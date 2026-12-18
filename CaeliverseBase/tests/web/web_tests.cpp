// Caeliverse::Base Web (Emscripten) 窗口后端自动化测试。
//
// 以浏览器页面运行 (CaeliverseBaseWebTests.html): main() 内同步执行全部用例,
// 通过 EM_JS 辅助函数在真实 DOM 上 dispatch 合成事件并检查 canvas / document 状态,
// 最后把 PASS/FAIL 汇总写入 <pre id="caeliverse-test-result" data-ok="1|0"> 与 document.title。
// 无头浏览器示例: msedge --headless=new --disable-gpu --virtual-time-budget=8000 --dump-dom URL

#include <Caeliverse/Base/Base.hpp>

#include <emscripten.h>

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

// doctest 默认对 CHECK 做表达式分解且禁止 && / ||; 统一外层加括号按 bool 判定。
#undef CHECK
#define CHECK(...) DOCTEST_CHECK((__VA_ARGS__))

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "software_scene.hpp"
#include "../shared/software_scene_checks.hpp"

using namespace Caeliverse::Base;

namespace {

// ---- 浏览器侧辅助函数 (仅测试使用) ----

EM_JS(int, TestHasDom, (), {
  return (typeof document !== 'undefined' && typeof window !== 'undefined') ? 1 : 0;
});

EM_JS(void, TestResetEnvironment, (), {
  if (typeof document === 'undefined') return;
  document.body.style.margin = '0px';
  var el = document.getElementById('canvas');
  if (el) {
    el.style.position = 'fixed';
    el.style.left = '0px';
    el.style.top = '0px';
    el.style.margin = '0px';
    el.style.padding = '0px';
    el.style.border = '0';
    el.style.display = 'block';
  }
  Object.defineProperty(window, 'devicePixelRatio', { value: 1, configurable: true });
  Object.defineProperty(document, 'visibilityState', { value: 'visible', configurable: true });
  Object.defineProperty(document, 'hidden', { value: false, configurable: true });
  Object.defineProperty(document, 'fullscreenElement', { value: null, configurable: true });
});

EM_JS(void, TestResetCanvasStyle, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  el.style.position = 'fixed';
  el.style.left = '0px';
  el.style.top = '0px';
  el.style.margin = '0px';
  el.style.padding = '0px';
  el.style.border = '0';
  el.style.display = 'block';
});

EM_JS(void, TestSetDpr, (double dpr), {
  Object.defineProperty(window, 'devicePixelRatio', { value: dpr, configurable: true });
});

EM_JS(double, TestGetDpr, (), {
  return window.devicePixelRatio;
});

EM_JS(void, TestSetVisibility, (int hidden), {
  Object.defineProperty(document, 'visibilityState', { value: hidden ? 'hidden' : 'visible', configurable: true });
  Object.defineProperty(document, 'hidden', { value: !!hidden, configurable: true });
  document.dispatchEvent(new Event('visibilitychange'));
});

EM_JS(void, TestSetFullscreenElement, (const char* selector, int present), {
  var el = present ? document.querySelector(UTF8ToString(selector)) : null;
  Object.defineProperty(document, 'fullscreenElement', { value: el, configurable: true });
  document.dispatchEvent(new Event('fullscreenchange'));
});

EM_JS(int, TestCanvasExistsAsCanvas, (const char* selector), {
  var el = null;
  try {
    el = document.querySelector(UTF8ToString(selector));
  } catch (e) {
    return 0;
  }
  return (el && el.tagName === 'CANVAS') ? 1 : 0;
});

EM_JS(void, TestCreateDiv, (const char* id), {
  if (document.getElementById(UTF8ToString(id))) return;
  var div = document.createElement('div');
  div.id = UTF8ToString(id);
  document.body.appendChild(div);
});

EM_JS(int, TestCanvasBufferWidth, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.width : -1;
});

EM_JS(int, TestCanvasBufferHeight, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.height : -1;
});

EM_JS(double, TestCanvasCssWidth, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.getBoundingClientRect().width : 0.0;
});

EM_JS(double, TestCanvasCssHeight, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return el ? el.getBoundingClientRect().height : 0.0;
});

// 直接改 canvas 的 CSS 尺寸 (模拟响应式 CSS / 页面布局变化), 随后由调用方派发 window resize
// 触发后端 SyncMetrics (真实浏览器中 ResizeObserver 也会自动派发同一事件)。
EM_JS(void, TestSetCanvasCssSize, (const char* selector, double width, double height), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return;
  el.style.width = width + 'px';
  el.style.height = height + 'px';
});

// 检查是否仍存在 emcc 默认 shell 的工具条/状态/输出框/logo 等 UI (应为 0)。
EM_JS(int, TestHasLegacyShellUi, (), {
  return (document.getElementById('controls') || document.getElementById('output') ||
          document.getElementById('status') || document.getElementById('spinner') ||
          document.querySelector('.emscripten, .emscripten_border, a[href*="emscripten.org"]')) ? 1 : 0;
});

// canvas 上的布局观察器状态: 1 观察中, 2 已断开, 0 未安装, -1 找不到 canvas。
EM_JS(int, TestResizeObserverState, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  if (!el) return -1;
  if (el.__caeliverseResizeObserver === undefined) return 0;
  if (el.__caeliverseResizeObserver === null) return 2;
  return 1;
});

EM_JS(int, TestCanvasDisplayNone, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return (el && el.style.display === 'none') ? 1 : 0;
});

EM_JS(int, TestTitleEquals, (const char* expected), {
  return document.title === UTF8ToString(expected) ? 1 : 0;
});

EM_JS(int, TestActiveElementIs, (const char* selector), {
  var el = document.querySelector(UTF8ToString(selector));
  return (el && document.activeElement === el) ? 1 : 0;
});

EM_JS(double, TestInnerWidth, (), {
  return window.innerWidth;
});

EM_JS(double, TestInnerHeight, (), {
  return window.innerHeight;
});

// 在 canvas 上派发键盘事件 (冒泡到 window 上的后端监听器)。返回 1 表示未被 preventDefault。
EM_JS(int, TestDispatchKey, (const char* type, const char* code, const char* key, int repeat, int ctrl, int shift,
                             int alt, int meta, int keyCode), {
  var canvas = document.getElementById('canvas');
  if (!canvas) return 0;
  var e = new KeyboardEvent(UTF8ToString(type), {
    code: UTF8ToString(code),
    key: UTF8ToString(key),
    repeat: !!repeat,
    ctrlKey: !!ctrl,
    shiftKey: !!shift,
    altKey: !!alt,
    metaKey: !!meta,
    bubbles: true,
    cancelable: true,
  });
  if (keyCode > 0) {
    Object.defineProperty(e, 'keyCode', { get: function() { return keyCode; } });
  }
  return canvas.dispatchEvent(e) ? 1 : 0;
});

// 派发鼠标事件。targetKind 为 "window" 或 CSS 选择器。返回 1 表示未被 preventDefault。
EM_JS(int, TestDispatchMouse, (const char* targetKind, const char* type, double clientX, double clientY, int button,
                               int buttons, int ctrl, int shift, int alt, int meta), {
  var kind = UTF8ToString(targetKind);
  var t = kind === 'window' ? window : document.querySelector(kind);
  if (!t) return 0;
  var e = new MouseEvent(UTF8ToString(type), {
    bubbles: true,
    cancelable: true,
    clientX: clientX,
    clientY: clientY,
    button: button,
    buttons: buttons,
    ctrlKey: !!ctrl,
    shiftKey: !!shift,
    altKey: !!alt,
    metaKey: !!meta,
  });
  return t.dispatchEvent(e) ? 1 : 0;
});

EM_JS(int, TestDispatchWheel, (double deltaX, double deltaY, int deltaMode, double clientX, double clientY), {
  var canvas = document.getElementById('canvas');
  if (!canvas) return 0;
  var e = new WheelEvent('wheel', {
    bubbles: true,
    cancelable: true,
    deltaX: deltaX,
    deltaY: deltaY,
    deltaMode: deltaMode,
    clientX: clientX,
    clientY: clientY,
  });
  return canvas.dispatchEvent(e) ? 1 : 0;
});

EM_JS(void, TestDispatchWindowEvent, (const char* type), {
  window.dispatchEvent(new Event(UTF8ToString(type), { bubbles: false, cancelable: true }));
});

EM_JS(int, TestTouchSupported, (), {
  return (typeof document !== 'undefined' && document.getElementById('canvas')) ? 1 : 0;
});

// phase: "start" / "move" / "end" / "cancel"。
// 优先用真实 Touch/TouchEvent; 桌面无头浏览器没有该构造函数时退回带同名属性的普通 Event,
// Emscripten 的 touch 监听器只读取 touches/changedTouches/targetTouches 等字段。
EM_JS(int, TestDispatchTouch, (const char* phase, int id, double clientX, double clientY), {
  var canvas = document.getElementById('canvas');
  if (!canvas) return 0;
  var phaseStr = UTF8ToString(phase);
  var type = 'touchstart';
  if (phaseStr === 'move') type = 'touchmove';
  else if (phaseStr === 'end') type = 'touchend';
  else if (phaseStr === 'cancel') type = 'touchcancel';
  var e = null;
  if (typeof TouchEvent !== 'undefined' && typeof Touch !== 'undefined') {
    var touch = new Touch({
      identifier: id,
      target: canvas,
      clientX: clientX,
      clientY: clientY,
      pageX: clientX,
      pageY: clientY,
      screenX: clientX,
      screenY: clientY,
      radiusX: 1,
      radiusY: 1,
      force: 0,
    });
    var init = { bubbles: true, cancelable: true, touches: [], targetTouches: [], changedTouches: [touch] };
    if (phaseStr === 'start' || phaseStr === 'move') {
      init.touches = [touch];
      init.targetTouches = [touch];
    }
    e = new TouchEvent(type, init);
  } else {
    var t = {
      identifier: id,
      target: canvas,
      clientX: clientX,
      clientY: clientY,
      pageX: clientX,
      pageY: clientY,
      screenX: clientX,
      screenY: clientY,
    };
    e = new Event(type, { bubbles: true, cancelable: true });
    var active = (phaseStr === 'start' || phaseStr === 'move') ? [t] : [];
    e.touches = active;
    e.targetTouches = active;
    e.changedTouches = [t];
    e.ctrlKey = false;
    e.shiftKey = false;
    e.altKey = false;
    e.metaKey = false;
  }
  return canvas.dispatchEvent(e) ? 1 : 0;
});

// 读取 canvas 2D 上下文指定像素 (x, y), 与给定 RGBA 比较 (用于验证软件呈现结果)。
EM_JS(int, TestCanvasPixelMatches, (const char* selector, int x, int y, int r, int g, int b, int a), {
  var canvas = document.querySelector(UTF8ToString(selector));
  if (!canvas || canvas.tagName !== 'CANVAS') return 0;
  var ctx = canvas.getContext('2d');
  if (!ctx) return 0;
  if (x < 0 || y < 0 || x >= canvas.width || y >= canvas.height) return 0;
  var data = ctx.getImageData(x, y, 1, 1).data;
  return (data[0] === r && data[1] === g && data[2] === b && data[3] === a) ? 1 : 0;
});

EM_JS(void, TestReportResult, (int ok, const char* summary, const char* log), {
  var text = UTF8ToString(summary);
  document.title = text;
  var pre = document.getElementById('caeliverse-test-result');
  if (!pre) {
    pre = document.createElement('pre');
    pre.id = 'caeliverse-test-result';
    document.body.appendChild(pre);
  }
  pre.setAttribute('data-ok', ok ? '1' : '0');
  var logText = UTF8ToString(log);
  pre.textContent = logText ? text + '\n' + logText : text;
  console.log(text);
  if (logText) console.log(logText);
});

// ---- C++ 测试辅助 ----

std::optional<Window> MakeWindow(const char* selector = "#canvas", int width = 320, int height = 240,
                                 bool visible = true, bool fullscreen = false) {
    WindowDesc desc;
    desc.title = "Caeliverse Web Test";
    desc.width = width;
    desc.height = height;
    desc.visible = visible;
    desc.fullscreen = fullscreen;
    desc.canvasSelector = selector;
    auto created = Window::Create(desc);
    if (!created) {
        CHECK_MESSAGE(false, "Window::Create(" << selector << "): code=" << static_cast<int>(created.error().code)
                                                << " " << created.error().message);
        return std::nullopt;
    }
    return std::move(*created);
}

bool PollEventOfType(Window& window, EventType type, Event& out) {
    Event event;
    while (window.PollEvent(event)) {
        if (event.type == type) {
            out = std::move(event);
            return true;
        }
    }
    return false;
}

// 期望事件队列恰好为一种类型, 且取出后队列为空。
bool ExpectSingleEvent(Window& window, EventType type, Event& out) {
    const auto events = window.PollEvents();
    const bool ok = events.size() == 1 && events[0].type == type;
    CHECK_MESSAGE(ok, "expected single event type=" << static_cast<int>(type) << ", got " << events.size()
                                                    << " events (first type="
                                                    << (events.empty() ? -1 : static_cast<int>(events[0].type)) << ")");
    if (ok) out = events[0];
    return ok;
}

void ExpectNoEvents(Window& window) {
    const auto events = window.PollEvents();
    CHECK_MESSAGE(events.empty(), "expected no events, got " << events.size() << " (first type="
                                                             << (events.empty() ? -1 : static_cast<int>(events[0].type))
                                                             << ")");
}

bool Approx(double a, double b, double eps = 1e-3) {
    return std::fabs(a - b) <= eps;
}

// ---- 用例 ----

TEST_CASE("web: minimal shell (no emcc toolbar) + layout observers") {
    CHECK(TestHasLegacyShellUi() == 0);
    CHECK(TestCanvasExistsAsCanvas("#canvas") == 1);

    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    CHECK(TestResizeObserverState("#canvas") == 1);
    CHECK(TestCanvasBufferWidth("#canvas") == 320);
    CHECK(TestCanvasBufferHeight("#canvas") == 240);

    window.Close();
    CHECK(TestResizeObserverState("#canvas") == 2);
}

TEST_CASE("web: create default canvas + native handle + title") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    CHECK(window.IsOpen());
    CHECK(!window.ShouldClose());
    CHECK(window.Width() == 320);
    CHECK(window.Height() == 240);
    CHECK(window.PixelWidth() == 320);
    CHECK(window.PixelHeight() == 240);
    CHECK(Approx(window.Scale(), 1.0));
    CHECK(window.IsVisible());
    CHECK(!window.IsMinimized());
    CHECK(!window.IsMaximized());
    CHECK(!window.IsFullscreen());
    CHECK(window.IsTextInputEnabled());
    CHECK(TestTitleEquals("Caeliverse Web Test") == 1);
    CHECK(TestCanvasExistsAsCanvas("#canvas") == 1);
    CHECK(TestCanvasBufferWidth("#canvas") == 320);
    CHECK(TestCanvasBufferHeight("#canvas") == 240);
    CHECK(Approx(TestCanvasCssWidth("#canvas"), 320.0));
    CHECK(Approx(TestCanvasCssHeight("#canvas"), 240.0));
    ExpectNoEvents(window); // 创建阶段初始状态不产生事件

    const NativeWindowHandle handle = window.NativeHandle();
    CHECK(handle.platform == NativePlatform::Web);
    CHECK(handle.display == nullptr);
    CHECK(handle.windowId == 0);
    CHECK(handle.window != nullptr);
    if (handle.window != nullptr) {
        CHECK(std::string(static_cast<const char*>(handle.window)) == "#canvas");
    }

    window.SetTitle("Renamed Title");
    CHECK(TestTitleEquals("Renamed Title") == 1);
    ExpectNoEvents(window);

    window.Focus();
    CHECK(TestActiveElementIs("#canvas") == 1);
    ExpectNoEvents(window); // Focus() 不产生 FocusGained

    // 浏览器不允许脚本最小化/最大化: no-op
    window.Minimize();
    window.Maximize();
    CHECK(!window.IsMinimized());
    CHECK(!window.IsMaximized());
    ExpectNoEvents(window);

    window.Close();
    CHECK(!window.IsOpen());
    CHECK(window.ShouldClose());
    const NativeWindowHandle closedHandle = window.NativeHandle();
    CHECK(closedHandle.platform == NativePlatform::Unknown);
    CHECK(closedHandle.window == nullptr);
    ExpectNoEvents(window);
}

TEST_CASE("web: canvasSelector validation / auto-create") {
    TestResetEnvironment();

    // 空选择器 -> InvalidArgument
    WindowDesc emptyDesc;
    emptyDesc.width = 100;
    emptyDesc.height = 80;
    emptyDesc.canvasSelector = "";
    auto emptyResult = Window::Create(emptyDesc);
    CHECK(!emptyResult.has_value());
    if (!emptyResult) CHECK(emptyResult.error().code == ErrorCode::InvalidArgument);

    // 复杂选择器找不到元素 -> WindowCreationFailed
    WindowDesc missingDesc;
    missingDesc.width = 100;
    missingDesc.height = 80;
    missingDesc.canvasSelector = "#no-such-card .canvas";
    auto missingResult = Window::Create(missingDesc);
    CHECK(!missingResult.has_value());
    if (!missingResult) CHECK(missingResult.error().code == ErrorCode::WindowCreationFailed);

    // 选择器指向非 <canvas> 元素 -> WindowCreationFailed
    TestCreateDiv("notACanvas");
    WindowDesc divDesc;
    divDesc.width = 100;
    divDesc.height = 80;
    divDesc.canvasSelector = "#notACanvas";
    auto divResult = Window::Create(divDesc);
    CHECK(!divResult.has_value());
    if (!divResult) CHECK(divResult.error().code == ErrorCode::WindowCreationFailed);

    // 简单 #id 选择器 -> 自动创建 <canvas id="customCanvas">
    CHECK(TestCanvasExistsAsCanvas("#customCanvas") == 0);
    auto customOpt = MakeWindow("#customCanvas", 200, 120);
    if (customOpt) {
        Window& custom = *customOpt;
        CHECK(custom.IsOpen());
        CHECK(TestCanvasExistsAsCanvas("#customCanvas") == 1);
        CHECK(custom.Width() == 200 && custom.Height() == 120);
        CHECK(TestCanvasBufferWidth("#customCanvas") == 200);
        const NativeWindowHandle handle = custom.NativeHandle();
        CHECK(handle.platform == NativePlatform::Web);
        CHECK(handle.window != nullptr &&
              std::string(static_cast<const char*>(handle.window)) == "#customCanvas");
        custom.Close();
        CHECK(!custom.IsOpen());
    }

    // 关闭后 canvas 元素保留在页面中
    CHECK(TestCanvasExistsAsCanvas("#customCanvas") == 1);
}

TEST_CASE("web: SetSize / Resized / devicePixelRatio / ScaleChanged") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    window.SetSize(400, 300);
    Event event;
    if (ExpectSingleEvent(window, EventType::Resized, event)) {
        CHECK(event.width == 400 && event.height == 300);
        CHECK(event.pixelWidth == 400 && event.pixelHeight == 300);
        CHECK(Approx(event.scale, 1.0));
    }
    CHECK(window.Width() == 400 && window.Height() == 300);
    CHECK(window.PixelWidth() == 400 && window.PixelHeight() == 300);
    CHECK(Approx(TestCanvasCssWidth("#canvas"), 400.0));
    CHECK(Approx(TestCanvasCssHeight("#canvas"), 300.0));
    CHECK(TestCanvasBufferWidth("#canvas") == 400);
    CHECK(TestCanvasBufferHeight("#canvas") == 300);

    // 非法尺寸忽略
    window.SetSize(0, 100);
    window.SetSize(100, -5);
    ExpectNoEvents(window);
    CHECK(window.Width() == 400 && window.Height() == 300);

    // devicePixelRatio 1 -> 2: ScaleChanged
    TestSetDpr(2.0);
    TestDispatchWindowEvent("resize");
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 2.0));
        CHECK(event.width == 400 && event.height == 300);
        CHECK(event.pixelWidth == 800 && event.pixelHeight == 600);
    }
    CHECK(Approx(window.Scale(), 2.0));
    CHECK(window.PixelWidth() == 800 && window.PixelHeight() == 600);
    CHECK(TestCanvasBufferWidth("#canvas") == 800);
    CHECK(TestCanvasBufferHeight("#canvas") == 600);
    CHECK(Approx(TestCanvasCssWidth("#canvas"), 400.0));

    // 无变化 resize 不产生事件
    TestDispatchWindowEvent("resize");
    ExpectNoEvents(window);

    // DPR = 2 时 SetSize: Resized 携带新物理像素
    window.SetSize(200, 100);
    if (ExpectSingleEvent(window, EventType::Resized, event)) {
        CHECK(event.width == 200 && event.height == 100);
        CHECK(event.pixelWidth == 400 && event.pixelHeight == 200);
        CHECK(Approx(event.scale, 2.0));
    }
    CHECK(TestCanvasBufferWidth("#canvas") == 400);
    CHECK(TestCanvasBufferHeight("#canvas") == 200);

    // DPR 2 -> 1: ScaleChanged
    TestSetDpr(1.0);
    TestDispatchWindowEvent("resize");
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 1.0));
        CHECK(event.width == 200 && event.height == 100);
        CHECK(event.pixelWidth == 200 && event.pixelHeight == 100);
    }
    CHECK(TestCanvasBufferWidth("#canvas") == 200);
    CHECK(TestCanvasBufferHeight("#canvas") == 100);

    // 仅 DPR 变化且没有 resize/fullscreenchange 等事件 (例如部分浏览器的缩放路径):
    // 下一次事件轮询 (Pump) 兜底发现并推送 ScaleChanged, 帧缓冲按新 DPR 重建。
    TestSetDpr(2.0);
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 2.0));
        CHECK(event.width == 200 && event.height == 100);
        CHECK(event.pixelWidth == 400 && event.pixelHeight == 200);
    }
    CHECK(Approx(window.Scale(), 2.0));
    CHECK(window.PixelWidth() == 400 && window.PixelHeight() == 200);
    CHECK(TestCanvasBufferWidth("#canvas") == 400);
    CHECK(TestCanvasBufferHeight("#canvas") == 200);

    TestSetDpr(1.0);
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 1.0));
        CHECK(event.width == 200 && event.height == 100);
        CHECK(event.pixelWidth == 200 && event.pixelHeight == 100);
    }
    CHECK(TestCanvasBufferWidth("#canvas") == 200);
    CHECK(TestCanvasBufferHeight("#canvas") == 100);

    window.Close();
}

TEST_CASE("web: layout resize / DPR mapping / pointer logical coords") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    // DPR 1 -> 2: CSS 尺寸不变, 帧缓冲 = CSS * DPR; ScaleChanged 携带新物理像素
    TestSetDpr(2.0);
    TestDispatchWindowEvent("resize");
    Event event;
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 2.0));
        CHECK(event.width == 320 && event.height == 240);
        CHECK(event.pixelWidth == 640 && event.pixelHeight == 480);
    }
    CHECK(window.Width() == 320 && window.Height() == 240);
    CHECK(window.PixelWidth() == 640 && window.PixelHeight() == 480);
    CHECK(TestCanvasBufferWidth("#canvas") == 640);
    CHECK(TestCanvasBufferHeight("#canvas") == 480);

    // DPR=2 时指针事件仍是 CSS/逻辑坐标 (不乘 DPR): 60,40 -> 60,40
    // (EmscriptenMouseEvent.clientX/Y 为 32 位整数, 小数由后端结合 canvas rect 计算 delta)
    TestDispatchMouse("#canvas", "mousedown", 60, 40, 0, 1, 0, 0, 0, 0);
    if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) {
        CHECK(Approx(event.x, 60) && Approx(event.y, 40));
    }
    TestDispatchMouse("window", "mouseup", 60, 40, 0, 0, 0, 0, 0, 0);
    ExpectSingleEvent(window, EventType::MouseButtonUp, event);

    // 布局/CSS 尺寸变化 (浏览器视口或页面布局驱动): 400x300 CSS, DPR=2 -> 800x600 帧缓冲
    TestSetCanvasCssSize("#canvas", 400, 300);
    TestDispatchWindowEvent("resize");
    if (ExpectSingleEvent(window, EventType::Resized, event)) {
        CHECK(event.width == 400 && event.height == 300);
        CHECK(event.pixelWidth == 800 && event.pixelHeight == 600);
        CHECK(Approx(event.scale, 2.0));
    }
    CHECK(window.Width() == 400 && window.Height() == 300);
    CHECK(window.PixelWidth() == 800 && window.PixelHeight() == 600);
    CHECK(TestCanvasBufferWidth("#canvas") == 800);
    CHECK(TestCanvasBufferHeight("#canvas") == 600);
    CHECK(Approx(TestCanvasCssWidth("#canvas"), 400.0));
    CHECK(Approx(TestCanvasCssHeight("#canvas"), 300.0));

    // 无变化 resize 不重复上报
    TestDispatchWindowEvent("resize");
    ExpectNoEvents(window);

    // DPR 2 -> 1: ScaleChanged 携带新的逻辑与物理尺寸
    TestSetDpr(1.0);
    TestDispatchWindowEvent("resize");
    if (ExpectSingleEvent(window, EventType::ScaleChanged, event)) {
        CHECK(Approx(event.scale, 1.0));
        CHECK(event.width == 400 && event.height == 300);
        CHECK(event.pixelWidth == 400 && event.pixelHeight == 300);
    }
    CHECK(TestCanvasBufferWidth("#canvas") == 400);
    CHECK(TestCanvasBufferHeight("#canvas") == 300);

    window.Close();
}

TEST_CASE("web: Show / Hide / visibilitychange") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    CHECK(TestCanvasDisplayNone("#canvas") == 0);

    window.Hide();
    CHECK(!window.IsVisible());
    CHECK(TestCanvasDisplayNone("#canvas") == 1);
    Event event;
    ExpectSingleEvent(window, EventType::Hidden, event);
    window.Hide(); // 幂等: 不重复发事件
    ExpectNoEvents(window);

    window.Show();
    CHECK(window.IsVisible());
    CHECK(TestCanvasDisplayNone("#canvas") == 0);
    ExpectSingleEvent(window, EventType::Shown, event);
    window.Show();
    ExpectNoEvents(window);

    // 页面切后台/回前台
    TestSetVisibility(1);
    CHECK(!window.IsVisible());
    ExpectSingleEvent(window, EventType::Hidden, event);
    TestSetVisibility(0);
    CHECK(window.IsVisible());
    ExpectSingleEvent(window, EventType::Shown, event);

    // 用户 Hide 后页面可见性恢复不应把窗口重新显示
    window.Hide();
    ExpectSingleEvent(window, EventType::Hidden, event);
    TestSetVisibility(1);
    ExpectNoEvents(window);
    TestSetVisibility(0);
    CHECK(!window.IsVisible());
    ExpectNoEvents(window);
    window.Show();
    CHECK(window.IsVisible());
    ExpectSingleEvent(window, EventType::Shown, event);

    // 初始 visible=false: canvas 不显示, 但事件仍可投递? 先检查状态
    window.Close();
    TestResetEnvironment();
    auto hiddenOpt = MakeWindow("#canvas", 320, 240, false);
    if (hiddenOpt) {
        Window& hidden = *hiddenOpt;
        CHECK(!hidden.IsVisible());
        CHECK(TestCanvasDisplayNone("#canvas") == 1);
        hidden.Show();
        CHECK(hidden.IsVisible());
        CHECK(TestCanvasDisplayNone("#canvas") == 0);
        Event shown;
        ExpectSingleEvent(hidden, EventType::Shown, shown);
        hidden.Close();
    }
    CHECK(TestCanvasDisplayNone("#canvas") == 0); // Close 恢复显示
}

struct KeySpec {
    const char* type = "keydown";
    const char* code = "";
    const char* key = "";
    bool repeat = false;
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool meta = false;
    int keyCode = 0;
};

int SendKey(const KeySpec& spec) {
    return TestDispatchKey(spec.type, spec.code, spec.key, spec.repeat ? 1 : 0, spec.ctrl ? 1 : 0,
                           spec.shift ? 1 : 0, spec.alt ? 1 : 0, spec.meta ? 1 : 0, spec.keyCode);
}

TEST_CASE("web: keyboard / TextInput / modifiers") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    // 普通字符: KeyDown + TextInput, 并阻止默认行为
    CHECK(SendKey({.code = "KeyA", .key = "a"}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown);
            CHECK(events[0].key == Key::A);
            CHECK(events[0].modifiers == Modifiers::None);
            CHECK(!events[0].repeat);
            CHECK(events[1].type == EventType::TextInput);
            CHECK(events[1].text == "a");
        }
    }

    CHECK(SendKey({.type = "keyup", .code = "KeyA", .key = "a"}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyUp, event)) {
            CHECK(event.key == Key::A);
        }
    }

    // Ctrl+A: 不产生文本, 放行浏览器快捷键
    CHECK(SendKey({.code = "KeyA", .key = "a", .ctrl = true}) == 1);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) {
            CHECK(event.key == Key::A);
            CHECK(HasModifier(event.modifiers, Modifiers::Control));
        }
    }

    // AltGr / Ctrl+Alt: 视为布局字符, 产生文本但不拦截浏览器快捷键
    CHECK(SendKey({.code = "KeyQ", .key = "@", .ctrl = true, .alt = true}) == 1);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::Q);
            CHECK(HasModifier(events[0].modifiers, Modifiers::Control));
            CHECK(HasModifier(events[0].modifiers, Modifiers::Alt));
            CHECK(events[1].type == EventType::TextInput && events[1].text == "@");
        }
    }

    // Meta+A: 不产生文本, 放行
    CHECK(SendKey({.code = "KeyA", .key = "a", .meta = true}) == 1);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) {
            CHECK(HasModifier(event.modifiers, Modifiers::Super));
        }
    }

    // Shift+1 -> '!'
    CHECK(SendKey({.code = "Digit1", .key = "!", .shift = true}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::Digit1);
            CHECK(HasModifier(events[0].modifiers, Modifiers::Shift));
            CHECK(events[1].type == EventType::TextInput && events[1].text == "!");
        }
    }

    // 自动重复: repeat 标志 + 文本重复
    CHECK(SendKey({.code = "KeyW", .key = "w", .repeat = true}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::W && events[0].repeat);
            CHECK(events[1].type == EventType::TextInput && events[1].text == "w");
        }
    }

    // Enter: 命名键不产生 TextInput
    CHECK(SendKey({.code = "Enter", .key = "Enter"}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) CHECK(event.key == Key::Enter);
    }

    // Space: KeyDown + TextInput " "
    CHECK(SendKey({.code = "Space", .key = " "}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::Space);
            CHECK(events[1].type == EventType::TextInput && events[1].text == " ");
        }
    }

    // Dead key: 只上报物理键
    CHECK(SendKey({.code = "Quote", .key = "Dead"}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) CHECK(event.key == Key::Apostrophe);
    }

    // 非 ASCII 可打印字符 (UTF-8 多字节)
    CHECK(SendKey({.code = "KeyE", .key = "\xC3\xA9"}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::E);
            CHECK(events[1].type == EventType::TextInput && events[1].text == "\xC3\xA9");
        }
    }

    // 小键盘 (NumLock 打开时带文本)
    CHECK(SendKey({.code = "Numpad5", .key = "5"}) == 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::KeyDown && events[0].key == Key::Numpad5);
            CHECK(events[1].type == EventType::TextInput && events[1].text == "5");
        }
    }

    // 方向键: 阻止页面滚动; 带 Ctrl 时放行
    CHECK(SendKey({.code = "ArrowLeft", .key = "ArrowLeft"}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) CHECK(event.key == Key::Left);
    }
    CHECK(SendKey({.code = "ArrowLeft", .key = "ArrowLeft", .ctrl = true}) == 1);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) {
            CHECK(event.key == Key::Left);
            CHECK(HasModifier(event.modifiers, Modifiers::Control));
        }
    }

    // F11
    CHECK(SendKey({.code = "F11", .key = "F11"}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) CHECK(event.key == Key::F11);
    }

    // 修饰键本身
    CHECK(SendKey({.code = "ShiftLeft", .key = "Shift", .shift = true}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) {
            CHECK(event.key == Key::LeftShift);
            CHECK(HasModifier(event.modifiers, Modifiers::Shift));
        }
    }
    CHECK(SendKey({.code = "AltRight", .key = "Alt", .alt = true}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) {
            CHECK(event.key == Key::RightAlt);
            CHECK(HasModifier(event.modifiers, Modifiers::Alt));
        }
    }

    // 旧浏览器无 KeyboardEvent.code 时退回 keyCode (0x41 -> A)
    CHECK(SendKey({.code = "", .key = "Unidentified", .keyCode = 0x41}) == 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::KeyDown, event)) CHECK(event.key == Key::A);
    }

    ExpectNoEvents(window);
    window.Close();
}

TEST_CASE("web: mouse enter/move/buttons/capture/wheel") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    // 进入 canvas: MouseEntered + MouseMoved (delta 0)
    TestDispatchMouse("window", "mousemove", 50, 60, 0, 0, 0, 0, 0, 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::MouseEntered);
            CHECK(events[1].type == EventType::MouseMoved);
            CHECK(Approx(events[1].x, 50) && Approx(events[1].y, 60));
            CHECK(Approx(events[1].deltaX, 0) && Approx(events[1].deltaY, 0));
        }
    }

    // 连续移动: 增量相对上次位置
    TestDispatchMouse("window", "mousemove", 55, 58, 0, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseMoved, event)) {
            CHECK(Approx(event.x, 55) && Approx(event.y, 58));
            CHECK(Approx(event.deltaX, 5) && Approx(event.deltaY, -2));
        }
    }

    // 按下左键 (在 canvas 上)
    TestDispatchMouse("#canvas", "mousedown", 55, 58, 0, 1, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) {
            CHECK(event.button == MouseButton::Left);
            CHECK(Approx(event.x, 55) && Approx(event.y, 58));
        }
    }

    // 拖拽移出 canvas: MouseExited, 但按键仍按下所以继续上报 MouseMoved
    TestDispatchMouse("window", "mousemove", 330, 58, 0, 1, 0, 0, 0, 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::MouseExited);
            CHECK(events[1].type == EventType::MouseMoved);
            CHECK(Approx(events[1].x, 330) && Approx(events[1].y, 58));
            CHECK(Approx(events[1].deltaX, 275) && Approx(events[1].deltaY, 0));
        }
    }

    // 在窗口任意位置抬起: MouseButtonUp (捕获语义)
    TestDispatchMouse("window", "mouseup", 330, 58, 0, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonUp, event)) {
            CHECK(event.button == MouseButton::Left);
            CHECK(Approx(event.x, 330) && Approx(event.y, 58));
        }
    }

    // 再次进入 (无按键) -> 重新发 MouseEntered, delta 归零
    TestDispatchMouse("window", "mousemove", 10, 20, 0, 0, 0, 0, 0, 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::MouseEntered);
            CHECK(events[1].type == EventType::MouseMoved);
            CHECK(Approx(events[1].x, 10) && Approx(events[1].y, 20));
            CHECK(Approx(events[1].deltaX, 0) && Approx(events[1].deltaY, 0));
        }
    }

    // 无按键移出: 仅 MouseExited
    TestDispatchMouse("window", "mousemove", 400, 400, 0, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseExited, event)) {
        }
    }

    // 未记录的按键抬起不上报
    TestDispatchMouse("window", "mouseup", 400, 400, 0, 0, 0, 0, 0, 0);
    ExpectNoEvents(window);

    // 再次进入后由 canvas mouseleave 触发 MouseExited (一次)
    TestDispatchMouse("window", "mousemove", 10, 20, 0, 0, 0, 0, 0, 0);
    {
        const auto events = window.PollEvents();
        CHECK(events.size() == 2);
        if (events.size() == 2) {
            CHECK(events[0].type == EventType::MouseEntered);
            CHECK(events[1].type == EventType::MouseMoved);
            CHECK(Approx(events[1].x, 10) && Approx(events[1].y, 20));
            CHECK(Approx(events[1].deltaX, 0) && Approx(events[1].deltaY, 0));
        }
    }
    TestDispatchMouse("#canvas", "mouseleave", 10, 20, 0, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseExited, event)) {
        }
    }
    TestDispatchMouse("#canvas", "mouseleave", 10, 20, 0, 0, 0, 0, 0, 0);
    ExpectNoEvents(window);

    // 右键 / 中键 / 侧键
    TestDispatchMouse("#canvas", "mousedown", 20, 30, 2, 2, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) CHECK(event.button == MouseButton::Right);
    }
    TestDispatchMouse("window", "mouseup", 20, 30, 2, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonUp, event)) CHECK(event.button == MouseButton::Right);
    }
    TestDispatchMouse("#canvas", "mousedown", 20, 30, 1, 4, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) CHECK(event.button == MouseButton::Middle);
    }
    TestDispatchMouse("window", "mouseup", 20, 30, 1, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonUp, event)) CHECK(event.button == MouseButton::Middle);
    }
    TestDispatchMouse("#canvas", "mousedown", 20, 30, 3, 8, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) CHECK(event.button == MouseButton::Back);
    }
    TestDispatchMouse("window", "mouseup", 20, 30, 3, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonUp, event)) CHECK(event.button == MouseButton::Back);
    }
    TestDispatchMouse("#canvas", "mousedown", 20, 30, 4, 16, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) CHECK(event.button == MouseButton::Forward);
    }
    TestDispatchMouse("window", "mouseup", 20, 30, 4, 0, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonUp, event)) CHECK(event.button == MouseButton::Forward);
    }
    // 未知按键忽略
    TestDispatchMouse("#canvas", "mousedown", 20, 30, 5, 32, 0, 0, 0, 0);
    ExpectNoEvents(window);

    // 滚轮: 像素模式 deltaY=100 -> -1 格
    TestDispatchWheel(0, 100, 0, 30, 40);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseWheel, event)) {
            CHECK(Approx(event.deltaX, 0) && Approx(event.deltaY, -1.0));
            CHECK(Approx(event.x, 30) && Approx(event.y, 40));
        }
    }
    // 像素模式横向 150px -> 1.5 格
    TestDispatchWheel(150, 0, 0, 30, 40);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseWheel, event)) {
            CHECK(Approx(event.deltaX, 1.5) && Approx(event.deltaY, 0));
        }
    }
    // 行模式 deltaY=3 -> -1 格
    TestDispatchWheel(0, 3, 1, 30, 40);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseWheel, event)) {
            CHECK(Approx(event.deltaY, -1.0));
        }
    }
    // 页模式 deltaY=-1 -> +1 格 (向上)
    TestDispatchWheel(0, -1, 2, 30, 40);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseWheel, event)) {
            CHECK(Approx(event.deltaY, 1.0));
        }
    }
    // 零滚动不产生事件
    TestDispatchWheel(0, 0, 0, 30, 40);
    ExpectNoEvents(window);

    window.Close();
}

TEST_CASE("web: focus / blur") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    // 归零到确定状态
    TestDispatchWindowEvent("blur");
    (void)window.PollEvents();
    CHECK(!window.IsFocused());

    TestDispatchWindowEvent("focus");
    CHECK(window.IsFocused());
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::FocusGained, event)) {
        }
    }
    TestDispatchWindowEvent("focus"); // 重复 focus 不重复发事件
    ExpectNoEvents(window);

    // 按下左键后失焦: 发 FocusLost 并清理按键, 之后的 mouseup 不再上报
    TestDispatchMouse("#canvas", "mousedown", 10, 10, 0, 1, 0, 0, 0, 0);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::MouseButtonDown, event)) {
        }
    }
    TestDispatchWindowEvent("blur");
    CHECK(!window.IsFocused());
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::FocusLost, event)) {
        }
    }
    TestDispatchMouse("window", "mouseup", 10, 10, 0, 0, 0, 0, 0, 0);
    ExpectNoEvents(window);
    TestDispatchWindowEvent("blur");
    ExpectNoEvents(window);

    window.Close();
}

TEST_CASE("web: beforeunload -> CloseRequested") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    TestDispatchWindowEvent("beforeunload");
    CHECK(window.ShouldClose());
    CHECK(window.IsOpen()); // CloseRequested 不自动销毁窗口
    CHECK(window.IsVisible());
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::CloseRequested, event)) {
        }
    }

    // 还原标志后再次收到 beforeunload 仍会入队
    window.SetShouldClose(false);
    CHECK(!window.ShouldClose());
    TestDispatchWindowEvent("beforeunload");
    CHECK(window.ShouldClose());
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::CloseRequested, event)) {
        }
    }

    // 显式 Close 后取消注册, 不再响应页面事件
    window.Close();
    CHECK(!window.IsOpen());
    CHECK(window.ShouldClose());
    TestDispatchWindowEvent("beforeunload");
    ExpectNoEvents(window);
}

TEST_CASE("web: fullscreenchange state / CSS size") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    // 模拟浏览器进入全屏 (真实环境由用户手势触发 requestFullscreen)
    TestSetFullscreenElement("#canvas", 1);
    CHECK(window.IsFullscreen());
    CHECK(window.Width() > 320 || window.Height() > 240); // 铺满视口
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::Resized, event)) {
            CHECK(event.width == window.Width() && event.height == window.Height());
            CHECK(event.pixelWidth == window.PixelWidth() && event.pixelHeight == window.PixelHeight());
        }
    }
    CHECK(TestCanvasBufferWidth("#canvas") == window.PixelWidth());
    CHECK(TestCanvasBufferHeight("#canvas") == window.PixelHeight());
    CHECK(Approx(TestCanvasCssWidth("#canvas"), static_cast<double>(window.Width()), 1.0));
    CHECK(Approx(TestCanvasCssHeight("#canvas"), static_cast<double>(window.Height()), 1.0));

    // 进入全屏会改 CSS 与 canvas 后备尺寸 (清空画布): 按新像素尺寸重绘后可正常呈现
    {
        const int pw = window.PixelWidth();
        const int ph = window.PixelHeight();
        std::vector<std::uint8_t> frame(static_cast<std::size_t>(pw) * static_cast<std::size_t>(ph) * 4);
        std::string error;
        REQUIRE_MESSAGE(Caeliverse::Examples::RenderSoftwareScene(frame.data(), pw, ph, 0.0,
                                                                  Caeliverse::Examples::DefaultSoftwareSceneFontPath(), &error),
                        error);
        REQUIRE(Caeliverse::Examples::PresentSoftwareScene(window, frame.data(), pw, ph));
        CHECK(TestCanvasPixelMatches("#canvas", 0, 0, 0, 0, 0, 255) == 1);
    }

    // 全屏时 SetSize 忽略
    window.SetSize(500, 500);
    ExpectNoEvents(window);
    CHECK(window.Width() != 500 || window.Height() != 500);

    // 退出全屏: 恢复进入前的窗口尺寸并上报 Resized
    TestSetFullscreenElement("#canvas", 0);
    CHECK(!window.IsFullscreen());
    CHECK(window.Width() == 320 && window.Height() == 240);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::Resized, event)) {
            CHECK(event.width == 320 && event.height == 240);
            CHECK(event.pixelWidth == 320 && event.pixelHeight == 240);
        }
    }
    CHECK(TestCanvasBufferWidth("#canvas") == 320);
    CHECK(TestCanvasBufferHeight("#canvas") == 240);
    CHECK(Approx(TestCanvasCssWidth("#canvas"), 320.0));

    // 退出全屏同样恢复 CSS 尺寸并清空画布: 按恢复尺寸重新渲染/呈现可找回画面
    {
        std::vector<std::uint8_t> frame(320u * 240u * 4u);
        std::string error;
        REQUIRE_MESSAGE(Caeliverse::Examples::RenderSoftwareScene(frame.data(), 320, 240, 0.0,
                                                                  Caeliverse::Examples::DefaultSoftwareSceneFontPath(), &error),
                        error);
        REQUIRE(Caeliverse::Examples::PresentSoftwareScene(window, frame.data(), 320, 240));
        CHECK(TestCanvasPixelMatches("#canvas", 0, 0, 0, 0, 0, 255) == 1);
    }

    // 重复事件不重复上报
    TestSetFullscreenElement("#canvas", 0);
    ExpectNoEvents(window);

    // 非全屏期间 SetFullscreen(false) 安全无事件
    window.SetFullscreen(false);
    TestDispatchWindowEvent("resize");
    ExpectNoEvents(window);

    // 非手势 SetFullscreen(true): 请求被排队或拒绝, 状态在 fullscreenchange 前保持 false
    window.SetFullscreen(true);
    CHECK(!window.IsFullscreen());
    window.Close();
    CHECK(!window.IsFullscreen());
}

TEST_CASE("web: touch start/move/end/cancel") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;

    CHECK(TestDispatchTouch("start", 7, 30, 40) == 0); // 被消费 (preventDefault)
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::TouchBegan, event)) {
            CHECK(event.touchId == 7);
            CHECK(Approx(event.x, 30) && Approx(event.y, 40));
            CHECK(Approx(event.pressure, 0.0));
        }
    }
    TestDispatchTouch("move", 7, 35, 50);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::TouchMoved, event)) {
            CHECK(event.touchId == 7);
            CHECK(Approx(event.x, 35) && Approx(event.y, 50));
            CHECK(Approx(event.deltaX, 5) && Approx(event.deltaY, 10));
            CHECK(Approx(event.pressure, 0.0));
        }
    }
    TestDispatchTouch("end", 7, 35, 50);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::TouchEnded, event)) {
            CHECK(event.touchId == 7);
            CHECK(Approx(event.x, 35) && Approx(event.y, 50));
        }
    }

    // 取消: 为所有活动触点发 TouchCancelled
    TestDispatchTouch("start", 9, 10, 12);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::TouchBegan, event)) CHECK(event.touchId == 9);
    }
    TestDispatchTouch("cancel", 9, 10, 12);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::TouchCancelled, event)) {
            CHECK(event.touchId == 9);
            CHECK(Approx(event.x, 10) && Approx(event.y, 12));
        }
    }
    window.Close();
}

TEST_CASE("web: move semantics") {
    TestResetEnvironment();
    auto windowOpt = MakeWindow();
    if (!windowOpt) return;
    Window window = std::move(*windowOpt);
    Window moved = std::move(window);
    CHECK(!window.IsOpen());
    CHECK(window.ShouldClose());
    CHECK(window.Width() == 0 && window.Height() == 0);
    CHECK(window.PixelWidth() == 0 && window.PixelHeight() == 0);
    CHECK(Approx(window.Scale(), 1.0));
    CHECK(!window.IsVisible() && !window.IsFocused() && !window.IsFullscreen());
    CHECK(!window.IsTextInputEnabled());
    CHECK(window.NativeHandle().platform == NativePlatform::Unknown);
    Event ignored;
    CHECK(!window.PollEvent(ignored)); // 空对象不产出事件
    CHECK(window.PollEvents().empty());
    CHECK(moved.IsOpen());
    CHECK(moved.Width() == 320 && moved.Height() == 240);
    TestDispatchWindowEvent("beforeunload");
    CHECK(moved.ShouldClose());
    Event event;
    if (ExpectSingleEvent(moved, EventType::CloseRequested, event)) {
    }
    moved.SetShouldClose(false);
    CHECK(!moved.ShouldClose());
    moved.Close();
    CHECK(!moved.IsOpen());
    CHECK(moved.ShouldClose());
    CHECK(moved.PollEvents().empty());
}

TEST_CASE("web: software scene CPU render + canvas present") {
    using namespace Caeliverse::Examples;
    using namespace Caeliverse::Tests;

    CheckSoftwareSceneTimeline();

    TestResetEnvironment();
    auto windowOpt = MakeWindow("#canvas", 640, 480);
    if (!windowOpt) return;
    Window& window = *windowOpt;

    const int width = window.PixelWidth();
    const int height = window.PixelHeight();
    CHECK(width == 640);
    CHECK(height == 480);
    CHECK(TestCanvasBufferWidth("#canvas") == width);
    CHECK(TestCanvasBufferHeight("#canvas") == height);

    std::vector<std::uint8_t> frame(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const char* fontPath = DefaultSoftwareSceneFontPath();
    REQUIRE(fontPath != nullptr);
    std::string error;

    // t=0: 黑底白字 (文字宽度 = 最短边 1/3); 经 canvas 2D putImageData 真正写入 <canvas>
    REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, 0.0, fontPath, &error), error);
    CheckSoftwareSceneFrame(frame.data(), width, height, 0.0);
    REQUIRE(PresentSoftwareScene(window, frame.data(), width, height));
    CHECK(TestCanvasPixelMatches("#canvas", 0, 0, 0, 0, 0, 255) == 1);
    CHECK(TestCanvasPixelMatches("#canvas", width - 1, height - 1, 0, 0, 0, 255) == 1);

    // t=2.5: 暗红底 (64,0,0) 黑字, 文字放大到最短边 2/3
    REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, 2.5, fontPath, &error), error);
    CheckSoftwareSceneFrame(frame.data(), width, height, 2.5);
    REQUIRE(PresentSoftwareScene(window, frame.data(), width, height));
    CHECK(TestCanvasPixelMatches("#canvas", 0, 0, 64, 0, 0, 255) == 1);
    CHECK(TestCanvasPixelMatches("#canvas", width - 1, height - 1, 64, 0, 0, 255) == 1);

    // 其余背景段关键时间点: 渲染并呈现, 检查画布角落颜色
    struct CanvasSample {
        double t;
        int r, g, b;
    };
    const CanvasSample samples[] = {
        {10.0, 255, 0, 0}, {20.0, 0, 0, 0}, {30.0, 0, 255, 0},
        {40.0, 0, 0, 0},   {50.0, 0, 0, 255}, {60.0, 0, 0, 0},
    };
    for (const CanvasSample& sample : samples) {
        REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, sample.t, fontPath, &error), error);
        CheckSoftwareSceneFrame(frame.data(), width, height, sample.t);
        REQUIRE(PresentSoftwareScene(window, frame.data(), width, height));
        CHECK_MESSAGE(TestCanvasPixelMatches("#canvas", 0, 0, sample.r, sample.g, sample.b, 255) == 1,
                      "canvas corner mismatch at t=" << sample.t);
    }

    // 帧尺寸与 canvas 不一致时应拒绝呈现
    CHECK(!PresentSoftwareScene(window, frame.data(), width - 1, height));

    // 窗口尺寸变化 (SetSize / 浏览器 resize) 会重建 canvas 后备并清空画布:
    // 旧尺寸帧拒绝呈现, 按新尺寸重绘后可继续呈现。
    window.SetSize(320, 240);
    {
        Event event;
        if (ExpectSingleEvent(window, EventType::Resized, event)) {
            CHECK(event.width == 320 && event.height == 240);
            CHECK(event.pixelWidth == 320 && event.pixelHeight == 240);
        }
    }
    CHECK(!PresentSoftwareScene(window, frame.data(), width, height));
    std::vector<std::uint8_t> resizedFrame(320u * 240u * 4u);
    REQUIRE_MESSAGE(RenderSoftwareScene(resizedFrame.data(), 320, 240, 0.0, fontPath, &error), error);
    REQUIRE(PresentSoftwareScene(window, resizedFrame.data(), 320, 240));
    CHECK(TestCanvasPixelMatches("#canvas", 0, 0, 0, 0, 0, 255) == 1);

    // 非法参数安全失败
    CHECK(!RenderSoftwareScene(nullptr, width, height, 0.0, fontPath));
    CHECK(!RenderSoftwareScene(frame.data(), 0, height, 0.0, fontPath));
    CHECK(!RenderSoftwareScene(frame.data(), width, height, 0.0, nullptr));

    window.Close();
}

} // namespace

int main() {
    if (TestHasDom() == 0) {
        std::printf("FAIL: no DOM (window backend requires a browser)\n");
        return 1;
    }

    // doctest 标准运行器: 输出重定向到字符串, 结果写入 <pre id="caeliverse-test-result"> 供无头浏览器解析。
    doctest::Context context;
    context.setOption("no-colors", true);
    context.setOption("no-path-filenames", true);
    std::ostringstream output;
    context.setCout(&output);
    const int failedAssertions = context.run();
    const bool ok = failedAssertions == 0;
    TestReportResult(ok ? 1 : 0, ok ? "PASS" : "FAIL", output.str().c_str());
    return ok ? 0 : 1;
}
