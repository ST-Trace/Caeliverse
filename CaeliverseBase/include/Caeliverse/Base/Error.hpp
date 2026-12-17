#pragma once

#include <cstdint>
#include <expected>
#include <string>

namespace Caeliverse::Base {

enum class ErrorCode : std::uint8_t {
    InvalidArgument,
    UnsupportedPlatform,
    WindowCreationFailed,
    PlatformFailure,
    GraphicsInitializationFailed, // 图形设备初始化失败 (surface / adapter / device / 交换链配置)
};

struct Error {
    ErrorCode code = ErrorCode::PlatformFailure;
    std::uint32_t systemCode = 0; // GetLastError() 等平台错误码, 0 表示无
    std::string message;
};

template <typename T>
using Result = std::expected<T, Error>;

} // namespace Caeliverse::Base
