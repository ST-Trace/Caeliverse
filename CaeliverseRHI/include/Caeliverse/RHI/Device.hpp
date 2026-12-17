#pragma once

#include <memory>

#include <Caeliverse/Base/Error.hpp>

namespace Caeliverse::Base {
class Window;
}

namespace Caeliverse::RHI {

// 每帧清屏颜色 (RGBA, 各分量 0.0..1.0)。字段含义与默认值见 CaeliverseRHI/API.md。
struct ClearColor {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

// Device 创建参数。
struct DeviceDesc {
    bool forceFallbackAdapter = false; // true: 仅使用软件回退适配器 (WARP / SwiftShader 等)
    bool highPerformance = true;       // true: 优先高性能适配器 (独显); false: 低功耗
};

// RHI 图形设备 (当前后端: WebGPU / wgpu-native)。
// 负责: 从 Base::Window 的原生句柄创建 WebGPU surface / adapter / device / queue,
// 管理交换链尺寸, 以及“获取当前帧 -> 清屏 -> 提交并呈现”的最小帧循环。
//
// 完整文档 (输入/返回/行为/错误/线程与生命周期) 见 CaeliverseRHI/API.md。
// 线程约束: 所有成员调用必须在同一线程; Device 存活期间不得销毁传入的 Window。
class Device {
public:
    // 以 window 的原生句柄创建 surface 与设备; 初始尺寸取自 window.PixelWidth()/PixelHeight()。
    static Base::Result<Device> Create(const Base::Window& window, const DeviceDesc& desc = {});

    ~Device();
    Device(Device&& other) noexcept;
    Device& operator=(Device&& other) noexcept;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    [[nodiscard]] bool IsValid() const noexcept;
    [[nodiscard]] int Width() const noexcept;  // 交换链宽度 (物理像素)
    [[nodiscard]] int Height() const noexcept; // 交换链高度 (物理像素)

    // 按窗口新的物理像素尺寸重新配置交换链; 尺寸 <=0 或设备无效时返回 false 并保留原配置。
    bool Resize(int pixelWidth, int pixelHeight);

    // 获取下一帧纹理并开始清屏 render pass; 本帧不可用 (超时/遮挡/过期等) 返回 false。
    [[nodiscard]] bool BeginFrame(const ClearColor& clear = {});
    // 结束当前帧: 提交命令并呈现; 没有活动帧时 no-op。
    void EndFrame();
    [[nodiscard]] bool IsFrameActive() const noexcept;

private:
    struct Impl;
    explicit Device(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> _impl;
};

} // namespace Caeliverse::RHI
