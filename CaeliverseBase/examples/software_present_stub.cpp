// 其他平台 (X11 / Wayland / macOS / Android / iOS) 的软件呈现尚未接入:
// 窗口后端可用, 但仍需按平台实现帧缓冲上传 (XPutImage / wl_shm / CALayer / ANativeWindow 等),
// 目前由示例/测试的 CPU 计算部分照常运行, 呈现返回 false。

#include "software_scene.hpp"

namespace Caeliverse::Examples {

bool PresentSoftwareScene(Base::Window& /*window*/, const std::uint8_t* /*rgba*/, int /*width*/, int /*height*/) {
    return false;
}

} // namespace Caeliverse::Examples
