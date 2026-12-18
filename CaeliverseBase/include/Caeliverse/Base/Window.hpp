#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include <Caeliverse/Base/Error.hpp>
#include <Caeliverse/Base/Event.hpp>
#include <Caeliverse/Base/NativeHandle.hpp>

// Windows 的 <windowsx.h> 把 IsMinimized / IsMaximized 定义为宏, 与 Window 的方法名冲突;
// 调用方若先包含了该头文件, 这里取消这两个宏, 保证公共头文件可独立包含。
#ifdef IsMinimized
#undef IsMinimized
#endif
#ifdef IsMaximized
#undef IsMaximized
#endif

namespace Caeliverse::Base {

// Window 的创建参数。字段含义与默认值见 CaeliverseBase/API.md。
struct WindowDesc {
    std::string_view title = "Caeliverse";
    int width = 1280; // 逻辑客户端宽度 (DIP); 移动端始终全屏, 忽略尺寸/装饰/缩放
    int height = 720;
    bool resizable = true;
    bool decorated = true;
    bool fullscreen = false;
    bool visible = true;
    // 仅 Web (Emscripten) 使用: 目标 <canvas> 的 CSS 选择器 (如 "#canvas")。
    // 找不到且为简单 #id 选择器时会自动创建 <canvas>; 其他平台忽略该字段。
    std::string_view canvasSelector = "#canvas";
};

// 跨平台窗口。公共 API 在所有平台上完全一致, 平台细节封装在实现 (.cpp) 背后。
//
// 完整的输入 / 返回值 / 用途 / 事件语义文档见 CaeliverseBase/API.md。
// 线程约束: 创建、事件轮询、窗口操作、销毁必须在同一个 (UI) 线程完成。
// 事件轮询永远非阻塞: 没有事件时立即返回 false / 空数组。
class Window {
public:
    static Result<Window> Create(const WindowDesc& desc = {});

    ~Window();
    Window(Window&& other) noexcept;
    Window& operator=(Window&& other) noexcept;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // ---- 事件 (非阻塞) ----
    [[nodiscard]] bool PollEvent(Event& out);
    [[nodiscard]] std::vector<Event> PollEvents();

    // ---- 窗口操作 (尺寸均以逻辑像素/DIP 为单位) ----
    void SetTitle(std::string_view title);
    void SetSize(int width, int height);
    void Show();
    void Hide();
    void Focus();
    void Minimize();
    void Maximize();
    void Restore(); // 从最小化/最大化/全屏恢复到普通窗口
    void SetFullscreen(bool fullscreen);
    void Close(); // 立即销毁原生窗口 (幂等; 之后仍可 poll 出队列中剩余事件)

    // ---- 文本输入 / IME ----
    // 默认开启。关闭后输入法不再拦截按键 (游戏按键不会被中文输入法吞掉), 普通字符仍通过 TextInput 上报。
    void SetTextInputEnabled(bool enabled);
    [[nodiscard]] bool IsTextInputEnabled() const noexcept;

    // ---- 状态 ----
    [[nodiscard]] bool IsOpen() const noexcept;
    [[nodiscard]] bool ShouldClose() const noexcept; // 收到关闭请求或已 Close()
    void SetShouldClose(bool value) noexcept;

    [[nodiscard]] bool IsVisible() const noexcept;
    [[nodiscard]] bool IsFocused() const noexcept;
    [[nodiscard]] bool IsMinimized() const noexcept;
    [[nodiscard]] bool IsMaximized() const noexcept;
    [[nodiscard]] bool IsFullscreen() const noexcept;

    [[nodiscard]] int Width() const noexcept;       // 逻辑客户端宽度
    [[nodiscard]] int Height() const noexcept;      // 逻辑客户端高度
    [[nodiscard]] int PixelWidth() const noexcept;  // 物理像素宽度
    [[nodiscard]] int PixelHeight() const noexcept; // 物理像素高度
    [[nodiscard]] float Scale() const noexcept;     // DPI 缩放 (96 DPI = 1.0)

    [[nodiscard]] NativeWindowHandle NativeHandle() const noexcept;

private:
    struct Impl;
    explicit Window(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> _impl;
};

} // namespace Caeliverse::Base
