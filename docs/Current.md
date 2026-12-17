# Caeliverse 当前进度

> 最后更新：2026-12-17。对应代码状态以 `git status` / `git log` 为准。

## 1. 已完成

### 1.1 项目骨架与仓库

- 根 `CMakeLists.txt`：项目 `Caeliverse` 0.1.0，C++26；MSVC 加 `/std:c++latest`、`/utf-8`，其他编译器设 `CMAKE_CXX_STANDARD 26`；统一输出目录；选项 `CAELIVERSE_BUILD_EXAMPLES`、`CAELIVERSE_BUILD_TESTS`、`CAELIVERSE_BUILD_RHI`（默认 ON）；`list(PREPEND CMAKE_MODULE_PATH cmake)` 后依次 `add_subdirectory(thirdparty)`、`add_subdirectory(CaeliverseBase)`、`add_subdirectory(CaeliverseRHI)`（开启 RHI 时）。
- `CMakePresets.json`：`msvc-x64`（Visual Studio 18 2026 生成器，`v145` 工具集）+ `msvc-x64-debug` / `msvc-x64-release` 构建预设。
- `cmake/FindZLIB.cmake`：优先复用 `thirdparty/zlib-ng` 提供的 `ZLIB::ZLIB`，避免查找系统 zlib。
- `.gitignore`：补充了 `build/`、`.workbuddy/`。
- `LICENSE` 未改动；`README.md` 重写为英文项目介绍。
- `origin` 远程使用 SSH：`git@github.com:ST-Trace/Caeliverse.git`；当前版本已提交一次并推送（后续默认不自动提交，仅用户明确要求时提交）。

### 1.2 CaeliverseBase 公共 API

位置 `CaeliverseBase/include/Caeliverse/Base/`，全部为纯 C++ 头文件，无平台类型；完整权威文档见 `CaeliverseBase/API.md`：

| 文件 | 内容 |
|---|---|
| `Base.hpp` | 汇总入口，包含 `Error.hpp`、`NativeHandle.hpp`、`Event.hpp`、`Window.hpp` |
| `Error.hpp` | `ErrorCode`、`Error{code, systemCode, message}` 与 `Result<T> = std::expected<T, Error>` |
| `KeyCode.hpp` | `Key`（物理键码，US 布局命名）、`Modifiers`（`\|`、`\|=`、`HasModifier`）、`MouseButton` |
| `NativeHandle.hpp` | `NativePlatform` 与 `NativeWindowHandle{platform, window, display, windowId}`，注释写明各平台各图形 API 的取用方式 |
| `Event.hpp` | `EventType`（窗口生命周期/焦点/表面失效恢复/键盘/文本/IME/鼠标）与统一事件结构 `Event` |
| `Window.hpp` | `WindowDesc`、只能移动的 `Window`：`Create`、非阻塞 `PollEvent/PollEvents`、窗口操作、文本输入开关、状态查询、`NativeHandle()` |

关键接口语义：

- `Window::Create(const WindowDesc&) -> Result<Window>`；尺寸为逻辑客户端 DIP，移动端忽略尺寸/装饰并恒全屏。
- `PollEvent(Event&)` / `PollEvents()` 永不阻塞；没有事件立即返回。
- `Close()` 立即销毁原生窗口，幂等；之后仍可 `PollEvent` 取出队列中剩余事件。
- `ShouldClose()` 在收到 `CloseRequested` 或显式关闭后为真；窗口不会因为点击关闭按钮自动销毁。
- `SetTextInputEnabled(bool)` 默认开启；关闭后中文输入法不再拦截按键，但普通字符仍通过 `TextInput` 上报。
- 窗口状态查询：`IsOpen/IsVisible/IsFocused/IsMinimized/IsMaximized/IsFullscreen`、`Width/Height/PixelWidth/PixelHeight/Scale` 等。
- `SurfaceLost` / `SurfaceRestored` 已作为跨平台事件预留（Win32 不会发出）。

### 1.3 Win32 后端

`CaeliverseBase/src/platform/win32/Win32Window.cpp`（约 1000 行）：

- Per-Monitor V2 DPI 感知与 `ScaleChanged`；创建期间抑制事件并在完成后清空队列，避免启动阶段误报事件。
- 非阻塞 `PeekMessage` 消息泵。
- 窗口事件：创建/销毁/显示隐藏/焦点/最小化/最大化/还原/移动/尺寸/关闭请求（`CloseRequested` 不自动销毁）。
- 键盘：scancode（set 1）+ 扩展位映射为物理 `Key`，记录 `Modifiers` 与自动重复 `repeat`。
- 文本：`WM_CHAR` / `WM_IME_CHAR` 上屏，过滤控制字符，UTF-16 代理对转 UTF-8（`src/shared/Utf.cpp`）。
- IME：IMM32 预编辑串 → `CompositionUpdated`（`text` + UTF-8 字节偏移 `cursor`）；提交结果交给 `DefWindowProc` 转成 `WM_CHAR`/`WM_IME_CHAR`，避免中文重复上屏。
- 文本输入开关：关闭时通过 `ImmAssociateContext(hwnd, nullptr)` 解除输入法关联。
- 鼠标：按键、移动（含 `deltaX/deltaY` 逻辑坐标增量）、滚轮、进入/离开、`TrackMouseEvent`、捕获处理。
- 全屏：保存/恢复窗口样式与位置；`SetFullscreen` 兼容最小化/最大化状态。
- 原生句柄：`platform = Win32`，`window = HWND`，`display = HINSTANCE`。
- 与 `<windowsx.h>` 的 `IsMinimized` / `IsMaximized` 宏冲突已通过 `#undef` 保护处理（`Window.hpp` 与 Win32 实现中均有注释说明）。

### 1.4 代码规范与文档

- 命名统一为：类与函数大驼峰（PascalCase），私有数据成员 `_` + 小驼峰。公共 API、Win32 实现、示例与测试均已按规范重命名（`Window::Create`、`PollEvent`、`_impl`、`Impl::_hwnd` 等）。
- `docs/Conventions.md`：记录命名规范、模块 API 文档要求、C++ 风格边界、Git/提交约定（SSH、不自动提交）、AI 协作流程。
- `CaeliverseBase/API.md`：公共 API 权威文档，逐项说明每个函数的输入、返回值、用途、行为与事件语义，并包含内部实现说明、平台后端扩展契约、构建测试命令。
- `docs/portability.md`：跨平台目录/CMake 分支设计、一套代码调用示例（已更新为新 API 名称）、GPU API × 平台对照表、Android GameActivity + Gradle + NDK 的 APK/AAB 导出流程与生命周期到事件的映射、macOS/Linux/Web 结构备忘、当前限制。
- `docs/Target.md`（目标与决策）、`docs/Current.md`（本文件）、`docs/Question.md`（问题与未完成事项）、`README.md`（英文，含优化后的项目定位与设计目标）。
- 项目记忆 `.workbuddy/memory/` 记录了命名规范与 Git 提交约定。

### 1.5 示例与测试

- `CaeliverseBase/examples/window_demo.cpp`：`CaeliverseWindowDemo`，演示窗口创建、事件循环、按键/文本/IME、鼠标与全屏切换。
- `CaeliverseBase/tests/win32/window_tests.cpp`：`CaeliverseBaseWindowTests`，使用隐藏窗口 + `PostMessage` 覆盖 10 组用例：非法参数、创建与句柄/非阻塞轮询、键盘（重复/扩展键/小键盘/`VK_PROCESSKEY` 过滤）、文本与代理对、输入开关、鼠标（进入/移动增量/按键/滚轮）、关闭请求与幂等关闭、`SetSize`、全屏切换、移动语义。
- 已验证：**Debug 与 Release 构建均通过，CTest 全部通过**（重命名后重新验证）。
- 冒烟：实际启动 `CaeliverseWindowDemo.exe`，窗口正常创建显示，`CloseMainWindow` 触发 `CloseRequested` 后进程正常退出。

### 1.6 第三方依赖

- 9 个依赖以 git submodule（浅克隆，`.gitmodules` 记录 `shallow = true`）引入 `thirdparty/`，固定到稳定 tag：quill v14.1.0、doctest v2.5.3、JoltPhysics v5.7.0、kcp 2.1.1、asio asio-1-39-0、glaze v9.1.0、libpng v1.6.59、libjpeg-turbo 3.2.1、zlib-ng 2.2.5；清单与接入说明见 `thirdparty/README.md`。
- **例外**：WebGPU 实现 wgpu-native **不是** submodule，也不在 `thirdparty/` 内，由 `cmake/FindWGPUNative.cmake` 按需下载到构建目录（见 §1.8 与 `thirdparty/README.md` §5）。
- 根 `CMakeLists.txt` 在 `CaeliverseBase` 之前 `add_subdirectory(thirdparty)`；全部按静态库 / header-only 接入，关闭各库自带测试、示例、工具与安装规则，统一暴露 `Caeliverse::Quill`、`Doctest`、`DoctestMain`、`Jolt`、`Kcp`、`Asio`、`Glaze`、`Zlib`、`Png`、`Jpeg` 别名。
- 特殊处理：`cmake/FindZLIB.cmake` 让 libpng 复用 zlib-ng 的 `ZLIB::ZLIB`；libjpeg-turbo 因上游禁止 `add_subdirectory()` 改用 `ExternalProject_Add()` 独立构建并按配置导入 `jpeg-static`（仅核心 libjpeg API；TurboJPEG 内嵌自有 zlib，与 zlib-ng 链接会重复符号，故关闭）；Jolt 关闭 GPU compute（DX12/VK/MTL）只保留 CPU compute；asio 手写 INTERFACE target。
- 已验证：Debug 与 Release 构建均通过（包含全部第三方库与多配置 libjpeg-turbo），CTest 通过；另用临时 smoke 用例编译链接全部 `Caeliverse::*` 依赖通过后已移除。本机未装 NASM，libjpeg-turbo 当前为纯 C 实现。

### 1.7 跨平台窗口后端 (2026-12-17)

- 非 Win32 平台抽取共享层：`src/shared/WindowBackend.hpp`（`WindowState`、`PlatformBackend` 接口、`PushUtf8Text`）与 `src/shared/WindowCommon.cpp`（全部 `Window` 公共语义实现，移动语义 `= default`）；Win32 保留原独立实现，未改动行为。
- 公共 API 扩展：`EventType` 新增触摸事件 `TouchBegan / TouchMoved / TouchEnded / TouchCancelled`，`Event` 新增 `touchId`、`pressure`；`NativePlatform` 新增 `iOS`；新增 `include/Caeliverse/Base/Android.hpp`（`SetAndroidApp(void* android_app)`，仅 Android 定义）；根 `CMakeLists.txt` 启用 `C` 语言（Wayland 生成的协议源码需要）。
- **Linux / FreeBSD** (`src/platform/linux/`)：`LinuxDispatch.cpp` 按 `XDG_SESSION_TYPE` / `WAYLAND_DISPLAY` / `DISPLAY` 选择并互相回落（XWayland 兜底）；`X11Window.cpp`（Xlib、EWMH、XIM/XIC 普通文本、鼠标/滚轮、无触摸、无 IME 组合）；`WaylandWindow.cpp`（wayland-client + 生成的 xdg-shell 协议 + xkbcommon；键盘/鼠标/触摸、客户端自动重复、整数输出缩放；`SetSize`/`Focus` 等协议限制 no-op）；`EvdevKeys.hpp` 共用物理键映射。CMake 使用 pkg-config 查找 wayland-client / xkbcommon / wayland-protocols，并用 wayland-scanner 生成 xdg-shell。
- **macOS** (`src/platform/macos/MacWindow.mm`)：Cocoa NSWindow/NSView + 委托；非阻塞 `nextEventMatchingMask:untilDate:distantPast`；键盘 keyCode→`Key`、`characters`→`TextInput`、鼠标/滚轮、`NSTouch` 触控板触摸（归一化近似坐标）、最小化/缩放/全屏、backing scale；无 IME。CMake 启用 OBJCXX + ARC，链接 Cocoa。
- **Android** (`src/platform/android/AndroidWindow.cpp`)：通过 `SetAndroidApp(android_app*)` 链式挂接 `onAppCmd`/`onInputEvent`；`ALooper_pollOnce(0, ...)` 非阻塞；处理 `INIT_WINDOW`/`TERM_WINDOW` → `SurfaceLost`/`SurfaceRestored`、焦点、尺寸/密度变化、`AKeyEvent`（物理键 + Unicode 文本）、`AMotionEvent` 触摸多点与基础鼠标；恒全屏；无 IME/Gradle 外壳。CMake 需要 NDK 的 `native_app_glue.h`，链接 `android log`。
- **iOS** (`src/platform/ios/IosWindow.mm`)：UIKit `UIWindow` + 根 `UIView` + `UIViewController`，宿主需自带 `UIApplicationMain`/Scene；多点触摸、硬件键盘（`UIPress`/`UIKey` HID usage）、生命周期焦点、布局/缩放；恒全屏；无软键盘/IME、无 SurfaceLost。CMake 链接 UIKit。
- 尚未实现：Web (Emscripten) 后端；非 Win32 平台 IME；X11 触摸 (XInput2)；Wayland fractional-scale / text-input / xdg-decoration。
- 验证：本机仅能验证 Win32，Debug/Release 构建与 CTest 通过；其余 5 个后端（X11/Wayland、macOS、Android、iOS）**均未在对应平台编译验证**。API 与平台约定已同步到 `CaeliverseBase/API.md`、`docs/portability.md`、`docs/Question.md`。

### 1.8 WebGPU RHI 初版 (2026-12-17)

- 新模块 `CaeliverseRHI`（目标 `CaeliverseRHI`，别名 `Caeliverse::RHI`，命名空间 `Caeliverse::RHI`）：公共头 `include/Caeliverse/RHI/{RHI.hpp,Device.hpp}`（pimpl，不暴露任何 WebGPU 类型），实现 `src/webgpu/WebGPUDevice.cpp`，权威文档 `CaeliverseRHI/API.md`。
- 公共 API：`ClearColor{r,g,b,a}`、`DeviceDesc{forceFallbackAdapter, highPerformance}`，以及只能移动的 `Device`：`Create / IsValid / Width / Height / Resize / BeginFrame / EndFrame / IsFrameActive`；`CaeliverseBase` 的 `ErrorCode` 新增 `GraphicsInitializationFailed`。
- 能力：从 `Base::Window::NativeHandle()` 创建 WebGPU surface → adapter → device + 默认 queue；查询 surface capabilities（`formats[0]`、`alphaModes[0]`、呈现模式固定 `Fifo`）；按窗口物理像素尺寸配置交换链；`BeginFrame` 获取当前帧纹理并开启 `LoadOp=Clear` render pass，`EndFrame` 提交并 `wgpuSurfacePresent`；`Timeout / Outdated / Lost / Occluded` 等状态跳过或按当前尺寸重配；帧内 `Resize` 延迟到 `EndFrame` 后应用；析构时丢弃未结束帧。
- **wgpu-native 接入（非 submodule）**：固定版本 `v29.0.1.1`。`cmake/FindWGPUNative.cmake` 优先使用 `WGPUNative_ROOT`（CMake 变量或环境变量），否则自动下载对应平台官方预编译 zip（SHA256 校验）并解压到 `build/<preset>/_deps/wgpu-native/v29.0.1.1/<asset>/`；只链接动态库（Windows 为 `wgpu_native.dll.lib` + `wgpu_native.dll`），`caeliverse_rhi_copy_runtime(<target>)` 在构建后复制运行库（Unix 追加 BUILD_RPATH）。仓库不包含 wgpu-native / Dawn / webgpu-headers 的源码或子模块。
- 平台范围：Win32 已验证（`WGPUSurfaceSourceWindowsHWND`，`hinstance=display`、`hwnd=window`）；Linux X11 / Wayland（`XlibWindow` / `WaylandSurface`）与 Android（`AndroidNativeWindow`）surface 分支代码已写但未编译验证；macOS / iOS 暂时返回 `UnsupportedPlatform`（缺 `CAMetalLayer` 适配层）；`ANDROID` 与 iOS 下 `CaeliverseRHI` 暂不构建（CMake 警告并跳过）；Web 未实现。
- 示例 / 测试：`CaeliverseWebGPUDemo`（窗口 + 随时间变化的清屏色；Esc 退出、F11 全屏、`Resized/ScaleChanged` 触发 `Resize`）；`CaeliverseRHITests`（CTest `CaeliverseRHI.WebGPU`：无效窗口错误、设备创建、帧循环、非法/帧外/帧内 `Resize`、移动语义、未结束帧析构）。
- 验证（2026-12-17，Windows x64 MSVC）：Debug 与 Release 全量构建成功；CTest 2 项全部通过（`CaeliverseBase.Window`、`CaeliverseRHI.WebGPU`）；`CaeliverseWebGPUDemo.exe` 启动输出 `WebGPU device ready: 1280x720 px` 并正常运行数秒（由 `timeout` 结束）。本机 `build/msvc-x64/_deps/wgpu-native/` 已缓存解压后的 v29.0.1.1；首次配置在无缓存环境会自动从 GitHub 下载，受限网络可手动解压并设置 `WGPUNative_ROOT`。

## 2. 当前环境

- Windows，CMake 4.5.1，Visual Studio 18 2026 BuildTools，MSVC 14.52（`/std:c++latest` 下 `__cplusplus = 202400L`）。
- Android SDK 已装（仅 SDK），**没有 NDK、没有 JDK**，因此 Android 后端尚未编译验证。
- WebGPU 依赖 wgpu-native v29.0.1.1 预编译包（`build/msvc-x64/_deps/wgpu-native/` 缓存，已加入 `.gitignore` 覆盖的 `build/`），无需额外 SDK。

## 3. 尚未完成

- 平台后端验证：X11/Wayland、macOS、Android、iOS 代码已实现并接入 CMake，但均未在对应平台编译/运行验证；Web (Emscripten) 未实现。
- Android：`platform/android/` Gradle 工程与 APK 外壳尚未创建；IME/软键盘（`InputConnection`）桥接未实现。
- 非 Win32 平台 IME：全部暂缓（仅普通键盘文本）；X11 触摸 (XInput2) 未接入；Wayland 的 text-input / fractional-scale / xdg-decoration 未实现。
- IME（Win32）：仅验证了消息路径与上屏路径；真实中文输入法组合、候选窗跟随光标未验证/未实现；TSF 替代 IMM32 未做。
- 其他窗口能力：无边框拖拽/边缘缩放、剪贴板、文件拖放、多显示器、光标形状等。
- RHI：`CaeliverseRHI` 目前只有 WebGPU 设备 / 交换链 / 单色清屏帧循环；纹理、缓冲、采样器、管线、绑定组、绘制命令、帧内自定义 render pass、MSAA、设备丢失处理均未实现。macOS/iOS WebGPU surface 缺 `CAMetalLayer` 适配层，Android/iOS 下模块未构建，Linux X11/Wayland 与 Android 的 surface 分支未编译验证。
- 2D 绘制层（GPUI 概念、retained + 脏矩形、FreeType、插值算法）尚未开始。

## 4. 建议的下一步

1. 确认 2D 绘制层方案（GPUI 概念、retained/dirty-rect、FreeType、插值算法）及其所需的 RHI 绘制接口（纹理/图集、缓冲、管线、绑定组、帧内 render pass），再在当前 `CaeliverseRHI` 上扩展。
2. 在各自平台环境编译验证窗口后端：Linux (X11/Wayland) → macOS → 装了 NDK 的 Android → iOS，并补对应平台测试；同时补 WebGPU 的 macOS/iOS `CAMetalLayer` 适配层与 Android/iOS wgpu-native 打包。
3. 再按需补 Web (Emscripten) 后端与非 Win32 IME。
4. 按“先读 `API.md` → 改代码 → 同步文档 → 构建测试”的流程继续迭代，不自动提交。
