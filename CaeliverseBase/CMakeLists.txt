# CaeliverseBase
# 跨平台基础层: 窗口 / 事件 / 原生句柄 / IME
#
# 公共头文件位于 include/Caeliverse/Base, 不出现任何平台类型;
# 平台实现位于 src/platform/<platform>/, 由 CMake 按目标平台选择。

set(CAELIVERSE_BASE_SOURCES
    src/shared/Utf.cpp
    src/shared/Utf.hpp
)

if(WIN32)
    list(APPEND CAELIVERSE_BASE_SOURCES
        src/platform/win32/Win32Window.cpp
    )
elseif(ANDROID)
    message(FATAL_ERROR "CaeliverseBase: Android backend is not implemented yet.")
elseif(APPLE)
    message(FATAL_ERROR "CaeliverseBase: macOS/iOS backend is not implemented yet.")
elseif(UNIX)
    message(FATAL_ERROR "CaeliverseBase: X11/Wayland backend is not implemented yet.")
else()
    message(FATAL_ERROR "CaeliverseBase: unsupported platform '${CMAKE_SYSTEM_NAME}'.")
endif()

add_library(CaeliverseBase STATIC ${CAELIVERSE_BASE_SOURCES})
add_library(Caeliverse::Base ALIAS CaeliverseBase)

target_include_directories(CaeliverseBase
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# MSVC 的 C++26 由 /std:c++latest 提供 (见根 CMakeLists.txt), 不走 CXX26 方言特性
if(NOT MSVC)
    target_compile_features(CaeliverseBase PUBLIC cxx_std_26)
endif()

if(WIN32)
    target_compile_definitions(CaeliverseBase PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
    )
    target_link_libraries(CaeliverseBase PRIVATE
        user32
        gdi32
        imm32
    )
endif()

if(CAELIVERSE_BUILD_EXAMPLES)
    add_executable(CaeliverseWindowDemo examples/window_demo.cpp)
    target_link_libraries(CaeliverseWindowDemo PRIVATE Caeliverse::Base)
endif()

if(CAELIVERSE_BUILD_TESTS AND WIN32)
    add_executable(CaeliverseBaseWindowTests tests/win32/window_tests.cpp)
    target_link_libraries(CaeliverseBaseWindowTests PRIVATE Caeliverse::Base)
    add_test(NAME CaeliverseBase.Window COMMAND CaeliverseBaseWindowTests)
endif()
