// Win32 软件呈现: 直接把 RGBA8 CPU 帧转换写入一个常驻的 32bpp DIB Section,
// 再用内存 DC BitBlt 到窗口客户区 (仅由 CMake 在 WIN32 目标中编译)。

#include "software_scene.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace Caeliverse::Examples {
namespace {

// 常驻的内存 DIB Section (按尺寸复用): 避免每帧分配数 MB 像素内存与重走
// StretchDIBits 的 DIB 解析路径。呈现只在窗口所属 UI 线程调用, thread_local 足够。
struct Win32DibSurface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ oldBitmap = nullptr;
    std::uint8_t* bits = nullptr;
    int width = 0;
    int height = 0;

    ~Win32DibSurface() { Reset(); }

    void Reset() {
        if (dc != nullptr) {
            if (oldBitmap != nullptr && oldBitmap != HGDI_ERROR) SelectObject(dc, oldBitmap);
            if (bitmap != nullptr) DeleteObject(bitmap);
            DeleteDC(dc);
        }
        dc = nullptr;
        bitmap = nullptr;
        oldBitmap = nullptr;
        bits = nullptr;
        width = 0;
        height = 0;
    }

    bool Ensure(int w, int h) {
        if (dc != nullptr && bitmap != nullptr && bits != nullptr && width == w && height == h) return true;
        Reset();
        dc = CreateCompatibleDC(nullptr);
        if (dc == nullptr) return false;

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h; // 负数: 顶行在前, 与 RGBA 缓冲一致
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        void* pixels = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (bitmap == nullptr || pixels == nullptr) {
            Reset();
            return false;
        }
        oldBitmap = SelectObject(dc, bitmap);
        if (oldBitmap == nullptr || oldBitmap == HGDI_ERROR) {
            Reset();
            return false;
        }
        bits = static_cast<std::uint8_t*>(pixels);
        width = w;
        height = h;
        return true;
    }
};

thread_local Win32DibSurface gDibSurface;

} // namespace

bool PresentSoftwareScene(Base::Window& window, const std::uint8_t* rgba, int width, int height) {
    const Base::NativeWindowHandle handle = window.NativeHandle();
    if (handle.platform != Base::NativePlatform::Win32 || handle.window == nullptr) return false;
    if (rgba == nullptr || width <= 0 || height <= 0) return false;

    Win32DibSurface& surface = gDibSurface;
    if (!surface.Ensure(width, height)) return false;

    // 32bpp BI_RGB 的字节序是 BGRA; 直接写进 DIB 像素内存 (小端下按 32 位交换 R/B)。
    const std::size_t pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::uint8_t* dstBytes = surface.bits;
    bool convertedFast = false;
#if !defined(__BYTE_ORDER__) || (__BYTE_ORDER__ != __ORDER_BIG_ENDIAN__)
    if ((reinterpret_cast<std::uintptr_t>(rgba) & 3u) == 0) {
        const auto* src = reinterpret_cast<const std::uint32_t*>(rgba);
        auto* dst = reinterpret_cast<std::uint32_t*>(dstBytes);
        for (std::size_t i = 0; i < pixelCount; ++i) {
            const std::uint32_t p = src[i];
            dst[i] = (p & 0xFF00FF00u) | ((p & 0x00FF0000u) >> 16) | ((p & 0x000000FFu) << 16);
        }
        convertedFast = true;
    }
#endif
    if (!convertedFast) {
        for (std::size_t i = 0; i < pixelCount; ++i) {
            const std::size_t offset = i * 4;
            dstBytes[offset + 0] = rgba[offset + 2];
            dstBytes[offset + 1] = rgba[offset + 1];
            dstBytes[offset + 2] = rgba[offset + 0];
            dstBytes[offset + 3] = 255;
        }
    }

    HWND hwnd = static_cast<HWND>(handle.window);
    HDC windowDc = GetDC(hwnd);
    if (windowDc == nullptr) return false;
    const BOOL copied = BitBlt(windowDc, 0, 0, width, height, surface.dc, 0, 0, SRCCOPY);
    ReleaseDC(hwnd, windowDc);
    return copied != FALSE;
}

} // namespace Caeliverse::Examples
