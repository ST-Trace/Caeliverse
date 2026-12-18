// Caeliverse::Base Win32 窗口自动化测试 (doctest; 隐藏窗口 + 投递消息, 不依赖人工交互)

#include <Caeliverse/Base/Base.hpp>

#include <doctest/doctest.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../shared/software_scene_checks.hpp"

using namespace Caeliverse::Base;
using namespace Caeliverse::Tests;

namespace {

HWND HwndOf(const Window& window) {
    return static_cast<HWND>(window.NativeHandle().window);
}

bool PollUntil(Window& window, EventType type, Event& out, int maxEvents = 64) {
    for (int i = 0; i < maxEvents; ++i) {
        Event ev;
        if (!window.PollEvent(ev)) return false;
        if (ev.type == type) {
            out = std::move(ev);
            return true;
        }
    }
    return false;
}

void Drain(Window& window) {
    Event ev;
    while (window.PollEvent(ev)) {
    }
}

std::optional<Window> MakeHiddenWindow(int width = 800, int height = 600) {
    WindowDesc desc;
    desc.title = "Caeliverse Test";
    desc.width = width;
    desc.height = height;
    desc.visible = false;
    auto created = Window::Create(desc);
    if (!created) {
        CHECK_MESSAGE(false, "Window::Create failed: " << created.error().message << " (system="
                                                         << created.error().systemCode << ")");
        return std::nullopt;
    }
    return std::move(*created);
}

} // namespace

TEST_CASE("win32: invalid desc") {
    WindowDesc desc;
    desc.width = 0;
    auto result = Window::Create(desc);
    CHECK(!result.has_value());
    if (!result) {
        CHECK(result.error().code == ErrorCode::InvalidArgument);
    }
}

TEST_CASE("win32: create + native handle") {
    auto windowOpt = MakeHiddenWindow(800, 600);
    if (!windowOpt) return;
    Window& window = *windowOpt;

    CHECK(window.IsOpen());
    CHECK(!window.IsVisible());
    CHECK(!window.ShouldClose());
    CHECK(!window.IsFullscreen());
    CHECK(window.IsTextInputEnabled());
    CHECK(window.Scale() > 0.0f);

    const float scale = window.Scale();
    CHECK(std::abs(window.Width() - 800) <= 1);
    CHECK(std::abs(window.Height() - 600) <= 1);
    CHECK(std::abs(window.PixelWidth() - static_cast<int>(std::lround(800.0f * scale))) <= 1);
    CHECK(std::abs(window.PixelHeight() - static_cast<int>(std::lround(600.0f * scale))) <= 1);

    const NativeWindowHandle handle = window.NativeHandle();
    CHECK(handle.platform == NativePlatform::Win32);
    CHECK(handle.window != nullptr);
    CHECK(handle.display != nullptr);
    CHECK(handle.windowId == 0);

    // 非阻塞: 没有事件时立即返回
    Event ev;
    CHECK(!window.PollEvent(ev));
    CHECK(window.PollEvents().empty());

    window.SetTitle("Renamed");
    window.Close();
    CHECK(!window.IsOpen());
    CHECK(window.ShouldClose());
    CHECK(window.NativeHandle().window == nullptr);
}

TEST_CASE("win32: keyboard events") {
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);

    // W: scan code 0x11, 首次按下
    PostMessageW(hwnd, WM_KEYDOWN, 'W', 1 | (0x11u << 16));
    Event ev;
    CHECK(PollUntil(window, EventType::KeyDown, ev));
    CHECK(ev.key == Key::W);
    CHECK(!ev.repeat);
    Drain(window);

    // 重复按下 (bit 30)
    PostMessageW(hwnd, WM_KEYDOWN, 'W', 1 | (0x11u << 16) | (1u << 30));
    CHECK(PollUntil(window, EventType::KeyDown, ev));
    CHECK(ev.key == Key::W);
    CHECK(ev.repeat);
    Drain(window);

    PostMessageW(hwnd, WM_KEYUP, 'W', 1 | (0x11u << 16) | (1u << 30) | (1u << 31));
    CHECK(PollUntil(window, EventType::KeyUp, ev));
    CHECK(ev.key == Key::W);
    CHECK(!ev.repeat);
    Drain(window);

    // 方向左键: 扩展键 (bit 24) + scan code 0x4B -> Key::Left, 不是 Numpad4
    PostMessageW(hwnd, WM_KEYDOWN, VK_LEFT, 1 | (0x4Bu << 16) | (1u << 24));
    CHECK(PollUntil(window, EventType::KeyDown, ev));
    CHECK(ev.key == Key::Left);
    Drain(window);

    // 数字键盘 4: 同一 scan code 无扩展位 -> Key::Numpad4
    PostMessageW(hwnd, WM_KEYDOWN, VK_NUMPAD4, 1 | (0x4Bu << 16));
    CHECK(PollUntil(window, EventType::KeyDown, ev));
    CHECK(ev.key == Key::Numpad4);
    Drain(window);

    // 左 Ctrl
    PostMessageW(hwnd, WM_KEYDOWN, VK_LCONTROL, 1 | (0x1Du << 16));
    CHECK(PollUntil(window, EventType::KeyDown, ev));
    CHECK(ev.key == Key::LeftControl);
    Drain(window);

    // IME 消费的按键 (VK_PROCESSKEY) 不应上报
    PostMessageW(hwnd, WM_KEYDOWN, VK_PROCESSKEY, 1 | (0x1Eu << 16));
    CHECK(!window.PollEvent(ev));

    window.Close();
}

TEST_CASE("win32: text input events") {
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);

    Event ev;
    PostMessageW(hwnd, WM_CHAR, 'A', 1);
    CHECK(PollUntil(window, EventType::TextInput, ev));
    CHECK(ev.text == "A");

    // BMP 中文
    PostMessageW(hwnd, WM_CHAR, 0x4F60, 1);
    CHECK(PollUntil(window, EventType::TextInput, ev));
    CHECK(ev.text == "\xE4\xBD\xA0"); // 你

    // 代理对 -> 4 字节 UTF-8
    PostMessageW(hwnd, WM_CHAR, 0xD83D, 1);
    PostMessageW(hwnd, WM_CHAR, 0xDE00, 1);
    CHECK(PollUntil(window, EventType::TextInput, ev));
    CHECK(ev.text == "\xF0\x9F\x98\x80"); // 笑脸

    // WM_IME_CHAR 路径
    PostMessageW(hwnd, WM_IME_CHAR, 0x597D, 0);
    CHECK(PollUntil(window, EventType::TextInput, ev));
    CHECK(ev.text == "\xE5\xA5\xBD"); // 好

    // 控制字符被过滤
    PostMessageW(hwnd, WM_CHAR, '\r', 1);
    PostMessageW(hwnd, WM_CHAR, '\b', 1);
    CHECK(!window.PollEvent(ev));

    window.Close();
}

TEST_CASE("win32: text input toggle") {
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);

    CHECK(window.IsTextInputEnabled());
    window.SetTextInputEnabled(false);
    CHECK(!window.IsTextInputEnabled());

    // 关闭 IME 后普通字符仍然可以输入
    Event ev;
    PostMessageW(hwnd, WM_CHAR, 'Z', 1);
    CHECK(PollUntil(window, EventType::TextInput, ev));
    CHECK(ev.text == "Z");

    window.SetTextInputEnabled(true);
    CHECK(window.IsTextInputEnabled());
    window.Close();
}

TEST_CASE("win32: mouse events") {
    auto windowOpt = MakeHiddenWindow(800, 600);
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);
    const float scale = window.Scale();

    // 连续两次移动一起投递:
    // 隐藏窗口不在真实光标下, 系统会在第一次移动后立刻补一个 MouseExited,
    // 因此这里一次取完事件, 验证连续 MouseMoved 的坐标与增量。
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(100, 80));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(130, 60));
    const std::vector<Event> events = window.PollEvents();
    bool sawEntered = false;
    std::vector<Event> moves;
    for (const Event& e : events) {
        if (e.type == EventType::MouseEntered) sawEntered = true;
        if (e.type == EventType::MouseMoved) moves.push_back(e);
    }
    CHECK(sawEntered);
    CHECK(moves.size() == 2);
    if (moves.size() == 2) {
        const Event& first = moves[0];
        const Event& second = moves[1];
        CHECK(std::abs(first.x - 100.0f / scale) < 0.01f);
        CHECK(std::abs(first.y - 80.0f / scale) < 0.01f);
        CHECK(first.deltaX == 0.0f);
        CHECK(first.deltaY == 0.0f);
        CHECK(std::abs(second.x - 130.0f / scale) < 0.01f);
        CHECK(std::abs(second.y - 60.0f / scale) < 0.01f);
        CHECK(std::abs(second.deltaX - 30.0f / scale) < 0.01f);
        CHECK(std::abs(second.deltaY + 20.0f / scale) < 0.01f);
    }

    // 左键按下 / 抬起
    Event ev;
    PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(50, 40));
    CHECK(PollUntil(window, EventType::MouseButtonDown, ev));
    CHECK(ev.button == MouseButton::Left);
    CHECK(std::abs(ev.x - 50.0f / scale) < 0.01f);
    CHECK(std::abs(ev.y - 40.0f / scale) < 0.01f);

    PostMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(50, 40));
    CHECK(PollUntil(window, EventType::MouseButtonUp, ev));
    CHECK(ev.button == MouseButton::Left);

    // 滚轮: 一格向上
    PostMessageW(hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), MAKELPARAM(100, 100));
    CHECK(PollUntil(window, EventType::MouseWheel, ev));
    CHECK(std::abs(ev.deltaY - 1.0f) < 0.001f);
    CHECK(ev.deltaX == 0.0f);

    // 滚轮: 一格向下
    PostMessageW(hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), MAKELPARAM(100, 100));
    CHECK(PollUntil(window, EventType::MouseWheel, ev));
    CHECK(std::abs(ev.deltaY + 1.0f) < 0.001f);

    window.Close();
}

TEST_CASE("win32: close request") {
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);

    PostMessageW(hwnd, WM_CLOSE, 0, 0);
    Event ev;
    CHECK(PollUntil(window, EventType::CloseRequested, ev));
    CHECK(window.ShouldClose());
    CHECK(window.IsOpen()); // 窗口不会自动销毁, 由调用方决定

    window.SetShouldClose(false);
    CHECK(!window.ShouldClose());
    CHECK(window.IsOpen());

    Drain(window);
    window.Close();
    CHECK(!window.IsOpen());
    CHECK(window.ShouldClose());
    CHECK(!window.PollEvent(ev)); // 关闭后无残留事件

    window.Close(); // 幂等
    CHECK(!window.IsOpen());
}

TEST_CASE("win32: resize") {
    auto windowOpt = MakeHiddenWindow(400, 300);
    if (!windowOpt) return;
    Window& window = *windowOpt;

    window.SetSize(640, 480);
    Event ev;
    CHECK(PollUntil(window, EventType::Resized, ev));
    CHECK(ev.width == 640);
    CHECK(ev.height == 480);
    const float scale = window.Scale();
    CHECK(ev.pixelWidth == static_cast<int>(std::lround(640.0f * scale)));
    CHECK(ev.pixelHeight == static_cast<int>(std::lround(480.0f * scale)));
    CHECK(window.Width() == 640);
    CHECK(window.Height() == 480);

    window.Close();
}

TEST_CASE("win32: fullscreen toggle") {
    auto windowOpt = MakeHiddenWindow(400, 300);
    if (!windowOpt) return;
    Window& window = *windowOpt;

    window.SetFullscreen(true);
    CHECK(window.IsFullscreen());
    bool sawResize = false;
    Event ev;
    while (window.PollEvent(ev)) {
        if (ev.type == EventType::Resized) sawResize = true;
    }
    CHECK(sawResize);
    CHECK(!window.IsMaximized());

    window.SetFullscreen(false);
    CHECK(!window.IsFullscreen());
    Drain(window);
    CHECK(std::abs(window.Width() - 400) <= 1);
    CHECK(std::abs(window.Height() - 300) <= 1);

    window.SetFullscreen(false); // 幂等
    CHECK(!window.IsFullscreen());
    window.Close();
}

TEST_CASE("win32: move semantics") {
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window& window = *windowOpt;
    const HWND hwnd = HwndOf(window);

    Window moved = std::move(window);
    Event ev;
    CHECK(!window.IsOpen());
    CHECK(!window.PollEvent(ev)); // moved-from 状态安全
    CHECK(moved.IsOpen());
    CHECK(HwndOf(moved) == hwnd);

    window = std::move(moved);
    CHECK(window.IsOpen());
    CHECK(!moved.IsOpen());
    CHECK(HwndOf(window) == hwnd);
    window.Close();
}

TEST_CASE("win32: software scene CPU render + GDI present") {
    using namespace Caeliverse::Examples;

    CheckSoftwareSceneTimeline();

    auto windowOpt = MakeHiddenWindow(640, 480);
    REQUIRE(windowOpt.has_value());
    Window& window = *windowOpt;

    const int width = window.PixelWidth();
    const int height = window.PixelHeight();
    REQUIRE(width > 0);
    REQUIRE(height == 480);

    std::vector<std::uint8_t> frame(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const char* fontPath = DefaultSoftwareSceneFontPath();
    REQUIRE_MESSAGE(fontPath != nullptr, "CAELIVERSE_SOFTWARE_SCENE_FONT not defined");
    std::string error;

    // t=0: 黑底白字, 文字宽度 = 最短边 1/3; t=2.5: 暗红底黑字, 宽度 = 2/3 (放大)
    REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, 0.0, fontPath, &error), error);
    CheckSoftwareSceneFrame(frame.data(), width, height, 0.0);
    REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, 2.5, fontPath, &error), error);
    CheckSoftwareSceneFrame(frame.data(), width, height, 2.5);

    // 从纯 CPU 缓冲经过 GDI StretchDIBits 真实写入窗口 DC
    CHECK(PresentSoftwareScene(window, frame.data(), width, height));

    // 背景 60s 六段关键时间点都渲染成功且底色/居中文字几何正确
    for (const double t : {10.0, 20.0, 30.0, 40.0, 50.0, 60.0}) {
        REQUIRE_MESSAGE(RenderSoftwareScene(frame.data(), width, height, t, fontPath, &error), error);
        CheckSoftwareSceneFrame(frame.data(), width, height, t);
    }

    // 非法参数与错误字体路径安全失败
    CHECK(!RenderSoftwareScene(nullptr, width, height, 0.0, fontPath));
    CHECK(!RenderSoftwareScene(frame.data(), 0, height, 0.0, fontPath));
    CHECK(!RenderSoftwareScene(frame.data(), width, height, 0.0, nullptr));
    std::string missingError;
    CHECK(!RenderSoftwareScene(frame.data(), width, height, 0.0, "Z:/caeliverse/does-not-exist.ttf", &missingError));
    CHECK(!missingError.empty());

    window.Close();
}
