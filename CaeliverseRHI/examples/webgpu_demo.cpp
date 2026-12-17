// Caeliverse::RHI WebGPU 示例:
// 创建窗口 + WebGPU 设备, 每帧清屏为随时间循环变化的颜色, 用于验证 surface / 交换链 / 呈现链路。
// 操作: Esc 退出 | F11 切换全屏

#include <Caeliverse/Base/Base.hpp>
#include <Caeliverse/RHI/RHI.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <utility>

int main() {
    using namespace Caeliverse::Base;
    using namespace Caeliverse::RHI;

    WindowDesc desc;
    desc.title = "Caeliverse - WebGPU Demo (Esc to close)";
    desc.width = 1280;
    desc.height = 720;
    desc.resizable = true;

    auto created = Window::Create(desc);
    if (!created) {
        const Error& err = created.error();
        std::fprintf(stderr, "Window::Create failed (code=%d, system=%u): %s\n",
                     static_cast<int>(err.code), err.systemCode, err.message.c_str());
        return 1;
    }
    Window window = std::move(*created);

    auto deviceResult = Device::Create(window);
    if (!deviceResult) {
        const Error& err = deviceResult.error();
        std::fprintf(stderr, "Device::Create failed (code=%d, system=%u): %s\n",
                     static_cast<int>(err.code), err.systemCode, err.message.c_str());
        window.Close();
        return 1;
    }
    Device device = std::move(*deviceResult);

    std::printf("WebGPU device ready: %dx%d px\n", device.Width(), device.Height());
    std::printf("Esc = close | F11 = fullscreen\n");

    const auto start = std::chrono::steady_clock::now();
    while (window.IsOpen() && !window.ShouldClose()) {
        Event event;
        while (window.PollEvent(event)) {
            switch (event.type) {
            case EventType::CloseRequested:
                window.Close();
                break;
            case EventType::Resized:
            case EventType::ScaleChanged:
                device.Resize(event.pixelWidth, event.pixelHeight);
                break;
            case EventType::KeyDown:
                if (event.key == Key::Escape) {
                    window.Close();
                } else if (event.key == Key::F11) {
                    window.SetFullscreen(!window.IsFullscreen());
                }
                break;
            default:
                break;
            }
        }
        if (!window.IsOpen() || window.ShouldClose()) break;

        if (window.IsMinimized()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }

        const float t = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        ClearColor clear;
        clear.r = 0.5f + 0.5f * std::sin(t * 1.0f);
        clear.g = 0.5f + 0.5f * std::sin(t * 1.3f + 2.0f);
        clear.b = 0.5f + 0.5f * std::sin(t * 1.7f + 4.0f);
        clear.a = 1.0f;

        if (device.BeginFrame(clear)) {
            device.EndFrame();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    // device 先于 window 声明, 离开作用域时按逆序先销毁 device 再销毁 window
    return 0;
}
