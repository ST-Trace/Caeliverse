# CaeliverseBase API 参考

> 模块：`CaeliverseBase/`（CMake 目标 `CaeliverseBase`，别名 `Caeliverse::Base`）。
> 本文档是该模块公共 API 与内部实现契约的权威说明。**修改公共接口或行为时必须同步更新本文件。**
> 当前已接入后端的平台：Windows（Win32，本机已构建测试）、Linux/FreeBSD（X11 + Wayland）、macOS（Cocoa）、Android（NDK android_app）、iOS（UIKit）。
> 除 Win32 外其余后端尚未在对应平台编译/运行验证（本机缺 Linux/macOS/Android NDK 工具链）；Web（Emscripten）尚未实现。完整跨平台设计见 `docs/portability.md`。

## 1. 概述与全局约定

`CaeliverseBase` 只做操作系统适配：窗口生命周期、非阻塞事件、键盘鼠标、文本输入 / IME、向渲染层交付原生 GPU 句柄。它**不链接任何图形库**，不包含渲染、输入映射或 UI。

公共入口头文件：`#include <Caeliverse/Base/Base.hpp>`，命名空间 `Caeliverse::Base`。所有公共头文件均为纯 C++，不出现平台类型或平台头文件。

### 1.1 单位与坐标

- **逻辑单位（DIP）**：`WindowDesc::width/height`、`Window::SetSize`、`Resized/Moved/ScaleChanged/鼠标/滚轮` 事件中的 `width/height/x/y/deltaX/deltaY`，以及 `Width()/Height()`。
- **物理像素**：`width * scale` 四舍五入；用于帧缓冲 / 交换链尺寸；通过 `PixelWidth()/PixelHeight()` 与 `Resized/ScaleChanged` 的 `pixelWidth/pixelHeight` 获取。
- **DPI 缩放**：`Scale()`，96 DPI 对应 `1.0`。窗口跨显示器移动或系统 DPI 变化时发 `ScaleChanged`。
- 鼠标坐标相对客户端区域左上角；`Moved` 的 `x/y` 是窗口左上角在屏幕上的逻辑坐标。
- 移动端约定始终全屏，忽略 `WindowDesc` 的尺寸 / 装饰 / 可缩放。

### 1.2 编码

- 所有文本（`WindowDesc::title`、`SetTitle`、`Event::text`）为 UTF-8。
- `Event::text` 的 `CompositionUpdated::cursor` 是以 UTF-8 **字节**为单位的光标偏移；`Key` 是物理键码，与文本无关。
- Win32 内部使用 UTF-16：转换函数在 `src/shared/Utf.cpp`，非法序列替换为 U+FFFD。

### 1.3 生命周期、线程与错误处理

- `Window` 是只能移动的 RAII 对象。`Create()` 通过 `Result<Window>` 返回；API 边界不使用异常。
- **线程约束**：`Create`、事件轮询、所有窗口操作与析构必须在同一个 UI 线程。Win32 的 `Close()` 在非创建线程上调用时静默返回。
- 被移动后的 `Window` 处于“空”状态：`_impl == nullptr`。所有操作安全 no-op，`PollEvent` 返回 `false`，`PollEvents` 返回空 vector，`ShouldClose()` 返回 `true`，`Scale()` 返回 `1.0f`，其余尺寸 / 状态为 `0/false`，`NativeHandle()` 返回零初始化值。
- 对已关闭（`IsOpen()==false`）但仍持有 `_impl` 的窗口调用窗口操作大多 no-op；状态查询返回关闭时的默认状态；`PollEvent/PollEvents` 仍会取出队列里剩余的事件。
- 所有原生操作失败时安全 no-op（当前接口不返回运行时错误）；只有 `Create` 返回 `Error`。

### 1.4 事件队列语义

- 每个窗口一个 FIFO 事件队列；`PollEvent` / `PollEvents` 先泵一次当前线程的系统消息（窗口仍打开时），然后**非阻塞**取出事件。
- 窗口刚创建时不会推送初始状态事件（`Shown`、`Resized` 等），调用方用 getter 查询初始状态。
- `CloseRequested` 只置 `ShouldClose()` 为真并入队，**不会销毁窗口**；由调用方决定 `Close()` 还是 `SetShouldClose(false)`。
- 事件为值语义结构体 `Event`，无堆分配（`text` 内部字符串除外）。当前无 `WaitEvent` / 线程唤醒 API。

### 1.5 平台后端支持矩阵

| 平台 | 后端源文件 | 窗口系统 / 依赖 | 状态 | 说明 |
|---|---|---|---|---|
| Windows | `src/platform/win32/Win32Window.cpp` | Win32 (`user32` / `gdi32` / `imm32`) | **本机已构建测试** | 完整窗口功能与 IME（IMM32） |
| Linux / FreeBSD 等 | `src/platform/linux/` | Xlib + wayland-client + wayland-protocols (生成 xdg-shell) + xkbcommon + pkg-config | 已实现，未编译验证 | 同时编译 X11 与 Wayland，运行时按 `XDG_SESSION_TYPE` / `WAYLAND_DISPLAY` / `DISPLAY` 选择并互相回落（XWayland 兜底）；FreeBSD 共用这两套后端 |
| macOS | `src/platform/macos/MacWindow.mm` | Cocoa (ARC, Objective-C++) | 已实现，未编译验证 | 自带 NSWindow/NSView，非阻塞事件泵 |
| Android | `src/platform/android/AndroidWindow.cpp` | NDK `android_native_app_glue.h`、`android`、`log` | 已实现，未编译验证 | 必须先在 `android_main` 调 `SetAndroidApp(android_app*)`；窗口由宿主 Activity 提供，恒全屏 |
| iOS | `src/platform/ios/IosWindow.mm` | UIKit (ARC, Objective-C++) | 已实现，未编译验证 | 宿主需有 `UIApplicationDelegate`/Scene，在 UI 线程 `Window::Create`；恒全屏 |
| Web | 未实现 | Emscripten | 计划 | `NativePlatform::Web` 仅预留 |

通用约定与限制（所有非 Win32 后端）：

- **IME 暂缓**：除 Win32 外均未接入系统输入法预编辑（不产生 `CompositionUpdated`）；普通文本仍通过 `TextInput` 上报（X11 `Xutf8LookupString`、Wayland xkb、macOS `NSEvent.characters`、Android `AKeyEvent_getUnicodeChar`、iOS 硬件键盘 `UIKey.characters`）。`SetTextInputEnabled` 仅保存开关状态，不影响普通文本。
- **逻辑单位 / 缩放**：`scale = 物理像素 / 逻辑单位`。Win32 与 X11 以 96 DPI 为 1.0；macOS 以 point 为逻辑单位（`backingScaleFactor`）；iOS 以 point 为逻辑单位（`nativeScale`）；Android 以 dp 为逻辑单位（`density / 160`，注意不是 96 DPI 基准）；Wayland 使用输出整数缩放因子（1、2…，暂不支持分数缩放）。
- **移动端（Android / iOS）**：恒全屏（`IsFullscreen()` 为真），忽略 `WindowDesc` 的尺寸 / 装饰 / 可缩放 / 全屏字段，`SetSize` / `Minimize` / `Maximize` / `SetFullscreen` 为 no-op；`IsVisible()` 反映窗口/表面是否可见。
- **Wayland 协议限制**：`SetSize` 无客户端 resize 请求（no-op，尺寸由合成器 configure 决定）；`Show`/`Hide` 只更新状态与事件（xdg-shell 没有直接 map/unmap 请求，实际显示由渲染层附加 buffer 决定）；`Focus` 不能由客户端请求；`Restore` 无法解除最小化（无 unminimize 请求）；全屏/最大化状态以合成器 `configure` 为准。事件语义其余与 Win32 一致（非阻塞、关闭请求不自动销毁、初始事件丢弃）。
- **X11**：依赖 EWMH 窗口管理器处理全屏/最大化/最小化；触摸暂未接入 XInput2（无 `Touch*` 事件）；`IsVisible` 由 Map/Unmap 跟踪。
- **macOS**：未接入 IME 输入上下文（不能输入中文组合）；触控板触摸 `Touch*` 的坐标为把 `NSTouch` 归一化位置映射到视图尺寸的近似值；`Moved` 使用主屏左上角为原点的全局逻辑坐标。滚轮/精确滚动换算为近似“格”。
- **Android**：`Window::Create` 会等待 `android_app` 收到原生窗口后才返回；表面失效期间 `NativeHandle()` 返回零值；`SurfaceLost` / `SurfaceRestored` 仅在真实 `TERM_WINDOW` / 重新 `INIT_WINDOW` 时发出。键盘/触摸为原生 `AInputEvent`；仅基础鼠标（左键/移动/滚轮）。
- **iOS**：需 iOS 13.4+（硬件键盘 `UIKey`）；无 `SurfaceLost` / `SurfaceRestored`；失焦时对未完成触摸补发 `TouchCancelled`。
- 非 Win32 平台共用 `src/shared/WindowCommon.cpp` 的公共语义实现与 `src/shared/WindowBackend.hpp` 的 `PlatformBackend` 接口；平台差异只出现在 `src/platform/**`。

## 2. 公共类型

### 2.1 Error / ErrorCode / Result（`Error.hpp`）

```cpp
struct Error {
    ErrorCode code = ErrorCode::PlatformFailure;
    std::uint32_t systemCode = 0; // 原生错误码 (Win32: GetLastError()), 0 表示无
    std::string message;          // 人类可读说明 (英文), 不要用于逻辑判断
};
template <typename T> using Result = std::expected<T, Error>;
```

| ErrorCode | 含义 | 典型产生位置 |
|---|---|---|
| `InvalidArgument` | 入参不合法 | `Window::Create`：`width <= 0` 或 `height <= 0`（`systemCode = 0`） |
| `UnsupportedPlatform` | 平台不支持（预留） | 后续平台后端使用 |
| `WindowCreationFailed` | 原生窗口创建失败 | `Window::Create`：`CreateWindowExW` 失败，`systemCode = GetLastError()` |
| `PlatformFailure` | 其他原生调用失败 | `Window::Create`：窗口类注册失败，`systemCode = GetLastError()` |
| `GraphicsInitializationFailed` | 图形设备初始化失败（surface / adapter / device / 交换链配置） | `CaeliverseRHI` 的 `Device::Create`；`systemCode` 为 wgpu 状态枚举值或 0 |

### 2.2 输入枚举与修饰键（`KeyCode.hpp`）

`enum class Key : std::uint16_t`：物理按键码，按 US 布局命名，与操作系统键盘布局 / 输入法无关（AZERTY 键盘上打出 A 的物理键仍上报 `Key::Q` 所在位置对应的 US 名）。

- 字母 `A`–`Z`；数字 `Digit0`–`Digit9`；
- 控制 / 编辑：`Escape, Enter, Tab, Backspace, Space, Insert, Delete, Home, End, PageUp, PageDown, Left, Right, Up, Down`；
- 锁定 / 系统：`CapsLock, ScrollLock, NumLock, PrintScreen, Pause, Menu`；
- 功能键 `F1`–`F24`；
- 符号：`Minus, Equal, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe, Grave, Comma, Period, Slash`；
- 小键盘：`Numpad0`–`Numpad9, NumpadMultiply, NumpadAdd, NumpadSubtract, NumpadDecimal, NumpadDivide, NumpadEnter`；
- 修饰键：`LeftShift, RightShift, LeftControl, RightControl, LeftAlt, RightAlt, LeftSuper, RightSuper`；
- `Unknown = 0`：无法识别，Win32 后端不上报此类按键。

`enum class Modifiers : std::uint8_t`（位掩码）：`None=0, Shift=1<<0, Control=1<<1, Alt=1<<2, Super=1<<3`（Windows/Command 键）, `CapsLock=1<<4, NumLock=1<<5`。

- `Modifiers operator|(Modifiers a, Modifiers b) noexcept`：按位或，返回组合。
- `Modifiers& operator|=(Modifiers& a, Modifiers b) noexcept`：原地组合并返回引用。
- `bool HasModifier(Modifiers set, Modifiers flag) noexcept`：`set` 是否包含 `flag`。用于 `HasModifier(ev.modifiers, Modifiers::Control)`。

`enum class MouseButton : std::uint8_t`：`Unknown=0, Left, Right, Middle, Back, Forward`（后两个为鼠标侧键）。

### 2.3 NativeWindowHandle（`NativeHandle.hpp`）

```cpp
enum class NativePlatform : std::uint8_t { Unknown=0, Win32, Android, macOS, X11, Wayland, Web };
struct NativeWindowHandle {
    NativePlatform platform = NativePlatform::Unknown;
    void* window = nullptr;
    void* display = nullptr;
    std::uintptr_t windowId = 0;
};
```

Base 与后续 RHI 之间唯一的窗口 / 表面交接点；图形 API 的 surface / context 创建在 RHI 内部完成，不属于 Base。

| 平台 | `platform` | `window` | `display` | `windowId` |
|---|---|---|---|---|
| Win32（已实现） | `Win32` | `HWND` | `HINSTANCE` | 0 |
| Android（已实现） | `Android` | `ANativeWindow*` | nullptr | 0 |
| macOS（已实现） | `macOS` | `NSView*`（contentView） | `NSWindow*` | 0 |
| iOS（已实现） | `iOS` | `UIView*`（根视图） | `UIWindow*` | 0 |
| X11（已实现） | `X11` | nullptr | `Display*` | `Window`（XID） |
| Wayland（已实现） | `Wayland` | `wl_surface*` | `wl_display*` | 0 |
| Web（计划） | `Web` | canvas 句柄 | nullptr | 0 |

- 仅在窗口打开且原生表面有效时有效；`Close()`、移动后或 Android `SurfaceLost` 期间为零值 / `window == nullptr`。
- 图形 API 使用方式备忘：Win32 OpenGL 用 `GetDC(HWND)`；Vulkan 用 `VkWin32SurfaceCreateInfoKHR{hinstance=display, hwnd=window}`；WebGPU 用 `WGPUSurfaceSourceWindowsHWND{display, window}`；OpenGL ES 经 ANGLE/EGL。完整对照表见 `docs/portability.md`。

### 2.4 Event（`Event.hpp`）

```cpp
struct Event {
    EventType type = EventType::None;
    int width = 0, height = 0;           // 逻辑尺寸
    int pixelWidth = 0, pixelHeight = 0; // 物理像素
    float scale = 1.0f;                  // 物理 / 逻辑
    float x = 0.0f, y = 0.0f;            // 位置坐标 (含义随事件)
    Key key = Key::Unknown;
    Modifiers modifiers = Modifiers::None;
    bool repeat = false;
    std::string text;                    // UTF-8
    int cursor = 0;                      // UTF-8 字节偏移
    MouseButton button = MouseButton::Unknown;
    float deltaX = 0.0f, deltaY = 0.0f;
};
```

| EventType | 有效字段 | 触发 / 含义 |
|---|---|---|
| `None` | — | 未使用 |
| `CloseRequested` | — | 用户点关闭按钮 / Alt+F4 / 系统关闭；`ShouldClose()` 置真，窗口不自动销毁 |
| `Resized` | `width, height, pixelWidth, pixelHeight, scale` | 客户端区域尺寸变化（含最大化/还原/全屏切换导致的变化） |
| `Moved` | `x, y` | 窗口左上角屏幕逻辑坐标变化 |
| `ScaleChanged` | `scale, width, height, pixelWidth, pixelHeight` | DPI 缩放变化（Win32 由 `WM_DPICHANGED` 触发） |
| `FocusGained` / `FocusLost` | — | 获得 / 失去键盘焦点；失焦时同时清理鼠标按键状态、未完成代理对和 IME 组合串（会先发 `CompositionUpdated` 空串） |
| `Shown` / `Hidden` | — | 可见性实际切换（`WM_SHOWWINDOW`） |
| `Minimized` | — | 进入最小化 |
| `Maximized` | — | 进入最大化；若从最小化恢复会先发 `Restored` |
| `Restored` | — | 离开最小化 / 最大化（状态由最小化/最大化变为普通） |
| `SurfaceLost` | — | 原生表面失效（Android 切后台等）；之后 `handle.window` 为空。Win32 不会发出 |
| `SurfaceRestored` | — | 原生表面重建完毕，渲染层需重建 surface/交换链。Win32 不会发出 |
| `KeyDown` | `key, modifiers, repeat` | 物理键按下；`repeat` 仅在自动重复时为真；输入法消费的按键（Win32 `VK_PROCESSKEY`）不上报 |
| `KeyUp` | `key, modifiers` | 物理键抬起；`repeat` 恒为假 |
| `TextInput` | `text` | 已提交的文本（键盘字符或输入法上屏结果），UTF-8；控制字符 `< 0x20` 与 `0x7F` 被过滤（Enter/Backspace/Tab 走 `Key*`）；Win32 每个 Unicode 标量发一条，UTF-16 代理对合并为一个 4 字节 UTF-8；`WM_CHAR` 与 `WM_IME_CHAR` 都走此路径 |
| `CompositionUpdated` | `text, cursor` | 输入法预编辑串更新；`text` 为空表示组合结束 / 取消；`cursor` 为 UTF-8 字节偏移（0..`text.size()`）；只在内容或光标实际变化时发出 |
| `MouseButtonDown` / `MouseButtonUp` | `button, x, y, modifiers` | 鼠标按键按下 / 抬起（左中右及侧键）；按下后 Win32 后端 `SetCapture`，释放所有按键后释放捕获 |
| `MouseMoved` | `x, y, deltaX, deltaY, modifiers` | 鼠标移动；`deltaX/deltaY` 为相对上次已知位置的逻辑坐标增量。进入客户区后第一条移动事件之前会先发 `MouseEntered`，该条 `delta` 为 0 |
| `MouseWheel` | `x, y, deltaX, deltaY, modifiers` | 滚轮；`deltaX/deltaY` 以“格”为单位（1.0 = 一格，`WHEEL_DELTA=120`）；`deltaY > 0` 表示向上 / 远离用户滚动；`x/y` 为光标客户端逻辑坐标 |
| `MouseEntered` / `MouseExited` | — | 鼠标进入 / 离开客户区（无按键事件自动捕获语义；移出后 `delta` 基准重置） |
| `TouchBegan` | `touchId, x, y, pressure, modifiers` | 手指/触控点按下（逻辑坐标）；`touchId` 在同一触摸生命周期内稳定；`pressure` 为 0..1，平台不支持时为 0 |
| `TouchMoved` | `touchId, x, y, deltaX, deltaY, pressure, modifiers` | 触摸移动；`deltaX/deltaY` 为相对该触点上次逻辑坐标的增量（无基准时为 0） |
| `TouchEnded` | `touchId, x, y, modifiers` | 触摸抬起 |
| `TouchCancelled` | `touchId, x, y, modifiers` | 触摸被系统取消（失焦、Android `ACTION_CANCEL`、Wayland cancel 等） |

事件推送顺序遵循原生消息顺序；同一原生消息可能产生多个事件（如 `WM_SIZE(SIZE_MAXIMIZED)` 依次可能产生 `Restored`、`Maximized`、`Resized`）。

### 2.5 WindowDesc（`Window.hpp`）

| 字段 | 类型 | 默认值 | 含义 |
|---|---|---|---|
| `title` | `std::string_view` | `"Caeliverse"` | UTF-8 窗口标题（只读视图，仅在 `Create` 调用期间使用） |
| `width` | `int` | `1280` | 逻辑客户端宽度（DIP）；必须 > 0 |
| `height` | `int` | `720` | 逻辑客户端高度（DIP）；必须 > 0 |
| `resizable` | `bool` | `true` | 是否允许用户拖动边框缩放（false 时去掉 Win32 的 `WS_THICKFRAME/WS_MAXIMIZEBOX`） |
| `decorated` | `bool` | `true` | 是否有系统标题栏 / 边框；false 时使用 `WS_POPUP | WS_EX_APPWINDOW` |
| `fullscreen` | `bool` | `false` | 创建时即进入无边框全屏 |
| `visible` | `bool` | `true` | 创建后是否立即显示；false 时保持隐藏 |

Win32 下创建位置为主显示器工作区居中；X11 / Wayland / macOS 默认居中或由窗口管理器 / 合成器摆放；移动端忽略尺寸 / 装饰 / 缩放并始终全屏。Android / iOS 的 `WindowDesc::title` 仅作视图控制器标题（基本不可见），Wayland 写入 `xdg_toplevel` title 与 app_id `caeliverse`。

### 2.6 Window（`Window.hpp`）

```cpp
class Window {
public:
    static Result<Window> Create(const WindowDesc& desc = {});
    ~Window();
    Window(Window&& other) noexcept;
    Window& operator=(Window&& other) noexcept;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ...
private:
    struct Impl;
    explicit Window(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> _impl;
};
```

不能拷贝、只能移动。析构等价于对有效对象调用 `Close()`。

#### 2.6.1 创建、销毁与特殊成员

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `static Result<Window> Create(const WindowDesc& desc = {})` | `desc`：窗口参数，必须 `width > 0 && height > 0` | 成功：持有原生窗口的 `Window`；失败：`Error`（`InvalidArgument` / `PlatformFailure` / `WindowCreationFailed`） | 创建原生窗口并返回 RAII 对象。必须在 UI 线程调用。Win32 上会注册窗口类（仅一次）、启用 Per-Monitor V2 DPI、按 `desc` 设置样式与初始位置；创建阶段产生的初始事件全部丢弃，初始状态用 getter 查询。`desc.title` 仅在本次调用期间需要有效 |
| `~Window()` | — | — | 若仍持有实现则调用 `Close()` 销毁原生窗口 |
| `Window(Window&& other) noexcept` | `other`：被移动的窗口 | 新 `Window` 接管实现 | 移动构造；`other` 变为空状态（`IsOpen()==false`，`ShouldClose()==true`）。不复制资源 |
| `Window& operator=(Window&& other) noexcept` | `other`：被移动的窗口 | 自身引用 | 移动赋值；释放自身原有窗口（通过临时对象析构）并接管 `other` 的实现；`other` 变为空状态 |

#### 2.6.2 事件轮询

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `bool PollEvent(Event& out)` | `out`：输出参数，仅在有事件时被赋值 | 有事件返回 `true` 并写入 `out`；无事件 / 已关闭且队列空 / 空对象返回 `false`（不修改 `out`） | **非阻塞**取出一条最早的事件。窗口仍打开时先泵一次当前线程的 Win32 消息（`PeekMessage(..., PM_REMOVE)` + `TranslateMessage`/`DispatchMessageW`）；窗口关闭后不泵消息，只排空剩余队列。队列为空立即返回 |
| `std::vector<Event> PollEvents()` | — | 当前队列中全部事件，按发生顺序的 vector（可能为空） | **非阻塞**取出全部已入队事件。窗口仍打开时先泵一次消息；关闭后只排空队列。适合帧末统一处理 |

#### 2.6.3 窗口控制

所有控制函数在 `_impl == nullptr` 或窗口已关闭时安全 no-op。`width/height` 参数均为逻辑单位（DIP）。

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `void SetTitle(std::string_view title)` | `title`：UTF-8 新标题，调用期间有效 | 无 | 修改原生窗口标题（Win32 `SetWindowTextW`）；不产生事件 |
| `void SetSize(int width, int height)` | `width, height`：目标逻辑客户端尺寸；`<= 0` 时忽略 | 无 | 调整窗口外框使客户端区域为 `width × height` 逻辑单位（按当前 DPI 换算物理像素并用 `AdjustWindowRectExForDpi` 计算边框）。全屏时忽略；最大化时先 `ShowWindow(SW_RESTORE)` 再调整。结果通过 `Resized` 事件与 `Width()/Height()` 体现 |
| `void Show()` | — | 无 | 显示窗口（Win32 `ShowWindow(SW_SHOW)`）；可见性变化时发 `Shown` |
| `void Hide()` | — | 无 | 隐藏窗口（`SW_HIDE`）；隐藏时发 `Hidden` |
| `void Focus()` | — | 无 | 请求键盘焦点：若最小化先 `SW_RESTORE`，再 `SetForegroundWindow` + `SetFocus`；受系统前台窗口限制影响可能不生效；是否成功以 `IsFocused()` 与 `FocusGained` 为准 |
| `void Minimize()` | — | 无 | 最小化窗口（`ShowWindow(SW_MINIMIZE)`）；进入最小化时发 `Minimized` |
| `void Maximize()` | — | 无 | 最大化窗口（`ShowWindow(SW_MAXIMIZE)`）；全屏状态下忽略；状态变化发 `Maximized`（及可能的 `Restored`）与 `Resized` |
| `void Restore()` | — | 无 | 从最小化 / 最大化 / 全屏恢复到普通窗口：全屏中则退出全屏；否则 `ShowWindow(SW_RESTORE)` |
| `void SetFullscreen(bool fullscreen)` | `fullscreen`：`true` 进入全屏，`false` 退出 | 无 | 切换无边框全屏：进入时保存窗口样式与位置并在当前（最近）显示器上铺满；退出时恢复保存的样式、扩展样式与位置 / 显示状态；幂等（状态相同或窗口未打开时无操作）。会触发 `Resized`（Win32 经 `WM_SIZE`），不单独推送 `Minimized/Maximized` |
| `void Close()` | — | 无 | 立即销毁原生窗口（Win32 `DestroyWindow`），幂等。成功销毁后：`IsOpen()==false`、`ShouldClose()==true`，窗口状态复位；**不清空事件队列**，之后仍可 `PollEvent` 取出队列中剩余事件。若在非创建线程调用则 win32 静默返回；`DestroyWindow` 失败也返回且窗口保持打开。对已关闭对象再次调用只置 `ShouldClose()` 为真 |

非 Win32 平台差异（其余行为一致）：

| 平台 | `SetTitle` | `SetSize` | `Focus` / `Minimize` / `Maximize` / `Restore` | `SetFullscreen` | `Close` |
|---|---|---|---|---|---|
| Linux X11 | `XStoreName` + `_NET_WM_NAME` | `XResizeWindow`（最大化/全屏时忽略） | EWMH / `XIconifyWindow` / `XSetInputFocus`；状态变化由 WM 属性与 ConfigureNotify 驱动 | `_NET_WM_STATE_FULLSCREEN` | 销毁 X 窗口并关闭 Display |
| Linux Wayland | `xdg_toplevel_set_title` | no-op（协议无客户端 resize） | 仅 `Minimize` / `Maximize` / `Restore` 调用 xdg_toplevel 请求，`Focus` no-op；状态来自 configure | `xdg_toplevel_set/unset_fullscreen`（异步 configure） | 销毁 surface 并断开连接 |
| macOS | `NSWindow.title` | `setContentSize:` | `makeKeyAndOrderFront` / `miniaturize` / `zoom` / `deminiaturize` | `toggleFullScreen:`（异步，由代理通知更新） | `orderOut` + `close`，释放视图/委托 |
| Android / iOS | 仅存标题（Android 无窗口标题；iOS 设 `UIViewController.title`） | no-op | no-op（恒全屏） | no-op | Android 解绑 `android_app` 回调；iOS 隐藏并释放窗口/控制器 |

#### 2.6.4 文本输入 / IME

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `void SetTextInputEnabled(bool enabled)` | `enabled`：是否启用系统输入法 | 无 | 默认启用。**关闭**：取消与窗口的 IME 上下文关联（Win32 `ImmAssociateContext(hwnd, nullptr)`，保存返回的 HIMC），清零未完成代理对，若存在预编辑串则发一条 `CompositionUpdated`（`text=""`, `cursor=0`）；之后中文输入法不再拦截按键，游戏 WASD 等按键不会被吞，但普通字符仍经 `WM_CHAR → TextInput` 上报。**启用**：重新关联之前保存的 HIMC，若为空则 `ImmCreateContext` 新建后关联。与当前状态相同或无窗口时 no-op |
| `bool IsTextInputEnabled() const noexcept` | — | 当前是否启用输入法；空对象返回 `false` | 查询文本输入开关 |

> 非 Win32 平台目前只实现普通文本的 `TextInput` 上报，未接入系统 IME 预编辑/候选窗，因此不会产生 `CompositionUpdated`；`SetTextInputEnabled` 只更新查询状态（详见 1.5）。

#### 2.6.5 状态查询

以下查询均 `noexcept`；空对象（被移动后）返回值见“空对象默认值”列；已关闭的普通对象返回关闭后状态。

| 函数 | 返回 | 用途 | 空对象 / 无窗口时 |
|---|---|---|---|
| `bool IsOpen() const noexcept` | 原生窗口当前是否存活 | 主循环条件 | `false` |
| `bool ShouldClose() const noexcept` | 是否收到关闭请求或已 `Close()` | 主循环退出条件 | `true` |
| `void SetShouldClose(bool value) noexcept` | 无 | 手动设置 / 清除 `ShouldClose` 标志（可在收到 `CloseRequested` 后 `SetShouldClose(false)` 取消退出；不会重新打开已关闭窗口） | no-op |
| `bool IsVisible() const noexcept` | 窗口是否可见 | 查询可见状态 | `false` |
| `bool IsFocused() const noexcept` | 是否拥有键盘焦点 | 查询焦点状态 | `false` |
| `bool IsMinimized() const noexcept` | 是否最小化 | 查询窗口状态 | `false` |
| `bool IsMaximized() const noexcept` | 是否最大化 | 查询窗口状态 | `false` |
| `bool IsFullscreen() const noexcept` | 是否处于全屏模式 | 查询 / 切换全屏前判断 | `false` |
| `int Width() const noexcept` | 逻辑客户端宽度（DIP） | UI 布局 | `0` |
| `int Height() const noexcept` | 逻辑客户端高度（DIP） | UI 布局 | `0` |
| `int PixelWidth() const noexcept` | 物理像素宽度 | 帧缓冲 / 交换链尺寸 | `0` |
| `int PixelHeight() const noexcept` | 物理像素高度 | 帧缓冲 / 交换链尺寸 | `0` |
| `float Scale() const noexcept` | DPI 缩放（96 DPI = 1.0） | 逻辑 ↔ 物理换算 | `1.0f` |
| `NativeWindowHandle NativeHandle() const noexcept` | 当前原生 GPU 句柄 | 交给 RHI 创建 surface / context；仅在 `IsOpen()` 时有效 | 零初始化（`platform=Unknown`，空指针，`windowId=0`） |

> 注意：`IsMinimized` / `IsMaximized` 与 Windows `<windowsx.h>` 中的同名函数宏冲突。`Window.hpp` 与 Win32 实现均主动 `#undef` 了这两个宏，因此包含顺序不影响使用，但调用方不应再依赖这两个 Windows 宏。

### 2.7 Android 扩展入口（`Android.hpp`）

仅 Android 构建提供实现：

| 函数 | 输入 | 返回 | 用途与行为 |
|---|---|---|---|
| `void SetAndroidApp(void* androidApp) noexcept` | 宿主 `android_main` 收到的 `android_app*`（void* 传入）；`nullptr` 解除关联 | 无 | 在 `Window::Create` 之前调用（UI 线程），把 NDK `android_native_app_glue` 的 `android_app` 交给 Base。Base 在其上链式安装 `onAppCmd` / `onInputEvent`（保留并转发原有回调），从 `app->window` / `ALooper` / `AInputEvent` 取得窗口、生命周期与输入。`Window::Close` 会恢复原回调但保留 `android_app` 关联，可再次 `Create`。未调用就 `Create` 返回 `UnsupportedPlatform`。 |

## 3. 内部实现说明（维护 / 扩展用）

### 3.1 文件地图

| 文件 | 职责 |
|---|---|
| `include/Caeliverse/Base/Base.hpp` | 汇总包含全部公共头 |
| `include/Caeliverse/Base/Error.hpp` | `ErrorCode`、`Error`、`Result<T>` |
| `include/Caeliverse/Base/KeyCode.hpp` | `Key`、`Modifiers`（含 `\|`、`\|=`、`HasModifier`）、`MouseButton` |
| `include/Caeliverse/Base/NativeHandle.hpp` | `NativePlatform`、`NativeWindowHandle` 及各平台字段约定 |
| `include/Caeliverse/Base/Event.hpp` | `EventType`、`Event` |
| `include/Caeliverse/Base/Window.hpp` | `WindowDesc`、`Window` 声明 |
| `src/shared/Utf.hpp/.cpp` | `Caeliverse::Base::Detail`：UTF-16 ↔ UTF-8、`AppendUtf8CodePoint`；非法输入替换 U+FFFD，拒绝过长编码、代理码点与越界码点 |
| `src/shared/WindowBackend.hpp` | 非 Win32 后端共用 `WindowState`（队列/标志/尺寸/DPI）、`PlatformBackend` 接口、`PushUtf8Text` |
| `src/shared/WindowCommon.cpp` | 非 Win32 平台的 `Window::Impl` 与全部 `Window` 成员公共实现（Create/事件轮询/窗口控制/状态查询/Close） |
| `src/platform/win32/Win32Window.cpp` | Win32 `Window::Impl` 与全部 `Window` 成员实现（独立实现，保留原行为） |
| `src/platform/linux/LinuxDispatch.cpp` | Linux/BSD 运行时选择: `XDG_SESSION_TYPE` / `WAYLAND_DISPLAY` / `DISPLAY`，失败时相互回落 |
| `src/platform/linux/X11Window.cpp` | Xlib 后端 + EWMH + XIM/XIC 文本翻译 |
| `src/platform/linux/WaylandWindow.cpp` | wayland-client + 生成的 xdg-shell 协议 + xkbcommon；键盘自动重复、鼠标、触摸、输出整数缩放 |
| `src/platform/linux/EvdevKeys.hpp` | evdev 键码 → 物理 `Key`（Wayland 与 X11 `keycode-8` 共用） |
| `src/platform/macos/MacWindow.mm` | Cocoa NSWindow/NSView/委托后端 (ARC) |
| `src/platform/android/AndroidWindow.cpp` | NDK `android_app` 后端；定义 `SetAndroidApp`，处理生命周期/表面/键鼠/触摸 |
| `src/platform/ios/IosWindow.mm` | UIKit UIWindow/UIView 后端 (ARC)，触摸与硬件键盘 |
| `examples/window_demo.cpp` | `CaeliverseWindowDemo`：手动演示 / 冒烟（Esc 关闭、F11 全屏、T 切换文本输入） |
| `tests/win32/window_tests.cpp` | `CaeliverseBaseWindowTests`：隐藏窗口 + `PostMessage` 自动化测试 |
| `CMakeLists.txt` | 按平台选源文件；Win32 私有链接 `user32 gdi32 imm32`；Linux/BSD 用 pkg-config 找 wayland-client/xkbcommon/wayland-protocols 并生成 xdg-shell；Android 链接 `android log`；Apple 启用 OBJCXX + ARC 并链接 Cocoa/UIKit；定义 `CAELIVERSE_BUILD_EXAMPLES/TESTS` 目标 |
| `include/Caeliverse/Base/Android.hpp` | Android 专用扩展入口 `SetAndroidApp` |

### 3.2 Win32 后端焦点逻辑

- **线程模型**：Win32 消息必须由创建窗口的线程处理。`PollEvent/PollEvents` 在调用线程用 `PeekMessageW(PM_REMOVE)` 泵消息并 `DispatchMessageW`；`WM_QUIT` 被丢弃（不使用阻塞 `GetMessage` 循环）。另存 `_threadId` 用于 `Close()` 的线程保护。
- **初始状态清理**：`Create` 期间 `_creating=true` 抑制 `PushEvent`，创建完成后清空队列，避免初始 `WM_SIZE/WM_SHOWWINDOW` 产生伪事件；初始尺寸 / 状态通过 `UpdateClientSize()` 与 getter 给出。
- **DPI**：进程级尝试设置 `DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2`（仅在未设置时生效；失败忽略）。`WM_DPICHANGED` 更新 `_scale`，全屏时重新铺满所在显示器，否则按 `lParam` 建议矩形定位；随后更新客户区尺寸并发 `ScaleChanged`。
- **键盘**：`WM_KEYDOWN/UP` 与 `WM_SYSKEYDOWN/UP` 的 `lParam` 提取 scan code set 1（bits 16–23）和扩展位（bit 24），通过 `KeyFromScancode` 映射为 `Key`；屏蔽 `VK_PROCESSKEY`；`repeat` 取 bit 30。`WM_SYS*` 继续交给 `DefWindowProcW` 以保留 Alt+F4 / 系统菜单。Alt 组合快捷键回归已由系统快捷键处理时可能不产生可见输出。
- **文本**：`WM_CHAR` 与 `WM_IME_CHAR` 进入 `HandleTextUnit`：过滤控制字符，代理对跨消息缓存（`_pendingHighSurrogate`）并合成 4 字节 UTF-8 的 `TextInput`；孤立低代理或失焦遗留下半部分被丢弃。
- **IME（IMM32）**：
  - `WM_IME_STARTCOMPOSITION`、`WM_IME_COMPOSITION`、`WM_IME_ENDCOMPOSITION` 都让 `DefWindowProcW` 继续处理（保留系统组合窗与候选窗）。
  - `WM_IME_COMPOSITION`：若含 `GCS_RESULTSTR`，只把已有预编辑串清空（发 `CompositionUpdated` 空串），结果串交给 `DefWindowProcW` 转成 `WM_CHAR/WM_IME_CHAR → TextInput`，**避免上屏字符重复**；否则读取 `GCS_COMPSTR` 与 `GCS_CURSORPOS`（UTF-16 单元下标 → UTF-8 字节偏移），变化时发 `CompositionUpdated`。`lParam == 0` 表示取消组合，清空预编辑串。
  - 关闭文本输入时 `ImmAssociateContext(hwnd, nullptr)` 保存 HIMC；重新启用时恢复或 `ImmCreateContext`。
- **鼠标**：`WM_MOUSEMOVE` 首次进入时 `TrackMouseEvent(TME_LEAVE)` 并发 `MouseEntered`（该次 `delta` 为 0）；坐标除以 `_scale`。按键维护 `_mouseButtonsDown` 位掩码与 `SetCapture`，`WM_CAPTURECHANGED` 清零按键状态。`WM_MOUSEWHEEL/WM_MOUSEHWHEEL` 将屏幕坐标转客户端并除以 `WHEEL_DELTA` 得到格数。`WM_MOUSELEAVE` 重置基准并发 `MouseExited`。
- **全屏**：进入时保存 `WINDOWPLACEMENT` / `GWL_STYLE` / `GWL_EXSTYLE`，改样式为 `WS_POPUP` 并铺满最近显示器；退出时恢复样式与 placement（隐藏窗口恢复为 `SW_HIDE`）并 `SWP_FRAMECHANGED`。
- **关闭**：`WM_CLOSE` 置 `_shouldClose=true` 并发 `CloseRequested`，不调用 `DefWindowProcW`（不自动销毁）；`WM_DESTROY` 仅将 `_open=false, _focused=false`；真正销毁由 `Window::Close()` 的 `DestroyWindow` 完成。

### 3.3 平台后端契约与实现结构

1. **Win32** 保持 `src/platform/win32/Win32Window.cpp` 独立实现；**非 Win32** 统一走 `src/shared/WindowCommon.cpp`：
   - `WindowState` 保存事件队列、可见/焦点/最小化/最大化/全屏/文本输入标志、逻辑与物理尺寸、`scale`，初始 `_creating = true` 时 `PushEvent` 丢弃创建期事件。
   - 各后端实现 `PlatformBackend` 与 `CreatePlatformBackend(WindowState&, const WindowDesc&)`；公共层负责参数校验、转发、关闭后的状态复位以及 `NativeHandle()` 的失效判断。
2. 后端只允许在 `src/platform/<platform>/` 使用平台头文件与 `#ifdef`；公共头不出现平台类型或平台宏。新增平台需要在 `CaeliverseBase/CMakeLists.txt` 加分支并在工厂函数中提供实现（Linux 工厂在 `LinuxDispatch.cpp`，其余在后端源文件内）。
3. 遵守第 1、2 节语义：逻辑/物理单位、`scale`、UTF-8、非阻塞轮询、创建期事件丢弃、移动后空状态、关闭后队列保留、`CloseRequested` 不自动销毁；平台原生失败安全 no-op。
4. 移动端：`WindowDesc` 尺寸/装饰/缩放字段忽略且恒全屏；Android 表面失效时发 `SurfaceLost` 并使 `NativeHandle()` 为零，重建后发 `SurfaceRestored` 与 `Resized`；`IsFullscreen()` 恒为真。
5. Android 后端依赖宿主传入 `android_app*`（`SetAndroidApp`）；iOS 后端依赖宿主提供已启动的 `UIApplication` 与（iOS 13+）已连接的 `UIWindowScene`。两者都不自带 `UIApplicationMain`/`android_main`。
6. 同步更新本文件、`docs/portability.md`、`docs/Current.md`；修改事件或平台行为时在 `docs/Question.md` 记录限制。新增平台需在可用环境编译并通过对应测试后再标记为已验证。

### 3.4 构建与测试命令

```bash
cmake --preset msvc-x64
cmake --build --preset msvc-x64-debug
ctest --test-dir build/msvc-x64 -C Debug --output-on-failure
cmake --build --preset msvc-x64-release
ctest --test-dir build/msvc-x64 -C Release --output-on-failure
```

当前 Win32 测试覆盖（隐藏窗口 + `PostMessage`，共 10 组）：非法参数、创建与句柄 / 非阻塞轮询、键盘（含 `repeat`、扩展键、小键盘、`VK_PROCESSKEY` 过滤）、文本（BMP 中文、代理对 → 4 字节 UTF-8、`WM_IME_CHAR`、控制字符过滤）、文本输入开关、鼠标（进入 / 连续移动与增量 / 按键 / 滚轮）、关闭请求与幂等关闭、`SetSize`、全屏切换、移动语义。IME 真实输入法与 DPI 多屏场景仍需人工验证。

非 Win32 后端的构建依赖：Linux/FreeBSD 需要 `pkg-config`、`libx11-dev`（或等价）、`wayland-client`、`wayland-protocols`、`wayland-scanner`、`libxkbcommon-dev`；macOS 需要 Xcode 命令行工具（Cocoa、Objective-C++ ARC）；iOS 需要 Xcode iOS SDK；Android 需要 NDK（`ANDROID_NDK` 下含 `sources/android/native_app_glue`）。这些后端尚未在本机编译验证，仅完成代码与 CMake 接入。
