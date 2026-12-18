# CaeliverseBase 跨平台结构与 Android APK 导出设计

> 状态（2026-12-18）：Windows (Win32) 与 Web (Emscripten 7.0.5，无头 Edge 自动化测试) 已实现并验证；X11 / Wayland（Linux 与 FreeBSD 等）、macOS、Android、iOS 后端代码已实现并接入 CMake，但尚未在对应平台编译验证。
> 测试统一使用 doctest（`thirdparty/doctest`）；示例与窗口测试内置 CPU 软件渲染场景（FreeType 文字光栅化 + Win32 GDI / Web canvas 2D 呈现）。
> RHI：`CaeliverseRHI` 已实现 WebGPU（wgpu-native v29.0.1.1，非 submodule）的设备 / 交换链 / 清屏帧循环，Win32 已验证；其他平台见 §3。
> 公共 API 头文件见 `CaeliverseBase/include/Caeliverse/Base/`，完整函数文档见 `CaeliverseBase/API.md`。

## 1. 分层原则

- `CaeliverseBase` 只做操作系统适配：窗口、事件、原生句柄、IME/文本输入。
- **不链接任何图形库**：OpenGL / OpenGL ES(ANGLE) / Vulkan / Metal / WebGPU 都由 RHI 模块（当前 `CaeliverseRHI` 的 WebGPU 后端）消费 `Window::NativeHandle()`，Base 只负责给出足够的原生信息。
- 公共头文件零平台类型、零 `#ifdef _WIN32`；平台差异全部封装在 `src/platform/<platform>/` 并由 CMake 选择。游戏层永远只写一套调用代码。

```
Caeliverse/
├── CaeliverseBase/
│   ├── API.md                       # 公共 API 权威文档 (输入/返回/用途/行为)
│   ├── include/Caeliverse/Base/     # 唯一公共 API 头文件
│   ├── src/shared/                  # UTF 转换 + WindowBackend.hpp + WindowCommon.cpp (非 Win32 公共实现)
│   ├── src/platform/
│   │   ├── win32/                   # [已实现,已测试] Win32Window.cpp
│   │   ├── android/                 # [已实现,未验证] AndroidWindow.cpp (android_app + glue)
│   │   ├── ios/                     # [已实现,未验证] IosWindow.mm (UIKit)
│   │   ├── macos/                   # [已实现,未验证] MacWindow.mm (Cocoa)
│   │   ├── linux/                   # [已实现,未验证] LinuxDispatch.cpp + X11Window.cpp + WaylandWindow.cpp (Linux/FreeBSD)
│   │   └── web/                     # [已实现,无头 Edge 已验证] WebWindow.cpp (Emscripten <canvas> + HTML5 事件)
│   ├── assets/                      # LiberationSansBold.ttf (SIL OFL 1.1, 软件渲染测试字体)
│   ├── examples/                    # window_demo.cpp + software_scene.* + software_present_{win32,web,stub}.cpp (CPU 软件渲染场景)
│   └── tests/                       # shared/software_scene_checks.hpp; win32/window_tests.cpp (doctest); web/web_tests.cpp + run_web_tests.py
├── CaeliverseRHI/                   # [已实现, Win32 已验证] WebGPU 设备层 (wgpu-native, 非 submodule)
│   ├── include/Caeliverse/RHI/      # Device 等公共 API
│   ├── src/webgpu/                  # WebGPU 后端 + 平台 surface 适配
│   └── CMakeLists.txt               # find_package(WGPUNative)
├── thirdparty/                      # 第三方 submodule（含 freetype；wgpu-native 不在此，见 cmake/FindWGPUNative.cmake）
└── docs/portability.md
```

### CMake 平台选择（当前写法，后续平台直接追加分支）

```cmake
if(WIN32)
    list(APPEND CAELIVERSE_BASE_SOURCES src/platform/win32/Win32Window.cpp)
else()
    list(APPEND CAELIVERSE_BASE_SOURCES
        src/shared/WindowBackend.hpp src/shared/WindowCommon.cpp)
    if(ANDROID)
        list(APPEND CAELIVERSE_BASE_SOURCES src/platform/android/AndroidWindow.cpp)
        target_link_libraries(CaeliverseBase PRIVATE android log)
    elseif(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
        list(APPEND CAELIVERSE_BASE_SOURCES src/platform/ios/IosWindow.mm)
        target_link_libraries(CaeliverseBase PRIVATE "-framework UIKit")
    elseif(APPLE)
        list(APPEND CAELIVERSE_BASE_SOURCES src/platform/macos/MacWindow.mm)
        target_link_libraries(CaeliverseBase PRIVATE "-framework Cocoa")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
        list(APPEND CAELIVERSE_BASE_SOURCES src/platform/web/WebWindow.cpp)
        # 示例/测试产出 .html (+ .js + .wasm)，链接选项 -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1
    elseif(UNIX)
        # X11 + Wayland, 运行时按 XDG_SESSION_TYPE / WAYLAND_DISPLAY / DISPLAY 选择并互相回落
        list(APPEND CAELIVERSE_BASE_SOURCES
            src/platform/linux/LinuxDispatch.cpp
            src/platform/linux/X11Window.cpp
            src/platform/linux/WaylandWindow.cpp)
        # pkg-config: wayland-client, xkbcommon, wayland-protocols; wayland-scanner 生成 xdg-shell
    endif()
endif()
```

## 2. 调用方语句（一套代码到处跑）

```cpp
#include <Caeliverse/Base/Base.hpp>

using namespace Caeliverse::Base;

auto created = Window::Create({
    .title = "Caeliverse",
    .width = 1280,
    .height = 720,
});
if (!created) { /* created.error().code / message */ }
Window window = std::move(*created);

// 交给渲染层（RHI）；游戏逻辑本身不关心平台
NativeWindowHandle native = window.NativeHandle();
renderer.attach(native);

while (window.IsOpen() && !window.ShouldClose()) {
    Event event;
    while (window.PollEvent(event)) {          // 非阻塞，没有事件立即返回 false
        switch (event.type) {
        case EventType::CloseRequested: window.Close(); break;
        case EventType::Resized:        renderer.resize(event.pixelWidth, event.pixelHeight); break;
        case EventType::ScaleChanged:   renderer.setDpiScale(event.scale); break;
        case EventType::KeyDown:        if (event.key == Key::Escape) window.Close(); break;
        case EventType::TextInput:      textField.append(event.text); break;               // 已提交文本 (UTF-8)
        case EventType::CompositionUpdated: imePreedit = event.text; imeCursor = event.cursor; break;
        case EventType::SurfaceLost:    renderer.releaseSurface(); break;                  // Android 切后台
        case EventType::SurfaceRestored: renderer.recreateSurface(window.NativeHandle()); break;
        default: break;
        }
    }
    renderFrame();
}
```

坐标约定：`width()/height()` 与事件里的 `width/height/x/y` 是逻辑单位（DIP）；`pixelWidth()/pixelHeight()` 是物理像素，`物理 = 逻辑 * scale`。渲染用物理像素，UI 用逻辑单位。

## 3. 原生句柄与图形 API 对应（RHI 层实现，不在 Base 内）

`NativeWindowHandle { platform, window, display, windowId }` 的字段含义：

| 平台 | window | display | windowId |
|---|---|---|---|
| Win32 | `HWND` | `HINSTANCE` | 0 |
| Android | `ANativeWindow*` | nullptr | 0 |
| macOS | `NSView*` (contentView) | `NSWindow*` | 0 |
| iOS | `UIView*` (根视图) | `UIWindow*` | 0 |
| X11 | nullptr | `Display*` | `Window` (XID) |
| Wayland | `wl_surface*` | `wl_display*` | 0 |
| Web | canvas CSS 选择器 (UTF-8 `char*`，如 `"#canvas"`) | nullptr | 0 |

| 图形 API | Win32 | Android | macOS / iOS | Linux / FreeBSD | Web |
|---|---|---|---|---|---|
| OpenGL | WGL: `GetDC(HWND)` | — | macOS: NSOpenGLContext(NSView)；iOS 无桌面 GL | GLX(`Display*`,`Window`) / EGL | WebGL (canvas) |
| OpenGL ES | ANGLE/EGL + HWND | 原生 EGL + `ANativeWindow*` | macOS: ANGLE/EGL + NSView；iOS: EAGL/EGL + UIView(CAMetalLayer/CALayer) | ANGLE/EGL 或 native EGL | WebGL2 |
| Vulkan | `VkWin32SurfaceCreateInfoKHR{HINSTANCE,HWND}` | `VkAndroidSurfaceCreateInfoKHR{ANativeWindow*}` | macOS: MoltenVK（NSView，Vulkan→Metal）；iOS 暂无 MoltenVK 路线 | `VkXlibSurfaceCreateInfoKHR` / `VkWaylandSurfaceCreateInfoKHR` | —（用 WebGPU） |
| Metal | — | — | macOS: NSView / CAMetalLayer（可先不写原生，靠 MoltenVK 走 Vulkan）；iOS: UIView.layer (CAMetalLayer) | — | — |
| WebGPU | `WGPUSurfaceSourceWindowsHWND`（[已验证] `hinstance=display, hwnd=window`） | `...AndroidNativeWindow`（[代码已写, 模块暂未构建]） | macOS / iOS 需 `WGPUSurfaceSourceMetalLayer`（[未实现] 缺 CAMetalLayer 适配层） | `WGPUSurfaceSourceXlibWindow(display, windowId)` / `...WaylandSurface(display, window)`（[代码已写, 未验证]） | 浏览器 `navigator.gpu`（尚未接入；`CaeliverseRHI` 在 Emscripten 下跳过） |

- WebGPU 是必须项：已确定使用 **wgpu-native**（Rust 版 wgpu 的 C API，`v29.0.1.1`），由 `CaeliverseRHI` 的 WebGPU 后端封装。**不以 git submodule 引入**（也不引入 Dawn / webgpu-headers）：`cmake/FindWGPUNative.cmake` 优先使用 `WGPUNative_ROOT`，否则把官方预编译 zip 下载到 `build/<preset>/_deps/wgpu-native/`（SHA256 校验，不入库）。平台 `#ifdef` 只出现在 `CaeliverseRHI/src/webgpu/WebGPUDevice.cpp` 的 `CreateSurface`（Win32 已验证；X11/Wayland/Android 分支代码已写未验证；macOS/iOS 未实现）。
- ANGLE 只在 RHI 的 OpenGL ES 后端里使用，Base 不感知。
- `#ifdef` 只允许出现在 RHI 的 surface 适配函数内部，形式类似：

```cpp
// RHI 内部：把 NativeWindowHandle 翻译成 VkSurfaceKHR（编译期按平台选择）
VkSurfaceKHR createVulkanSurface(VkInstance instance, const NativeWindowHandle& h) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
#if defined(_WIN32)
    VkWin32SurfaceCreateInfoKHR ci{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
    ci.hinstance = static_cast<HINSTANCE>(h.display);
    ci.hwnd = static_cast<HWND>(h.window);
    vkCreateWin32SurfaceKHR(instance, &ci, nullptr, &surface);
#elif defined(__ANDROID__)
    VkAndroidSurfaceCreateInfoKHR ci{ VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR };
    ci.window = static_cast<ANativeWindow*>(h.window);
    vkCreateAndroidSurfaceKHR(instance, &ci, nullptr, &surface);
#elif defined(__APPLE__)
    // MoltenVK: VkMetalSurfaceCreateInfoEXT / MVK 的 NSView 方式
#elif defined(__linux__)
    // X11: display + windowId;  Wayland: display + window
#endif
    return surface;
}
```

## 4. Android 后端与 APK 导出设计

### 4.1 平台语义差异

- 移动端只有一个全屏窗口：`WindowDesc` 的宽高/装饰/可缩放被忽略，`fullscreen` 恒为真；标题基本不生效（用 launcher label）。
- 原生句柄只有 `ANativeWindow*`，通过 `window` 字段返回，`platform == NativePlatform::Android`。
- **表面会失效与重建**：切后台/旋转/分屏时 `APP_CMD_TERM_WINDOW` → `APP_CMD_INIT_WINDOW`。Window 对象保持存活，`nativeHandle().window` 变空/更新，同时发出 `SurfaceLost` / `SurfaceRestored`，渲染层据此释放/重建 surface/交换链（Win32 不会发这两个事件，但跨平台渲染循环可以统一处理）。
- 事件仍为非阻塞：`pollEvents()` 里调用 `ALooper_pollOnce(0, ...)`，与桌面主循环写法一致。

### 4.2 Activity 方案

- **基本事实**：NDK/CMake 只负责编译原生 `.so`；APK 仍需要 `AndroidManifest.xml`、入口 Activity 壳和 Gradle 打包。入口 Activity 由 app 模块（Java/Kotlin 或系统内置类 + manifest）决定，**CMake 不能单独决定 Activity 类型**；CMake 只编译原生库，可用 option 决定哪份 native glue 参与编译，壳的切换需在 Gradle 侧（属性 / productFlavor / 条件依赖与 manifest 替换）同步完成。
- 可选外壳，均非 NDK 强制要求：
  - **标准 Activity（自写）**：`Activity` + `SurfaceView` + JNI。零 AndroidX 依赖，IME/光标/软键盘完全可控（类似 SDLActivity 的做法），需维护一份 Java/Kotlin 薄壳。
  - **NativeActivity**：系统内置的标准 Activity（`android.app.NativeActivity`）+ `android_native_app_glue`，`android:hasCode="false"`，纯 NDK、无 Java 代码、体积小；但文本输入/IME 能力弱，组合串与软键盘要自己桥接。
  - **Jetpack GameActivity**（`androidx.games:games-activity`，AGDK）：Google 推荐给新的 C++ 游戏/应用，是 NativeActivity 的后继者；内置 `GameTextInput`（`InputConnection`）文字输入、SurfaceView、输入事件与生命周期，可回退到 API 19。它不是 NDK 的要求，是需要引入 AndroidX 的可选外壳。
- 设计原则：`CaeliverseBase` 的 Android 后端不绑定任何 Activity，只暴露原生接口（surface 挂载/卸载、生命周期、输入）由薄壳调用；因此三种外壳可随时切换，默认选型待定（见 `Question.md`）。

以下按“外壳可插拔（默认候选 GameActivity 或自写标准 Activity）+ NDK 构建最终 `.so`”设计。

### 4.3 目录结构（计划）

```
platform/android/                      # APK 外壳，不属于 CaeliverseBase
├── settings.gradle.kts
├── build.gradle.kts
├── gradle.properties
├── gradlew / gradlew.bat / gradle/wrapper/
└── app/
    ├── build.gradle.kts               # externalNativeBuild.cmake 指向 app/CMakeLists.txt
    ├── CMakeLists.txt                 # add_subdirectory(../../../..) + add_library(main SHARED ...)
    └── src/main/
        ├── AndroidManifest.xml        # GameActivity、全屏主题、configChanges、arm64-v8a
        ├── java/.../CaeliverseActivity.kt   # 仅为 GameActivity 的薄子类/配置
        └── res/                       # 图标、主题

CaeliverseBase/src/platform/android/
└── AndroidWindow.cpp                  # [已实现,未验证] SetAndroidApp + ALooper 非阻塞轮询 + APP_CMD_* / AInputEvent -> Event (触摸/基础鼠标; IME 暂缓)
```

`CaeliverseBase` 编译为静态库，最终链接进 `libmain.so`（或引擎总 `libcaeliverse.so`）；Gradle 负责把 `.so` 打进 APK。

### 4.4 生命周期到事件的映射

| 原生来源 | Base 事件 / 状态 |
|---|---|
| `APP_CMD_INIT_WINDOW` | `SurfaceRestored` + `Resized`；`nativeHandle().window = ANativeWindow*` |
| `APP_CMD_TERM_WINDOW` | `SurfaceLost`；`window = nullptr` |
| `APP_CMD_GAINED_FOCUS` / `LOST_FOCUS` | `FocusGained` / `FocusLost`（同时启停输入法） |
| `APP_CMD_CONTENT_RECT_CHANGED` / `WINDOW_RESIZED` | `Resized`、`ScaleChanged` |
| `APP_CMD_CONFIG_CHANGED` | 密度变化时 `ScaleChanged` |
| `APP_CMD_DESTROY` / 返回键 | `CloseRequested`（`shouldClose()` 置真） |
| `AInputEvent` 按键/指针/触摸 | `KeyDown/Up`、`Mouse*`、`TouchBegan/Moved/Ended/Cancelled` |
| `InputConnection` 提交/预编辑 | 暂缓未实现（IME 放在后续） |

### 4.5 导出 APK / AAB 的流程

Gradle 通过 AGP 的 `externalNativeBuild` 调 CMake + NDK 工具链：

```kotlin
// platform/android/app/build.gradle.kts 要点
android {
    namespace = "com.caeliverse.app"
    defaultConfig {
        minSdk = 26
        targetSdk = 35
        ndk { abiFilters += listOf("arm64-v8a") }   // 模拟器加 x86_64
        externalNativeBuild {
            cmake {
                arguments += listOf("-DCAELIVERSE_BUILD_EXAMPLES=OFF", "-DCAELIVERSE_BUILD_TESTS=OFF")
            }
        }
    }
    externalNativeBuild {
        cmake { path = file("CMakeLists.txt"); version = "3.22.1+" }
    }
    buildTypes {
        getByName("release") { isMinifyEnabled = false }
    }
}
```

命令行（需先安装 Android SDK、NDK、JDK；本机目前只有 SDK，没有 NDK/JDK）：

```bash
cd platform/android
./gradlew :app:assembleDebug        # -> app/build/outputs/apk/debug/app-debug.apk
adb install -r app/build/outputs/apk/debug/app-debug.apk

./gradlew :app:assembleRelease      # 配好 signingConfig 后 -> app-release.apk
./gradlew :app:bundleRelease        # 上架用 -> app-release.aab
```

如果只想交叉编译 C++ 库做验证（不打包）：

```bash
cmake -S . -B build/android-arm64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DCAELIVERSE_BUILD_EXAMPLES=OFF -DCAELIVERSE_BUILD_TESTS=OFF
cmake --build build/android-arm64
```

APK 内关键内容：`lib/arm64-v8a/libmain.so`（含 CaeliverseBase 与引擎）、`AndroidManifest.xml`、`res/`、`META-INF/`（签名）。`AndroidManifest.xml` 需声明全屏主题、`android:configChanges="orientation|screenSize|screenLayout|keyboardHidden|uiMode|density"`（避免无谓重建，但仍正确处理 `SurfaceLost/Restored`）、`android:resizeableActivity` 与屏幕方向策略。

## 5. 其他平台结构备忘

| 平台 | 后端要点 | 非阻塞事件泵 | 打包产物 |
|---|---|---|---|
| macOS | Cocoa：主线程初始化 `NSApplication`，`NSWindow` + `NSView`；`nativeHandle` 给 NSView/NSWindow；Retina 下 `backingScaleFactor` 即 `scale` | `nextEventMatchingMask:untilDate:[NSDate distantPast]` 循环取出 `NSEvent` 并分发 | `Caeliverse.app` bundle（CMake `MACOSX_BUNDLE`，Info.plist，签名/公证） |
| Linux X11 | Xlib/xcb + Xkb 键映射；`Display*` + `Window` | `XPending` + `XNextEvent` | 可执行文件 / AppImage / deb |
| Linux / FreeBSD Wayland | xdg-shell、wl_seat、xkbcommon；`wl_display*` + `wl_surface*`；与 X11 运行时按 `XDG_SESSION_TYPE` / `WAYLAND_DISPLAY` 选择并互相回落；text-input-v3 暂缓 | `wl_display_prepare_read` + `poll(0)` + `wl_display_read_events` + `wl_display_dispatch_pending`（非阻塞，含客户端键盘自动重复） | 同上 |
| iOS | UIKit：`UIWindow` + 根 `UIView`（可挂 CAMetalLayer）；`UIView*` + `UIWindow*`；恒全屏；宿主需自己 `UIApplicationMain` 与 Scene | 主运行循环派发 UIKit 回调，回调内直接入队 | `.app` / `.ipa` (Xcode) |
| Web | Emscripten：窗口是页面 `<canvas>`（默认 `#canvas`，可由 `WindowDesc::canvasSelector` 指定，简单 `#id` 自动创建）；`NativeHandle::window` 为后端持有的 canvas 选择器 UTF-8 字符串；逻辑尺寸 = canvas CSS 像素，`scale = devicePixelRatio`，帧缓冲 = 逻辑 × DPR；WebGL/WebGPU 用该 canvas/选择器 | 浏览器事件驱动：`emscripten_set_*_callback` 回调直接入队，`pollEvents()` 出队；主循环必须用 `emscripten_set_main_loop(_arg)`（阻塞 while 会卡死页面） | 静态站点（`.html` + `.js` + `.wasm`，经 HTTP 提供） |

## 6. 当前实现状态与限制

- **Win32（已本机验证）**：窗口创建/销毁、非阻塞事件队列、窗口控制（尺寸/标题/显示隐藏/最小化/最大化/还原/全屏）、DPI Per-Monitor V2 与 `ScaleChanged`、物理键码 `Key`、UTF-8 文本输入（含代理对）、IME 预编辑/上屏（IMM32 默认组合窗 + 系统候选窗）、开关文本输入（`setTextInputEnabled`，关闭后输入法不吞游戏按键）、鼠标按键/移动/进出/滚轮、原生句柄。
- **X11（Linux/FreeBSD，未编译验证）**：Xlib 窗口、EWMH 状态请求（全屏/最大化/最小化）、Map/Unmap、焦点、配置/移动事件、evdev→Key、XIM/XIC 普通文本（无 IME 组合）、鼠标/滚轮（含后退/前进）；触摸暂未接入 XInput2。
- **Wayland（Linux/FreeBSD，未编译验证）**：xdg-shell（configure/close）、wl_seat 键盘/指针/触摸、xkbcommon 文本与修饰键、客户端按键自动重复、整数输出缩放、滚轮离散/连续；`SetSize`/`Focus` 受协议限制 no-op、`Show/Hide` 仅状态事件、无 fractional-scale / text-input。
- **macOS（未编译验证）**：Cocoa NSWindow/NSView、非阻塞 nextEvent 泵、键盘 keyCode→Key + characters 文本、鼠标/滚轮、NSTouch 触控板触摸（近似坐标）、全屏/最小化/缩放、backing scale；无 IME 组合。
- **Android（未编译验证）**：`android_app`（通过 `SetAndroidApp`，与 `android_native_app_glue` 配套）、生命周期/表面失效重建、表面尺寸/密度缩放、物理键与 Unicode 文本、触摸多点、基础鼠标；无 IME/软键盘、无 Gradle 外壳。
- **iOS（未编译验证）**：UIKit `UIWindow`/`UIView`、布局/缩放、多点触摸、硬件键盘（UIKey/HID）、前后台焦点、前后台切换取消触摸；无软键盘/IME、无 `SurfaceLost`。
- **FreeBSD**：无独立后端；与 Linux 共用 X11 / Wayland 两份实现（CMake `UNIX` 分支同样生效），依赖 pkg-config 找到 libX11、wayland-client、wayland-protocols、xkbcommon。
- **RHI / WebGPU（Win32 已验证）**：`CaeliverseRHI`（wgpu-native v29.0.1.1，非 submodule）提供 `Device::Create / Resize / BeginFrame / EndFrame` 清屏帧循环；surface 来源 Win32 已验证，X11/Wayland/Android 分支未编译验证，macOS/iOS 未实现，Android/iOS 暂不构建；无纹理/管线/绑定组/绘制 API。
- **Web（Emscripten 7.0.5，无头 Edge 已验证）**：`src/platform/web/WebWindow.cpp`；canvas 选择/自动创建、CSS 尺寸与 DPR 同步（`ResizeObserver` 监听布局尺寸、`matchMedia` + `Pump` 轮询检测 DPR → `Resized`/`ScaleChanged`，帧缓冲 = CSS × DPR）、`SetSize`、键盘（`code` 优先 + `keyCode` 回退、修饰键、repeat、`TextInput`）、鼠标（进入/移动增量/按键/拖拽移出近似捕获/滚轮 deltaMode 换算）、触摸（start/move/end/cancel，pressure 恒 0）、焦点、`Show/Hide` 与 Page Visibility、`beforeunload → CloseRequested`、全屏 `requestFullscreen`/`exitFullscreen`（直接对 canvas，进入 `100vw/100vh`、退出恢复 CSS 并重新同步帧缓冲；宿主按 `Resized`/`ScaleChanged` 重绘）、`NativeHandle` 返回选择器字符串；无 IME、单页建议单窗口、`Minimize/Maximize` no-op、无 `Moved`；产物使用自定义最小 HTML 外壳 `CaeliverseBase/assets/web_shell.html`（`--shell-file`，不含 emcc 默认 logo/工具条/输出框）；`CaeliverseBase.Web` 测试（doctest，14 用例 / 540 项断言）通过，含 CPU 软件渲染 + canvas 2D 呈现、布局 resize/DPR、全屏/尺寸变化后重绘呈现用例。完整说明见 `CaeliverseBase/API.md` §3.5。
- **软件渲染场景（CPU）**：`examples/software_scene.*`（`SoftwareSceneRenderer` 跨帧缓存 FreeType 与字形）用 FreeType（`thirdparty/freetype` 子模块，`Caeliverse::Freetype`，`cmake/CaeliverseFreetype.cmake`）在 CPU 上计算 RGBA8 帧缓冲（背景 60 s RGB 循环 + 居中的 `"Caeliverse Window Test"` 5 s 颜色/大小循环），再经 `PresentSoftwareScene` 呈现：Win32 常驻 32bpp DIB Section + `BitBlt`、Web canvas 2D `putImageData`（缓存 context/ImageData）；其他平台为返回 `false` 的 stub。示例主循环 60 FPS 节拍，Win32 通过 `timeBeginPeriod(1)` 与 HWND 子类化在拖动/缩放模态循环内继续渲染，避免冻结/黑屏。仅用于窗口测试与 Demo，不是引擎渲染路径。
- IME 后续增强：TSF（替代 IMM32）、候选窗/组合窗跟随光标（需要 `setImeCursorRect` 之类接口）。
- 无边框窗口的自定义拖拽/边缘缩放命中测试、剪贴板、文件拖放、多显示器枚举、光标形状等尚未实现。
- 触摸事件 `TouchBegan/Moved/Ended/Cancelled` 已加入公共 API 并由 Wayland/Android/iOS/macOS(触控板)/Web 发出；Web 有合成事件自动化测试，其余平台尚无自动化测试。
- Web 构建（Emscripten）当前跳过 `thirdparty` 与 `CaeliverseRHI`（`CAELIVERSE_BUILD_THIRDPARTY`、`CAELIVERSE_BUILD_RHI` 默认 OFF），其余第三方库与浏览器端 WebGPU 尚未适配（浏览器 WebGPU 不在 2026-12-19 窗口修复需求内）；FreeType 仅在示例/测试需要软件渲染时按需构建。
- Web 窗口修复（2026-12-19 已完成，见 `docs/Question.md` §5 与 `docs/Current.md` §1.12）：移除 emcc 默认模板窗口（改用自定义最小 shell `assets/web_shell.html` + `cmake/CaeliverseEmscripten.cmake`）；修正缩放/DPR 映射（`ResizeObserver` + `matchMedia` + `Pump` 兜底）；全屏/退出全屏后重新同步尺寸并重绘（Demo 按 `Resized`/`ScaleChanged` 强制重绘、尺寸变化重建帧缓冲，呈现失败不再静默）；浏览器 resize 通过 canvas 跟随视口（Demo `100vw×100vh`）自动生效；测试 14 用例 / 540 断言，无头 Edge 截图与 CDP 动态视口/DPR/全屏验证通过。
