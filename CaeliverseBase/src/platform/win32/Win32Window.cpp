#include <Caeliverse/Base/Window.hpp>

#include "shared/Utf.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <imm.h>

// windowsx.h 将 IsMinimized / IsMaximized 定义为宏, 与 Window 的状态查询方法重名
#ifdef IsMinimized
#undef IsMinimized
#endif
#ifdef IsMaximized
#undef IsMaximized
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Caeliverse::Base {
namespace {

constexpr wchar_t kWindowClassName[] = L"CaeliverseBaseWindow";
constexpr int kBaseDpi = 96;

UINT DpiForWindow(HWND _hwnd) noexcept {
    const UINT dpi = GetDpiForWindow(_hwnd);
    return dpi != 0 ? dpi : static_cast<UINT>(kBaseDpi);
}

UINT SystemDpi() noexcept {
    const UINT dpi = GetDpiForSystem();
    return dpi != 0 ? dpi : static_cast<UINT>(kBaseDpi);
}

float ScaleFromDpi(UINT dpi) noexcept {
    return static_cast<float>(dpi) / static_cast<float>(kBaseDpi);
}

Modifiers CurrentModifiers() noexcept {
    Modifiers mods = Modifiers::None;
    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) mods |= Modifiers::Shift;
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) mods |= Modifiers::Control;
    if ((GetKeyState(VK_MENU) & 0x8000) != 0) mods |= Modifiers::Alt;
    if (((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0) mods |= Modifiers::Super;
    if ((GetKeyState(VK_CAPITAL) & 1) != 0) mods |= Modifiers::CapsLock;
    if ((GetKeyState(VK_NUMLOCK) & 1) != 0) mods |= Modifiers::NumLock;
    return mods;
}

// Scan code set 1 (AT) -> 物理按键。与系统键盘布局无关。
Key KeyFromScancode(std::uint8_t sc, bool extended) noexcept {
    switch (sc) {
    case 0x01: return Key::Escape;
    case 0x02: return Key::Digit1;
    case 0x03: return Key::Digit2;
    case 0x04: return Key::Digit3;
    case 0x05: return Key::Digit4;
    case 0x06: return Key::Digit5;
    case 0x07: return Key::Digit6;
    case 0x08: return Key::Digit7;
    case 0x09: return Key::Digit8;
    case 0x0A: return Key::Digit9;
    case 0x0B: return Key::Digit0;
    case 0x0C: return Key::Minus;
    case 0x0D: return Key::Equal;
    case 0x0E: return Key::Backspace;
    case 0x0F: return Key::Tab;
    case 0x10: return Key::Q;
    case 0x11: return Key::W;
    case 0x12: return Key::E;
    case 0x13: return Key::R;
    case 0x14: return Key::T;
    case 0x15: return Key::Y;
    case 0x16: return Key::U;
    case 0x17: return Key::I;
    case 0x18: return Key::O;
    case 0x19: return Key::P;
    case 0x1A: return Key::LeftBracket;
    case 0x1B: return Key::RightBracket;
    case 0x1C: return extended ? Key::NumpadEnter : Key::Enter;
    case 0x1D: return extended ? Key::RightControl : Key::LeftControl;
    case 0x1E: return Key::A;
    case 0x1F: return Key::S;
    case 0x20: return Key::D;
    case 0x21: return Key::F;
    case 0x22: return Key::G;
    case 0x23: return Key::H;
    case 0x24: return Key::J;
    case 0x25: return Key::K;
    case 0x26: return Key::L;
    case 0x27: return Key::Semicolon;
    case 0x28: return Key::Apostrophe;
    case 0x29: return Key::Grave;
    case 0x2A: return Key::LeftShift;
    case 0x2B: return Key::Backslash;
    case 0x2C: return Key::Z;
    case 0x2D: return Key::X;
    case 0x2E: return Key::C;
    case 0x2F: return Key::V;
    case 0x30: return Key::B;
    case 0x31: return Key::N;
    case 0x32: return Key::M;
    case 0x33: return Key::Comma;
    case 0x34: return Key::Period;
    case 0x35: return extended ? Key::NumpadDivide : Key::Slash;
    case 0x36: return Key::RightShift;
    case 0x37: return extended ? Key::PrintScreen : Key::NumpadMultiply;
    case 0x38: return extended ? Key::RightAlt : Key::LeftAlt;
    case 0x39: return Key::Space;
    case 0x3A: return Key::CapsLock;
    case 0x3B: return Key::F1;
    case 0x3C: return Key::F2;
    case 0x3D: return Key::F3;
    case 0x3E: return Key::F4;
    case 0x3F: return Key::F5;
    case 0x40: return Key::F6;
    case 0x41: return Key::F7;
    case 0x42: return Key::F8;
    case 0x43: return Key::F9;
    case 0x44: return Key::F10;
    case 0x45: return extended ? Key::Pause : Key::NumLock;
    case 0x46: return Key::ScrollLock;
    case 0x47: return extended ? Key::Home : Key::Numpad7;
    case 0x48: return extended ? Key::Up : Key::Numpad8;
    case 0x49: return extended ? Key::PageUp : Key::Numpad9;
    case 0x4A: return Key::NumpadSubtract;
    case 0x4B: return extended ? Key::Left : Key::Numpad4;
    case 0x4C: return extended ? Key::Unknown : Key::Numpad5;
    case 0x4D: return extended ? Key::Right : Key::Numpad6;
    case 0x4E: return Key::NumpadAdd;
    case 0x4F: return extended ? Key::End : Key::Numpad1;
    case 0x50: return extended ? Key::Down : Key::Numpad2;
    case 0x51: return extended ? Key::PageDown : Key::Numpad3;
    case 0x52: return extended ? Key::Insert : Key::Numpad0;
    case 0x53: return extended ? Key::Delete : Key::NumpadDecimal;
    case 0x57: return Key::F11;
    case 0x58: return Key::F12;
    case 0x5B: return Key::LeftSuper;
    case 0x5C: return Key::RightSuper;
    case 0x5D: return Key::Menu;
    default: return Key::Unknown;
    }
}

unsigned MouseButtonBit(MouseButton button) noexcept {
    switch (button) {
    case MouseButton::Left: return 1u << 0;
    case MouseButton::Right: return 1u << 1;
    case MouseButton::Middle: return 1u << 2;
    case MouseButton::Back: return 1u << 3;
    case MouseButton::Forward: return 1u << 4;
    default: return 0;
    }
}

} // namespace

struct Window::Impl {
    HWND _hwnd = nullptr;
    HINSTANCE _hinstance = nullptr;
    DWORD _threadId = 0;
    std::deque<Event> _queue;

    bool _open = false;
    bool _creating = false;
    bool _shouldClose = false;
    bool _visible = false;
    bool _focused = false;
    bool _minimized = false;
    bool _maximized = false;
    bool _fullscreen = false;

    bool _mouseTracked = false;
    bool _hasMousePosition = false;
    float _mouseX = 0.0f;
    float _mouseY = 0.0f;
    unsigned _mouseButtonsDown = 0;

    int _logicalWidth = 0;
    int _logicalHeight = 0;
    int _pixelWidth = 0;
    int _pixelHeight = 0;
    float _scale = 1.0f;

    WINDOWPLACEMENT _savedPlacement{sizeof(WINDOWPLACEMENT)};
    LONG_PTR _savedStyle = 0;
    LONG_PTR _savedExStyle = 0;

    bool _textInputEnabled = true;
    HIMC _imeContext = nullptr; // 关闭文本输入时保存的 IME 上下文
    std::string _composition;
    int _compositionCursor = 0;
    wchar_t _pendingHighSurrogate = 0;

    // ---- 内部工具 ----
    void PushEvent(Event event) {
        if (_creating) return;
        _queue.push_back(std::move(event));
    }

    void PushSimpleEvent(EventType type) {
        Event e;
        e.type = type;
        PushEvent(std::move(e));
    }

    void PushResizedEvent() {
        Event e;
        e.type = EventType::Resized;
        e.width = _logicalWidth;
        e.height = _logicalHeight;
        e.pixelWidth = _pixelWidth;
        e.pixelHeight = _pixelHeight;
        e.scale = _scale;
        PushEvent(std::move(e));
    }

    void UpdateClientSize() {
        RECT rc{};
        if (_hwnd != nullptr && GetClientRect(_hwnd, &rc)) {
            _pixelWidth = rc.right - rc.left;
            _pixelHeight = rc.bottom - rc.top;
            _logicalWidth = static_cast<int>(std::lround(static_cast<float>(_pixelWidth) / _scale));
            _logicalHeight = static_cast<int>(std::lround(static_cast<float>(_pixelHeight) / _scale));
        }
    }

    void PumpThreadMessages() {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) continue; // 不使用阻塞消息循环, 丢弃线程退出标记
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    void SetComposition(std::string text, int cursor) {
        if (_composition == text && _compositionCursor == cursor) return;
        _composition = std::move(text);
        _compositionCursor = cursor;
        Event e;
        e.type = EventType::CompositionUpdated;
        e.text = _composition;
        e.cursor = cursor;
        PushEvent(std::move(e));
    }

    void HandleTextUnit(wchar_t unit) {
        char32_t cp = 0;
        const auto u = static_cast<std::uint16_t>(unit);
        if (u >= 0xD800 && u <= 0xDBFF) {
            _pendingHighSurrogate = unit;
            return;
        }
        if (u >= 0xDC00 && u <= 0xDFFF) {
            if (_pendingHighSurrogate == 0) return; // 孤立低代理
            const auto high = static_cast<std::uint16_t>(_pendingHighSurrogate);
            _pendingHighSurrogate = 0;
            cp = 0x10000 + ((static_cast<char32_t>(high) - 0xD800) << 10) + (static_cast<char32_t>(u) - 0xDC00);
        } else {
            _pendingHighSurrogate = 0;
            if (u < 0x20 || u == 0x7F) return; // 过滤控制字符 (Enter/Backspace/Tab 等走 Key 事件)
            cp = u;
        }

        Event e;
        e.type = EventType::TextInput;
        Detail::AppendUtf8CodePoint(e.text, cp);
        PushEvent(std::move(e));
    }

    void HandleImeComposition(LPARAM lParam) {
        const DWORD flags = static_cast<DWORD>(lParam);
        const bool hasResult = (flags & GCS_RESULTSTR) != 0;
        const bool hasComp = (flags & GCS_COMPSTR) != 0;

        if (hasResult) {
            // 结果串留给 DefWindowProc 转成 WM_CHAR / WM_IME_CHAR 上屏, 避免重复上报
            if (!_composition.empty()) SetComposition({}, 0);
            return;
        }

        HIMC himc = ImmGetContext(_hwnd);
        if (himc == nullptr) return;

        if (hasComp) {
            const LONG byteLen = ImmGetCompositionStringW(himc, GCS_COMPSTR, nullptr, 0);
            if (byteLen >= 0) {
                std::wstring comp(static_cast<std::size_t>(byteLen) / sizeof(wchar_t), L'\0');
                if (!comp.empty()) {
                    ImmGetCompositionStringW(himc, GCS_COMPSTR, comp.data(), static_cast<DWORD>(byteLen));
                }
                const LONG cursorRaw = ImmGetCompositionStringW(himc, GCS_CURSORPOS, nullptr, 0);
                const std::size_t cursorUnits = std::clamp<std::size_t>(
                    cursorRaw > 0 ? static_cast<std::size_t>(cursorRaw) : 0u, 0u, comp.size());
                const std::string utf8 = Detail::Utf16ToUtf8(comp);
                int cursorBytes = 0;
                if (cursorUnits > 0) {
                    cursorBytes = static_cast<int>(
                        Detail::Utf16ToUtf8(std::wstring_view(comp).substr(0, cursorUnits)).size());
                }
                SetComposition(utf8, cursorBytes);
            }
        } else if (flags == 0) {
            // 不带任何 GCS 标志表示组合被取消
            if (!_composition.empty()) SetComposition({}, 0);
        }

        ImmReleaseContext(_hwnd, himc);
    }

    void HandleButton(MouseButton button, bool down, LPARAM lParam) {
        const float x = static_cast<float>(GET_X_LPARAM(lParam)) / _scale;
        const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / _scale;
        _mouseX = x;
        _mouseY = y;
        _hasMousePosition = true;

        Event e;
        e.type = down ? EventType::MouseButtonDown : EventType::MouseButtonUp;
        e.button = button;
        e.x = x;
        e.y = y;
        e.modifiers = CurrentModifiers();
        PushEvent(std::move(e));

        if (down) {
            _mouseButtonsDown |= MouseButtonBit(button);
            SetCapture(_hwnd);
        } else {
            _mouseButtonsDown &= ~MouseButtonBit(button);
            if (_mouseButtonsDown == 0 && GetCapture() == _hwnd) {
                ReleaseCapture();
            }
        }
    }

    void ApplyDpiChanged(WPARAM wParam, LPARAM lParam) {
        const UINT newDpi = HIWORD(wParam);
        _scale = ScaleFromDpi(newDpi);

        if (_fullscreen) {
            HMONITOR monitor = MonitorFromWindow(_hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{sizeof(MONITORINFO)};
            if (monitor != nullptr && GetMonitorInfoW(monitor, &mi)) {
                SetWindowPos(_hwnd, nullptr, mi.rcMonitor.left, mi.rcMonitor.top,
                             mi.rcMonitor.right - mi.rcMonitor.left,
                             mi.rcMonitor.bottom - mi.rcMonitor.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
        } else if (lParam != 0) {
            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(_hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left,
                         suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }

        UpdateClientSize();
        Event e;
        e.type = EventType::ScaleChanged;
        e.scale = _scale;
        e.width = _logicalWidth;
        e.height = _logicalHeight;
        e.pixelWidth = _pixelWidth;
        e.pixelHeight = _pixelHeight;
        PushEvent(std::move(e));
    }

    void SetFullscreenInternal(bool enable) {
        if (_fullscreen == enable || _hwnd == nullptr || !_open) return;

        if (enable) {
            _savedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(_hwnd, &_savedPlacement);
            _savedStyle = GetWindowLongPtrW(_hwnd, GWL_STYLE);
            _savedExStyle = GetWindowLongPtrW(_hwnd, GWL_EXSTYLE);

            MONITORINFO mi{sizeof(MONITORINFO)};
            HMONITOR monitor = MonitorFromWindow(_hwnd, MONITOR_DEFAULTTONEAREST);
            if (monitor == nullptr || !GetMonitorInfoW(monitor, &mi)) return;

            _fullscreen = true;
            const LONG_PTR newStyle = (_savedStyle & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW | WS_POPUP)) | WS_POPUP;
            SetWindowLongPtrW(_hwnd, GWL_STYLE, newStyle);
            SetWindowPos(_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        } else {
            _fullscreen = false;
            SetWindowLongPtrW(_hwnd, GWL_STYLE, _savedStyle);
            SetWindowLongPtrW(_hwnd, GWL_EXSTYLE, _savedExStyle);

            WINDOWPLACEMENT placement = _savedPlacement;
            if (_visible) {
                if (placement.showCmd == SW_HIDE || placement.showCmd == 0) {
                    placement.showCmd = SW_SHOWNORMAL;
                }
            } else {
                placement.showCmd = SW_HIDE;
            }
            SetWindowPlacement(_hwnd, &placement);
            SetWindowPos(_hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    }

    static bool EnsureClassRegistered() {
        static const bool registered = [] {
            // Per-Monitor V2 DPI 感知; 若宿主进程已设置则保持不变 (调用失败无副作用)
            using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
            if (HMODULE user32 = GetModuleHandleW(L"user32.dll"); user32 != nullptr) {
                if (auto fn = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
                        GetProcAddress(user32, "SetProcessDpiAwarenessContext"))) {
                    fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                }
            }

            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
            wc.lpfnWndProc = &Impl::WndProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            wc.lpszClassName = kWindowClassName;

            SetLastError(0);
            const ATOM atom = RegisterClassExW(&wc);
            return atom != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        }();
        return registered;
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        Impl* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            self = static_cast<Impl*>(cs->lpCreateParams);
            self->_hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self != nullptr) {
            bool handled = false;
            const LRESULT result = self->HandleMessage(msg, wParam, lParam, handled);
            if (msg == WM_NCDESTROY) {
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            if (handled) return result;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam, bool& handled) {
        handled = true;
        switch (msg) {
        case WM_CLOSE: {
            _shouldClose = true;
            PushSimpleEvent(EventType::CloseRequested);
            return 0;
        }
        case WM_DESTROY:
            _open = false;
            _focused = false;
            return 0;
        case WM_SHOWWINDOW: {
            const bool nowVisible = wParam != 0;
            if (_visible != nowVisible) {
                _visible = nowVisible;
                PushSimpleEvent(nowVisible ? EventType::Shown : EventType::Hidden);
            }
            handled = false;
            return 0;
        }
        case WM_SIZE: {
            if (wParam == SIZE_MINIMIZED) {
                if (!_minimized) {
                    _minimized = true;
                    PushSimpleEvent(EventType::Minimized);
                }
            } else if (wParam == SIZE_MAXIMIZED) {
                const bool wasMinimized = _minimized;
                const bool wasMaximized = _maximized;
                _minimized = false;
                _maximized = true;
                UpdateClientSize();
                if (wasMinimized) PushSimpleEvent(EventType::Restored);
                if (!wasMaximized) PushSimpleEvent(EventType::Maximized);
                PushResizedEvent();
            } else { // SIZE_RESTORED
                const bool wasMinimized = _minimized;
                const bool wasMaximized = _maximized;
                _minimized = false;
                _maximized = false;
                UpdateClientSize();
                if (wasMinimized || wasMaximized) PushSimpleEvent(EventType::Restored);
                PushResizedEvent();
            }
            return 0;
        }
        case WM_MOVE: {
            RECT rc{};
            if (GetWindowRect(_hwnd, &rc)) {
                Event e;
                e.type = EventType::Moved;
                e.x = static_cast<float>(rc.left) / _scale;
                e.y = static_cast<float>(rc.top) / _scale;
                PushEvent(std::move(e));
            }
            return 0;
        }
        case WM_DPICHANGED:
            ApplyDpiChanged(wParam, lParam);
            return 0;
        case WM_SETFOCUS:
            _focused = true;
            PushSimpleEvent(EventType::FocusGained);
            return 0;
        case WM_KILLFOCUS:
            _focused = false;
            _mouseButtonsDown = 0;
            _pendingHighSurrogate = 0;
            if (!_composition.empty()) SetComposition({}, 0);
            PushSimpleEvent(EventType::FocusLost);
            return 0;

        // ---- 键盘 ----
        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP: {
            if (wParam == VK_PROCESSKEY) return 0; // 输入法正在消费该按键
            const auto scanCode = static_cast<std::uint8_t>((lParam >> 16) & 0xFF);
            const bool extended = (lParam & (1LL << 24)) != 0;
            const Key key = KeyFromScancode(scanCode, extended);
            if (key == Key::Unknown) return 0;

            const bool down = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
            Event e;
            e.type = down ? EventType::KeyDown : EventType::KeyUp;
            e.key = key;
            e.modifiers = CurrentModifiers();
            e.repeat = down && ((lParam & (1LL << 30)) != 0);
            PushEvent(std::move(e));

            // 系统按键 (Alt 组合) 继续交给 DefWindowProc, 保留 Alt+F4 / 系统菜单行为
            if (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) {
                handled = false;
            }
            return 0;
        }
        case WM_CHAR:
        case WM_IME_CHAR:
            HandleTextUnit(static_cast<wchar_t>(wParam));
            return 0;

        // ---- IME ----
        case WM_IME_STARTCOMPOSITION:
            handled = false; // 默认 IME 窗口负责组合串/候选窗显示
            return 0;
        case WM_IME_COMPOSITION:
            HandleImeComposition(lParam);
            handled = false; // 让 DefWindowProc 将上屏结果转成 WM_CHAR / WM_IME_CHAR
            return 0;
        case WM_IME_ENDCOMPOSITION:
            if (!_composition.empty()) SetComposition({}, 0);
            handled = false;
            return 0;

        // ---- 鼠标 ----
        case WM_MOUSEMOVE: {
            if (!_mouseTracked) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = _hwnd;
                TrackMouseEvent(&tme);
                _mouseTracked = true;
                _hasMousePosition = false;
                PushSimpleEvent(EventType::MouseEntered);
            }
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / _scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / _scale;
            Event e;
            e.type = EventType::MouseMoved;
            e.x = x;
            e.y = y;
            e.modifiers = CurrentModifiers();
            if (_hasMousePosition) {
                e.deltaX = x - _mouseX;
                e.deltaY = y - _mouseY;
            }
            _mouseX = x;
            _mouseY = y;
            _hasMousePosition = true;
            PushEvent(std::move(e));
            return 0;
        }
        case WM_MOUSELEAVE:
            _mouseTracked = false;
            _hasMousePosition = false;
            PushSimpleEvent(EventType::MouseExited);
            return 0;
        case WM_LBUTTONDOWN:
            HandleButton(MouseButton::Left, true, lParam);
            return 0;
        case WM_LBUTTONUP:
            HandleButton(MouseButton::Left, false, lParam);
            return 0;
        case WM_RBUTTONDOWN:
            HandleButton(MouseButton::Right, true, lParam);
            return 0;
        case WM_RBUTTONUP:
            HandleButton(MouseButton::Right, false, lParam);
            return 0;
        case WM_MBUTTONDOWN:
            HandleButton(MouseButton::Middle, true, lParam);
            return 0;
        case WM_MBUTTONUP:
            HandleButton(MouseButton::Middle, false, lParam);
            return 0;
        case WM_XBUTTONDOWN:
            HandleButton(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? MouseButton::Back : MouseButton::Forward, true, lParam);
            return 0;
        case WM_XBUTTONUP:
            HandleButton(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? MouseButton::Back : MouseButton::Forward, false, lParam);
            return 0;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(_hwnd, &pt);
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            Event e;
            e.type = EventType::MouseWheel;
            e.x = static_cast<float>(pt.x) / _scale;
            e.y = static_cast<float>(pt.y) / _scale;
            e.modifiers = CurrentModifiers();
            if (msg == WM_MOUSEWHEEL) {
                e.deltaY = static_cast<float>(delta) / static_cast<float>(WHEEL_DELTA);
            } else {
                e.deltaX = static_cast<float>(delta) / static_cast<float>(WHEEL_DELTA);
            }
            _mouseX = e.x;
            _mouseY = e.y;
            _hasMousePosition = true;
            PushEvent(std::move(e));
            return 0;
        }
        case WM_CAPTURECHANGED:
            _mouseButtonsDown = 0;
            return 0;
        default:
            handled = false;
            return 0;
        }
    }
};

// ---- Window 实现 ----

Result<Window> Window::Create(const WindowDesc& desc) {
    if (desc.width <= 0 || desc.height <= 0) {
        return std::unexpected(Error{ErrorCode::InvalidArgument, 0, "Window size must be positive"});
    }
    if (!Impl::EnsureClassRegistered()) {
        return std::unexpected(Error{ErrorCode::PlatformFailure, static_cast<std::uint32_t>(GetLastError()),
                                     "Failed to register window class"});
    }

    auto impl = std::make_unique<Impl>();
    impl->_hinstance = GetModuleHandleW(nullptr);
    impl->_threadId = GetCurrentThreadId();
    impl->_creating = true;

    const UINT initialDpi = SystemDpi();
    impl->_scale = ScaleFromDpi(initialDpi);

    DWORD style = WS_OVERLAPPEDWINDOW;
    DWORD exStyle = 0;
    if (!desc.decorated) {
        style = WS_POPUP;
        exStyle = WS_EX_APPWINDOW;
    } else if (!desc.resizable) {
        style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }
    if (!desc.resizable && desc.decorated) {
        // 已在上面移除 WS_THICKFRAME / WS_MAXIMIZEBOX
    }

    // 初始外框尺寸: desc.width/height 为逻辑客户端尺寸
    RECT rc{0, 0,
            static_cast<LONG>(std::lround(static_cast<float>(desc.width) * impl->_scale)),
            static_cast<LONG>(std::lround(static_cast<float>(desc.height) * impl->_scale))};
    AdjustWindowRectExForDpi(&rc, style, FALSE, exStyle, initialDpi);
    const int outerW = rc.right - rc.left;
    const int outerH = rc.bottom - rc.top;

    // 在主显示器工作区居中
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - outerW) / 2;
    int y = work.top + ((work.bottom - work.top) - outerH) / 2;
    x = std::max<int>(x, work.left);
    y = std::max<int>(y, work.top);

    const std::wstring title = Detail::Utf8ToUtf16(desc.title);
    HWND hwnd = CreateWindowExW(exStyle, kWindowClassName, title.c_str(), style,
                                x, y, outerW, outerH,
                                nullptr, nullptr, impl->_hinstance, impl.get());
    if (hwnd == nullptr) {
        const DWORD err = GetLastError();
        return std::unexpected(Error{ErrorCode::WindowCreationFailed, static_cast<std::uint32_t>(err),
                                     "CreateWindowExW failed"});
    }

    impl->_hwnd = hwnd;
    impl->_open = true;
    impl->_scale = ScaleFromDpi(DpiForWindow(hwnd));
    impl->UpdateClientSize();

    if (desc.fullscreen) {
        impl->SetFullscreenInternal(true);
    }
    if (desc.visible) {
        ShowWindow(hwnd, SW_SHOW);
    }

    impl->_creating = false;
    impl->_queue.clear(); // 丢弃创建阶段的初始状态事件, 初始状态通过 getter 查询

    return Window(std::move(impl));
}

Window::Window(std::unique_ptr<Impl> impl) noexcept : _impl(std::move(impl)) {}

Window::~Window() {
    if (_impl) Close();
}

Window::Window(Window&& other) noexcept = default;
Window& Window::operator=(Window&& other) noexcept = default;

bool Window::PollEvent(Event& out) {
    if (!_impl) return false;
    if (_impl->_open) _impl->PumpThreadMessages();
    if (_impl->_queue.empty()) return false;
    out = std::move(_impl->_queue.front());
    _impl->_queue.pop_front();
    return true;
}

std::vector<Event> Window::PollEvents() {
    std::vector<Event> events;
    if (!_impl) return events;
    if (_impl->_open) _impl->PumpThreadMessages();
    events.reserve(_impl->_queue.size());
    while (!_impl->_queue.empty()) {
        events.push_back(std::move(_impl->_queue.front()));
        _impl->_queue.pop_front();
    }
    return events;
}

void Window::SetTitle(std::string_view title) {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr) return;
    const std::wstring wide = Detail::Utf8ToUtf16(title);
    SetWindowTextW(_impl->_hwnd, wide.c_str());
}

void Window::SetSize(int width, int height) {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr) return;
    if (width <= 0 || height <= 0 || _impl->_fullscreen) return;
    if (_impl->_maximized) ShowWindow(_impl->_hwnd, SW_RESTORE);

    const UINT dpi = DpiForWindow(_impl->_hwnd);
    const float s = ScaleFromDpi(dpi);
    RECT rc{0, 0,
            static_cast<LONG>(std::lround(static_cast<float>(width) * s)),
            static_cast<LONG>(std::lround(static_cast<float>(height) * s))};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(_impl->_hwnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(_impl->_hwnd, GWL_EXSTYLE));
    AdjustWindowRectExForDpi(&rc, style, FALSE, exStyle, dpi);
    SetWindowPos(_impl->_hwnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Window::Show() {
    if (_impl && _impl->_open && _impl->_hwnd != nullptr) ShowWindow(_impl->_hwnd, SW_SHOW);
}

void Window::Hide() {
    if (_impl && _impl->_open && _impl->_hwnd != nullptr) ShowWindow(_impl->_hwnd, SW_HIDE);
}

void Window::Focus() {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr) return;
    if (IsIconic(_impl->_hwnd)) ShowWindow(_impl->_hwnd, SW_RESTORE);
    SetForegroundWindow(_impl->_hwnd);
    SetFocus(_impl->_hwnd);
}

void Window::Minimize() {
    if (_impl && _impl->_open && _impl->_hwnd != nullptr) ShowWindow(_impl->_hwnd, SW_MINIMIZE);
}

void Window::Maximize() {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr || _impl->_fullscreen) return;
    ShowWindow(_impl->_hwnd, SW_MAXIMIZE);
}

void Window::Restore() {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr) return;
    if (_impl->_fullscreen) {
        _impl->SetFullscreenInternal(false);
    } else {
        ShowWindow(_impl->_hwnd, SW_RESTORE);
    }
}

void Window::SetFullscreen(bool fullscreen) {
    if (_impl && _impl->_open) _impl->SetFullscreenInternal(fullscreen);
}

void Window::Close() {
    if (!_impl) return;
    if (!_impl->_open) {
        _impl->_shouldClose = true;
        return;
    }
    if (_impl->_hwnd != nullptr) {
        // 必须在创建窗口的 UI 线程调用
        if (_impl->_threadId != GetCurrentThreadId()) return;
        if (!DestroyWindow(_impl->_hwnd)) return;
    }
    _impl->_hwnd = nullptr;
    _impl->_open = false;
    _impl->_focused = false;
    _impl->_visible = false;
    _impl->_minimized = false;
    _impl->_maximized = false;
    _impl->_fullscreen = false;
    _impl->_shouldClose = true;
}

void Window::SetTextInputEnabled(bool enabled) {
    if (!_impl || !_impl->_open || _impl->_hwnd == nullptr) return;
    if (_impl->_textInputEnabled == enabled) return;
    _impl->_textInputEnabled = enabled;

    if (!enabled) {
        _impl->_pendingHighSurrogate = 0;
        if (!_impl->_composition.empty()) _impl->SetComposition({}, 0);
        if (HIMC ctx = ImmAssociateContext(_impl->_hwnd, nullptr)) {
            _impl->_imeContext = ctx;
        }
    } else {
        HIMC ctx = _impl->_imeContext;
        if (ctx == nullptr) ctx = ImmCreateContext();
        if (ctx != nullptr) {
            ImmAssociateContext(_impl->_hwnd, ctx);
            _impl->_imeContext = ctx;
        }
    }
}

bool Window::IsTextInputEnabled() const noexcept {
    return _impl ? _impl->_textInputEnabled : false;
}

bool Window::IsOpen() const noexcept {
    return _impl && _impl->_open;
}

bool Window::ShouldClose() const noexcept {
    return !_impl || _impl->_shouldClose;
}

void Window::SetShouldClose(bool value) noexcept {
    if (_impl) _impl->_shouldClose = value;
}

bool Window::IsVisible() const noexcept {
    return _impl && _impl->_visible;
}

bool Window::IsFocused() const noexcept {
    return _impl && _impl->_focused;
}

bool Window::IsMinimized() const noexcept {
    return _impl && _impl->_minimized;
}

bool Window::IsMaximized() const noexcept {
    return _impl && _impl->_maximized;
}

bool Window::IsFullscreen() const noexcept {
    return _impl && _impl->_fullscreen;
}

int Window::Width() const noexcept {
    return _impl ? _impl->_logicalWidth : 0;
}

int Window::Height() const noexcept {
    return _impl ? _impl->_logicalHeight : 0;
}

int Window::PixelWidth() const noexcept {
    return _impl ? _impl->_pixelWidth : 0;
}

int Window::PixelHeight() const noexcept {
    return _impl ? _impl->_pixelHeight : 0;
}

float Window::Scale() const noexcept {
    return _impl ? _impl->_scale : 1.0f;
}

NativeWindowHandle Window::NativeHandle() const noexcept {
    NativeWindowHandle handle{};
    if (_impl && _impl->_open && _impl->_hwnd != nullptr) {
        handle.platform = NativePlatform::Win32;
        handle.window = static_cast<void*>(_impl->_hwnd);
        handle.display = static_cast<void*>(_impl->_hinstance);
    }
    return handle;
}

} // namespace Caeliverse::Base
