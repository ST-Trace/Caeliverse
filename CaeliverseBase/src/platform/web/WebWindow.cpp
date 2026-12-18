// Web (Emscripten) 后端: 浏览器 DOM <canvas> 窗口与 HTML5 事件适配。
//
// - 窗口即页面中的一个 <canvas> (默认选择器 "#canvas")；逻辑尺寸 = canvas 的 CSS 像素尺寸，
//   物理像素 = 逻辑尺寸 * devicePixelRatio (scale)。Base 同步 canvas.width/height (帧缓冲尺寸)。
// - 事件由 emscripten_set_*_callback 注册的 HTML5 回调在浏览器主线程直接入队，
//   PollEvent/PollEvents 非阻塞出队；Pump() 不需要额外取事件。阻塞 while 循环会卡死页面,
//   宿主主循环需使用 emscripten_set_main_loop(_arg)。
// - 进入全屏时 canvas 内联 CSS 尺寸设为 100vw/100vh, 退出恢复; 状态以 fullscreenchange 为准。
// - 键盘 / 焦点 / resize 监听注册在 window 上, 建议一个页面只创建一个 Web 窗口。
// - 未接入系统 IME (不产生 CompositionUpdated); 全屏受浏览器用户手势限制;
//   浏览器不允许脚本最小化/最大化顶层窗口 (Minimize/Maximize 为 no-op)。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#include <emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

// ---- 浏览器 DOM 辅助函数 (所有名字带 CaeliverseWeb 前缀，避免与页面 JS 冲突) ----

EM_JS(int, CaeliverseWebHasDom, (), {
  return (typeof document !== 'undefined' && typeof window !== 'undefined' && document !== null) ? 1 : 0;
});

EM_JS(int, CaeliverseWebEnsureCanvas, (const char* selector), {
  if (typeof document === 'undefined') return 0;
  var sel = UTF8ToString(selector);
  var el = null;
  try {
    el = document.querySelector(sel);
  } catch (e) {
    return 0;
  }
  if (!el) {
    // 仅对简单的 #id 选择器自动创建 <canvas>; 复杂选择器要求页面预先提供元素。
    if (sel.length > 1 && sel.charAt(0) === '#' && !/[^A-Za-z0-9_-]/.test(sel.substring(1))) {
      el = document.createElement('canvas');
      el.id = sel.substring(1);
      (document.body || document.documentElement).appendChild(el);
    } else {
      return 0;
    }
  }
  if (el.tagName !== 'CANVAS') return 0;
  if (el.getAttribute('tabindex') === null) el.tabIndex = 0;
  if (!el.style.touchAction) el.style.touchAction = 'none';
  if (!el.__caeliverseInit) {
    el.__caeliverseInit = true;
    el.addEventListener('contextmenu', function(e) { e.preventDefault(); });
    el.style.userSelect = 'none';
    el.style.webkitUserSelect = 'none';
  }
  return 1;
});

EM_JS(double, CaeliverseWebGetDevicePixelRatio, (), {
  return (typeof window !== 'undefined' && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1.0;
});

EM_JS(double, CaeliverseWebGetCanvasCssWidth, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.getBoundingClientRect().width : 0.0;
});

EM_JS(double, CaeliverseWebGetCanvasCssHeight, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.getBoundingClientRect().height : 0.0;
});

EM_JS(void, CaeliverseWebSetCanvasShown, (const char* selector, int shown), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  if (shown) {
    if (el.__caeliverseSavedDisplay !== undefined) {
      el.style.display = el.__caeliverseSavedDisplay;
      delete el.__caeliverseSavedDisplay;
    }
  } else if (el.style.display !== 'none') {
    el.__caeliverseSavedDisplay = el.style.display;
    el.style.display = 'none';
  }
});

EM_JS(void, CaeliverseWebSetDocumentTitle, (const char* utf8), {
  if (typeof document !== 'undefined') document.title = UTF8ToString(utf8);
});

EM_JS(int, CaeliverseWebHasDocumentFocus, (), {
  return (typeof document !== 'undefined' && document.hasFocus) ? (document.hasFocus() ? 1 : 0) : 1;
});

EM_JS(int, CaeliverseWebIsDocumentHidden, (), {
  return (typeof document !== 'undefined' && (document.visibilityState === 'hidden' || document.hidden)) ? 1 : 0;
});

EM_JS(int, CaeliverseWebIsCanvasFullscreen, (const char* selector), {
  if (typeof document === 'undefined') return 0;
  var el = document.querySelector(UTF8ToString(selector));
  var fs = document.fullscreenElement || document.webkitFullscreenElement || null;
  return (el && fs === el) ? 1 : 0;
});

// 全屏时让 canvas 填满视口 (100vw/100vh); 退出时恢复此前的内联 CSS 尺寸。
EM_JS(void, CaeliverseWebSetCanvasFullscreenSize, (const char* selector, int fullscreen), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  if (fullscreen) {
    if (el.__caeliverseFullscreenCss) return;
    el.__caeliverseFullscreenCss = { width: el.style.width, height: el.style.height };
    el.style.width = '100vw';
    el.style.height = '100vh';
  } else {
    if (!el.__caeliverseFullscreenCss) return;
    el.style.width = el.__caeliverseFullscreenCss.width;
    el.style.height = el.__caeliverseFullscreenCss.height;
    delete el.__caeliverseFullscreenCss;
  }
});

// 监听 canvas 布局尺寸变化 (ResizeObserver, 例如响应式 CSS/视口变化/全屏) 与
// devicePixelRatio 变化 (matchMedia resolution, 例如浏览器缩放/跨屏拖动)。
// 触发时派发 window resize 事件, 复用已注册的 Emscripten resize 回调同步指标。
EM_JS(void, CaeliverseWebInstallLayoutObservers, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  function notify() {
    window.dispatchEvent(new Event('resize'));
  }
  if (typeof ResizeObserver !== 'undefined' && !el.__caeliverseResizeObserver) {
    el.__caeliverseResizeObserver = new ResizeObserver(function() { notify(); });
    el.__caeliverseResizeObserver.observe(el);
  }
  function armDpr() {
    if (!window.matchMedia) return;
    var dpr = (window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
    var mq = null;
    try {
      mq = window.matchMedia('(resolution: ' + dpr + 'dppx)');
    } catch (e) {
      return;
    }
    if (!mq) return;
    var handler = function() { armDpr(); notify(); };
    if (mq.addEventListener) mq.addEventListener('change', handler, { once: true });
    else if (mq.addListener) mq.addListener(handler);
    el.__caeliverseDprQuery = mq;
    el.__caeliverseDprHandler = handler;
  }
  armDpr();
});

EM_JS(void, CaeliverseWebDisposeLayoutObservers, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  if (el.__caeliverseResizeObserver) {
    el.__caeliverseResizeObserver.disconnect();
    el.__caeliverseResizeObserver = null;
  }
  if (el.__caeliverseDprQuery && el.__caeliverseDprHandler) {
    if (el.__caeliverseDprQuery.removeEventListener) {
      el.__caeliverseDprQuery.removeEventListener('change', el.__caeliverseDprHandler);
    } else if (el.__caeliverseDprQuery.removeListener) {
      el.__caeliverseDprQuery.removeListener(el.__caeliverseDprHandler);
    }
    el.__caeliverseDprQuery = null;
    el.__caeliverseDprHandler = null;
  }
});

EM_JS(void, CaeliverseWebFocusCanvas, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  if (el && el.focus) {
    try {
      el.focus({ preventScroll: true });
    } catch (e) {
      el.focus();
    }
  }
});

EM_JS(void, CaeliverseWebClientToCanvas, (const char* selector, double clientX, double clientY,
                                          double* outX, double* outY), {
  var el = document.querySelector(UTF8ToString(selector));
  var r = el ? el.getBoundingClientRect() : { left: 0, top: 0 };
  HEAPF64[outX >> 3] = clientX - r.left;
  HEAPF64[outY >> 3] = clientY - r.top;
});

namespace Caeliverse::Base {
namespace {

constexpr double kWheelPixelsPerNotch = 100.0;
constexpr double kWheelLinesPerNotch = 3.0;

struct DomCodeEntry {
    std::string_view code;
    Key key;
};

constexpr DomCodeEntry kDomCodeTable[] = {
    {"Escape", Key::Escape},
    {"Enter", Key::Enter},
    {"Tab", Key::Tab},
    {"Backspace", Key::Backspace},
    {"Space", Key::Space},
    {"Insert", Key::Insert},
    {"Delete", Key::Delete},
    {"Home", Key::Home},
    {"End", Key::End},
    {"PageUp", Key::PageUp},
    {"PageDown", Key::PageDown},
    {"ArrowLeft", Key::Left},
    {"ArrowUp", Key::Up},
    {"ArrowRight", Key::Right},
    {"ArrowDown", Key::Down},
    {"CapsLock", Key::CapsLock},
    {"ScrollLock", Key::ScrollLock},
    {"NumLock", Key::NumLock},
    {"PrintScreen", Key::PrintScreen},
    {"Pause", Key::Pause},
    {"ContextMenu", Key::Menu},
    {"F1", Key::F1},
    {"F2", Key::F2},
    {"F3", Key::F3},
    {"F4", Key::F4},
    {"F5", Key::F5},
    {"F6", Key::F6},
    {"F7", Key::F7},
    {"F8", Key::F8},
    {"F9", Key::F9},
    {"F10", Key::F10},
    {"F11", Key::F11},
    {"F12", Key::F12},
    {"F13", Key::F13},
    {"F14", Key::F14},
    {"F15", Key::F15},
    {"F16", Key::F16},
    {"F17", Key::F17},
    {"F18", Key::F18},
    {"F19", Key::F19},
    {"F20", Key::F20},
    {"F21", Key::F21},
    {"F22", Key::F22},
    {"F23", Key::F23},
    {"F24", Key::F24},
    {"Minus", Key::Minus},
    {"Equal", Key::Equal},
    {"BracketLeft", Key::LeftBracket},
    {"BracketRight", Key::RightBracket},
    {"Backslash", Key::Backslash},
    {"Semicolon", Key::Semicolon},
    {"Quote", Key::Apostrophe},
    {"Backquote", Key::Grave},
    {"Comma", Key::Comma},
    {"Period", Key::Period},
    {"Slash", Key::Slash},
    {"NumpadMultiply", Key::NumpadMultiply},
    {"NumpadAdd", Key::NumpadAdd},
    {"NumpadSubtract", Key::NumpadSubtract},
    {"NumpadDecimal", Key::NumpadDecimal},
    {"NumpadDivide", Key::NumpadDivide},
    {"NumpadEnter", Key::NumpadEnter},
    {"ShiftLeft", Key::LeftShift},
    {"ShiftRight", Key::RightShift},
    {"ControlLeft", Key::LeftControl},
    {"ControlRight", Key::RightControl},
    {"AltLeft", Key::LeftAlt},
    {"AltRight", Key::RightAlt},
    {"MetaLeft", Key::LeftSuper},
    {"MetaRight", Key::RightSuper},
    {"OSLeft", Key::LeftSuper},
    {"OSRight", Key::RightSuper},
};

std::string_view CStrView(const char* value) noexcept {
    return value != nullptr ? std::string_view(value) : std::string_view();
}

// DOM KeyboardEvent.code -> 物理按键 (与布局无关; 优先使用)。
Key KeyFromDomCode(std::string_view code) noexcept {
    if (code.size() == 4 && code.substr(0, 3) == "Key") {
        const char ch = code[3];
        if (ch >= 'A' && ch <= 'Z') {
            return static_cast<Key>(static_cast<std::uint16_t>(Key::A) + static_cast<std::uint16_t>(ch - 'A'));
        }
    }
    if (code.size() == 6 && code.substr(0, 5) == "Digit") {
        const char ch = code[5];
        if (ch >= '0' && ch <= '9') {
            return static_cast<Key>(static_cast<std::uint16_t>(Key::Digit0) + static_cast<std::uint16_t>(ch - '0'));
        }
    }
    if (code.size() == 7 && code.substr(0, 6) == "Numpad") {
        const char ch = code[6];
        if (ch >= '0' && ch <= '9') {
            return static_cast<Key>(static_cast<std::uint16_t>(Key::Numpad0) + static_cast<std::uint16_t>(ch - '0'));
        }
    }
    for (const auto& entry : kDomCodeTable) {
        if (entry.code == code) return entry.key;
    }
    return Key::Unknown;
}

// 旧浏览器缺少 KeyboardEvent.code 时退回 legacy keyCode (Windows VK 兼容值)。
Key KeyFromLegacyKeyCode(unsigned int keyCode, unsigned int location) noexcept {
    if (keyCode >= 0x41 && keyCode <= 0x5A) {
        return static_cast<Key>(static_cast<std::uint16_t>(Key::A) + static_cast<std::uint16_t>(keyCode - 0x41));
    }
    if (keyCode >= 0x30 && keyCode <= 0x39) {
        return static_cast<Key>(static_cast<std::uint16_t>(Key::Digit0) + static_cast<std::uint16_t>(keyCode - 0x30));
    }
    if (keyCode >= 0x60 && keyCode <= 0x69) {
        return static_cast<Key>(static_cast<std::uint16_t>(Key::Numpad0) + static_cast<std::uint16_t>(keyCode - 0x60));
    }
    if (keyCode >= 0x70 && keyCode <= 0x87) {
        return static_cast<Key>(static_cast<std::uint16_t>(Key::F1) + static_cast<std::uint16_t>(keyCode - 0x70));
    }
    switch (keyCode) {
    case 0x0D: return location == 3 ? Key::NumpadEnter : Key::Enter;
    case 0x1B: return Key::Escape;
    case 0x09: return Key::Tab;
    case 0x08: return Key::Backspace;
    case 0x20: return Key::Space;
    case 0x2D: return Key::Insert;
    case 0x2E: return Key::Delete;
    case 0x24: return Key::Home;
    case 0x23: return Key::End;
    case 0x21: return Key::PageUp;
    case 0x22: return Key::PageDown;
    case 0x25: return Key::Left;
    case 0x27: return Key::Right;
    case 0x26: return Key::Up;
    case 0x28: return Key::Down;
    case 0x14: return Key::CapsLock;
    case 0x91: return Key::ScrollLock;
    case 0x90: return Key::NumLock;
    case 0x2C: return Key::PrintScreen;
    case 0x13: return Key::Pause;
    case 0x5D: return Key::Menu;
    case 0x6A: return Key::NumpadMultiply;
    case 0x6B: return Key::NumpadAdd;
    case 0x6D: return Key::NumpadSubtract;
    case 0x6E: return Key::NumpadDecimal;
    case 0x6F: return Key::NumpadDivide;
    case 0x10: return location == 2 ? Key::RightShift : Key::LeftShift;
    case 0xA0: return Key::LeftShift;
    case 0xA1: return Key::RightShift;
    case 0x11: return location == 2 ? Key::RightControl : Key::LeftControl;
    case 0xA2: return Key::LeftControl;
    case 0xA3: return Key::RightControl;
    case 0x12: return location == 2 ? Key::RightAlt : Key::LeftAlt;
    case 0xA4: return Key::LeftAlt;
    case 0xA5: return Key::RightAlt;
    case 0x5B: return Key::LeftSuper;
    case 0x5C: return Key::RightSuper;
    case 0xBA: return Key::Semicolon;
    case 0xBB: return Key::Equal;
    case 0xBC: return Key::Comma;
    case 0xBD: return Key::Minus;
    case 0xBE: return Key::Period;
    case 0xBF: return Key::Slash;
    case 0xC0: return Key::Grave;
    case 0xDB: return Key::LeftBracket;
    case 0xDC: return Key::Backslash;
    case 0xDD: return Key::RightBracket;
    case 0xDE: return Key::Apostrophe;
    default: return Key::Unknown;
    }
}

Modifiers ModifiersFromEvent(const EmscriptenKeyboardEvent& event) noexcept {
    Modifiers modifiers = Modifiers::None;
    if (event.shiftKey) modifiers |= Modifiers::Shift;
    if (event.ctrlKey) modifiers |= Modifiers::Control;
    if (event.altKey) modifiers |= Modifiers::Alt;
    if (event.metaKey) modifiers |= Modifiers::Super;
    return modifiers;
}

Modifiers ModifiersFromEvent(const EmscriptenMouseEvent& event) noexcept {
    Modifiers modifiers = Modifiers::None;
    if (event.shiftKey) modifiers |= Modifiers::Shift;
    if (event.ctrlKey) modifiers |= Modifiers::Control;
    if (event.altKey) modifiers |= Modifiers::Alt;
    if (event.metaKey) modifiers |= Modifiers::Super;
    return modifiers;
}

Modifiers ModifiersFromEvent(const EmscriptenTouchEvent& event) noexcept {
    Modifiers modifiers = Modifiers::None;
    if (event.shiftKey) modifiers |= Modifiers::Shift;
    if (event.ctrlKey) modifiers |= Modifiers::Control;
    if (event.altKey) modifiers |= Modifiers::Alt;
    if (event.metaKey) modifiers |= Modifiers::Super;
    return modifiers;
}

MouseButton MouseButtonFromDom(unsigned short button) noexcept {
    switch (button) {
    case 0: return MouseButton::Left;
    case 1: return MouseButton::Middle;
    case 2: return MouseButton::Right;
    case 3: return MouseButton::Back;
    case 4: return MouseButton::Forward;
    default: return MouseButton::Unknown;
    }
}

std::uint32_t MouseButtonBit(MouseButton button) noexcept {
    if (button == MouseButton::Unknown) return 0;
    return 1u << static_cast<unsigned>(button);
}

// 是否恰好是一个可打印的 UTF-8 标量 (排除 "Dead" / "Enter" / "Unidentified" 等命名键)。
bool IsSinglePrintableScalar(std::string_view utf8) noexcept {
    if (utf8.empty()) return false;
    const auto lead = static_cast<unsigned char>(utf8[0]);
    std::size_t length = 1;
    if (lead < 0x80u) length = 1;
    else if ((lead & 0xE0u) == 0xC0u) length = 2;
    else if ((lead & 0xF0u) == 0xE0u) length = 3;
    else if ((lead & 0xF8u) == 0xF0u) length = 4;
    else return false;
    if (utf8.size() != length) return false;

    std::uint32_t cp = lead;
    if (length == 2) cp = ((lead & 0x1Fu) << 6) | (static_cast<unsigned char>(utf8[1]) & 0x3Fu);
    else if (length == 3) cp = ((lead & 0x0Fu) << 12) | ((static_cast<unsigned char>(utf8[1]) & 0x3Fu) << 6) |
                                 (static_cast<unsigned char>(utf8[2]) & 0x3Fu);
    else if (length == 4) cp = ((lead & 0x07u) << 18) | ((static_cast<unsigned char>(utf8[1]) & 0x3Fu) << 12) |
                                 ((static_cast<unsigned char>(utf8[2]) & 0x3Fu) << 6) |
                                 (static_cast<unsigned char>(utf8[3]) & 0x3Fu);
    if (cp < 0x20u || cp == 0x7Fu) return false;
    return cp <= 0x10FFFFu && !(cp >= 0xD800u && cp <= 0xDFFFu);
}

class WebBackend final : public PlatformBackend {
public:
    explicit WebBackend(WindowState& state) : _state(state) {}
    ~WebBackend() override { UnregisterCallbacks(); }

    Result<bool> Initialize(const WindowDesc& desc) {
        _threadId = std::this_thread::get_id(); // Emscripten 主线程 (单线程构建)

        if (desc.canvasSelector.empty()) {
            return std::unexpected(Error{ErrorCode::InvalidArgument, 0, "canvasSelector must not be empty"});
        }
        if (CaeliverseWebHasDom() == 0) {
            return std::unexpected(Error{ErrorCode::UnsupportedPlatform, 0,
                                         "Web window backend requires a browser DOM (document/window)"});
        }
        _canvasSelector.assign(desc.canvasSelector);
        const char* const selector = _canvasSelector.c_str();
        if (CaeliverseWebEnsureCanvas(selector) == 0) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Canvas not found or not a <canvas>: " + _canvasSelector});
        }

        const std::string titleUtf8(desc.title);
        CaeliverseWebSetDocumentTitle(titleUtf8.c_str());

        // 初始尺寸: CSS 尺寸 = 逻辑尺寸, canvas.width/height = 逻辑尺寸 * devicePixelRatio
        const double dpr = CurrentDpr();
        if (emscripten_set_element_css_size(selector, static_cast<double>(desc.width), static_cast<double>(desc.height)) !=
            EMSCRIPTEN_RESULT_SUCCESS) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Failed to set canvas CSS size: " + _canvasSelector});
        }
        const int pixelWidth = std::max(1, static_cast<int>(std::lround(static_cast<double>(desc.width) * dpr)));
        const int pixelHeight = std::max(1, static_cast<int>(std::lround(static_cast<double>(desc.height) * dpr)));
        if (emscripten_set_canvas_element_size(selector, pixelWidth, pixelHeight) != EMSCRIPTEN_RESULT_SUCCESS) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Failed to set canvas backing size: " + _canvasSelector});
        }

        _state._open = true;
        _state._shouldClose = false;
        _state._fullscreen = false;
        _state._minimized = false;
        _state._maximized = false;
        _state._scale = static_cast<float>(dpr);
        _state._logicalWidth = desc.width;
        _state._logicalHeight = desc.height;
        _state._pixelWidth = pixelWidth;
        _state._pixelHeight = pixelHeight;
        SyncMetrics(false);

        _userHidden = !desc.visible;
        if (_userHidden) CaeliverseWebSetCanvasShown(selector, 0);
        _state._visible = !_userHidden && CaeliverseWebIsDocumentHidden() == 0;
        _state._focused = _state._visible && CaeliverseWebHasDocumentFocus() != 0;

        RegisterCallbacks();
        CaeliverseWebInstallLayoutObservers(selector);
        if (desc.fullscreen) {
            // 全屏请求可能因缺少用户手势被排队 (defer=true), 实际状态以 fullscreenchange 为准。
            emscripten_request_fullscreen(selector, true);
        }
        return true;
    }

    bool CloseNative() override {
        if (_closed) return false;
        if (std::this_thread::get_id() != _threadId) return false;
        const char* const selector = _canvasSelector.c_str();
        // 先停止布局/DPR 观察器, 再退出真实全屏并恢复 canvas 显示与内联样式。
        CaeliverseWebDisposeLayoutObservers(selector);
        emscripten_exit_fullscreen();
        CaeliverseWebSetCanvasFullscreenSize(selector, 0);
        CaeliverseWebSetCanvasShown(selector, 1);
        UnregisterCallbacks();
        _closed = true;
        _mouseButtons = 0;
        _mouseInside = false;
        _hasMousePos = false;
        _activeTouches.clear();
        return true;
    }

    void Pump() override {
        // 浏览器事件由回调在发生时入队，无需额外轮询原生消息。
        // 兜底检测 DPR 变化: 某些环境 (浏览器缩放/CDP 模拟) 只改 devicePixelRatio 而不派发
        // resize 或 matchMedia change; 每次事件轮询时比较一次, 变化则同步并推送 ScaleChanged。
        if (!_closed && std::fabs(CurrentDpr() - static_cast<double>(_state._scale)) > 1e-4) {
            SyncMetrics(true);
        }
    }

    void SetTitle(std::string_view title) override {
        if (_closed) return;
        const std::string titleUtf8(title);
        CaeliverseWebSetDocumentTitle(titleUtf8.c_str());
    }

    void SetSize(int width, int height) override {
        if (_closed || width <= 0 || height <= 0) return;
        if (_state._fullscreen) return;
        if (emscripten_set_element_css_size(_canvasSelector.c_str(), static_cast<double>(width),
                                            static_cast<double>(height)) != EMSCRIPTEN_RESULT_SUCCESS) {
            return;
        }
        // 触发 Resized (或 ScaleChanged) 并同步 canvas.width/height。
        SyncMetrics(true);
    }

    void Show() override {
        if (_closed) return;
        _userHidden = false;
        CaeliverseWebSetCanvasShown(_canvasSelector.c_str(), 1);
        if (!_state._visible && CaeliverseWebIsDocumentHidden() == 0) {
            _state._visible = true;
            _state.PushSimpleEvent(EventType::Shown);
        }
        SyncMetrics(false);
    }

    void Hide() override {
        if (_closed) return;
        _userHidden = true;
        CaeliverseWebSetCanvasShown(_canvasSelector.c_str(), 0);
        if (_state._visible) {
            _state._visible = false;
            _state.PushSimpleEvent(EventType::Hidden);
        }
    }

    void Focus() override {
        if (_closed) return;
        CaeliverseWebFocusCanvas(_canvasSelector.c_str());
    }

    void Minimize() override {
        // 浏览器不允许脚本最小化顶层窗口。
    }

    void Maximize() override {
        // 浏览器不允许脚本最大化顶层窗口。
    }

    void Restore() override {
        if (_closed) return;
        if (_state._fullscreen) SetFullscreen(false);
    }

    void SetFullscreen(bool fullscreen) override {
        if (_closed) return;
        const char* const selector = _canvasSelector.c_str();
        if (fullscreen) {
            if (_state._fullscreen) return;
            // 浏览器要求全屏请求由用户手势触发; defer=true 时非手势调用会排队到下一次用户交互。
            // 请求被拒绝或尚未生效时状态保持 false, 以 fullscreenchange 事件为准。
            emscripten_request_fullscreen(selector, true);
        } else {
            // 退出全屏 (异步, 由 fullscreenchange 更新状态并恢复尺寸);
            // 不在全屏时调用会移除尚未触发的排队请求。
            emscripten_exit_fullscreen();
        }
    }

    void SetTextInputEnabled(bool /*enabled*/) override {
        // 未接入系统 IME: 开关只由公共层记录 (普通字符仍经 TextInput 上报)。
    }

    NativeWindowHandle NativeHandle() const override {
        NativeWindowHandle handle{};
        if (!_closed && !_canvasSelector.empty()) {
            handle.platform = NativePlatform::Web;
            // window: 指向后端持有的 canvas CSS 选择器 UTF-8 字符串 (NUL 结尾)，窗口存活期间有效。
            handle.window = const_cast<char*>(_canvasSelector.c_str());
            handle.display = nullptr;
            handle.windowId = 0;
        }
        return handle;
    }

private:
    static WebBackend* FromUserData(void* userData) noexcept {
        return static_cast<WebBackend*>(userData);
    }

    // ---- HTML5 回调 thunk (userData = this) ----
    static bool KeyDownCallback(int eventType, const EmscriptenKeyboardEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleKey(eventType == EMSCRIPTEN_EVENT_KEYDOWN, *event);
    }

    static bool KeyUpCallback(int eventType, const EmscriptenKeyboardEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleKey(eventType == EMSCRIPTEN_EVENT_KEYDOWN, *event);
    }

    static bool MouseDownCallback(int /*eventType*/, const EmscriptenMouseEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleMouseDown(*event);
    }

    static bool WindowMouseUpCallback(int /*eventType*/, const EmscriptenMouseEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleMouseUp(*event);
    }

    static bool WindowMouseMoveCallback(int /*eventType*/, const EmscriptenMouseEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleMouseMove(*event);
    }

    static bool CanvasMouseLeaveCallback(int /*eventType*/, const EmscriptenMouseEvent* /*event*/, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self == nullptr) return false;
        self->HandleMouseLeave();
        return false;
    }

    static bool WheelCallback(int /*eventType*/, const EmscriptenWheelEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleWheel(*event);
    }

    static bool TouchStartCallback(int eventType, const EmscriptenTouchEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleTouch(eventType, *event);
    }

    static bool TouchMoveCallback(int eventType, const EmscriptenTouchEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleTouch(eventType, *event);
    }

    static bool TouchEndCallback(int eventType, const EmscriptenTouchEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleTouch(eventType, *event);
    }

    static bool TouchCancelCallback(int eventType, const EmscriptenTouchEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        return self != nullptr && event != nullptr && self->HandleTouch(eventType, *event);
    }

    static bool FocusCallback(int /*eventType*/, const EmscriptenFocusEvent* /*event*/, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self == nullptr) return false;
        self->HandleFocus(true);
        return false;
    }

    static bool BlurCallback(int /*eventType*/, const EmscriptenFocusEvent* /*event*/, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self == nullptr) return false;
        self->HandleFocus(false);
        return false;
    }

    static bool ResizeCallback(int /*eventType*/, const EmscriptenUiEvent* /*event*/, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self != nullptr) self->SyncMetrics(true);
        return false;
    }

    static bool VisibilityCallback(int /*eventType*/, const EmscriptenVisibilityChangeEvent* event, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self != nullptr && event != nullptr) self->HandleVisibility(event->hidden);
        return false;
    }

    static bool FullscreenChangeCallback(int /*eventType*/, const EmscriptenFullscreenChangeEvent* /*event*/,
                                         void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self != nullptr) self->HandleFullscreenChange();
        return false;
    }

    static const char* BeforeUnloadCallback(int /*eventType*/, const void* /*reserved*/, void* userData) {
        WebBackend* self = FromUserData(userData);
        if (self != nullptr && !self->_closed) {
            self->_state._shouldClose = true;
            self->_state.PushSimpleEvent(EventType::CloseRequested);
        }
        return nullptr;
    }

    void RegisterCallbacks() {
        const char* const window = EMSCRIPTEN_EVENT_TARGET_WINDOW;
        const char* const document = EMSCRIPTEN_EVENT_TARGET_DOCUMENT;
        const char* const canvas = _canvasSelector.c_str();

        emscripten_set_keydown_callback(window, this, false, &WebBackend::KeyDownCallback);
        emscripten_set_keyup_callback(window, this, false, &WebBackend::KeyUpCallback);
        emscripten_set_focus_callback(window, this, false, &WebBackend::FocusCallback);
        emscripten_set_blur_callback(window, this, false, &WebBackend::BlurCallback);
        emscripten_set_resize_callback(window, this, false, &WebBackend::ResizeCallback);
        emscripten_set_mousemove_callback(window, this, false, &WebBackend::WindowMouseMoveCallback);
        emscripten_set_mouseup_callback(window, this, false, &WebBackend::WindowMouseUpCallback);

        emscripten_set_mousedown_callback(canvas, this, false, &WebBackend::MouseDownCallback);
        emscripten_set_mouseleave_callback(canvas, this, false, &WebBackend::CanvasMouseLeaveCallback);
        emscripten_set_wheel_callback(canvas, this, false, &WebBackend::WheelCallback);
        emscripten_set_touchstart_callback(canvas, this, false, &WebBackend::TouchStartCallback);
        emscripten_set_touchmove_callback(canvas, this, false, &WebBackend::TouchMoveCallback);
        emscripten_set_touchend_callback(canvas, this, false, &WebBackend::TouchEndCallback);
        emscripten_set_touchcancel_callback(canvas, this, false, &WebBackend::TouchCancelCallback);

        emscripten_set_visibilitychange_callback(this, false, &WebBackend::VisibilityCallback);
        emscripten_set_fullscreenchange_callback(document, this, false, &WebBackend::FullscreenChangeCallback);
        emscripten_set_beforeunload_callback(this, &WebBackend::BeforeUnloadCallback);
        _registered = true;
    }

    void UnregisterCallbacks() noexcept {
        if (!_registered) return;
        const char* const window = EMSCRIPTEN_EVENT_TARGET_WINDOW;
        const char* const document = EMSCRIPTEN_EVENT_TARGET_DOCUMENT;
        const char* const canvas = _canvasSelector.c_str();

        emscripten_set_keydown_callback(window, this, false, nullptr);
        emscripten_set_keyup_callback(window, this, false, nullptr);
        emscripten_set_focus_callback(window, this, false, nullptr);
        emscripten_set_blur_callback(window, this, false, nullptr);
        emscripten_set_resize_callback(window, this, false, nullptr);
        emscripten_set_mousemove_callback(window, this, false, nullptr);
        emscripten_set_mouseup_callback(window, this, false, nullptr);

        emscripten_set_mousedown_callback(canvas, this, false, nullptr);
        emscripten_set_mouseleave_callback(canvas, this, false, nullptr);
        emscripten_set_wheel_callback(canvas, this, false, nullptr);
        emscripten_set_touchstart_callback(canvas, this, false, nullptr);
        emscripten_set_touchmove_callback(canvas, this, false, nullptr);
        emscripten_set_touchend_callback(canvas, this, false, nullptr);
        emscripten_set_touchcancel_callback(canvas, this, false, nullptr);

        emscripten_set_visibilitychange_callback(this, false, nullptr);
        emscripten_set_fullscreenchange_callback(document, this, false, nullptr);
        emscripten_set_beforeunload_callback(this, nullptr);
        _registered = false;
    }

    double CurrentDpr() const {
        const double dpr = CaeliverseWebGetDevicePixelRatio();
        return dpr > 0.0 ? dpr : 1.0;
    }

    // 从 DOM 重新读取 scale 与 canvas CSS/帧缓冲尺寸; 在尺寸/DPR 变化时同步状态并按需推送事件。
    void SyncMetrics(bool emitEvents) {
        if (_closed) return;
        const char* const selector = _canvasSelector.c_str();
        const double dpr = CurrentDpr();
        const double cssWidth = CaeliverseWebGetCanvasCssWidth(selector);
        const double cssHeight = CaeliverseWebGetCanvasCssHeight(selector);
        if (!(cssWidth > 0.5) || !(cssHeight > 0.5)) {
            // display:none (Hidden) 时 rect 为 0, 保持原尺寸不变。
            return;
        }

        const int logicalWidth = std::max(1, static_cast<int>(std::lround(cssWidth)));
        const int logicalHeight = std::max(1, static_cast<int>(std::lround(cssHeight)));
        const float scale = static_cast<float>(dpr);
        const int pixelWidth = std::max(1, static_cast<int>(std::lround(cssWidth * dpr)));
        const int pixelHeight = std::max(1, static_cast<int>(std::lround(cssHeight * dpr)));

        int bufferWidth = 0;
        int bufferHeight = 0;
        if (emscripten_get_canvas_element_size(selector, &bufferWidth, &bufferHeight) == EMSCRIPTEN_RESULT_SUCCESS) {
            if (bufferWidth != pixelWidth || bufferHeight != pixelHeight) {
                emscripten_set_canvas_element_size(selector, pixelWidth, pixelHeight);
            }
        }

        const bool scaleChanged = std::fabs(scale - _state._scale) > 1e-4f;
        const bool sizeChanged = logicalWidth != _state._logicalWidth || logicalHeight != _state._logicalHeight ||
                                 pixelWidth != _state._pixelWidth || pixelHeight != _state._pixelHeight;

        _state._scale = scale;
        _state._logicalWidth = logicalWidth;
        _state._logicalHeight = logicalHeight;
        _state._pixelWidth = pixelWidth;
        _state._pixelHeight = pixelHeight;

        if (!emitEvents) return;
        if (scaleChanged) {
            _state.PushScaleChangedEvent();
        } else if (sizeChanged) {
            _state.PushResizedEvent();
        }
    }

    void ClientToCanvas(double clientX, double clientY, double& x, double& y) const {
        CaeliverseWebClientToCanvas(_canvasSelector.c_str(), clientX, clientY, &x, &y);
    }

    bool HandleKey(bool down, const EmscriptenKeyboardEvent& event) {
        if (_closed) return false;
        const std::string_view code = CStrView(event.code);
        Key key = Key::Unknown;
        if (!code.empty()) key = KeyFromDomCode(code);
        if (key == Key::Unknown) key = KeyFromLegacyKeyCode(event.keyCode, event.location);

        const Modifiers modifiers = ModifiersFromEvent(event);
        bool consumed = false;
        if (key != Key::Unknown) {
            Event e;
            e.type = down ? EventType::KeyDown : EventType::KeyUp;
            e.key = key;
            e.modifiers = modifiers;
            e.repeat = down && event.repeat;
            _state.PushEvent(std::move(e));
            consumed = true;
        }

        if (down) {
            // Ctrl/Meta 组合是浏览器快捷键，不产生文本; Ctrl+Alt 视为 AltGr 布局字符。
            const bool shortcut = event.metaKey || (event.ctrlKey && !event.altKey);
            const std::string_view text = CStrView(event.key);
            if (!shortcut && IsSinglePrintableScalar(text)) {
                Event e;
                e.type = EventType::TextInput;
                e.text.assign(text);
                _state.PushEvent(std::move(e));
                consumed = true;
            }
        }

        // 已处理的按键阻止浏览器默认行为 (滚动/焦点切换/页面查找); 带 Ctrl/Meta 的快捷键放行。
        return consumed && !event.ctrlKey && !event.metaKey;
    }

    bool HandleMouseDown(const EmscriptenMouseEvent& event) {
        if (_closed) return false;
        const MouseButton button = MouseButtonFromDom(event.button);
        if (button == MouseButton::Unknown) return false;
        double x = 0.0;
        double y = 0.0;
        ClientToCanvas(event.clientX, event.clientY, x, y);
        _mouseX = static_cast<float>(x);
        _mouseY = static_cast<float>(y);
        _mouseInside = true;
        _hasMousePos = true;
        _mouseButtons |= MouseButtonBit(button);

        Event e;
        e.type = EventType::MouseButtonDown;
        e.button = button;
        e.x = _mouseX;
        e.y = _mouseY;
        e.modifiers = ModifiersFromEvent(event);
        _state.PushEvent(std::move(e));
        return true;
    }

    bool HandleMouseUp(const EmscriptenMouseEvent& event) {
        if (_closed) return false;
        const MouseButton button = MouseButtonFromDom(event.button);
        if (button == MouseButton::Unknown) return false;
        const std::uint32_t bit = MouseButtonBit(button);
        if ((_mouseButtons & bit) == 0) return false; // 按下不在本 canvas 上 (或未记录)
        _mouseButtons &= ~bit;

        double x = 0.0;
        double y = 0.0;
        ClientToCanvas(event.clientX, event.clientY, x, y);
        _mouseX = static_cast<float>(x);
        _mouseY = static_cast<float>(y);
        _hasMousePos = true;

        Event e;
        e.type = EventType::MouseButtonUp;
        e.button = button;
        e.x = _mouseX;
        e.y = _mouseY;
        e.modifiers = ModifiersFromEvent(event);
        _state.PushEvent(std::move(e));
        return true;
    }

    bool HandleMouseMove(const EmscriptenMouseEvent& event) {
        if (_closed) return false;
        double rawX = 0.0;
        double rawY = 0.0;
        ClientToCanvas(event.clientX, event.clientY, rawX, rawY);
        const float x = static_cast<float>(rawX);
        const float y = static_cast<float>(rawY);
        const double cssWidth = CaeliverseWebGetCanvasCssWidth(_canvasSelector.c_str());
        const double cssHeight = CaeliverseWebGetCanvasCssHeight(_canvasSelector.c_str());
        if (!(cssWidth > 0.5) || !(cssHeight > 0.5)) return false;
        const bool inside = rawX >= 0.0 && rawY >= 0.0 && rawX < cssWidth && rawY < cssHeight;
        const Modifiers modifiers = ModifiersFromEvent(event);

        if (inside && !_mouseInside) {
            _mouseInside = true;
            _hasMousePos = true;
            _mouseX = x;
            _mouseY = y;
            _state.PushSimpleEvent(EventType::MouseEntered);
            PushMouseMoved(x, y, 0.0f, 0.0f, modifiers);
            return true;
        }
        if (!inside && _mouseInside) {
            _mouseInside = false;
            if (_mouseButtons == 0) {
                _hasMousePos = false;
            }
            _state.PushSimpleEvent(EventType::MouseExited);
            // 按键仍按下时继续保持拖拽 (近似 Win32 SetCapture): 保留上次位置以便 delta 连续,
            // 下方继续上报 MouseMoved。
        }
        if (inside || _mouseButtons != 0) {
            const float deltaX = _hasMousePos ? x - _mouseX : 0.0f;
            const float deltaY = _hasMousePos ? y - _mouseY : 0.0f;
            _mouseX = x;
            _mouseY = y;
            _hasMousePos = true;
            PushMouseMoved(x, y, deltaX, deltaY, modifiers);
            return true;
        }
        return false;
    }

    void HandleMouseLeave() {
        if (_closed || !_mouseInside) return;
        _mouseInside = false;
        _hasMousePos = false;
        _state.PushSimpleEvent(EventType::MouseExited);
    }

    void PushMouseMoved(float x, float y, float deltaX, float deltaY, Modifiers modifiers) {
        Event e;
        e.type = EventType::MouseMoved;
        e.x = x;
        e.y = y;
        e.deltaX = deltaX;
        e.deltaY = deltaY;
        e.modifiers = modifiers;
        _state.PushEvent(std::move(e));
    }

    bool HandleWheel(const EmscriptenWheelEvent& event) {
        if (_closed) return false;
        double rawX = 0.0;
        double rawY = 0.0;
        ClientToCanvas(event.mouse.clientX, event.mouse.clientY, rawX, rawY);

        double notchesX = 0.0;
        double notchesY = 0.0;
        if (event.deltaMode == DOM_DELTA_LINE) {
            notchesX = event.deltaX / kWheelLinesPerNotch;
            notchesY = event.deltaY / kWheelLinesPerNotch;
        } else if (event.deltaMode == DOM_DELTA_PAGE) {
            notchesX = event.deltaX;
            notchesY = event.deltaY;
        } else { // DOM_DELTA_PIXEL (0) 及未知模式按像素处理
            notchesX = event.deltaX / kWheelPixelsPerNotch;
            notchesY = event.deltaY / kWheelPixelsPerNotch;
        }
        if (notchesX == 0.0 && notchesY == 0.0) return false;

        Event e;
        e.type = EventType::MouseWheel;
        e.x = static_cast<float>(rawX);
        e.y = static_cast<float>(rawY);
        e.deltaX = static_cast<float>(notchesX);
        // DOM deltaY > 0 表示向下滚动; 本引擎约定 deltaY > 0 表示向上/远离用户。
        e.deltaY = static_cast<float>(-notchesY);
        e.modifiers = ModifiersFromEvent(event.mouse);
        _state.PushEvent(std::move(e));
        return true;
    }

    bool HandleTouch(int eventType, const EmscriptenTouchEvent& event) {
        if (_closed) return false;
        const Modifiers modifiers = ModifiersFromEvent(event);
        const int count = std::clamp(event.numTouches, 0, 32);

        if (eventType == EMSCRIPTEN_EVENT_TOUCHSTART) {
            for (int i = 0; i < count; ++i) {
                const EmscriptenTouchPoint& point = event.touches[i];
                if (!point.isChanged || !point.onTarget) continue;
                const auto id = static_cast<std::int32_t>(point.identifier);
                const float x = static_cast<float>(point.targetX);
                const float y = static_cast<float>(point.targetY);
                _activeTouches[id] = {x, y};

                Event e;
                e.type = EventType::TouchBegan;
                e.touchId = id;
                e.x = x;
                e.y = y;
                e.pressure = 0.0f; // Emscripten HTML5 触摸事件不提供压力
                e.modifiers = modifiers;
                _state.PushEvent(std::move(e));
            }
            return true;
        }

        if (eventType == EMSCRIPTEN_EVENT_TOUCHMOVE) {
            for (int i = 0; i < count; ++i) {
                const EmscriptenTouchPoint& point = event.touches[i];
                if (!point.isChanged) continue;
                const auto id = static_cast<std::int32_t>(point.identifier);
                const auto it = _activeTouches.find(id);
                if (it == _activeTouches.end()) continue;
                const float x = static_cast<float>(point.targetX);
                const float y = static_cast<float>(point.targetY);

                Event e;
                e.type = EventType::TouchMoved;
                e.touchId = id;
                e.x = x;
                e.y = y;
                e.deltaX = x - it->second.first;
                e.deltaY = y - it->second.second;
                e.pressure = 0.0f;
                e.modifiers = modifiers;
                it->second = {x, y};
                _state.PushEvent(std::move(e));
            }
            return true;
        }

        if (eventType == EMSCRIPTEN_EVENT_TOUCHEND) {
            for (int i = 0; i < count; ++i) {
                const EmscriptenTouchPoint& point = event.touches[i];
                if (!point.isChanged) continue;
                const auto id = static_cast<std::int32_t>(point.identifier);
                const auto it = _activeTouches.find(id);
                if (it == _activeTouches.end()) continue;
                _activeTouches.erase(it);

                Event e;
                e.type = EventType::TouchEnded;
                e.touchId = id;
                e.x = static_cast<float>(point.targetX);
                e.y = static_cast<float>(point.targetY);
                e.modifiers = modifiers;
                _state.PushEvent(std::move(e));
            }
            return true;
        }

        if (eventType == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
            for (const auto& [id, pos] : _activeTouches) {
                Event e;
                e.type = EventType::TouchCancelled;
                e.touchId = id;
                e.x = pos.first;
                e.y = pos.second;
                e.modifiers = modifiers;
                _state.PushEvent(std::move(e));
            }
            _activeTouches.clear();
            return true;
        }
        return false;
    }

    void HandleFocus(bool focused) {
        if (_closed) return;
        if (focused) {
            if (!_state._focused) {
                _state._focused = true;
                _state.PushSimpleEvent(EventType::FocusGained);
            }
            return;
        }
        _mouseButtons = 0;
        if (_state._focused) {
            _state._focused = false;
            _state.PushSimpleEvent(EventType::FocusLost);
        }
    }

    void HandleVisibility(bool hidden) {
        if (_closed) return;
        if (hidden) {
            if (_state._visible) {
                _state._visible = false;
                _state.PushSimpleEvent(EventType::Hidden);
            }
            return;
        }
        if (!_userHidden && !_state._visible) {
            _state._visible = true;
            _state.PushSimpleEvent(EventType::Shown);
            SyncMetrics(false);
        }
    }

    void HandleFullscreenChange() {
        if (_closed) return;
        const char* const selector = _canvasSelector.c_str();
        const bool fullscreen = CaeliverseWebIsCanvasFullscreen(selector) != 0;
        if (fullscreen == _state._fullscreen) return;
        _state._fullscreen = fullscreen;
        // 进入全屏: canvas 铺满视口 (100vw/100vh); 退出: 恢复此前的窗口尺寸。
        CaeliverseWebSetCanvasFullscreenSize(selector, fullscreen ? 1 : 0);
        SyncMetrics(true); // 尺寸/DPI 变化经 Resized 或 ScaleChanged 上报
    }

    WindowState& _state;
    std::thread::id _threadId;
    std::string _canvasSelector;
    bool _registered = false;
    bool _closed = false;
    bool _userHidden = false;

    std::uint32_t _mouseButtons = 0;
    bool _mouseInside = false;
    bool _hasMousePos = false;
    float _mouseX = 0.0f;
    float _mouseY = 0.0f;

    std::map<std::int32_t, std::pair<float, float>> _activeTouches;
};

} // namespace

Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<WebBackend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
