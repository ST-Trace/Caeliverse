// Web (Emscripten) 软件呈现: 把 RGBA8 CPU 帧用 Canvas 2D putImageData 直接写入 <canvas>。
// (仅由 CMake 在 EMSCRIPTEN 目标中编译。)

#include "software_scene.hpp"

#include <emscripten.h>

#include <cstdint>

// pixelsPtr: HEAPU8 中的字节偏移; 写入当前窗口 backend 管理的 canvas (尺寸必须与帧一致)。
// 缓存 canvas 的 2D context 与 ImageData, 避免每帧新分配整帧像素内存。
EM_JS(int, CaeliversePresentSoftwareFrame, (const char* selector, int pixelsPtr, int width, int height), {
  var canvas = document.querySelector(UTF8ToString(selector));
  if (!canvas || canvas.tagName !== 'CANVAS') return 0;
  if (canvas.width !== width || canvas.height !== height) return 0;
  var ctx = canvas.__caeliverseSoftwareContext2d;
  if (!ctx) {
    ctx = canvas.getContext('2d');
    if (!ctx) return 0;
    canvas.__caeliverseSoftwareContext2d = ctx;
  }
  var length = width * height * 4;
  if (pixelsPtr < 0 || pixelsPtr + length > HEAPU8.length) return 0;
  var image = canvas.__caeliverseSoftwareImage;
  if (!image || image.width !== width || image.height !== height) {
    image = ctx.createImageData(width, height);
    canvas.__caeliverseSoftwareImage = image;
  }
  image.data.set(HEAPU8.subarray(pixelsPtr, pixelsPtr + length));
  ctx.putImageData(image, 0, 0);
  return 1;
});

namespace Caeliverse::Examples {

bool PresentSoftwareScene(Base::Window& window, const std::uint8_t* rgba, int width, int height) {
    const Base::NativeWindowHandle handle = window.NativeHandle();
    if (handle.platform != Base::NativePlatform::Web || handle.window == nullptr) return false;
    if (rgba == nullptr || width <= 0 || height <= 0) return false;
    const auto* selector = static_cast<const char*>(handle.window);
    return CaeliversePresentSoftwareFrame(selector, static_cast<int>(reinterpret_cast<std::intptr_t>(rgba)), width,
                                          height) != 0;
}

} // namespace Caeliverse::Examples
