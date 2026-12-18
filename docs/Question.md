# Caeliverse 问题与未完成事项

> 记录待决问题、已解决的坑和已知限制。最后更新：2026-12-19。

## 1. 待用户决策

| # | 问题 | 选项 / 影响 |
|---|---|---|
| Q1 | **WebGPU 绑定选哪个** | **已确定**：wgpu-native（Rust 版 wgpu 的 C API，`webgpu.h`），固定 `v29.0.1.1`。**不作为 git submodule，也不引入 Dawn / webgpu-headers**：`cmake/FindWGPUNative.cmake` 优先用 `WGPUNative_ROOT`，否则自动下载官方预编译 zip 到 `build/<preset>/_deps/wgpu-native/`（SHA256 校验，不入库）。详见 `CaeliverseRHI/API.md`。 |
| Q2 | **macOS 的 Metal 路线** | 先不写原生 Metal，只走 MoltenVK（Vulkan → Metal）；或同时做原生 Metal（NSView/CAMetalLayer）。当前倾向先靠 MoltenVK，与用户“metal 可以先不写”一致。 |
| Q3 | ~~**Linux 后端范围**~~ | **已确定**：Wayland 必须支持，同时兼容 X11（X Window）；运行时按会话选择后端。详见 `docs/Target.md` §3.3。不再作为待决项。 |
| Q4 | **平台验证顺序** | 6 个窗口后端代码均已接入。Win32（MSVC）与 Web（Emscripten 7.0.5 + 无头 Edge 页面内自动化测试）已验证；X11/Wayland、macOS、Android、iOS 尚未在对应环境编译验证。 |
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
- **平台后端验证**：X11、Wayland、macOS、Android、iOS 后端代码已完成并接入 CMake，但本机缺 Linux/macOS/NDK 工具链，**均未编译/运行验证**。Web（Emscripten）已实现并通过无头 Edge 自动化测试（`CaeliverseBase.Web`），但仅覆盖合成 DOM 事件，真实用户手势/触摸硬件未人工验证。
- **软件渲染场景（CPU FreeType + 呈现）**：`CaeliverseBase/examples/software_scene.*` 已实现时间轴与 FreeType 渲染，并在 Win32 与 Web 的窗口测试及 Demo 中验证；X11/Wayland/macOS/Android/iOS 的 `PresentSoftwareScene` 由 `software_present_stub.cpp` 返回 `false`，未实现对应呈现。软件渲染仅用于测试/演示，不是引擎渲染路径。
- **Web (Emscripten) 限制**：
  - 无 IME 预编辑（不产生 `CompositionUpdated`）；`TextInput` 仅来自 `KeyboardEvent.key` 的单个可打印标量，`SetTextInputEnabled` 仅保存开关。
  - 键盘 / `focus` / `blur` / `resize` 监听注册在 `window` 上：**一个页面只应创建一个 Web 窗口**，否则这些事件会同时投递给多个窗口（鼠标 `mousedown`/滚轮/触摸绑定各自 canvas）。后续如需多窗口需改为按 `document.activeElement` / pointer capture 路由。
  - 全屏受浏览器用户手势限制：`SetFullscreen(true)` 通过 `emscripten_request_fullscreen(selector, true)` 排队到下一次用户交互，实际进入/退出以 `fullscreenchange` 为准；无头测试用模拟 `document.fullscreenElement` + `fullscreenchange` 验证状态与尺寸恢复，真实 `requestFullscreen`/Esc 退出尚未人工验证。
  - `Minimize` / `Maximize` 无法由脚本操作顶层窗口（no-op，`IsMinimized/IsMaximized` 恒 false）；无 `Moved`、`SurfaceLost`/`SurfaceRestored`；触摸 `pressure` 恒 0（HTML5 Touch 无压力）；`SetSize` 直接改 canvas CSS 尺寸，用户浏览器缩放改变 `devicePixelRatio` 时需有 resize 事件或操作触发 `SyncMetrics` 才上报 `ScaleChanged`。
  - 未支持 `-pthread` 共享内存多线程构建；`CAELIVERSE_BUILD_THIRDPARTY` 与 `CAELIVERSE_BUILD_RHI` 在 Emscripten 下默认关闭（其余第三方库未适配、浏览器端 WebGPU 未接入，`CaeliverseRHI` 在 `EMSCRIPTEN` 下跳过；FreeType 仅在需要软件渲染场景时按需单独构建，产物带 `.data` 字体包）。
  - 2026-12-19 用户实测 Web Demo 反馈的浏览器缩放、全屏黑屏/退出丢画面、resize 无效、emcc 默认 HTML 外壳 UI、WebGPU 导出问题，见 §5「下次修改计划」。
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
  - 触摸事件已有公共事件类型（`TouchBegan/Moved/Ended/Cancelled`），Wayland/Android/iOS/macOS（触控板近似）/Web 已发；X11 暂未接入 XInput2。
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
| Web 后端 `Key::AltRight` 编译失败 | `KeyCode.hpp` 枚举名是 `LeftAlt` / `RightAlt`（`Key::AltRight` 不存在） | 修正 `WebWindow.cpp` 的 DOM code 映射为 `Key::RightAlt` |
| 拖出 canvas 时 `MouseMoved.delta` 为 0 | `HandleMouseMove` 离开 canvas 时无条件重置 `_hasMousePos=false`，即使按键仍按下 | 仅当 `_mouseButtons == 0` 才重置基准；按键按下时保留基准继续上报（测试断言 delta=275） |
| Web 全屏后 canvas 不铺满屏幕 | `emscripten_request_fullscreen` 默认策略 (`CANVAS_SCALE_NONE`) 不改变 canvas CSS 尺寸；`Canvas` 内联宽高保持不变 | 进入全屏时 `CaeliverseWebSetCanvasFullscreenSize` 暂存内联宽高并设为 `100vw/100vh`，退出恢复，再 `SyncMetrics(true)` 上报 `Resized`/`ScaleChanged` |
| 无头 Edge `--dump-dom` 看不到测试失败详情 | 测试只把汇总写入 DOM，`std::printf` 只进页面控制台 | 测试改用 doctest 后由自定义 `main()` 用 `std::ostringstream` 捕获 `doctest::Context` 输出，最终 `TestReportResult` 把完整输出（含失败断言详情）写进 `<pre id="caeliverse-test-result">` |
| 浏览器测试页无法用 `file://` 加载 wasm | Chromium 禁止 `file://` 下 `fetch` `.wasm` | `tests/web/run_web_tests.py` 用本地随机端口 HTTP 服务 + 无头浏览器 `--dump-dom`，解析 `data-ok` |
| Emscripten 下 `CAELIVERSE_BUILD_RHI` 默认应为 OFF 却为 ON | `option(CAELIVERSE_BUILD_RHI ... ON)` 写在 `if(EMSCRIPTEN)` 之前，`option()` 不覆盖已存在的 cache 条目 | 根 `CMakeLists.txt` 先用 `if(EMSCRIPTEN) ... else() ... endif()` 按平台决定所有平台相关默认值，再统一 `option()`；并新增 `CAELIVERSE_BUILD_THIRDPARTY` 控制 `add_subdirectory(thirdparty)` |
| 子项目内部开关泄漏到工程 `CMakeCache.txt`（`PNG_TESTS`、`ZLIB_COMPAT`、`JPH_USE_DX12`、`ENABLE_INSTALL`、`DOCTEST_WITH_TESTS`、`QUILL_BUILD_TESTS`、`glaze_INSTALL` 等） | 子项目 `option()` / 自身 CMake 直接写入共享 cache | `thirdparty/CMakeLists.txt` 在引入子项目前 `caeliverse_thirdparty_cache_begin()` 快照全部 `CACHE_VARIABLES`（类型+值），末尾 `caeliverse_thirdparty_cache_end()` 恢复被改写的已有条目、`unset(... CACHE)` 删除新建条目；已验证新 cache 中不再出现泄漏变量 |
| FreeType 在 Emscripten 精简构建（`CAELIVERSE_BUILD_THIRDPARTY=OFF`）下找不到目标 | FreeType 原接在 `thirdparty/CMakeLists.txt` 内，而该文件在 Web 构建中不参与 | 抽出 `cmake/CaeliverseFreetype.cmake`（已存在 `Caeliverse::Freetype` 时 `return()`），`thirdparty/CMakeLists.txt` 与 `CaeliverseBase/CMakeLists.txt` 共用；字体用 `--preload-file=<abs>@/software_scene_font.ttf` 打包进 `.data` |
| doctest 报 `Expression Too Complex Please Rewrite As Binary Comparison!` | doctest 的表达式分解不接受 `&&`/`||` 等复合表达式（`DOCTEST_CONFIG_SUPER_FAST_ASSERTS` 也不会移除分解） | 复合条件加括号写 `CHECK((a && b))` / `CHECK_MESSAGE((...), msg)`，或拆成多条断言；Web 测试在包含 doctest 后重定义 `CHECK(...)` 为 `DOCTEST_CHECK((__VA_ARGS__))` |
| Emscripten 下 doctest 的 `REQUIRE` 失败不中止用例 | Emscripten 默认禁用 C++ 异常，`DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS` 下 `REQUIRE` 仅记录失败 | 前置条件不满足时用例提前 `return`（如 `CheckSoftwareSceneFrame` 开头的参数检查） |
| MSVC 编译 doctest 测试报 `C2589 '(' : illegal token on right side of '::'` / 找不到 `CheckSoftwareScene*` | doctest 头间接包含 `<windows.h>`，其 `min`/`max` 宏破坏 `std::min/max` 与 `<algorithm>` | 测试源文件在包含 doctest / `windows.h` 前 `#define NOMINMAX`（`API.md` 已注明调用方不再依赖 `IsMinimized`/`IsMaximized` 宏） |
| Emscripten 编译 FreeType 出现 `-Wunsequenced-volatile` 警告 | FreeType 上游 `ttcmap.c` 等代码写法 | 仅警告不影响构建与测试；不改子模块源码 |
| 软件渲染示例 `PresentSoftwareScene` 触发 MSVC C4834 warning | `PresentSoftwareScene` 标了 `[[nodiscard]]`，示例里丢弃返回值 | 示例中显式 `(void)PresentSoftwareScene(...)`，失败只打印一次错误 |
| 软件渲染 Demo 帧率过低（低于 30 FPS） | 每帧 `FT_Init_FreeType` + `FT_New_Face` + 重测/重光栅化全部字形；Win32 呈现每帧新分配并清零 3.7 MB BGRA `vector` 后 `StretchDIBits`（本机实测该路径 10–200 ms 波动）；主循环 `sleep_for(1ms)` 被 Windows 默认 ~15.6 ms 休眠粒度拖到 ~30 FPS 上限 | 新增 `SoftwareSceneRenderer` 缓存 FreeType/face/参考字宽/当前字号字形；背景按 32 位填充、字内 `alpha==0/255` 快速路径；Win32 改为线程内复用 32bpp DIB Section + `BitBlt`（present ~2 ms Release / ~5 ms Debug）；Web 缓存 context/`ImageData`；主循环 16.667 ms 节拍 + Win32 `timeBeginPeriod(1)` + 14 ms 节流；实测 Debug/Release 均约 60 FPS |
| 拖动/缩放 Win32 窗口时黑屏、画面停止计算 | Windows 在拖动标题栏/边框时由 `DefWindowProc` 进入系统模态循环（`WM_ENTERSIZEMOVE`），应用主循环阻塞在 `DispatchMessage` 内不再出帧；窗口类 `hbrBackground=BLACK_BRUSH` 在重绘时擦黑 | 示例层子类化 HWND（转发原窗口过程）：`WM_ENTERSIZEMOVE` 启 10 ms 定时器在模态循环内持续渲染/呈现、`WM_EXITSIZEMOVE` 停表补帧、`WM_SIZE` 先让 Base 更新入队再重绘、`WM_PAINT` 后 `ValidateRect` 并重绘、`WM_ERASEBKGND` 返回 1 跳过黑刷；Base 公共 API/事件语义不变。GLFW 同类问题靠 refresh callback 在模态循环内重绘，SDL 表面也需在 `WM_PAINT` 重贴 |
| Win32 窗口拖动期间 `Moved`/`Resized` 事件会积压 | 模态循环内 Base 窗口过程仍同步更新尺寸并把事件入队，但主循环无法 `PollEvent` | 事件只入队不丢；模态循环结束返回后主循环按序取出并打印/处理（事件数量多但语义不变） |

## 4. 验证缺口

- Win32 自动化测试只验证消息路径，未在真实中文输入法、不同 DPI 显示器、多显示器、无边框窗口等场景下人工验证。
- 没有测试 `CaeliverseBase` 在非 MSVC 编译器（GCC/Clang）上的构建。
- X11/Wayland/macOS/Android/iOS 后端尚无任何编译或运行验证。
- 新增触摸事件只有平台代码发出，尚无自动化测试覆盖；Web 端的触摸用例通过合成 `TouchEvent`（或等价普通 `Event`）在桌面无头浏览器中验证，未在真实触屏设备验证。
- Web 端：真实用户手势触发 `requestFullscreen` 与 Esc 退出、真实中文/输入法、页面卸载真实 `beforeunload`、多窗口场景（已声明不支持）未人工验证；`CaeliverseBase.Web` 依赖本机 Python3 + Edge/Chrome/Chromium，无浏览器环境会被跳过（CMake 仅在找到 Python3 时注册测试，浏览器由脚本自动探测，可用 `CAELIVERSE_BROWSER` 指定）。
- `CaeliverseRHI`（WebGPU）仅 Windows x64 MSVC 编译/运行验证（设备创建 + 清屏帧循环）；Linux X11/Wayland、Android surface 分支未编译验证，macOS/iOS 未实现；无 GPU/软件适配器的环境会在测试中失败。
- 测试框架统一为 doctest（Win32 11 用例 / 243 断言、Web 12 用例 / 479 断言、RHI WebGPU）；尚未接入 doctest 覆盖率统计。软件渲染场景在 Win32/Web 的测试中已验证，其呈现层在其余平台仅有 stub，且 Demo 的软件场景仅做过数秒冒烟（含无头 Edge），未做长时间运行/视觉人工核对。
- 软件渲染帧率实测基于本机 Windows x64（1280×720，Debug/Release 约 60 FPS）；其他分辨率/低端机/Web 端帧率未系统测量。Win32 拖动/缩放模态循环处理只用脚本投递 `WM_ENTERSIZEMOVE`/`WM_SIZE`/`WM_EXITSIZEMOVE` 冒烟，**尚需人工鼠标拖动确认画面是否持续更新、无黑屏**。
- 2026-12-19 用户实测 Web Demo 发现下列问题（见 §5）：浏览器缩放显示/尺寸不对、全屏黑屏且退出全屏后原画面丢失、resize 完全无效、emcc 默认 HTML 外壳多余 UI、WebGPU 无法导出到 Web。现有 Web 无头测试用合成事件 + 模拟 `fullscreenElement`，未覆盖真实浏览器缩放/全屏 canvas 像素/默认 shell 交互，需补真实或更贴近的回归用例。

## 5. 下次修改计划（2026-12-19 用户反馈，待修复；下次必须改掉）

1. **WebGPU 导出（Emscripten）不可用**：当前 `CAELIVERSE_BUILD_RHI` 在 Emscripten 下默认 OFF，`CaeliverseRHI/CMakeLists.txt` 遇 `EMSCRIPTEN` 直接跳过；`FindWGPUNative.cmake` 只下载桌面预编译包、无 wasm 目标，Web 窗口 `NativeHandle` 是 canvas 选择器，也缺浏览器 `navigator.gpu` / `emscripten_webgpu_*` 的 surface/device 适配。下次需重新评估 Web 端 WebGPU 路线（`-sUSE_WEBGPU`/WebGPU headers，或 wgpu-native 是否提供 wasm 目标），实现 Web surface 适配并让 Web 构建/导出可用。
2. **去掉 emcc 自带工具窗口（默认 HTML shell UI）**：未传 `--shell-file`，产物带 Emscripten 默认外壳：logo 链接、spinner/`#status`、`#controls`（Resize canvas / 锁定鼠标 / Fullscreen 复选框与按钮）、`<textarea id="output">`、`emscripten_border`（已确认 `build/web/bin/CaeliverseWindowDemo.html` 含 `emscripten_logo`、`id=status`、`id=controls`、`id=output`）。下次提供自定义最小 shell（`--shell-file`，仅 canvas 与必要加载脚本），移除全部默认工具 UI，并把全屏入口改由应用自己控制（按键/按钮）。
3. **缩放完全不对**：`WebWindow.cpp` 初始把 canvas CSS 尺寸固定为逻辑尺寸、物理缓冲为 CSS×`devicePixelRatio`；`SyncMetrics` 只在 `window` resize 时触发，没有监听 DPR 变化（浏览器缩放）的机制（如 `matchMedia`/`ResizeObserver`）；鼠标坐标经 `CaeliverseWebClientToCanvas` 用 `clientX - rect.left` 未按 CSS→物理像素比例换算。下次需统一逻辑尺寸 / CSS 尺寸 / 帧缓冲 / DPR 的映射，DPR 变化时发 `ScaleChanged`/`Resized`，指针坐标按比例换算。
4. **全屏黑屏，退出全屏后原画面也没了**：`HandleFullscreenChange` 先调 `CaeliverseWebSetCanvasFullscreenSize` 把 canvas 内联 `style.width/height` 改为 `100vw/100vh`，再 `SyncMetrics(true)` 调 `emscripten_set_canvas_element_size` 改 `canvas.width/height`——改 canvas 像素尺寸会清空画布内容；进入/退出全屏若没有立即重绘或尺寸回退有误就黑屏，退出恢复旧 CSS 尺寸时内容也已被清空。下次需在全屏/退出全屏后同步尺寸并强制重绘（保证帧缓冲匹配新像素尺寸），真实浏览器手势全屏与 Esc 退出人工验证。
5. **resize 完全没用**：canvas 初始 CSS 尺寸是固定像素（Demo 为 1280×720），浏览器窗口/页面 resize 不会改变 canvas CSS 尺寸；`ResizeCallback` 仅调 `SyncMetrics(true)`，只有 `Window::SetSize` 才改 CSS 尺寸；Demo 未处理浏览器窗口变化后的画布自适应。下次需确定 Web resize 语义（例如 canvas 跟随容器/视口自适应，用 `ResizeObserver`/`resize` 事件同步 `SyncMetrics`），确保 `Resized` 事件、帧缓冲重建、软件场景重绘三者同步，并补 Web resize 自动化用例。
- X11/Wayland、macOS、Android、iOS 无测试环境，暂未编写或运行对应测试（`CaeliverseBase` 仅 Win32 与 Web 注册 CTest）。
