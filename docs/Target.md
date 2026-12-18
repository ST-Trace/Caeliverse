# Caeliverse 目标与设计约定

> 本文记录项目阶段性目标、已经拍板的设计决策和硬性约束。进度看 `Current.md`，未决/踩坑看 `Question.md`，跨平台细节看 `portability.md`。

## 1. 项目定位

- 自研游戏引擎，目标是在一套统一的 C++ 代码上跨平台运行：桌面端（Windows / macOS / Linux / FreeBSD 等类 Unix）、移动端（Android / iOS）以及 Web。
- 当前阶段只做**基础层**，不包含渲染器、输入映射（Action/按键绑定）、UI 和资源系统。
- 第三方依赖统一放在根目录 `thirdparty/` 下，以 git submodule 固定在稳定 release tag，由 `thirdparty/CMakeLists.txt` 统一接入（清单与 target 见 `thirdparty/README.md`）；自写 CMake 模块放 `cmake/`。
- **例外**：WebGPU 实现 **wgpu-native** 不以 git submodule 引入，也不引入 Dawn / webgpu-headers；由 `cmake/FindWGPUNative.cmake` 固定版本（`v29.0.1.1`）按需下载预编译包到构建目录或使用 `WGPUNative_ROOT`，详见 `CaeliverseRHI/API.md`。

## 2. 技术基线

- **构建**：CMake，最低版本 4.0，使用 `CMakePresets.json` 提供 `msvc-x64` 配置预设与 Debug/Release 构建预设。
- **语言标准**：C++26。
  - MSVC 在 CMake 中还没有 `CXX26` 方言映射，因此根 `CMakeLists.txt` 对 MSVC 直接加 `/std:c++latest` 和 `/utf-8`；其他编译器走 `CMAKE_CXX_STANDARD 26`。
  - MSVC 工具集要求 latest：预设用 `Visual Studio 18 2026` 生成器 + `v145`（本机为 VS 2026 BuildTools，MSVC 19.52，`__cplusplus == 202400L`）。
- **目录约定**：

```
Caeliverse/
├── CMakeLists.txt            # 根项目
├── CMakePresets.json         # msvc-x64 配置/构建预设
├── cmake/                    # 自写 CMake 模块（FindZLIB.cmake 等）
├── thirdparty/               # 第三方依赖 git submodule + CMakeLists.txt（见 thirdparty/README.md）
├── docs/                     # 目标 / 进度 / 问题 / 规范 / 移植设计
├── CaeliverseBase/           # 跨平台基础层子项目
│   ├── CMakeLists.txt
│   ├── API.md                # 公共 API 权威文档（输入/返回/用途/行为）
│   ├── include/Caeliverse/Base/   # 公共 API 头文件（零平台类型）
│   ├── src/shared/                # 平台无关实现
│   ├── src/platform/<platform>/   # 各平台后端
│   ├── examples/                  # 示例
│   └── tests/                     # 自动化测试
└── CaeliverseRHI/            # RHI 图形设备层子项目（当前 WebGPU / wgpu-native）
    ├── CMakeLists.txt
    ├── API.md                # 公共 API 与 wgpu-native 接入权威文档
    ├── include/Caeliverse/RHI/  # 公共 API 头（Device / ClearColor / DeviceDesc）
    ├── src/webgpu/              # WebGPU 后端实现
    ├── examples/                # CaeliverseWebGPUDemo
    └── tests/                   # CaeliverseRHITests
```

- 根构建产出统一输出到 `build/<preset>/bin` 与 `lib`；开关 `CAELIVERSE_BUILD_EXAMPLES`、`CAELIVERSE_BUILD_TESTS` 默认开启；`CAELIVERSE_BUILD_RHI`、`CAELIVERSE_BUILD_THIRDPARTY` 默认开启，但在 Emscripten 下默认关闭（Web 构建当前只编 `CaeliverseBase` 的 Web 窗口后端，第三方库与浏览器端 WebGPU 尚未适配）。
- 公共命名：CMake 目标 `CaeliverseBase`，别名 `Caeliverse::Base`，API 命名空间 `Caeliverse::Base`；CMake 目标 `CaeliverseRHI`，别名 `Caeliverse::RHI`，API 命名空间 `Caeliverse::RHI`。
- 代码规范：类与函数使用大驼峰（PascalCase），私有数据成员使用 `_` + 小驼峰；详见 `docs/Conventions.md`。
- 模块文档：每个大模块根目录必须放置 `API.md`，严格记录所有公共函数的输入、返回值、用途和行为，以文档驱动维护，避免项目扩大后上下文超限；详见 `docs/Conventions.md`。
- README 使用英文，其余文档使用中文。

## 3. CaeliverseBase 职责边界

**只做操作系统适配层**：

- 窗口创建 / 销毁 / 显示隐藏 / 最小化最大化还原 / 全屏 / 尺寸标题；
- 非阻塞事件轮询与事件队列；
- 鼠标、键盘物理键码（与输入法和布局无关）、滚轮、进出；
- 文本输入与 IME（预编辑串、提交串、光标位置、输入开关）；
- 向渲染层交付**原生 GPU 句柄**（`NativeWindowHandle`）。

**明确不做**：

- 不链接、不封装任何图形库；不实现软件渲染或像素提交；
- 不包含渲染器 / RHI，不包含输入映射、UI；
- 不阻塞事件循环——`pollEvent` 只是非阻塞地取事件，上层可自由决定是否 `wait` 或自己用 `postEmptyEvent` 之类机制唤醒（唤醒接口尚未设计）。

### 3.1 跨平台调用风格

- 调用方只写一套代码（`#include <Caeliverse/Base/Base.hpp>`），不出现平台 `#ifdef`、不出现平台类型；平台细节全部封装在 `.cpp` 后面。
- `Window` 是只能移动的 RAII 对象，`Window::Create()` 返回 `Result<Window>`（`std::expected<Window, Error>`），边界不抛异常。
- `EVENT` 为统一的值语义结构，按 `type` 读取字段；不引入堆分配。
- 所有窗口操作与事件轮询固定在同一个 UI 线程（macOS 尤其要求主线程）。
- 坐标约定：逻辑尺寸与坐标用 DIP（`width/height/x/y`），物理像素用 `pixelWidth/pixelHeight`，`物理 = 逻辑 * scale`（96 DPI = 1.0）。

### 3.2 原生句柄与图形 API 目标

`NativeWindowHandle { platform, window, display, windowId }` 是 Base 与渲染层之间唯一的窗口/表面交接点：

- **OpenGL**：Win32 用 `GetDC(HWND)` + WGL；macOS 用 `NSOpenGLContext` + NSView；Linux 用 GLX/EGL。
- **Vulkan**：Win32 `VkWin32SurfaceCreateInfoKHR`；Android `VkAndroidSurfaceCreateInfoKHR`；macOS 经 **MoltenVK**（Vulkan → Metal）；Linux X11/Wayland 各自 surface 扩展。
- **OpenGL ES**：走 Google **ANGLE**（EGL + 原生窗口），属于 RHI/第三方能力，Base 只提供句柄。
- **WebGPU**：**必须支持**；桌面/移动端已确定使用 **wgpu-native**（`v29.0.1.1`，非 submodule）作为 WebGPU 实现，由 `CaeliverseRHI` 封装；Web 端路线为浏览器 `navigator.gpu`（尚未接入，Emscripten 下跳过 `CaeliverseRHI`）。桌面 surface source：Win32 `WGPUSurfaceSourceWindowsHWND`（已验证）、X11 `...XlibWindow` / Wayland `...WaylandSurface`（代码已写未验证）；Android `...AndroidNativeWindow`（代码已写，模块暂未构建）；macOS / iOS 需要 `...MetalLayer`（尚缺 CAMetalLayer 适配层）。
- **Metal**：原生后端可先不做；需要时用 MoltenVK 或后续补原生 `CAMetalLayer`。
- 平台 `#ifdef` 只允许出现在 RHI 的 surface 适配函数里，不允许进入游戏层代码。
- 移动端只有一个全屏窗口（忽略尺寸、装饰、可缩放），但桌面端事件语义必须完整，重点在桌面事件。
- Web (Emscripten) 后端已实现（`src/platform/web/WebWindow.cpp`）：窗口是页面中的 `<canvas>`，主循环必须由 `emscripten_set_main_loop` 驱动；公共 API 与桌面端一致，无 IME 预编辑。（2026-12-18）

### 3.3 Linux 后端目标（Wayland 必须，兼容 X11）

- **Wayland 必须支持**，作为现代 Linux 桌面（GNOME/KDE 等）的默认主会话；**同时兼容 X11（X Window）**，两个后端共用同一套公共 API 与事件语义。
- 运行时按 `XDG_SESSION_TYPE`（或 `WAYLAND_DISPLAY` / `DISPLAY` 可用性）选择后端，不要求用户改代码；游戏层不出现任何后端 `#ifdef`。同一目标 `CaeliverseBase` 内由 `src/platform/linux/` 下的 `WaylandWindow.cpp` 与 `X11Window.cpp` 实现，`LinuxDispatch.cpp` 负责选择与回落；FreeBSD 等类 Unix 系统共用这两套后端。
- **Wayland 后端**：xdg-shell（窗口创建、全屏/最大化/最小化、配置与尺寸变更）；`wl_seat` 处理指针/键盘/触摸；`text-input-v3`（及 input-method）处理 IME 预编辑/提交/光标矩形；读取 `wl_output` 的 scale 及 `wp_fractional_scale_v1`（分数缩放）计算逻辑/物理尺寸；窗口装饰通过 xdg-decoration 或客户端自绘（默认服务端装饰优先）。
- **X11 后端**：Xlib 或 xcb；EWMH/ICCCM 处理全屏/最大化/状态与 `_NET_WM_SYNC_REQUEST`；XKB 提供物理键码与修饰键；XIM 处理 IME。
- 原生句柄：Wayland 为 `wl_display*` + `wl_surface*`；X11 为 `Display*` + `Window`(XID)。渲染侧分别对应 Vulkan `VkWaylandSurfaceCreateInfoKHR` / `VkXlibSurfaceCreateInfoKHR`（或 `VkXcbSurfaceCreateInfoKHR`）、OpenGL EGL（Wayland）/ GLX 或 EGL（X11）、WebGPU 的 Wayland/Xlib surface source。
- 降级：Wayland 后端未覆盖或运行在 XWayland 下时，可回落到 X11 后端（通过 `DISPLAY` 连接 XWayland），但 XWayland 仅作兜底，不作为替代 Wayland 的方案。

## 4. Android APK 导出目标

- **基本事实**：NDK/CMake 只是编译原生库（`.so`）；APK 还需要 `AndroidManifest.xml`、入口 Activity 壳和 Gradle（或手动 aapt2/签名）打包。**Activity 类型不由 CMake 决定**：入口 Activity 写在 manifest，类来自 app 模块源码或依赖库；CMake 只能选择编译哪份 native glue 源码。
- **外壳可插拔，Base 不绑定 Activity**：CaeliverseBase Android 后端只暴露原生 surface/生命周期/输入接口，由 app 壳翻译。可选：① 自写标准 `Activity` + `SurfaceView` + JNI（零 AndroidX 依赖，IME 完全可控，类似 SDL）；② 系统 `NativeActivity` + `android_native_app_glue`（纯 NDK、无 Java 代码，但 IME 弱）；③ Jetpack **GameActivity**（`androidx.games:games-activity`，Google 推荐给新 C++ 游戏，内置 `GameTextInput`，非强制）。默认选型待定。
- 目录约定：`platform/android/` 放 Gradle 工程、manifest 与外壳；`CaeliverseBase/src/platform/android/` 放 `ALooper` 非阻塞轮询、`APP_CMD_*` 生命周期映射、`AInputEvent` 与 IME 桥接；`CaeliverseBase` 作为静态库链接进 `libmain.so` 打进 APK。
- 生命周期变化映射为跨平台事件：`SurfaceLost` / `SurfaceRestored`（原生表面失效与重建，渲染层据此释放/重建 surface/交换链）。
- 打包流程：`assembleDebug` → debug APK；配置签名后 `assembleRelease` → APK，`bundleRelease` → AAB。详细设计见 `docs/portability.md`。

## 5. 仓库策略

- **`CaeliverseBase` 暂时不独立成仓库**，保留在主仓库子目录中。
- 但始终按“随时可以拆出去”的标准维护：自带独立 `CMakeLists.txt`、独立 `include/Caeliverse/Base` 根、别名 `Caeliverse::Base`，且不反向依赖引擎其他模块。
- 真正需要拆分的时机：其他项目也要使用它、出现外部贡献者、或 CI/构建需要解耦。届时用 `git subtree split` 导出即可；在此之前不引入 submodule。

## 6. 协作与文档驱动

- 目标：AI / 协作者仅阅读少量文档即可安全修改代码。推荐入口：`README.md` → `docs/Current.md` → `docs/Question.md` → 模块 `API.md`（`CaeliverseBase/API.md`）→ `docs/Conventions.md`。
- 修改公共 API 或可观察行为时，同一次改动内同步更新对应 `API.md` 与进度 / 问题文档。
- 代码规范（大驼峰函数 / 类、私有成员 `_` + 小驼峰、模块 API 文档要求）与 Git 提交约定（SSH 远程、不要每次改动都自动提交）统一记录在 `docs/Conventions.md`。

## 7. 现阶段非目标

- 渲染器、2D 绘制层、窗口内软件绘制；RHI 目前只有 WebGPU 设备、交换链与清屏帧循环的初版，纹理/缓冲/管线/绑定组/绘制命令尚未开始。
- 无边框窗口拖拽/边缘缩放命中、触摸扩展、剪贴板、文件拖放、多显示器枚举、光标形状。
- 原生 Metal 后端、真实中文输入法的候选窗跟随（后续做）。
