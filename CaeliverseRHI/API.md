# CaeliverseRHI API 参考

> 模块：`CaeliverseRHI/`（CMake 目标 `CaeliverseRHI`，别名 `Caeliverse::RHI`；命名空间 `Caeliverse::RHI`）。
> 本文档是该模块公共 API、依赖接入与内部实现契约的权威说明。**修改公共接口或行为时必须同步更新本文件。**
> 当前后端：WebGPU（wgpu-native）。当前能力：设备创建、交换链尺寸管理、清屏帧循环（`BeginFrame` / `EndFrame`）。绘制 API 尚未开始。

## 1. 概述与边界

`CaeliverseRHI` 位于 `CaeliverseBase` 之上，是引擎的 GPU 设备 / 交换链层：

- 从 `Base::NativeWindowHandle` 创建 WebGPU surface，并创建 instance / adapter / device / queue；
- 管理交换链尺寸（物理像素）与 `Resize` 重配；
- 提供最小帧循环：获取当前帧纹理 → 清屏 render pass → 提交 → 呈现。

**明确不做**：不创建窗口或处理窗口事件（由 `CaeliverseBase` 负责）；不提供纹理、缓冲、管线、采样器、绑定组、绘制命令等 API（2D 绘制层 / 渲染器尚未开始，后续在同一模块内扩展）；不做输入映射或 UI。

### 1.1 依赖与 wgpu-native 接入（不作为 git submodule）

WebGPU 实现选用 **wgpu-native**（Rust 版 wgpu 的 C API 发行包，头文件 `<webgpu/webgpu.h>` + `<webgpu/wgpu.h>`，与 `webgpu-headers` / wgpu 生态对齐）。它**不是** `thirdparty/` 下的 git submodule，也没有引入 Dawn / webgpu-headers 子模块；仓库只保存查找/下载脚本与固定版本校验和：

- 固定版本：`v29.0.1.1`（`cmake/FindWGPUNative.cmake` 中的 `CAELIVERSE_WGPU_NATIVE_VERSION` 与各平台 SHA256）。
- 解析顺序（`cmake/FindWGPUNative.cmake`）：
  1. `WGPUNative_ROOT`（CMake 变量或同名环境变量）：使用本机已解压的发行包目录（含 `include/webgpu/webgpu.h` 与 `lib/`）；
  2. 否则，若 `CAELIVERSE_WGPU_NATIVE_AUTO_DOWNLOAD=ON`（默认），从 GitHub Release 下载对应平台的预编译 zip（带 SHA256 校验）并解压到 `build/<preset>/_deps/wgpu-native/v<version>/<asset>/`；该目录位于构建目录内，不进入版本控制；
  3. 下载失败或关闭自动下载时，配置阶段报错并提示手动下载 + 设置 `WGPUNative_ROOT`（或关闭 `CAELIVERSE_BUILD_RHI`）。
- 只使用动态库：Windows 导入库 `wgpu_native.dll.lib` + 运行库 `wgpu_native.dll`；Linux `libwgpu_native.so`；macOS `libwgpu_native.dylib`。发行包内同时带有体积很大的静态库（`wgpu_native.lib` / `libwgpu_native.a`），本项目不链接。
- 平台资产（`v29.0.1.1`）：Windows x64 MSVC / GNU、Windows ARM64 MSVC、Linux x64 / ARM64、macOS x64 / ARM64。Android / iOS 发行包布局不同，尚未接入。
- 公共头文件不出现任何 WebGPU / wgpu-native 类型；只有 `src/webgpu/` 下的 `.cpp` 包含 `<webgpu/webgpu.h>`，且链接声明为 `PRIVATE`。
- 运行库复制：Windows 下消费方需把 `wgpu_native.dll` 放到可执行文件旁（或 PATH）。`CaeliverseRHI/CMakeLists.txt` 提供函数 `caeliverse_rhi_copy_runtime(<target>)`（Win32：POST_BUILD 复制 DLL 到 `$<TARGET_FILE_DIR>`；Unix：追加 `BUILD_RPATH` 到 wgpu-native 运行库目录）。模块自带的示例与测试已调用；新的可执行目标也应调用它。
- 升级版本：把 `CAELIVERSE_WGPU_NATIVE_VERSION` 与对应资产 SHA256 更新到 `FindWGPUNative.cmake`，删除旧的 `build/<preset>/_deps/wgpu-native/` 缓存后重新配置；如果 `WGPUNative_ROOT` 指向旧目录需要同步替换。

### 1.2 支持矩阵

| 平台 | WebGPU surface 来源 | 状态 | 说明 |
|---|---|---|---|
| Windows | `WGPUSurfaceSourceWindowsHWND`（`display` = HINSTANCE，`window` = HWND） | **已构建测试（Debug/Release，CTest）** | 仅 x64 MSVC 已验证；ARM64 / MinGW 资产已配置但未验证 |
| Linux X11 / Wayland、FreeBSD 等 | `WGPUSurfaceSourceXlibWindow`（`display` = Display*，`window` = XID）；`WGPUSurfaceSourceWaylandSurface`（`display` = wl_display*，`window` = wl_surface*） | 代码已写，未编译验证 | 与 Base 的运行时 X11/Wayland 选择对应；需 wgpu-native 构建时启用对应后端 |
| Android | `WGPUSurfaceSourceAndroidNativeWindow`（`window` = ANativeWindow*） | 代码已写；CMake 暂不构建模块 | `CaeliverseRHI/CMakeLists.txt` 在 `ANDROID` 下警告并跳过；待移动端打包接入 |
| macOS / iOS | 需要 `WGPUSurfaceSourceMetalLayer` | **未实现** | `Device::Create` 返回 `UnsupportedPlatform`；Base 给出 `NSView*` / `UIView*`，尚缺 CAMetalLayer 适配层（需链接 QuartzCore） |
| Web (Emscripten) | 浏览器 canvas | 未实现 | 需 Emscripten 专用构建路径 |

## 2. 全局约定

### 2.1 单位与颜色

- `Width()` / `Height()`、`Resize(pixelWidth, pixelHeight)` 与 `Window::PixelWidth()/PixelHeight()` 一致，均为**物理像素**。
- `ClearColor` 各分量为 RGBA 0.0..1.0（写入 WebGPU `clearValue` 时转换为 `double`）；不做 sRGB / 线性空间转换（直接作为目标格式的 clear 值）。

### 2.2 线程、阻塞与生命周期

- `Device` 的所有成员与 `Create` 必须在**同一线程**调用（不要求是窗口创建线程，但若与窗口事件同线程，应像普通帧循环一样交替调用 `Window::PollEvent` 与 `Device::BeginFrame/EndFrame`）。
- `Window` 必须**先于** `Device` 创建，并且**后于** `Device` 销毁。`Device` 只复制 `NativeWindowHandle`，不持有 `Window` 引用；窗口被关闭或销毁后继续使用 `Device` 属于未定义行为。推荐声明顺序：先 `Window` 后 `Device`（离开作用域时逆序销毁）。
- `Create` 是**阻塞式**初始化：请求 adapter / device 使用 wgpu-native 异步回调（`WGPUCallbackMode_AllowProcessEvents`），内部循环调用 `wgpuInstanceProcessEvents` 并以 1 ms 间隔等待，单次请求超时 15 秒；超时返回 `GraphicsInitializationFailed`。内部不抽取窗口消息，也不调用 `Window::PollEvent`。
- `BeginFrame` 调用 `wgpuSurfaceGetCurrentTexture`（可能因交换链无空闲图像而等待/超时，失败时返回 `false`）；`EndFrame` 提交并呈现。两者都不处理窗口事件，也不保证非阻塞。
- 所有失败路径安全降级：API 边界不抛异常；可失败的创建用 `Base::Result<T>`（`std::expected<T, Error>`）；普通操作失败为 `false` 或 no-op。

### 2.3 移动语义与空状态

- `Device` 只能移动，不可拷贝。被移动后的源对象处于空状态（`_impl == nullptr`）：`IsValid()` 返回 `false`，`Width()/Height()` 返回 `0`，`Resize` 返回 `false`，`BeginFrame` 返回 `false`，`EndFrame` 为 no-op，`IsFrameActive()` 返回 `false`。
- 移动赋值先销毁目标原持有的设备（见 2.4 析构行为），再接管源对象。

### 2.4 析构行为

- `~Device()` 按序释放：未结束帧资源（若有）→ queue → device → adapter → surface → instance。
- 若析构时存在活动帧（调用了 `BeginFrame` 但未 `EndFrame`），该帧被**丢弃**：结束并释放 render pass / command encoder / texture view / surface texture，不提交、不呈现。
- 未配置成功的设备（窗口创建时为 0 像素且未调用 `Resize`）也可以正常析构。

## 3. 公共类型与函数

公共头文件：`include/Caeliverse/RHI/RHI.hpp`（汇总入口，包含 `Device.hpp`）。所有声明位于命名空间 `Caeliverse::RHI`。

### 3.1 ClearColor（`Device.hpp`）

```cpp
struct ClearColor { float r = 0.0f; float g = 0.0f; float b = 0.0f; float a = 1.0f; };
```

| 字段 | 默认值 | 含义 |
|---|---|---|
| `r/g/b/a` | 0 / 0 / 0 / 1 | 每帧清屏颜色（RGBA，0.0..1.0，未做裁剪，超出范围由 WebGPU 处理） |

### 3.2 DeviceDesc（`Device.hpp`）

| 字段 | 默认值 | 含义 |
|---|---|---|
| `forceFallbackAdapter` | `false` | `true` 时只请求回退适配器（WARP / SwiftShader 等软件实现）；没有软件适配器时 `Create` 失败 |
| `highPerformance` | `true` | `true` 请求 `WGPUPowerPreference_HighPerformance`（优先独显）；`false` 请求 `LowPower`。提示性的，具体由 wgpu-native / 驱动决定 |

### 3.3 Device（`Device.hpp`）

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `static Base::Result<Device> Create(const Base::Window& window, const DeviceDesc& desc = {})` | `window`：已打开的 `Base::Window`；`desc`：见 3.2 | 成功：有效 `Device`；失败：`Base::Error` | 创建 WebGPU 实例、surface、adapter、device、默认 queue，并读取 surface 能力后按 `window.PixelWidth()/PixelHeight()` 配置交换链。详见 3.4。初始尺寸为 0（例如创建时窗口被最小化）时仍返回成功，但交换链未配置，直到 `Resize` 生效 |
| `~Device()` | — | — | 释放全部 WebGPU 资源；活动帧被丢弃（见 2.4） |
| `Device(Device&&) noexcept` / `operator=(Device&&) noexcept` | 另一 `Device&&` | — | 移动构造 / 移动赋值；源对象变为空状态 |
| `Device(const Device&)` / `operator=(const Device&)` | — | 删除 | 不可拷贝 |
| `bool IsValid() const noexcept` | — | 是否持有有效设备；空状态为 `false` | 查询。设备丢失（device lost）目前不会主动置 `false`（尚无设备丢失回调处理） |
| `int Width() const noexcept` / `int Height() const noexcept` | — | 交换链当前配置宽度 / 高度（物理像素）；空状态为 0 | 查询当前（或最近一次成功配置的）交换链尺寸；未配置过为 0 |
| `bool Resize(int pixelWidth, int pixelHeight)` | 新的物理像素尺寸 | 是否接受 | 重新配置交换链。`pixelWidth <= 0` 或 `pixelHeight <= 0`、设备无效时返回 `false` 且保留原配置（窗口最小化产生 0 尺寸时可安全调用）。与当前尺寸相同且已配置时返回 `true` 不重配。**帧外**立即配置并更新 `Width()/Height()`；**帧内**（`IsFrameActive()`）只记录，`EndFrame` 呈现后应用，期间 `Width()/Height()` 仍为旧值，`Resize` 返回 `true` |
| `bool BeginFrame(const ClearColor& clear = {})` | `clear`：本帧清屏色 | 是否成功开始一帧 | 应用挂起的 `Resize` → `wgpuSurfaceGetCurrentTexture` → 创建 texture view、command encoder、以 `LoadOp=Clear` / `StoreOp=Store` / `clear` 为清屏值的 render pass。成功返回 `true` 并进入活动帧（此后调用 `EndFrame` 提交）。已有活动帧时返回 `false`。本帧不可用时返回 `false` 且不进入活动帧，见 3.5 |
| `void EndFrame()` | — | 无 | 结束当前帧：结束 render pass → `wgpuCommandEncoderFinish` → `wgpuQueueSubmit` → `wgpuSurfacePresent` → 释放帧资源 → 应用帧内挂起的 `Resize`。没有活动帧时为 no-op。提交/呈现的失败被忽略（该帧丢弃），当前无错误返回通道 |
| `bool IsFrameActive() const noexcept` | — | 是否处于 `BeginFrame` 成功之后、`EndFrame` 之前；空状态为 `false` | 查询 |

**注意**：当前 API 只提供整帧单色清屏。需要在帧内绘制（2D 层）时，后续版本会在 `BeginFrame` 与 `EndFrame` 之间加入绘制/编码接口；`ClearColor` 始终作为该帧 render pass 的 `LoadOp=Clear` 值。

### 3.4 Create 流程与错误

流程（按顺序，任一步失败即返回错误并释放已创建的资源）：

1. 校验 `window.IsOpen()` 且 `window.NativeHandle().platform != Unknown`，否则 `InvalidArgument`。
2. `wgpuCreateInstance`（默认描述符；不请求额外实例特性）。
3. 按 `NativeWindowHandle` 创建 surface（平台分支只在本步骤内）。句柄字段缺失/平台不匹配为 `InvalidArgument`；macOS / iOS 为 `UnsupportedPlatform`；其他未支持平台为 `UnsupportedPlatform`；`wgpuInstanceCreateSurface` 失败为 `GraphicsInitializationFailed`。
4. 请求 adapter：`compatibleSurface = surface`、`powerPreference` 取自 `desc.highPerformance`、`forceFallbackAdapter` 取自 `desc.forceFallbackAdapter`。等待回调（最长 15 秒）。无可用 adapter / 回调取消 / 超时 → `GraphicsInitializationFailed`，`systemCode` 为 `WGPURequestAdapterStatus` 值（超时为 0）。
5. 请求 device 与默认 queue（`wgpuAdapterRequestDevice` → `wgpuDeviceGetQueue`）。失败 / 超时 → `GraphicsInitializationFailed`，`systemCode` 为 `WGPURequestDeviceStatus` 值（超时/取 queue 失败为 0）。
6. `wgpuSurfaceGetCapabilities`：格式取 `formats[0]`，合成模式取 `alphaModes[0]`（若 `alphaModeCount == 0` 用 `Auto`），呈现模式固定 `Fifo`（规范保证所有实现支持）。失败或 `formatCount == 0` → `GraphicsInitializationFailed`，`systemCode` 为 `WGPUStatus` 值。
7. 若 `window.PixelWidth() > 0 && window.PixelHeight() > 0`：`wgpuSurfaceConfigure` 配置交换链并设置 `Width()/Height()`；否则保持未配置。

错误码（`Caeliverse::Base::ErrorCode`）：

| ErrorCode | 本模块中的产生条件 | `systemCode` |
|---|---|---|
| `InvalidArgument` | 窗口未打开 / 句柄为空 / 平台与编译平台不匹配 | 0 |
| `UnsupportedPlatform` | macOS / iOS（缺 CAMetalLayer 适配层）；其他未配置 surface 来源的平台 | 0 |
| `GraphicsInitializationFailed` | 实例创建失败、surface 创建失败、无可用 adapter、adapter/device 请求超时、device 创建失败、queue 获取失败、surface 无可用格式 | wgpu 状态枚举值（无对应时 0） |

`Error::message` 为英文可读说明（含 wgpu 返回的校验/错误消息）；不要用于逻辑判断。

### 3.5 BeginFrame 的 surface 状态处理

`wgpuSurfaceGetCurrentTexture` 的 `status`（`WGPUSurfaceGetCurrentTextureStatus`）与行为：

| 状态 | 行为 |
|---|---|
| `SuccessOptimal` / `SuccessSuboptimal` | 正常开始帧，返回 `true`；`Suboptimal` 当前不做额外处理 |
| `Timeout` | 释放可能返回的纹理，跳过本帧，返回 `false`（不重配） |
| `Outdated` / `Lost` | 释放纹理，按当前 `Width()/Height()` 调用 `wgpuSurfaceConfigure` 重配，跳过本帧，返回 `false`（下一帧再试）。若当前未配置（尺寸为 0）不会重配 |
| `Error` / wgpu-native 扩展 `Occluded`（`0x00030001`）/ 其他值 | 释放可能返回的纹理，跳过本帧，返回 `false`（不重配） |

其他使 `BeginFrame` 返回 `false` 的情况：已有活动帧；设备无效/为空状态；交换链未配置（初始尺寸为 0 且未成功 `Resize`）；纹理/视图/编码器/render pass 创建失败（相关中间资源已释放）。

> `wgpuSurfaceConfigure` 本身返回 `void`，配置期的校验错误目前只能通过 wgpu-native 日志观察到，不会从 `Resize` 返回。

## 4. 内部实现说明（维护 / 扩展用）

### 4.1 文件地图

| 文件 | 职责 |
|---|---|
| `include/Caeliverse/RHI/RHI.hpp` | 汇总入口，包含 `Device.hpp` |
| `include/Caeliverse/RHI/Device.hpp` | 公共 API：`ClearColor`、`DeviceDesc`、`Device` 声明（pimpl） |
| `src/webgpu/WebGPUDevice.cpp` | `Device::Impl` 与全部成员实现：surface 适配、adapter/device 请求等待、能力查询、交换链配置、帧生命周期 |
| `CMakeLists.txt` | 构建 `CaeliverseRHI` 静态库；`find_package(WGPUNative REQUIRED)`；`caeliverse_rhi_copy_runtime`；示例与测试目标 |
| `examples/webgpu_demo.cpp` | `CaeliverseWebGPUDemo`：窗口 + 设备 + 随时间变化的清屏色（Esc 退出、F11 全屏、处理 `Resized` / `ScaleChanged`） |
| `tests/webgpu_tests.cpp` | `CaeliverseRHITests`（doctest，链接 `Caeliverse::DoctestMain`，CTest `CaeliverseRHI.WebGPU`）：无效窗口错误、创建、帧循环、非法/帧外/帧内 `Resize`、移动语义、未结束帧析构 |
| `../../cmake/FindWGPUNative.cmake` | 解析/下载 wgpu-native 并创建 `WGPUNative::wgpu_native` SHARED IMPORTED 目标（固定版本 + SHA256） |

### 4.2 关键实现不变量

- **平台分支位置**：只有 `WebGPUDevice.cpp` 的 `CreateSurface` 使用平台 `#if`（`_WIN32` / `__ANDROID__` / `__APPLE__` / Unix）；符合“平台 `#ifdef` 只出现在 RHI surface 适配层”的约定。
- **异步请求等待**：`OnAdapterRequested` / `OnDeviceRequested` 把结果写入栈上的 `AdapterRequestState` / `DeviceRequestState`；`PumpUntil` 循环调用 `wgpuInstanceProcessEvents` + 1 ms sleep 直到 `done` 或超时。回调模式固定 `WGPUCallbackMode_AllowProcessEvents`，回调只会在 `wgpuInstanceProcessEvents` 内触发；超时后不再泵事件，`Impl` 析构释放 instance，不会在栈帧销毁后回调。
- **所有权**：`surface`、`adapter`、`device`、`queue`、`commandEncoder`、`renderPassEncoder`、`textureView`、`commandBuffer` 以及 `wgpuSurfaceGetCurrentTexture` 返回的 `texture` 均按 wgpu-native 的返回所有权语义在 `Impl` / `EndFrame` 中成对 `Release`。
- **状态字段**（`Device::Impl`，按规范使用 `_` + 小驼峰）：`_instance/_surface/_adapter/_device/_queue`、`_format/_alphaMode/_presentMode`、`_width/_height/_pendingWidth/_pendingHeight/_configured`、`_frameActive/_encoder/_pass/_view/_texture`。
- **帧内 Resize 延迟**：`Resize` 在 `frameActive` 时写入 `pendingWidth/pendingHeight`，`EndFrame` 呈递后统一调用 `ConfigureSurface`；`BeginFrame` 开头也会兜底应用挂起值。
- **析构清理**：`Impl::~Impl` 先结束并释放未完成帧资源，再按 queue → device → adapter → surface → instance 顺序释放（与 wgpu-native 示例一致）。

### 4.3 扩展方式

- **增加绘制能力（2D 层前置）**：在 `BeginFrame` 打开的 render pass/encoder 基础上添加 `Draw*` / 资源创建接口；公共头仍只暴露自有类型与不透明句柄，不包含 `<webgpu/webgpu.h>`。所有新公共函数需同步本文档。
- **macOS / iOS**：新增 `src/webgpu/WebGPUSurfaceApple.mm`（Objective-C++，链接 CoreAnimation/QuartzCore），把 `NSView*` / `UIView*` 包装出 `CAMetalLayer` 后按 `WGPUSurfaceSourceMetalLayer` 创建 surface，并替换 `__APPLE__` 分支的 `UnsupportedPlatform`；CMake 需要启用 OBJCXX。
- **Android / iOS 构建**：`CaeliverseRHI/CMakeLists.txt` 目前对 `ANDROID` 与 iOS 跳过；接入时需扩展 `FindWGPUNative.cmake` 的移动端资产映射（静态库 + 打包到 APK/framework），并处理 `SurfaceLost` / `SurfaceRestored` 时重建 `Device`。
- **其他后端（Vulkan / OpenGL 等）**：`Device` 公共 API 已与 WebGPU 类型解耦，可在 `src/<backend>/` 下新增实现并按构建选项选择；当前 `Device::Impl` 直接定义在 `WebGPUDevice.cpp`，引入多后端时需将 `Impl` 抽象为后端接口或按后端分文件编译。

## 5. 构建与测试

```bash
# 首次配置: 若 build/<preset>/_deps/wgpu-native 下没有缓存, 会自动下载 wgpu-native v29.0.1.1
# 离线/受限网络环境先手动解压发行包并设置 -DWGPUNative_ROOT=<目录>
cmake --preset msvc-x64
cmake --build --preset msvc-x64-debug
ctest --preset msvc-x64-debug            # 等价 ctest --test-dir build/msvc-x64 -C Debug --output-on-failure
cmake --build --preset msvc-x64-release
ctest --preset msvc-x64-release
```

- 根开关：`CAELIVERSE_BUILD_RHI`（默认 `ON`，Emscripten 下默认 `OFF`）。关闭后不配置/构建 `CaeliverseRHI`（也不触发 wgpu-native 下载）。测试目标仅在 `Caeliverse::DoctestMain` 可用时创建（需 `thirdparty/doctest` 子模块）。
- `CaeliverseRHITests`（doctest，CTest `CaeliverseRHI.WebGPU`）需要可用的 WebGPU 适配器（硬件或软件回退）；无适配器时测试报错失败。测试覆盖：无效窗口（移动后/已关闭）的 `Create` 错误、设备创建、基本帧、连续 5 帧、非法尺寸 `Resize`、帧外 `Resize`、帧内延迟 `Resize`、移动构造/移动赋值、空状态安全操作、未结束帧的析构。
- `CaeliverseWebGPUDemo`：手动冒烟（窗口显示循环变化的清屏色；Esc 关闭、F11 全屏、`Resized`/`ScaleChanged` 触发 `Resize`）。
- 本机（Windows x64 MSVC，Debug + Release）已验证构建与两项 CTest（`CaeliverseBase.Window`、`CaeliverseRHI.WebGPU`）通过，并短暂运行 `CaeliverseWebGPUDemo.exe` 确认设备创建成功。其他平台后端尚未编译验证。

## 6. 已知限制与待办

- 只有清屏；没有纹理/缓冲/管线/绘制命令，也没有帧内自定义 render pass。
- macOS / iOS 的 WebGPU surface 尚未接入；Android / iOS 目前不构建本模块；FreeBSD 等非 Linux Unix 无 wgpu-native 预编译包（可用 `WGPUNative_ROOT` 自备，但表面来源与库支持未验证）。
- 设备丢失（`device lost`）与未捕获错误未注册回调，`IsValid()` 不会因设备丢失变为 `false`；`wgpuSurfaceConfigure` 的错误不可见；`EndFrame` 不返回成败。
- 未处理 `WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal` 的重配建议；未暴露 `PresentMode` / `alphaMode` / HDR / sRGB 选择；未处理窗口跨 DPI 缩放时与 `ScaleChanged` 的自动同步（由调用方调 `Resize`）。
- `BeginFrame` / `EndFrame` 为单线程设计，未做多线程录制或离线渲染支持。
