#pragma once

#include <cstdint>

namespace Caeliverse::Base {

enum class NativePlatform : std::uint8_t {
    Unknown = 0,
    Win32,
    Android,
    macOS,
    iOS,
    X11,
    Wayland,
    Web,
};

// 平台原生窗口句柄 (纯 C++ 公共头文件, 不引入任何平台头文件)。
//
// 这是 Base 与后续渲染层 (RHI) 之间唯一的窗口/表面交接点:
//   | 平台    | window                                   | display                 | windowId        |
//   |---------|------------------------------------------|-------------------------|-----------------|
//   | Win32   | HWND                                     | HINSTANCE               | 0               |
//   | Android | ANativeWindow*                           | nullptr                 | 0               |
//   | macOS   | NSView* (contentView, 可挂 CAMetalLayer)  | NSWindow*               | 0               |
//   | iOS     | UIView* (根视图, 可挂 CAMetalLayer)       | UIWindow*               | 0               |
//   | X11     | nullptr                                  | Display*                | Window (XID)    |
//   | Wayland | wl_surface*                              | wl_display*             | 0               |
//   | Web     | canvas CSS 选择器 (UTF-8 char*, "#canvas")| nullptr                 | 0               |
//   (Web 的 window 指向后端持有的 NUL 结尾选择器字符串, 窗口存活期间有效; 交给 Emscripten/JS 查找同一 canvas)
//
// 各图形 API 的取用方式 (RHI 层实现, 不属于 Base):
//   - OpenGL:    Win32: GetDC((HWND)window) / WGL; X11: GLX(display, windowId);
//                macOS: NSOpenGLContext with NSView; Android: EGL + ANativeWindow
//                (GLES 经 ANGLE 时同样用 EGL + 原生窗口/HDC)
//   - Vulkan:    Win32: VkWin32SurfaceCreateInfoKHR{hinstance=display, hwnd=window}
//                Android: VkAndroidSurfaceCreateInfoKHR{window}; X11: VkXlibSurfaceCreateInfoKHR{display, windowId};
//                Wayland: VkWaylandSurfaceCreateInfoKHR{display, surface=window}; macOS: MoltenVK (NSView)
//   - Metal:     macOS: NSView (contentView) / 自建 CAMetalLayer; 需要时用 Vulkan->Metal 转译库 (如 MoltenVK)
//   - WebGPU:    Win32: WGPUSurfaceSourceWindowsHWND{display, window}; Android: ...AndroidNativeWindow{window};
//                X11: ...XlibWindow{display, windowId}; Wayland: ...WaylandSurface{display, surface}; macOS: ...MetalLayer
struct NativeWindowHandle {
    NativePlatform platform = NativePlatform::Unknown;
    void* window = nullptr;
    void* display = nullptr;
    std::uintptr_t windowId = 0;
};

} // namespace Caeliverse::Base
