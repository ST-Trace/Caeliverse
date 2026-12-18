# Caeliverse 当前进度

> 最后更新：2026-12-19。对应代码状态以 `git status` / `git log` 为准。

## 1. 已完成

### 1.1 项目骨架与仓库

- 根 `CMakeLists.txt`：项目 `Caeliverse` 0.1.0，C++26；MSVC 加 `/std:c++latest`、`/utf-8`，其他编译器设 `CMAKE_CXX_STANDARD 26`；统一输出目录；选项 `CAELIVERSE_BUILD_EXAMPLES`、`CAELIVERSE_BUILD_TESTS`、`CAELIVERSE_BUILD_RHI`、`CAELIVERSE_BUILD_THIRDPARTY`（默认 ON；Emscripten 下 RHI 与 thirdparty 默认 OFF，只编 Base 的 Web 窗口后端）；`list(PREPEND CMAKE_MODULE_PATH cmake)` 后依次 `add_subdirectory(thirdparty)`（开启时）、`add_subdirectory(CaeliverseBase)`、`add_subdirectory(CaeliverseRHI)`（开启时）。
- `CMakePresets.json`：configure 预设 `msvc-x64`（Visual Studio 18 2026 生成器，`v145` 工具集，`build/msvc-x64`）与 `web`（Ninja，工具链文件 `$env{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake`，`CMAKE_BUILD_TYPE=Release`，`build/web`）；build 预设 `msvc-x64-debug` / `msvc-x64-release` / `web`；test 预设 `msvc-x64-debug` / `msvc-x64-release` / `web`（均 `outputOnFailure`）。
- `cmake/FindZLIB.cmake`：优先复用 `thirdparty/zlib-ng` 提供的 `ZLIB::ZLIB`，避免查找系统 zlib。
- `cmake/CaeliverseFreetype.cmake`：FreeType 接入选项目配置（关闭 zlib/bzip2/png/harfbuzz/brotli 与安装规则，导出 `Caeliverse::Freetype`），供 `thirdparty/CMakeLists.txt` 与 `CaeliverseBase` 按需共用。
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

- `CaeliverseBase/examples/window_demo.cpp`：`CaeliverseWindowDemo`，演示窗口创建、事件循环、按键/文本/IME、鼠标与全屏切换；非 Web 主循环按 60 FPS 节拍（Win32 `timeBeginPeriod(1)`）运行 CPU 软件渲染场景并每秒打印 `[fps] ... (avg render/present ms)`；Win32 下用窗口子类化在拖动/缩放模态循环内持续渲染（详见 §1.11）。
- 软件渲染场景（`examples/software_scene.hpp/.cpp` + `examples/software_present_{win32,web,stub}.cpp` + `assets/LiberationSansBold.ttf`，OFL 1.1）：纯 CPU 计算 RGBA8 帧缓冲再呈现到窗口，不依赖图形 API。`EvaluateSoftwareScene(seconds)` 解析计算：背景 `fmod(t,60)` 每 10 s 一段，黑→红→黑→绿→绿→黑→蓝→蓝→黑（整循环 60 s）；居中文字 `"Caeliverse Window Test"` 颜色在 5 s 内白↔黑三角变化，宽度按窗口最短边在 1/3↔2/3 之间循环（周期 5 s）。`SoftwareSceneRenderer` 跨帧缓存 FreeType library/face、参考字宽与当前字号字形，`Render` 做背景 32 位填充 + 灰阶 alpha 混合；`RenderSoftwareScene` 为单帧便捷入口；`PresentSoftwareScene` 在 Win32 经常驻 DIB Section + `BitBlt`、在 Web 经缓存的 canvas 2D context/`ImageData` `putImageData` 呈现，其他平台 stub 返回 `false`。校验逻辑在 `tests/shared/software_scene_checks.hpp`（时间轴采样 + 渲染帧四角/文字包围盒宽度/中心检查）。
- `CaeliverseBase/tests/win32/window_tests.cpp`：`CaeliverseBaseWindowTests`，改用 **doctest**（链接 `Caeliverse::DoctestMain`），隐藏窗口 + `PostMessage` 共 11 个 `TEST_CASE` / 243 项断言：非法参数、创建与句柄/非阻塞轮询、键盘（重复/扩展键/小键盘/`VK_PROCESSKEY` 过滤）、文本与代理对、输入开关、鼠标（进入/移动增量/按键/滚轮）、关闭请求与幂等关闭、`SetSize`、全屏切换、移动语义、**软件场景 CPU 渲染 + GDI 呈现**（时间轴、帧像素校验、`PresentSoftwareScene` 成功、非法参数与缺失字体报错）。
- `CaeliverseBase/tests/web/web_tests.cpp`：改用 **doctest** 无异常模式（`DOCTEST_CONFIG_IMPLEMENT` + `DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS` + 自定义 `main`，输出汇总写 DOM），当前 14 个用例 / 540 项断言（2026-12-19 扩充最小 shell/布局观察器、布局 resize/DPR/指针逻辑坐标、全屏/尺寸变化后重绘呈现像素校验，见 §1.12），含 **软件场景 CPU 渲染 + canvas 2D 呈现**（`putImageData` 后读回四角像素在 0/2.5/10/20/30/40/50/60 s 与期望颜色一致）。
- `CaeliverseRHI/tests/webgpu_tests.cpp`：改用 doctest（`Caeliverse::DoctestMain`）。
- 已验证：**Debug 与 Release 构建及 `ctest --preset msvc-x64-debug` / `msvc-x64-release` 均 2/2 通过**（`CaeliverseBase.Window`、`CaeliverseRHI.WebGPU`）；`ctest --preset web` 1/1 通过（doctest 当前 `14 test cases / 540 assertions / 0 failed`，见 §1.12）；Win32 doctest 输出 `11 test cases / 243 assertions / 0 failed`。
- 冒烟：实际启动 `CaeliverseWindowDemo.exe` 创建窗口并运行软件渲染场景数秒无异常；无头 Edge 打开 Web 版 Demo 控制台输出 `platform=7`、`software render scene`。

### 1.6 第三方依赖

- 10 个依赖以 git submodule（浅克隆，`.gitmodules` 记录 `shallow = true`）引入 `thirdparty/`，固定到稳定 tag：quill v14.1.0、doctest v2.5.3、JoltPhysics v5.7.0、kcp 2.1.1、asio asio-1-39-0、glaze v9.1.0、libpng v1.6.59、libjpeg-turbo 3.2.1、zlib-ng 2.2.5、**freetype VER-2-14-3**（commit `0a0221a`，CPU 字体光栅化）；清单与接入说明见 `thirdparty/README.md`。
- **例外**：WebGPU 实现 wgpu-native **不是** submodule，也不在 `thirdparty/` 内，由 `cmake/FindWGPUNative.cmake` 按需下载到构建目录（见 §1.8 与 `CaeliverseRHI/API.md` §1.1）。
- 根 `CMakeLists.txt` 在 `CaeliverseBase` 之前 `add_subdirectory(thirdparty)`；全部按静态库 / header-only 接入，关闭各库自带测试、示例、工具与安装规则，统一暴露 `Caeliverse::Quill`、`Doctest`、`DoctestMain`、`Jolt`、`Kcp`、`Asio`、`Glaze`、`Zlib`、`Png`、`Jpeg`、`Freetype` 别名。
- 特殊处理：`cmake/FindZLIB.cmake` 让 libpng 复用 zlib-ng 的 `ZLIB::ZLIB`；libjpeg-turbo 因上游禁止 `add_subdirectory()` 改用 `ExternalProject_Add()` 独立构建并按配置导入 `jpeg-static`（仅核心 libjpeg API；TurboJPEG 内嵌自有 zlib，与 zlib-ng 链接会重复符号，故关闭）；Jolt 关闭 GPU compute（DX12/VK/MTL）只保留 CPU compute；asio 手写 INTERFACE target；FreeType 通过 `cmake/CaeliverseFreetype.cmake` 只保留核心光栅化（关闭 zlib/bzip2/png/harfbuzz/brotli 与安装规则）。
- **缓存隔离**：`thirdparty/CMakeLists.txt` 用 `caeliverse_thirdparty_cache_begin/end()` 在配置子项目前后快照并还原 `CMakeCache.txt`，子项目内部开关（`PNG_TESTS`、`ZLIB_COMPAT`、`JPH_USE_DX12`、`ENABLE_INSTALL`、`DOCTEST_WITH_TESTS`、`QUILL_BUILD_TESTS`、`glaze_INSTALL` 等）不再泄漏到工程 cache。
- 已验证：Debug 与 Release 构建均通过（包含全部第三方库与多配置 libjpeg-turbo），CTest 通过；根 `CMakeCache.txt` 复查不再出现上述泄漏变量。本机未装 NASM，libjpeg-turbo 当前为纯 C 实现。

### 1.7 跨平台窗口后端 (2026-12-17)

- 非 Win32 平台抽取共享层：`src/shared/WindowBackend.hpp`（`WindowState`、`PlatformBackend` 接口、`PushUtf8Text`）与 `src/shared/WindowCommon.cpp`（全部 `Window` 公共语义实现，移动语义 `= default`）；Win32 保留原独立实现，未改动行为。
- 公共 API 扩展：`EventType` 新增触摸事件 `TouchBegan / TouchMoved / TouchEnded / TouchCancelled`，`Event` 新增 `touchId`、`pressure`；`NativePlatform` 新增 `iOS`；新增 `include/Caeliverse/Base/Android.hpp`（`SetAndroidApp(void* android_app)`，仅 Android 定义）；根 `CMakeLists.txt` 启用 `C` 语言（Wayland 生成的协议源码需要）。
- **Linux / FreeBSD** (`src/platform/linux/`)：`LinuxDispatch.cpp` 按 `XDG_SESSION_TYPE` / `WAYLAND_DISPLAY` / `DISPLAY` 选择并互相回落（XWayland 兜底）；`X11Window.cpp`（Xlib、EWMH、XIM/XIC 普通文本、鼠标/滚轮、无触摸、无 IME 组合）；`WaylandWindow.cpp`（wayland-client + 生成的 xdg-shell 协议 + xkbcommon；键盘/鼠标/触摸、客户端自动重复、整数输出缩放；`SetSize`/`Focus` 等协议限制 no-op）；`EvdevKeys.hpp` 共用物理键映射。CMake 使用 pkg-config 查找 wayland-client / xkbcommon / wayland-protocols，并用 wayland-scanner 生成 xdg-shell。
- **macOS** (`src/platform/macos/MacWindow.mm`)：Cocoa NSWindow/NSView + 委托；非阻塞 `nextEventMatchingMask:untilDate:distantPast`；键盘 keyCode→`Key`、`characters`→`TextInput`、鼠标/滚轮、`NSTouch` 触控板触摸（归一化近似坐标）、最小化/缩放/全屏、backing scale；无 IME。CMake 启用 OBJCXX + ARC，链接 Cocoa。
- **Android** (`src/platform/android/AndroidWindow.cpp`)：通过 `SetAndroidApp(android_app*)` 链式挂接 `onAppCmd`/`onInputEvent`；`ALooper_pollOnce(0, ...)` 非阻塞；处理 `INIT_WINDOW`/`TERM_WINDOW` → `SurfaceLost`/`SurfaceRestored`、焦点、尺寸/密度变化、`AKeyEvent`（物理键 + Unicode 文本）、`AMotionEvent` 触摸多点与基础鼠标；恒全屏；无 IME/Gradle 外壳。CMake 需要 NDK 的 `native_app_glue.h`，链接 `android log`。
- **iOS** (`src/platform/ios/IosWindow.mm`)：UIKit `UIWindow` + 根 `UIView` + `UIViewController`，宿主需自带 `UIApplicationMain`/Scene；多点触摸、硬件键盘（`UIPress`/`UIKey` HID usage）、生命周期焦点、布局/缩放；恒全屏；无软键盘/IME、无 SurfaceLost。CMake 链接 UIKit。
- 当时尚未实现（2026-12-18 已由 §1.9 补齐 Web 后端）：Web (Emscripten) 后端；非 Win32 平台 IME；X11 触摸 (XInput2)；Wayland fractional-scale / text-input / xdg-decoration。
- 验证：本机仅能验证 Win32，Debug/Release 构建与 CTest 通过；其余 5 个后端（X11/Wayland、macOS、Android、iOS）**均未在对应平台编译验证**。API 与平台约定已同步到 `CaeliverseBase/API.md`、`docs/portability.md`、`docs/Question.md`。

### 1.8 WebGPU RHI 初版 (2026-12-17)

- 新模块 `CaeliverseRHI`（目标 `CaeliverseRHI`，别名 `Caeliverse::RHI`，命名空间 `Caeliverse::RHI`）：公共头 `include/Caeliverse/RHI/{RHI.hpp,Device.hpp}`（pimpl，不暴露任何 WebGPU 类型），实现 `src/webgpu/WebGPUDevice.cpp`，权威文档 `CaeliverseRHI/API.md`。
- 公共 API：`ClearColor{r,g,b,a}`、`DeviceDesc{forceFallbackAdapter, highPerformance}`，以及只能移动的 `Device`：`Create / IsValid / Width / Height / Resize / BeginFrame / EndFrame / IsFrameActive`；`CaeliverseBase` 的 `ErrorCode` 新增 `GraphicsInitializationFailed`。
- 能力：从 `Base::Window::NativeHandle()` 创建 WebGPU surface → adapter → device + 默认 queue；查询 surface capabilities（`formats[0]`、`alphaModes[0]`、呈现模式固定 `Fifo`）；按窗口物理像素尺寸配置交换链；`BeginFrame` 获取当前帧纹理并开启 `LoadOp=Clear` render pass，`EndFrame` 提交并 `wgpuSurfacePresent`；`Timeout / Outdated / Lost / Occluded` 等状态跳过或按当前尺寸重配；帧内 `Resize` 延迟到 `EndFrame` 后应用；析构时丢弃未结束帧。
- **wgpu-native 接入（非 submodule）**：固定版本 `v29.0.1.1`。`cmake/FindWGPUNative.cmake` 优先使用 `WGPUNative_ROOT`（CMake 变量或环境变量），否则自动下载对应平台官方预编译 zip（SHA256 校验）并解压到 `build/<preset>/_deps/wgpu-native/v29.0.1.1/<asset>/`；只链接动态库（Windows 为 `wgpu_native.dll.lib` + `wgpu_native.dll`），`caeliverse_rhi_copy_runtime(<target>)` 在构建后复制运行库（Unix 追加 BUILD_RPATH）。仓库不包含 wgpu-native / Dawn / webgpu-headers 的源码或子模块。
- 平台范围：Win32 已验证（`WGPUSurfaceSourceWindowsHWND`，`hinstance=display`、`hwnd=window`）；Linux X11 / Wayland（`XlibWindow` / `WaylandSurface`）与 Android（`AndroidNativeWindow`）surface 分支代码已写但未编译验证；macOS / iOS 暂时返回 `UnsupportedPlatform`（缺 `CAMetalLayer` 适配层）；`ANDROID` 与 iOS 下 `CaeliverseRHI` 暂不构建（CMake 警告并跳过）；Web 未实现。
- 示例 / 测试：`CaeliverseWebGPUDemo`（窗口 + 随时间变化的清屏色；Esc 退出、F11 全屏、`Resized/ScaleChanged` 触发 `Resize`）；`CaeliverseRHITests`（CTest `CaeliverseRHI.WebGPU`：无效窗口错误、设备创建、帧循环、非法/帧外/帧内 `Resize`、移动语义、未结束帧析构）。
- 验证（2026-12-17，Windows x64 MSVC）：Debug 与 Release 全量构建成功；CTest 2 项全部通过（`CaeliverseBase.Window`、`CaeliverseRHI.WebGPU`）；`CaeliverseWebGPUDemo.exe` 启动输出 `WebGPU device ready: 1280x720 px` 并正常运行数秒（由 `timeout` 结束）。本机 `build/msvc-x64/_deps/wgpu-native/` 已缓存解压后的 v29.0.1.1；首次配置在无缓存环境会自动从 GitHub 下载，受限网络可手动解压并设置 `WGPUNative_ROOT`。

### 1.9 Web (Emscripten) 窗口后端 (2026-12-18)

- 环境：`C:\Users\24081\Documents\emsdk` 安装 **emsdk latest → Emscripten 7.0.5**（`emsdk install latest` + `activate latest` 非永久；`source .../emsdk_env.sh` 后可用 `emcc/em++/emcmake`；组件含 Node 24.19.0、Python 3.13.3）。`emsdk/downloads/` 保留了缓存 zip 与未清理完的 `.parts_0c579737...` 分片目录。
- 后端子项目：`CaeliverseBase/src/platform/web/WebWindow.cpp`（约 1100 行）实现 `CreatePlatformBackend`，复用 `src/shared/WindowCommon.cpp` 的公共 `Window` 语义：
  - **窗口即页面 `<canvas>`**：`WindowDesc::canvasSelector`（默认 `"#canvas"`）选择目标；简单 `#id` 不存在时自动创建 `<canvas id="...">` 追加到 `body`，复杂选择器必须指向已存在的 `<canvas>`；空选择器 → `InvalidArgument`，无 DOM → `UnsupportedPlatform`，找不到/非 canvas → `WindowCreationFailed`。
  - **尺寸与缩放**：逻辑尺寸 = canvas CSS 像素（`getBoundingClientRect`），`scale = devicePixelRatio`，帧缓冲 `canvas.width/height = round(逻辑 × DPR)`；`SetSize` 设内联 CSS 尺寸并 `SyncMetrics` 上报 `Resized`（DPR 变化时 `ScaleChanged`）；`window resize` 事件与 DPR 变化触发同步；canvas 隐藏（rect=0）时保持原尺寸。
  - **事件**：`EM_JS` DOM 辅助函数（统一 `CaeliverseWeb` 前缀）+ `emscripten_set_*_callback` 回调直接入队，`Pump()` no-op。`canvas` 上 `mousedown/mouseleave/wheel/touchstart/touchmove/touchend/touchcancel`；`window` 上 `keydown/keyup/focus/blur/resize/mousemove/mouseup`（拖拽捕获近似）；`document` 上 `visibilitychange/fullscreenchange`；`beforeunload` → `CloseRequested`（回调返回 `nullptr` 不弹离开确认）。
  - **键盘/文本**：`KeyboardEvent.code` 映射物理 `Key`（`KeyA`–`KeyZ`、`Digit/Numpad`、`F1`–`F24`、方向/编辑/修饰键表），缺失时退回 `keyCode + location`；`keydown` 且 `key` 为单个可打印 Unicode 标量、非 Meta / Ctrl（Ctrl+Alt 视为 AltGr）时追加 `TextInput`；返回 `consumed && !ctrlKey && !metaKey` 阻止浏览器默认滚动；无 IME（无 `CompositionUpdated`）。
  - **鼠标/滚轮/触摸**：拖出 canvas 时无按键发 `MouseExited` 并重置 delta 基准，按键按下则保留基准继续 `MouseMoved`；`mouseup` 只对记录过的按键上报，`blur` 清空按键；滚轮按 `deltaMode`（像素/100、行/3、页原值）换算格数并对 `deltaY` 取反；触摸按 `Touch.identifier` 追踪，`touchcancel` 为所有活动触点发 `TouchCancelled`，`pressure` 恒 0。
  - **显示/可见性/全屏/关闭**：`Show/Hide` 切换 canvas `display`（保存/恢复原值）并受 Page Visibility API 影响；`Focus` 调 `canvas.focus({preventScroll:true})`（不发 `FocusGained`）；`Minimize/Maximize` no-op；`SetFullscreen(true)` 调 `emscripten_request_fullscreen(selector, true)`（需用户手势，否则排队；状态以 `fullscreenchange` 为准），进入时 canvas 内联尺寸设 `100vw/100vh`、退出恢复并上报 `Resized`；`Close` 注销全部回调、`emscripten_exit_fullscreen()` 并恢复 canvas 显示与样式，canvas 元素保留在页面中。
  - **NativeHandle**：`platform = NativePlatform::Web`，`window` 指向后端持有的 NUL 结尾选择器 UTF-8 字符串（窗口存活期间有效），`display=nullptr`，`windowId=0`。
- CMake / 示例 / 测试：
  - 根 `CMakeLists.txt` 新增 `CAELIVERSE_BUILD_THIRDPARTY`（Emscripten 默认 OFF，其他平台默认 ON；`CAELIVERSE_BUILD_RHI` 在 Emscripten 默认 OFF）；`CaeliverseRHI/CMakeLists.txt` 在 `EMSCRIPTEN` 下跳过并提示（浏览器 WebGPU 尚未接入）。
  - `CaeliverseBase/CMakeLists.txt` 新增 `CMAKE_SYSTEM_NAME STREQUAL "Emscripten"` 分支编译 `WebWindow.cpp`；示例 `CaeliverseWindowDemo` 产出 `.html`（Emscripten 下 `window_demo.cpp` 改用 `emscripten_set_main_loop_arg` 驱动，其余平台仍为阻塞主循环 + 1 ms 休眠）；新增测试目标 `CaeliverseBaseWebTests`（`tests/web/web_tests.cpp`）与 Python 无头浏览器驱动 `tests/web/run_web_tests.py`，有 Python3 时注册 CTest `CaeliverseBase.Web`；Emscripten 目标加 `-sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1`。
- 验证（2026-12-18，Windows x64 + Emscripten 7.0.5 + 无头 Edge `--headless=new --dump-dom`）：
  - 配置/构建成功（`emcmake cmake -S . -B build/web -G Ninja ...`），产出 `build/web/bin/CaeliverseWindowDemo.{html,js,wasm,data}` 与 `CaeliverseBaseWebTests.{html,js,wasm,data}`。
  - `ctest --test-dir build/web`：`CaeliverseBase.Web` 通过；后续迁移 doctest 后为 12 个用例 / 479 项断言，2026-12-19 扩充至 **14 个用例 / 540 项断言**（见 §1.12 与 `CaeliverseBase/API.md` §3.4 覆盖清单）。
  - 冒烟：无头 Edge 打开 `CaeliverseWindowDemo.html`，控制台输出 `window created: 1280x720 logical, 1280x720 px, scale=1.00, platform=7 (Web), window=<非空>, display=0`、`Esc = close | ...`；页面 `<title>` 更新为 `Caeliverse - Window Demo (Esc to close)`，canvas 内联样式 `width:1280px;height:720px;touch-action:none;user-select:none`。
  - 未验证/限制：真实用户手势触发全屏与 `requestFullscreen` 成功路径、真实触摸硬件、真实输入法、共享内存多线程（`-pthread`）构建；单页建议只创建一个 Web 窗口（键盘/焦点/resize 监听在 `window` 上）。详见 `CaeliverseBase/API.md` §3.5 与 `docs/Question.md`。

### 1.10 CMake 修正、doctest 接入与软件渲染场景 (2026-12-18)

- **CMake 问题修复**：
  - 根 `CMakeLists.txt` 的 `CAELIVERSE_BUILD_THIRDPARTY` / `CAELIVERSE_BUILD_RHI` 改为按 `if(EMSCRIPTEN)` 在 `option()` 之前决定默认值（此前 `option(CAELIVERSE_BUILD_RHI ... ON)` 写在平台块前面导致 Web 缓存里仍为 ON）；Emscripten 下两者默认 OFF，其他平台 ON。
  - `thirdparty/CMakeLists.txt` 删除了重复的 `CMP0225` 策略块；新增缓存快照/还原函数隔离子项目内部 cache 变量。
  - 新增 `cmake/CaeliverseFreetype.cmake`；`CaeliverseBase/CMakeLists.txt` 增加 FreeType / 软件场景配置函数 `caeliverse_configure_software_scene()`。
- **doctest 正式接入**：Win32 窗口测试、RHI 测试迁移到 doctest（`Caeliverse::DoctestMain`）；Web 测试使用 doctest 无异常模式与自定义 `main()`；`CaeliverseBase/CMakeLists.txt` 在缺少 `Caeliverse::DoctestMain` 时跳过 Win32 测试并打印状态（`Caeliverse::DoctestMain` 在 Web 构建不可用时不影响）。
- **FreeType**：新增子模块 `thirdparty/freetype`（VER-2-14-3，浅克隆）；字体 `CaeliverseBase/assets/LiberationSansBold.ttf`。
- **所有窗口用例加入软件渲染案例**：Win32（doctest 用例 `"win32: software scene CPU render + GDI present"`）与 Web（`"web: software scene CPU render + canvas present"`）测试套件均验证时间轴、帧内容与真实呈现；Demo 同步展示。
- 验证：`ctest --preset msvc-x64-debug` / `msvc-x64-release` 2/2 通过；`ctest --preset web` 1/1 通过；MSVC / Web 全量构建成功。

### 1.11 软件渲染帧率与 Win32 拖动冻结修复 (2026-12-19)

- **帧率**：
  - 根因：`RenderSoftwareScene` 每帧 `FT_Init_FreeType` + `FT_New_Face` + 两次字体测量 + 逐字重光栅化；Win32 呈现每帧新分配并清零 3.7 MB 的 BGRA `vector` 后 `StretchDIBits`（本机实测窗口 DC 上可慢至 10–200 ms 且波动大）；主循环 `sleep_for(1ms)` 受 Windows 默认 ~15.6 ms 休眠粒度限制，叠加 16 ms 节流后上限约 30 FPS。
  - 处理：新增 `SoftwareSceneRenderer`（pimpl，跨帧缓存 FreeType library/face、64 px 参考字宽与当前字号字形位图；`alpha==0/255` 快速路径）；背景 4 字节对齐时按 32 位像素填充；Win32 呈现改为线程内复用 32bpp DIB Section（`CreateDIBSection`）+ 内存 DC `BitBlt`，RGBA→BGRA 直接写入 DIB 像素；Web 呈现缓存 canvas 2D context 与 `ImageData`；示例主循环改为 16.667 ms 节拍（`sleep_until` 到目标前 1 ms + `yield` 微调），Win32 `timeBeginPeriod(1)`；渲染节流 14 ms。每秒打印一次 `[fps]`。
  - 结果：`1280×720` Debug / Release 均约 **60 FPS**（Release 约 render 0.3 ms + present 2 ms；Debug 约 render 2.5 ms + present 5 ms）。
- **拖动/缩放冻结与黑屏**：
  - 根因：拖动标题栏/边框时 `DefWindowProc` 进入系统模态循环（`WM_ENTERSIZEMOVE`），应用的 `PeekMessage/DispatchMessage` 主循环阻塞在该次 `DispatchMessage` 内，不再计算新帧；同时窗口类黑色背景刷在重绘时擦出黑屏。GLFW 等同样受 Windows 模态循环影响（其靠 window refresh callback 在 `WM_PAINT` 内重绘），SDL 窗口表面也需在 `WM_PAINT` 中自己重贴。
  - 处理：在示例层对 HWND 用 `SetWindowLongPtrW(GWLP_WNDPROC)` 子类化并转发给 Base 原窗口过程：`WM_ENTERSIZEMOVE` 启动 10 ms 定时器在模态循环内持续渲染/呈现，`WM_EXITSIZEMOVE` 停表补帧，`WM_SIZE` 先交 Base 更新尺寸后再渲染，`WM_PAINT` 后 `ValidateRect` 并渲染，`WM_ERASEBKGND` 返回 1 跳过黑色背景刷；Base 公共 API 与事件语义不变（`Moved`/`Resized` 仍入队，拖动结束后由主循环处理）。
- 验证：MSVC Debug/Release 构建通过，`ctest --preset msvc-x64-debug|release` 2/2 通过；Web 构建通过、`ctest --preset web` 1/1 通过（5.75 s）；Demo Debug/Release 运行输出 60 FPS，并用脚本向窗口投递 `WM_ENTERSIZEMOVE` / `WM_SIZE` / `WM_EXITSIZEMOVE` / `WM_CLOSE` 冒烟通过；真实鼠标拖动路径待人工确认。

### 1.12 Web 窗口修复：最小外壳 / 视口缩放 / 全屏 / resize (2026-12-19)

> 仅修复 Web 窗口问题（去掉 emcc 默认模板窗口、视口缩放、全屏与退出全屏显示、resize）；**未接入 WebGPU**（用户澄清未要求 WebGPU 导出，`CaeliverseRHI` 与 Web 构建选项保持不变）。

- **去掉 emcc 默认模板 UI**：
  - 新增 `CaeliverseBase/assets/web_shell.html`：仅含 `<canvas id="canvas" tabindex="0">`、必要样式与 `Module` 配置（`canvas` 关联、`print/printErr` 写 console、静默 `setStatus`），无 logo/`#status`/`#controls`/`<textarea id="output">`/`emscripten_border`。
  - 新增 `cmake/CaeliverseEmscripten.cmake`：校验 shell 存在；`caeliverse_configure_emscripten_shell(<target>)` 追加 `--shell-file=<abs>`。`CaeliverseBase/CMakeLists.txt` 在 Emscripten 下 `include(...)` 并在 `caeliverse_configure_software_scene()` 中为所有示例/测试目标调用（`CaeliverseWindowDemo`、`CaeliverseBaseWebTests`）。
  - 默认 shell 的 Fullscreen 按钮走旧 `Module.requestFullscreen`（`libbrowser.js` 包装 div），与 Base 直接 `canvas.requestFullscreen()` 冲突导致全屏黑屏；移除后全屏入口为 Demo 的 F11 / 宿主调用 `Window::SetFullscreen`。
- **视口缩放与 resize**：
  - `WebWindow.cpp` 新增 `CaeliverseWebInstallLayoutObservers` / `CaeliverseWebDisposeLayoutObservers`：`ResizeObserver` 监听 canvas 布局尺寸，`matchMedia('(resolution: Xdppx)')` 监听 DPR，触发时派发合成 `window resize` 复用 `ResizeCallback → SyncMetrics(true)`；`CloseNative` 先断开观察器。
  - `Pump()` 增加 DPR 兜底：每次事件轮询比较 `devicePixelRatio` 与 `_state._scale`，不同则 `SyncMetrics(true)`（修复仅改 DPR 不派发 `resize`/媒体查询事件的场景；已在无头 Edge + CDP 复现并验证修复）。
  - 统一映射：逻辑尺寸 = canvas CSS 像素，`scale = devicePixelRatio`，帧缓冲 = `round(CSS × DPR)`；仅尺寸变化发 `Resized`，DPR 变化优先发 `ScaleChanged`；指针仍为相对 canvas 的逻辑坐标（`clientX/Y - rect.left/top`）。
  - `window_demo.cpp`（Emscripten）：`CaeliverseDemoFillViewport` 在窗口创建后把 canvas 内联宽高设为 `100vw/100vh` 并触发一次 resize；`PollAndHandle` 返回是否遇到 `Resized`/`ScaleChanged`，`Tick` 以此强制 `RenderSoftwareFrame(force=true)`（尺寸变化自动重建帧缓冲）；`PresentSoftwareScene` 失败改为向 `stderr` 提示一次，不再静默吞掉。
- **全屏 / 退出全屏显示**：
  - `emscripten_request_fullscreen("#canvas", …)` 直接对 canvas 元素请求全屏（`document.fullscreenElement === canvas`）；`HandleFullscreenChange` 进入时保存 canvas 内联宽高并设 `100vw/100vh`，退出恢复原值，随后 `SyncMetrics(true)` 上报 `Resized`/`ScaleChanged`；改 `canvas.width/height` 会清空画布，宿主按新尺寸重绘后即恢复画面（Demo 强制重绘 + 重建帧缓冲）。
- **测试与验证**：
  - `tests/web/web_tests.cpp` 新增/扩充：`web: minimal shell (no emcc toolbar) + layout observers`（无遗留 UI、观察器安装/关闭断开）、`web: layout resize / DPR mapping / pointer logical coords`（DPR 1↔2、CSS 尺寸变化、`Resized`/`ScaleChanged` 字段、canvas 后备尺寸、指针逻辑坐标、无变化不重复上报）、仅 DPR 变化无事件时的 `Pump` 兜底、全屏进入/退出后按新尺寸重绘/呈现并校对像素、`SetSize` 重建画布后旧帧拒绝与新尺寸重绘呈现。
  - `ctest --preset web`：14 个用例 / 540 项断言全部通过。
  - 无头 Edge 实测 Demo：640×360 与 900×500 视口截图均只显示 canvas（无模板 UI）、软件场景正常绘制；CDP `Emulation.setDeviceMetricsOverride` 连续改视口/DPR：canvas CSS 始终等于视口、buffer = CSS × DPR（含 500×300@1 → @2 仅 DPR 变化，buffer 500×300 → 1000×600）；CDP 真实 `requestFullscreen`/`exitFullscreen` 成功且退出后尺寸恢复。
  - 待人工确认：真实浏览器 F11 手势全屏、Esc 退出、不同显示器间拖动 DPR 切换；真实触摸/输入法仍不在本轮范围。

## 2. 当前环境

- Windows，CMake 4.5.1，Visual Studio 18 2026 BuildTools，MSVC 14.52（`/std:c++latest` 下 `__cplusplus = 202400L`）。
- Android SDK 已装（仅 SDK），**没有 NDK、没有 JDK**，因此 Android 后端尚未编译验证。
- WebGPU 依赖 wgpu-native v29.0.1.1 预编译包（`build/msvc-x64/_deps/wgpu-native/` 缓存，已加入 `.gitignore` 覆盖的 `build/`），无需额外 SDK。
- Emscripten SDK 位于 `C:\Users\24081\Documents\emsdk`（Emscripten 7.0.5，`emcc/em++/emcmake`、Node 24.19.0、Python 3.13.3）；本机无系统 `ninja` 于 PATH，Web 配置使用 VS BuildTools 自带的 Ninja 路径并指定 `-DCMAKE_MAKE_PROGRAM`（`cmake --preset web` 同样适用）；无头浏览器使用 `C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe`。
- 构建预设：`cmake --preset msvc-x64`、`cmake --build --preset msvc-x64-debug|release`、`ctest --preset msvc-x64-debug|release`；Web：`cmake --preset web`（需 `EMSDK` 环境变量）、`cmake --build --preset web`、`ctest --preset web`。

## 3. 尚未完成

- 平台后端验证：X11/Wayland、macOS、Android、iOS 代码已实现并接入 CMake，但均未在对应平台编译/运行验证（Web 已实现并通过无头 Edge 自动化测试）。
- 软件渲染场景的呈现层：仅 Win32（GDI）与 Web（canvas 2D）实现；X11/Wayland/macOS/Android/iOS 走 `software_present_stub.cpp` 返回 `false`，未实现各平台呈现，也没有对应平台测试环境。
- Web 后端限制：无 IME 预编辑；单页建议单窗口；全屏需用户手势（本轮已支持真实 canvas 全屏与退出恢复显示，待人工手势确认）；`Minimize/Maximize` no-op、无 `Moved`；触摸压力恒 0；未支持 `-pthread` 构建；浏览器端 WebGPU 未接入（`CaeliverseRHI` 在 Emscripten 下跳过；本轮需求未包含 WebGPU）；其余第三方库未适配 Emscripten（`CAELIVERSE_BUILD_THIRDPARTY` 默认 OFF，仅 FreeType 在需要软件渲染时按需单独构建）。
- Android：`platform/android/` Gradle 工程与 APK 外壳尚未创建；IME/软键盘（`InputConnection`）桥接未实现。
- 非 Win32 平台 IME：全部暂缓（仅普通键盘文本）；X11 触摸 (XInput2) 未接入；Wayland 的 text-input / fractional-scale / xdg-decoration 未实现。
- IME（Win32）：仅验证了消息路径与上屏路径；真实中文输入法组合、候选窗跟随光标未验证/未实现；TSF 替代 IMM32 未做。
- 其他窗口能力：无边框拖拽/边缘缩放、剪贴板、文件拖放、多显示器、光标形状等。
- RHI：`CaeliverseRHI` 目前只有 WebGPU 设备 / 交换链 / 单色清屏帧循环；纹理、缓冲、采样器、管线、绑定组、绘制命令、帧内自定义 render pass、MSAA、设备丢失处理均未实现。macOS/iOS WebGPU surface 缺 `CAMetalLayer` 适配层，Android/iOS 下模块未构建，Linux X11/Wayland 与 Android 的 surface 分支未编译验证。
- 2D 绘制层（GPUI 概念、retained + 脏矩形、FreeType、插值算法）尚未开始；FreeType 已作为子模块与 `Caeliverse::Freetype` 目标就绪，目前只被软件渲染场景/测试使用。

### Web 窗口问题修复状态（2026-12-19）

用户反馈的 Web 窗口问题（去掉 emcc 默认模板窗口/工具条、视口缩放与 DPR 映射、全屏与退出全屏显示、浏览器 resize 无效）已在 §1.12 全部修复；`ctest --preset web`（14 用例 / 540 断言）通过，并用无头 Edge 截图与 CDP 动态视口/DPR/全屏验证。
WebGPU 导出到 Web **不在本次范围**（用户澄清未要求接入 WebGPU）：`CaeliverseRHI` 仍仅桌面 wgpu-native，Web 构建 `CAELIVERSE_BUILD_RHI` 默认 OFF、`CaeliverseRHI/CMakeLists.txt` 在 `EMSCRIPTEN` 下跳过。

## 4. 建议的下一步

1. 确认 2D 绘制层方案（GPUI 概念、retained/dirty-rect、FreeType、插值算法）及其所需的 RHI 绘制接口（纹理/图集、缓冲、管线、绑定组、帧内 render pass），再在当前 `CaeliverseRHI` 上扩展。
2. 在各自平台环境编译验证窗口后端：Linux (X11/Wayland) → macOS → 装了 NDK 的 Android → iOS，并补对应平台测试；同时补 WebGPU 的 macOS/iOS `CAMetalLayer` 适配层与 Android/iOS wgpu-native 打包。
3. 再按需补非 Win32 平台 IME，以及 Web 端多线程构建 / 其余第三方库适配（浏览器 WebGPU 接入不在当前需求内，如需再做另开任务）。
4. 按“先读 `API.md` → 改代码 → 同步文档 → 构建测试”的流程继续迭代，不自动提交。
