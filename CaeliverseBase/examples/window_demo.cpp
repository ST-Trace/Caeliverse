// Caeliverse::Base 窗口示例:
// 一套代码创建窗口、非阻塞轮询事件、读取原生 GPU 句柄、处理 IME/文本输入,
// 并用 CPU 软件渲染 ("硬渲染") 直接计算 RGBA 画布后呈现到窗口:
//   - 底色: 黑->红->黑->绿->黑->蓝->黑, 60 秒一整套循环;
//   - 居中文字 "Caeliverse Window Test": 白<->黑、宽度占窗口最短边 1/3<->2/3, 5 秒一循环。
// 软件场景与呈现实现见 examples/software_scene.{hpp,cpp} 及 software_present_*.cpp。
//
// 操作: Esc 退出 | F11 切换全屏 | T 开关文本输入(输入法)
//
// 帧率: 主循环按 60 FPS 节拍驱动 (Windows 下 timeBeginPeriod(1) 提升定时精度),
// 渲染器 SoftwareSceneRenderer 跨帧缓存 FreeType 与字形, Win32 呈现复用 BGRA 缓冲,
// 每秒在控制台输出一次 [fps] 实测帧率与渲染/呈现耗时。
// Win32 拖动/缩放窗口: Windows 在拖动标题栏或边框时会进入系统自带模态循环
// (WM_ENTERSIZEMOVE), 阻塞应用主循环; 这里通过窗口子类化在该模态循环内用 10 ms
// 定时器继续渲染并呈现, 并拦截 WM_ERASEBKGND / WM_PAINT 避免黑屏, 画面不再冻结。
//
// 浏览器 (Emscripten) 构建产物为 CaeliverseWindowDemo.html:
// 阻塞 while 循环会卡死页面, 因此 Web 平台改用 emscripten_set_main_loop_arg 驱动每帧轮询。

#include "software_scene.hpp"

#include <Caeliverse/Base/Base.hpp>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

// Web 演示: 让 canvas 铺满浏览器视口, 浏览器窗口缩放 (以及全屏进/出) 时由后端
// ResizeObserver 同步尺寸并上报 Resized, 主循环按新物理像素重绘。
EM_JS(void, CaeliverseDemoFillViewport, (), {
  var el = document.getElementById('canvas');
  if (!el) return;
  el.style.width = '100vw';
  el.style.height = '100vh';
  window.dispatchEvent(new Event('resize'));
});
#endif

namespace {

// 打印一条事件并按按键约定执行示例操作。
void HandleEvent(Caeliverse::Base::Window& window, const Caeliverse::Base::Event& event) {
    using namespace Caeliverse::Base;

    switch (event.type) {
    case EventType::CloseRequested:
        std::printf("[event] CloseRequested\n");
        window.Close();
        break;
    case EventType::Resized:
        std::printf("[event] Resized: logical=%dx%d pixel=%dx%d\n",
                    event.width, event.height, event.pixelWidth, event.pixelHeight);
        break;
    case EventType::Moved:
        std::printf("[event] Moved: (%.1f, %.1f)\n", static_cast<double>(event.x), static_cast<double>(event.y));
        break;
    case EventType::ScaleChanged:
        std::printf("[event] ScaleChanged: scale=%.2f pixel=%dx%d\n",
                    static_cast<double>(event.scale), event.pixelWidth, event.pixelHeight);
        break;
    case EventType::FocusGained:
        std::printf("[event] FocusGained\n");
        break;
    case EventType::FocusLost:
        std::printf("[event] FocusLost\n");
        break;
    case EventType::Minimized:
        std::printf("[event] Minimized\n");
        break;
    case EventType::Maximized:
        std::printf("[event] Maximized\n");
        break;
    case EventType::Restored:
        std::printf("[event] Restored\n");
        break;
    case EventType::KeyDown:
        if (event.key == Key::Escape) {
            window.Close();
            break;
        }
        if (event.key == Key::F11) {
            window.SetFullscreen(!window.IsFullscreen());
            break;
        }
        if (event.key == Key::T) {
            window.SetTextInputEnabled(!window.IsTextInputEnabled());
            std::printf("[event] text input %s\n", window.IsTextInputEnabled() ? "enabled" : "disabled");
            break;
        }
        std::printf("[event] KeyDown: key=%u repeat=%d\n",
                    static_cast<unsigned>(event.key), event.repeat ? 1 : 0);
        break;
    case EventType::TextInput:
        std::printf("[event] TextInput: \"%s\"\n", event.text.c_str());
        break;
    case EventType::CompositionUpdated:
        std::printf("[event] CompositionUpdated: \"%s\" cursor=%d\n", event.text.c_str(), event.cursor);
        break;
    case EventType::MouseButtonDown:
        std::printf("[event] MouseButtonDown: button=%u (%.1f, %.1f)\n",
                    static_cast<unsigned>(event.button), static_cast<double>(event.x), static_cast<double>(event.y));
        break;
    case EventType::MouseWheel:
        std::printf("[event] MouseWheel: (%.2f, %.2f)\n",
                    static_cast<double>(event.deltaX), static_cast<double>(event.deltaY));
        break;
    default:
        break;
    }
}

// 处理当前队列中的全部事件; 返回是否需要强制重绘 (发生 Resized/ScaleChanged)。
bool PollAndHandle(Caeliverse::Base::Window& window) {
    bool forceRender = false;
    Caeliverse::Base::Event event;
    while (window.PollEvent(event)) {
        if (event.type == Caeliverse::Base::EventType::Resized ||
            event.type == Caeliverse::Base::EventType::ScaleChanged) {
            forceRender = true;
        }
        HandleEvent(window, event);
    }
    return forceRender;
}

// 主循环节拍: 60 FPS; 渲染最小间隔略小于节拍, 避免时钟抖动把某一帧误判为"太早"而跳帧。
constexpr auto kFrameInterval = std::chrono::microseconds(16667);
constexpr auto kMinRenderInterval = std::chrono::milliseconds(14);

// 软件渲染示例状态: 复用的渲染器/帧缓冲、动画起始时间与帧率统计。
struct SoftwareDemoState {
    Caeliverse::Base::Window* window = nullptr;
    Caeliverse::Examples::SoftwareSceneRenderer renderer;
    std::vector<std::uint8_t> frame;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastRender{};
    std::chrono::steady_clock::time_point fpsWindowStart{};
    int fpsFrames = 0;
    double renderMsTotal = 0.0;
    double presentMsTotal = 0.0;
    bool hasRendered = false;
    bool reportedError = false;
    bool reportedPresentError = false;
};

// 按窗口当前物理像素尺寸在 CPU 上渲染一帧并呈现。
// force=false 时遵守 kMinRenderInterval 节流 (Win32 模态拖动定时器 / 主循环共用);
// force=true 或在窗口像素尺寸变化时必定重绘。
void RenderSoftwareFrame(SoftwareDemoState& state, bool force = false) {
    using namespace Caeliverse::Examples;
    Caeliverse::Base::Window& window = *state.window;
    if (!window.IsOpen()) return;

    const int width = window.PixelWidth();
    const int height = window.PixelHeight();
    if (width <= 0 || height <= 0) return;

    const auto now = std::chrono::steady_clock::now();
    const std::size_t bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    const bool sizeMatches = state.frame.size() == bytes;
    if (!force && state.hasRendered && sizeMatches && now - state.lastRender < kMinRenderInterval) return;
    if (!sizeMatches) state.frame.resize(bytes);

    const double seconds = std::chrono::duration<double>(now - state.start).count();
    std::string error;
    const auto renderStart = std::chrono::steady_clock::now();
    const bool rendered =
        state.renderer.Render(state.frame.data(), width, height, seconds, DefaultSoftwareSceneFontPath(), &error);
    const auto renderEnd = std::chrono::steady_clock::now();
    if (!rendered) {
        if (!state.reportedError) {
            state.reportedError = true;
            std::fprintf(stderr, "software scene render failed: %s\n", error.c_str());
            std::fflush(stderr);
        }
        return;
    }

    const auto presentStart = std::chrono::steady_clock::now();
    // 呈现失败 (例如画布后备尺寸与帧不一致) 只提示一次, 不静默吞掉。
    if (!PresentSoftwareScene(window, state.frame.data(), width, height) && !state.reportedPresentError) {
        state.reportedPresentError = true;
        std::fprintf(stderr, "software scene present failed (%dx%d)\n", width, height);
        std::fflush(stderr);
    }
    const auto presentEnd = std::chrono::steady_clock::now();

    state.lastRender = now;
    state.hasRendered = true;
    state.renderMsTotal += std::chrono::duration<double, std::milli>(renderEnd - renderStart).count();
    state.presentMsTotal += std::chrono::duration<double, std::milli>(presentEnd - presentStart).count();
    ++state.fpsFrames;

    const double fpsElapsed = std::chrono::duration<double>(presentEnd - state.fpsWindowStart).count();
    if (fpsElapsed >= 1.0) {
        const double invFrames = 1.0 / static_cast<double>(state.fpsFrames);
        std::printf("[fps] %.1f frames/s (avg render %.2f ms, present %.2f ms)\n",
                    static_cast<double>(state.fpsFrames) / fpsElapsed, state.renderMsTotal * invFrames,
                    state.presentMsTotal * invFrames);
        std::fflush(stdout);
        state.fpsWindowStart = presentEnd;
        state.fpsFrames = 0;
        state.renderMsTotal = 0.0;
        state.presentMsTotal = 0.0;
    }
}

// 处理事件并刷新软件画面; 返回窗口是否仍应继续运行。
bool Tick(SoftwareDemoState& state) {
    Caeliverse::Base::Window& window = *state.window;
    const bool forceRender = PollAndHandle(window);
    if (!window.IsOpen() || window.ShouldClose()) return false;
    RenderSoftwareFrame(state, forceRender);
    return true;
}

#ifdef _WIN32
// ---- Win32 模态拖动/缩放期间的持续渲染 ----
// 用户拖动标题栏或边框时, DefWindowProc 进入系统自带模态循环, 应用的
// PeekMessage/DispatchMessage 主循环会停在该次 DispatchMessage 内; 期间 Windows 仍会向
// 窗口过程派发 WM_TIMER / WM_PAINT / WM_SIZE。这里在示例层给 HWND 装一个轻量 WndProc
// 子类 (转发给 Base 的窗口过程), 在模态循环里驱动 RenderSoftwareFrame。
constexpr UINT_PTR kLiveRenderTimerId = 0x4341; // 示例私有定时器 ID ("CA")
constexpr UINT kLiveRenderTimerMs = 10;

struct LivePaintHook {
    SoftwareDemoState* state = nullptr;
    HWND hwnd = nullptr;
    WNDPROC baseProc = nullptr;
    bool inFrame = false;
};

LivePaintHook gLivePaintHook;

void RenderFromLiveHook(bool force) {
    LivePaintHook& hook = gLivePaintHook;
    if (hook.state == nullptr || hook.inFrame) return;
    hook.inFrame = true;
    RenderSoftwareFrame(*hook.state, force);
    hook.inFrame = false;
}

LRESULT CALLBACK LivePaintWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LivePaintHook& hook = gLivePaintHook;
    WNDPROC base = hook.baseProc;
    if (base == nullptr) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_ENTERSIZEMOVE:
        SetTimer(hwnd, kLiveRenderTimerId, kLiveRenderTimerMs, nullptr);
        return CallWindowProcW(base, hwnd, msg, wParam, lParam);
    case WM_EXITSIZEMOVE: {
        const LRESULT result = CallWindowProcW(base, hwnd, msg, wParam, lParam);
        KillTimer(hwnd, kLiveRenderTimerId);
        RenderFromLiveHook(true);
        return result;
    }
    case WM_TIMER:
        if (wParam == kLiveRenderTimerId) {
            RenderFromLiveHook(false);
            return 0;
        }
        return CallWindowProcW(base, hwnd, msg, wParam, lParam);
    case WM_ERASEBKGND:
        // 软件呈现覆盖整个客户区, 跳过系统黑色背景刷, 避免拖动/缩放/重绘时闪黑。
        return 1;
    case WM_PAINT: {
        const LRESULT result = CallWindowProcW(base, hwnd, msg, wParam, lParam);
        ValidateRect(hwnd, nullptr);
        RenderFromLiveHook(false);
        return result;
    }
    case WM_SIZE: {
        // 先让 Base 更新尺寸并入队 Resized, 再用新尺寸立即渲染一帧。
        const LRESULT result = CallWindowProcW(base, hwnd, msg, wParam, lParam);
        RenderFromLiveHook(false);
        return result;
    }
    default:
        return CallWindowProcW(base, hwnd, msg, wParam, lParam);
    }
}

void InstallLivePaintHook(SoftwareDemoState& state) {
    const Caeliverse::Base::NativeWindowHandle handle = state.window->NativeHandle();
    if (handle.platform != Caeliverse::Base::NativePlatform::Win32 || handle.window == nullptr) return;
    HWND hwnd = static_cast<HWND>(handle.window);
    const LONG_PTR previous = SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&LivePaintWndProc));
    if (previous == 0) return;
    gLivePaintHook.state = &state;
    gLivePaintHook.hwnd = hwnd;
    gLivePaintHook.baseProc = reinterpret_cast<WNDPROC>(previous);
    gLivePaintHook.inFrame = false;
}

void RemoveLivePaintHook() {
    if (gLivePaintHook.hwnd != nullptr && gLivePaintHook.baseProc != nullptr && IsWindow(gLivePaintHook.hwnd)) {
        KillTimer(gLivePaintHook.hwnd, kLiveRenderTimerId);
        SetWindowLongPtrW(gLivePaintHook.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(gLivePaintHook.baseProc));
    }
    gLivePaintHook = {};
}
#endif

} // namespace

int main() {
    using namespace Caeliverse::Base;

    WindowDesc desc;
    desc.title = "Caeliverse - Window Demo (Esc to close)";
    desc.width = 1280;
    desc.height = 720;
    desc.resizable = true;
    desc.decorated = true;

    auto created = Window::Create(desc);
    if (!created) {
        const Error& err = created.error();
        std::fprintf(stderr, "Window::Create failed (code=%d, system=%u): %s\n",
                     static_cast<int>(err.code), err.systemCode, err.message.c_str());
        return 1;
    }
    Window window = std::move(*created);

#ifdef __EMSCRIPTEN__
    // Web 演示的 canvas 跟随浏览器视口; 在窗口创建 (含后端初始尺寸设置) 之后应用。
    CaeliverseDemoFillViewport();
#endif

    // 后续渲染层 (RHI) / OpenGL / Vulkan / WebGPU 都从这里拿原生句柄
    const NativeWindowHandle native = window.NativeHandle();
    std::printf("window created: %dx%d logical, %dx%d px, scale=%.2f, platform=%d, window=%p, display=%p\n",
                window.Width(), window.Height(), window.PixelWidth(), window.PixelHeight(),
                static_cast<double>(window.Scale()), static_cast<int>(native.platform),
                native.window, native.display);
    std::printf("Esc = close | F11 = fullscreen | T = toggle text input (IME) | software render scene\n");
    std::fflush(stdout);

    SoftwareDemoState state;
    state.window = &window;
    state.start = std::chrono::steady_clock::now();
    state.lastRender = state.start;
    state.fpsWindowStart = state.start;

#ifdef __EMSCRIPTEN__
    // simulate_infinite_loop=1: 不返回, 由浏览器 requestAnimationFrame 驱动回调。
    emscripten_set_main_loop_arg(
        [](void* arg) {
            SoftwareDemoState& s = *static_cast<SoftwareDemoState*>(arg);
            if (!Tick(s)) {
                emscripten_cancel_main_loop();
                std::printf("window closed\n");
            }
        },
        &state, 0, 1);
    return 0;
#else
#ifdef _WIN32
    // 1 ms 系统定时器精度: 让主循环节拍与模态拖动中的 WM_TIMER 都能稳定在 ~60Hz。
    timeBeginPeriod(1);
    InstallLivePaintHook(state);
#endif

    using Clock = std::chrono::steady_clock;
    auto nextFrame = Clock::now();
    while (true) {
        if (!Tick(state)) break;
        nextFrame += kFrameInterval;
        const auto now = Clock::now();
        if (nextFrame < now) nextFrame = now; // 渲染超过一帧时重置节拍, 不追帧
        // 先睡到目标前 1 ms, 剩余时间用 yield 精调, 避免默认 ~15.6ms 休眠粒度拖低帧率。
        const auto sleepUntil = nextFrame - std::chrono::milliseconds(1);
        if (sleepUntil > now) std::this_thread::sleep_until(sleepUntil);
        while (Clock::now() < nextFrame) std::this_thread::yield();
    }

#ifdef _WIN32
    RemoveLivePaintHook();
    timeEndPeriod(1);
#endif
    std::printf("window closed\n");
    std::fflush(stdout);
    return 0;
#endif
}
