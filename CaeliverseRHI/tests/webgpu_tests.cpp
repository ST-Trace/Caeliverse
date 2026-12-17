// Caeliverse::RHI WebGPU 设备层自动化测试 (隐藏窗口 + 真实 wgpu-native surface/设备)
// 需要可用适配器 (硬件或软件回退); 若适配器初始化失败会直接报告错误。

#include <Caeliverse/Base/Base.hpp>
#include <Caeliverse/RHI/RHI.hpp>

#include <cstdio>
#include <optional>
#include <utility>

using namespace Caeliverse::Base;
using namespace Caeliverse::RHI;

namespace {

int gFailures = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            ++gFailures;                                                            \
        }                                                                           \
    } while (false)

std::optional<Window> MakeHiddenWindow(int width = 320, int height = 240) {
    WindowDesc desc;
    desc.title = "Caeliverse RHI Test";
    desc.width = width;
    desc.height = height;
    desc.visible = false;
    auto created = Window::Create(desc);
    if (!created) {
        std::printf("  FAIL Window::Create: %s (system=%u)\n",
                    created.error().message.c_str(), created.error().systemCode);
        ++gFailures;
        return std::nullopt;
    }
    return std::move(*created);
}

void TestCreateErrors() {
    std::printf("[1] 无效窗口时的 Create 错误\n");
    auto windowOpt = MakeHiddenWindow();
    if (!windowOpt) return;
    Window window = std::move(*windowOpt);
    Window moved = std::move(window);

    // 移动后的源窗口为空状态 -> NativeHandle 为零, Create 返回 InvalidArgument
    auto fromMoved = Device::Create(window);
    CHECK(!fromMoved.has_value());
    if (!fromMoved) CHECK(fromMoved.error().code == ErrorCode::InvalidArgument);

    // 已关闭的窗口同样失败
    moved.Close();
    auto fromClosed = Device::Create(moved);
    CHECK(!fromClosed.has_value());
    if (!fromClosed) CHECK(fromClosed.error().code == ErrorCode::InvalidArgument);
}

void TestDeviceLifecycle() {
    std::printf("[2] 设备创建 / 帧循环 / 缩放 / 移动语义\n");
    auto windowOpt = MakeHiddenWindow(320, 240);
    if (!windowOpt) return;
    Window window = std::move(*windowOpt);

    auto created = Device::Create(window);
    if (!created) {
        std::printf("  FAIL Device::Create: code=%d system=%u: %s\n",
                    static_cast<int>(created.error().code), created.error().systemCode,
                    created.error().message.c_str());
        ++gFailures;
        return;
    }
    Device device = std::move(*created);

    CHECK(device.IsValid());
    CHECK(device.Width() == window.PixelWidth());
    CHECK(device.Height() == window.PixelHeight());
    CHECK(!device.IsFrameActive());

    // 基本帧: Begin -> End, 重复调用安全
    CHECK(device.BeginFrame(ClearColor{0.1f, 0.2f, 0.3f, 1.0f}));
    CHECK(device.IsFrameActive());
    CHECK(!device.BeginFrame()); // 已有活动帧
    device.EndFrame();
    CHECK(!device.IsFrameActive());
    device.EndFrame(); // 无活动帧 no-op

    // 连续多帧
    for (int i = 0; i < 5; ++i) {
        if (device.BeginFrame(ClearColor{0.0f, 0.5f, 1.0f, 1.0f})) {
            CHECK(device.IsFrameActive());
            device.EndFrame();
        } else {
            std::printf("  note: frame %d skipped by surface\n", i);
        }
    }

    // 非法尺寸: 返回 false, 保留原配置
    const int oldWidth = device.Width();
    const int oldHeight = device.Height();
    CHECK(!device.Resize(0, 0));
    CHECK(!device.Resize(-4, 100));
    CHECK(device.Width() == oldWidth);
    CHECK(device.Height() == oldHeight);

    // 帧外缩放: 立即生效
    CHECK(device.Resize(200, 150));
    CHECK(device.Width() == 200);
    CHECK(device.Height() == 150);

    // 帧内缩放: 延迟到 EndFrame 之后
    CHECK(device.BeginFrame(ClearColor{0.2f, 0.2f, 0.2f, 1.0f}));
    CHECK(device.Resize(160, 120));
    CHECK(device.Width() == 200); // 帧内仍保持旧尺寸
    device.EndFrame();
    CHECK(device.Width() == 160);
    CHECK(device.Height() == 120);

    // 移动构造: 源对象进入空状态, 所有操作安全 no-op
    Device movedDevice = std::move(device);
    CHECK(!device.IsValid());
    CHECK(device.Width() == 0);
    CHECK(device.Height() == 0);
    CHECK(!device.IsFrameActive());
    CHECK(!device.Resize(64, 64));
    CHECK(!device.BeginFrame());
    device.EndFrame();
    CHECK(movedDevice.IsValid());

    // 移动赋值
    Device assigned = std::move(movedDevice);
    CHECK(!movedDevice.IsValid());
    CHECK(assigned.IsValid());
    CHECK(assigned.Width() == 160);
    CHECK(assigned.Height() == 120);

    // 帧结束后留下未提交的帧, 析构时应安全丢弃
    CHECK(assigned.BeginFrame(ClearColor{0.4f, 0.4f, 0.4f, 1.0f}));
}

} // namespace

int main() {
    TestCreateErrors();
    TestDeviceLifecycle();

    if (gFailures == 0) {
        std::printf("All CaeliverseRHI tests passed.\n");
        return 0;
    }
    std::printf("CaeliverseRHI tests: %d failure(s).\n", gFailures);
    return 1;
}
