// Linux / BSD 运行时后端选择:
//   XDG_SESSION_TYPE=wayland (或只有 WAYLAND_DISPLAY) -> 先 Wayland, 失败且存在 DISPLAY 时回落 X11 (XWayland);
//   其他情况 (x11 / tty / 未设置) -> 先 X11, 失败且存在 WAYLAND_DISPLAY 时回落 Wayland。

#include "platform/linux/LinuxBackends.hpp"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <utility>

namespace Caeliverse::Base {
namespace {

bool HasEnv(const char* name) noexcept {
    const char* value = std::getenv(name);
    return value != nullptr && value[0] != '\0';
}

} // namespace

Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc) {
    const char* session = std::getenv("XDG_SESSION_TYPE");
    const bool sessionWayland = session != nullptr && std::strcmp(session, "wayland") == 0;
    const bool hasWayland = HasEnv("WAYLAND_DISPLAY");
    const bool hasX11 = HasEnv("DISPLAY");
    const bool preferWayland = sessionWayland || (hasWayland && !hasX11);

    if (preferWayland) {
        auto wayland = CreateWaylandBackend(state, desc);
        if (wayland) return wayland;
        if (hasX11) {
            auto x11 = CreateX11Backend(state, desc);
            if (x11) return x11;
            return std::unexpected(Error{ErrorCode::PlatformFailure, x11.error().systemCode,
                                         "Wayland and X11 backends both failed: " + x11.error().message});
        }
        return wayland;
    }

    if (hasX11) {
        auto x11 = CreateX11Backend(state, desc);
        if (x11) return x11;
        if (hasWayland) {
            auto wayland = CreateWaylandBackend(state, desc);
            if (wayland) return wayland;
            return std::unexpected(Error{ErrorCode::PlatformFailure, wayland.error().systemCode,
                                         "X11 and Wayland backends both failed: " + wayland.error().message});
        }
        return x11;
    }

    if (hasWayland) return CreateWaylandBackend(state, desc);
    return std::unexpected(Error{ErrorCode::PlatformFailure, 0,
                                 "No display server available (DISPLAY / WAYLAND_DISPLAY are unset)"});
}

} // namespace Caeliverse::Base
