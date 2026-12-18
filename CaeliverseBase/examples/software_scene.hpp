// CPU 软件渲染场景 (演示 / 自动化测试共用的“硬渲染”案例):
// 不依赖任何图形 API, 直接在内存 RGBA8 画布上按时间计算像素, 用 FreeType 在 CPU 上
// 光栅化文字, 再由各平台的最小呈现函数把帧送到窗口 (Win32 GDI / Web canvas)。
//
// 动画约定 (t 为秒):
// - 背景: 60 秒一整套循环, 每段 10 秒线性变化:
//     0-10 黑->红, 10-20 红->黑, 20-30 黑->绿, 30-40 绿->黑,
//     40-50 黑->蓝, 50-60 蓝->黑, 60 回到黑。
// - 文字: 内容固定为 "Caeliverse Window Test", 位于窗口正中央;
//   5 秒一循环: t=0 时字号最小 (文字整体宽度 = 窗口最短边的 1/3) 且为白色,
//   t=2.5 时最大 (2/3) 且为黑色, t=5 回到起点; 尺寸与颜色同步往返变化。

#pragma once

#include <Caeliverse/Base/Base.hpp>

#include <cstdint>
#include <memory>
#include <string>

namespace Caeliverse::Examples {

struct Rgba8 {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

inline constexpr double kSoftwareSceneBackgroundCycleSeconds = 60.0;
inline constexpr double kSoftwareSceneTextCycleSeconds = 5.0;
inline constexpr const char* kSoftwareSceneText = "Caeliverse Window Test";

struct SoftwareSceneStyle {
    Rgba8 background;       // 底色
    Rgba8 textColor;        // 文字颜色 (灰度)
    double textWidthRatio;  // 文字整体渲染宽度 / 窗口最短边, 范围 [1/3, 2/3]
};

// 根据时间 (秒) 计算当前帧的底色、文字颜色与文字宽度占比。纯函数, 便于测试。
[[nodiscard]] SoftwareSceneStyle EvaluateSoftwareScene(double seconds);

// 带缓存的 CPU 软件场景渲染器 (只移动, 非线程安全; 同一实例须在单线程内使用):
// 跨帧复用 FreeType library/face、参考字宽测量结果与当前字号的光栅化字形, 适合在
// 主循环中每帧调用。Render 的输出与 RenderSoftwareScene 的语义完全一致:
// width / height 为物理像素尺寸, 文字按最短边 (min(width, height)) 计算宽度占比并居中,
// fontPath 为 TTF/OTF 字体文件路径 (见 DefaultSoftwareSceneFontPath);
// 失败返回 false 并在 error 非空时写入原因 (例如字体路径不存在、画布参数非法)。
class SoftwareSceneRenderer {
public:
    SoftwareSceneRenderer();
    ~SoftwareSceneRenderer();
    SoftwareSceneRenderer(SoftwareSceneRenderer&& other) noexcept;
    SoftwareSceneRenderer& operator=(SoftwareSceneRenderer&& other) noexcept;
    SoftwareSceneRenderer(const SoftwareSceneRenderer&) = delete;
    SoftwareSceneRenderer& operator=(const SoftwareSceneRenderer&) = delete;

    [[nodiscard]] bool Render(std::uint8_t* rgba, int width, int height, double seconds, const char* fontPath,
                              std::string* error = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

// 单帧便捷入口 (等价于每次新建一个临时 SoftwareSceneRenderer 并调用 Render):
// 在 CPU 上生成完整一帧到 rgba (RGBA8, 行优先, 顶行在前, 大小 width * height * 4 字节)。
// 建议 4 字节对齐 (例如 std::vector<uint8_t>); 未对齐时自动走逐字节回退路径。
// 失败时返回 false, 若 error 非空则写入原因。
[[nodiscard]] bool RenderSoftwareScene(std::uint8_t* rgba, int width, int height, double seconds,
                                       const char* fontPath, std::string* error = nullptr);

// 把 RGBA8 帧呈现到窗口客户区 (负责各平台的“拿到画布直接写”实现):
//   Win32     -> GDI StretchDIBits (软件绘制, 不依赖 GPU)
//   Web       -> canvas 2D context putImageData
//   其他平台  -> 尚未接入, 返回 false
// 不改变窗口尺寸/状态; 成功返回 true。
[[nodiscard]] bool PresentSoftwareScene(Base::Window& window, const std::uint8_t* rgba, int width, int height);

// 仓库自带字体 (CaeliverseBase/assets/LiberationSansBold.ttf, SIL OFL) 的运行时路径;
// 由 CMake 通过 CAELIVERSE_SOFTWARE_SCENE_FONT 注入 (Web 为预加载后的虚拟路径)。
// 未定义该宏时返回 nullptr。
[[nodiscard]] const char* DefaultSoftwareSceneFontPath();

} // namespace Caeliverse::Examples
