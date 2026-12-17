# Caeliverse 问题与未完成事项

> 记录待决问题、已解决的坑和已知限制。最后更新：2026-12-17。

## 1. 待用户决策

| # | 问题 | 选项 / 影响 |
|---|---|---|
| Q1 | **WebGPU 绑定选哪个** | **已确定**：wgpu-native（Rust 版 wgpu 的 C API，`webgpu.h`），固定 `v29.0.1.1`。**不作为 git submodule，也不引入 Dawn / webgpu-headers**：`cmake/FindWGPUNative.cmake` 优先用 `WGPUNative_ROOT`，否则自动下载官方预编译 zip 到 `build/<preset>/_deps/wgpu-native/`（SHA256 校验，不入库）。详见 `CaeliverseRHI/API.md`。 |
| Q2 | **macOS 的 Metal 路线** | 先不写原生 Metal，只走 MoltenVK（Vulkan → Metal）；或同时做原生 Metal（NSView/CAMetalLayer）。当前倾向先靠 MoltenVK，与用户“metal 可以先不写”一致。 |
| Q3 | ~~**Linux 后端范围**~~ | **已确定**：Wayland 必须支持，同时兼容 X11（X Window）；运行时按会话选择后端。详见 `docs/Target.md` §3.3。不再作为待决项。 |
| Q4 | **平台验证顺序** | 6 个窗口后端代码均已接入（Win32 已测；X11/Wayland、macOS、Android、iOS 未编译验证）。后续需要在对应环境验证，并决定是否/何时补 Web (Emscripten) 后端。 |
| Q5 | **iOS 是否需要** | 已按“其他平台”要求接入 UIKit 窗口后端（`NativePlatform::iOS`，未编译验证）；iOS 是否作为长期一级目标与 Metal 路线待确认。 |
| Q6 | **独立仓库时机** | 目前决定不拆；后续若其他项目复用、出现外部贡献者或 CI 需要解耦，再从子目录拆出（`git subtree split`）。需确认是否有时间点或触发条件。 |
| Q7 | **Android 入口 Activity 默认选哪个** | 均非 NDK 强制要求，壳可插拔：自写标准 `Activity` + `SurfaceView` + JNI（零 AndroidX、IME 完全可控）、系统 `NativeActivity`（纯 NDK、IME 弱）、Jetpack `GameActivity`（官方推荐、内置 `GameTextInput`）。**窗口后端当前按 `android_app` + `android_native_app_glue` 接入（`SetAndroidApp`）**，与 NativeActivity / GameActivity 的 glue 兼容；仍需确定默认外壳与 `platform/android/` Gradle 工程。 |

已确定的约定（详见 `docs/Conventions.md`）：

- 命名：类与函数大驼峰（PascalCase），私有数据成员 `_` + 小驼峰；现有代码已全部按此重命名。
- 文档：大模块根目录必须放置 `API.md`（`CaeliverseBase/API.md` 已建立），严格记录每个函数的输入、返回、用途与行为；接口/行为变更必须同步更新。
- Git：`origin` 使用 SSH（`git@github.com:ST-Trace/Caeliverse.git`）；**不每次改动都提交**，仅在用户明确要求时 commit / push。当前窗口功能版本已提交一次并推送。
- README 使用英文，其余文档使用中文。

## 2. 尚未实现的功能（待办）

- **RHI / WebGPU（2026-12-17 初版）**：`CaeliverseRHI` 仅实现设备创建、交换链尺寸管理与清屏帧循环（Win32 已验证）。尚无纹理/缓冲/采样器/管线/绑定组/绘制命令、帧内自定义 render pass、MSAA、PresentMode / alphaMode / HDR 选项；2D 绘制层与 GPUI 风格 retained/dirty-rect 树尚未开始。
  - macOS / iOS：WebGPU surface 需要 `CAMetalLayer`（`WGPUSurfaceSourceMetalLayer`），Base 给的是 `NSView*` / `UIView*`，缺适配层；`Device::Create` 返回 `UnsupportedPlatform`。
  - Android / iOS：`CaeliverseRHI/CMakeLists.txt` 目前警告并跳过构建；移动端 wgpu-native 发行包（静态库）未接入 `FindWGPUNative.cmake` 与 APK / framework 打包。
  - Linux X11 / Wayland 与 Android 的 surface 分支代码已写但未编译验证；FreeBSD 无官方预编译 wgpu-native 包（可用 `WGPUNative_ROOT` 自备，未验证）。
  - 设备丢失 / 未捕获错误回调、`SuccessSuboptimal` 重配、`wgpuSurfaceConfigure` 错误上报、`EndFrame` 成败返回均未实现。
- **平台后端验证**：X11、Wayland、macOS、Android、iOS 后端代码已完成并接入 CMake，但本机缺 Linux/macOS/NDK 工具链，**均未编译/运行验证**；Web（Emscripten）后端未实现。
- **Android APK 导出**：`platform/android/` Gradle 工程、外壳、`AndroidManifest.xml` 尚未创建；窗口层已按 `android_app` + `SetAndroidApp` 接入，本机缺 NDK/JDK，无法编译验证；IME/`InputConnection` 未实现。
- **非 Win32 IME**：X11/Wayland/macOS/Android/iOS 均未接入系统输入法预编辑与候选窗（只上报普通键盘文本）；`SetTextInputEnabled` 仅保留开关状态。
- **IME 增强（Win32）**：
  - 真实中文输入法（微软拼音/搜狗等）下的预编辑与上屏体验未人工验证，仅通过消息级测试验证路径。
  - 候选窗/组合窗跟随光标位置：需要类似 `SetImeCursorRect` 的公共 API 和 `ImmSetCompositionWindow` / `ImmSetCandidateWindow` 调用，未实现。
  - IMM32 换 TSF：接口已按 TSF 风格（组合串 + 提交串 + 光标）设计，但实现仍是 IMM32。
- **窗口能力**：
  - 无边框窗口拖拽移动 / 边缘缩放命中测试。
  - 多窗口与跨窗口事件队列、`postEmptyEvent` 线程唤醒接口。
  - 多显示器信息、显示器切换、窗口最小尺寸约束。
  - 剪贴板、文件拖放、光标形状、系统菜单。
  - 触摸事件已有公共事件类型（`TouchBegan/Moved/Ended/Cancelled`），Wayland/Android/iOS/macOS（触控板近似）已发；X11 暂未接入 XInput2，Web 未实现。
  - 触控板精确滚动、手势（捏合/旋转）。
- **输入**：
  - 按键布局查询/显示名称（目前只有物理键码）。
  - 手柄 / 游戏控制器。
  - 鼠标捕获/锁定模式、原始输入（raw input）。
- **其他**：
  - `Window::SetSize` 在各平台语义不同：Wayland no-op（协议限制）、macOS 经 `setContentSize:` 异步生效、移动端 no-op。
  - Wayland：`Show/Hide` 仅更新状态与事件（实际映射由渲染层附加 buffer 决定）、`Focus` no-op、最小化无法解除、仅整数缩放。
  - X11：全屏/最大化/最小化依赖 EWMH 窗口管理器；无触摸；X11 文本翻译使用 XIM/XIC（`XIMPreeditNothing`），不处理 IME 组合。
  - `SurfaceLost` / `SurfaceRestored` 由 Android 表面销毁/重建发出；iOS 与桌面端不发。RHI 尚未订阅/处理这两个事件（移动端 RHI 接入时需重建 Device）。
  - 非 Win32 平台由 `src/shared/WindowCommon.cpp` 统一实现 `Window` 成员（移动构造/赋值 `= default`）；Win32 仍为独立实现，两套需保持语义同步（尚未把 Win32 迁到 `PlatformBackend`）。
  - 没有 CI 配置，也没有更多平台测试。

## 3. 已解决的坑

| 问题 | 原因 | 处理 |
|---|---|---|
| CMake 预设 `"toolset": "v145,version=latest"` 报非法版本 | CMake 的 `CMAKE_GENERATOR_TOOLSET` 不支持多值工具集写法 | 改为 `v145`，MSBuild 默认使用已安装的最新 14.52 工具集 |
| CMake 没有为 MSVC 提供 `CXX26` 方言 | 当前 CMake 4.5 的 MSVC-CXX 模块未映射 C++26 | 根 `CMakeLists.txt` 对 MSVC 直接加 `/std:c++latest`；其他编译器走 `CMAKE_CXX_STANDARD 26` |
| 中文注释导致编译告警/解析异常 | MSVC 默认按 936 代码页读源文件 | 加 `/utf-8` |
| 中文 IME 上屏字符重复 | 应用处理 `WM_IME_COMPOSITION` 的 `GCS_RESULTSTR` 后，若 `DefWindowProc` 再生成 `WM_IME_CHAR`/`WM_CHAR` 会重复上屏 | 只把预编辑串上报为 `CompositionUpdated`，结果串交给 `DefWindowProc` 统一转成 `WM_CHAR`/`WM_IME_CHAR` |
| 鼠标移动测试首次失败 | `TrackMouseEvent` / 进入状态与初始基准点处理不一致 | 修正 `WM_MOUSEMOVE` 处理逻辑（首次移动先发 `MouseEntered`，后续移动计算逻辑位移） |
| 窗口刚创建就收到无效事件 | 创建期间 `WM_SIZE` 等消息误报 | 隐藏创建并清空初始消息队列后再显示 |
| `Window::IsMinimized` / `IsMaximized` 编译报错 | Windows `<windowsx.h>` 把 `IsMinimized(hwnd)` / `IsMaximized(hwnd)` 定义为函数宏，与本类方法名冲突 | 在 `Window.hpp` 与 `Win32Window.cpp` 中主动 `#undef IsMinimized` / `IsMaximized` 并注释说明原因 |
| wgpu-native v29 异步请求模型（`WGPUFuture` + `CallbackInfo.mode`） | 官方 C 示例未显式设置 `mode`；`AllowSpontaneous` 会在任意线程回调，不适合在 `Create` 返回前用栈上状态等待 | 显式使用 `WGPUCallbackMode_AllowProcessEvents`，在 `PumpUntil` 中循环 `wgpuInstanceProcessEvents`（1 ms 间隔，15 s 超时）等待 adapter / device 回调完成 |
| wgpu-native 发行包同时带巨大的静态库与动态库 | `wgpu_native.lib` 约 54 MB（静态）；动态库 `wgpu_native.dll` 约 9 MB + 导入库 `wgpu_native.dll.lib` | CMake 只链接导入库/共享库；由 `caeliverse_rhi_copy_runtime` 在构建后复制 DLL 到可执行文件目录；头文件需定义 `WGPU_SHARED_LIBRARY` 才能按 `dllimport` 声明 |
| WebGPU 测试/示例运行时找不到 `wgpu_native.dll` | 运行时 DLL 不在系统搜索路径，CMake 不会自动复制 IMPORTED 目标的 DLL | 模块 CMake 提供 `caeliverse_rhi_copy_runtime(<target>)`（Win32 POST_BUILD 复制，Unix 追加 BUILD_RPATH），示例与测试已调用 |

## 4. 验证缺口

- Win32 自动化测试只验证消息路径，未在真实中文输入法、不同 DPI 显示器、多显示器、无边框窗口等场景下人工验证。
- 没有测试 `CaeliverseBase` 在非 MSVC 编译器（GCC/Clang）上的构建。
- X11/Wayland/macOS/Android/iOS 后端尚无任何编译或运行验证；Web 未实现。
- 新增触摸事件只有平台代码发出，尚无自动化测试覆盖。
- `CaeliverseRHI`（WebGPU）仅 Windows x64 MSVC 编译/运行验证（设备创建 + 清屏帧循环）；Linux X11/Wayland、Android surface 分支未编译验证，macOS/iOS 未实现；无 GPU/软件适配器的环境会在测试中失败。
