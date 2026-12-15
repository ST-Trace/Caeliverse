// Caeliverse::Base 窗口示例:
// 演示一套代码创建窗口、非阻塞轮询事件、读取原生 GPU 句柄、处理 IME/文本输入。
// 操作: Esc 退出 | F11 切换全屏 | T 开关文本输入(输入法)

#include <Caeliverse/Base/Base.hpp>

#include <chrono>
#include <cstdio>
#include <thread>
#include <utility>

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

    // 后续渲染层 (RHI) / OpenGL / Vulkan / WebGPU 都从这里拿原生句柄
    const NativeWindowHandle native = window.NativeHandle();
    std::printf("window created: %dx%d logical, %dx%d px, scale=%.2f, platform=%d, window=%p, display=%p\n",
                window.Width(), window.Height(), window.PixelWidth(), window.PixelHeight(),
                static_cast<double>(window.Scale()), static_cast<int>(native.platform),
                native.window, native.display);
    std::printf("Esc = close | F11 = fullscreen | T = toggle text input (IME)\n");

    while (window.IsOpen() && !window.ShouldClose()) {
        Event event;
        while (window.PollEvent(event)) {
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
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    std::printf("window closed\n");
    return 0;
}
