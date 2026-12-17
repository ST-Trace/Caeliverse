#pragma once

#include <memory>

#include "shared/WindowBackend.hpp"

namespace Caeliverse::Base {

Result<std::unique_ptr<PlatformBackend>> CreateX11Backend(WindowState& state, const WindowDesc& desc);
Result<std::unique_ptr<PlatformBackend>> CreateWaylandBackend(WindowState& state, const WindowDesc& desc);

} // namespace Caeliverse::Base
