# CaeliverseBase
# 跨平台基础层: 窗口 / 事件 / 原生句柄
#
# 公共头文件位于 include/Caeliverse/Base, 不出现任何平台类型;
# 平台实现位于 src/platform/<platform>/, 由 CMake 按目标平台选择:
#   Windows -> win32;  Linux/FreeBSD -> linux (X11 + Wayland, 运行时选择);
#   macOS -> macos (Cocoa); iOS -> ios (UIKit); Android -> android (NDK android_app)。

set(CAELIVERSE_BASE_SOURCES
    src/shared/Utf.cpp
    src/shared/Utf.hpp
)

set(CAELIVERSE_BASE_PLATFORM_INCLUDE_DIRS "")
set(CAELIVERSE_BASE_PLATFORM_LIBS "")

if(WIN32)
    list(APPEND CAELIVERSE_BASE_SOURCES
        src/platform/win32/Win32Window.cpp
    )
else()
    # 非 Win32 平台共用统一的状态/队列实现 (Win32 保留其原有独立实现)
    list(APPEND CAELIVERSE_BASE_SOURCES
        src/shared/WindowBackend.hpp
        src/shared/WindowCommon.cpp
    )

    if(ANDROID)
        list(APPEND CAELIVERSE_BASE_SOURCES
            src/platform/android/AndroidWindow.cpp
        )
        find_path(CAELIVERSE_NATIVE_APP_GLUE_INCLUDE_DIR
            NAMES native_app_glue.h
            PATHS "${ANDROID_NDK}/sources/android/native_app_glue"
            NO_DEFAULT_PATH
        )
        if(NOT CAELIVERSE_NATIVE_APP_GLUE_INCLUDE_DIR)
            message(FATAL_ERROR
                "CaeliverseBase: android_native_app_glue.h not found. "
                "Set ANDROID_NDK or use an NDK that contains sources/android/native_app_glue.")
        endif()
        list(APPEND CAELIVERSE_BASE_PLATFORM_INCLUDE_DIRS "${CAELIVERSE_NATIVE_APP_GLUE_INCLUDE_DIR}")
        list(APPEND CAELIVERSE_BASE_PLATFORM_LIBS android log)
    elseif(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS")
        list(APPEND CAELIVERSE_BASE_SOURCES
            src/platform/ios/IosWindow.mm
        )
        find_library(CAELIVERSE_UIKIT_FRAMEWORK UIKit REQUIRED)
        list(APPEND CAELIVERSE_BASE_PLATFORM_LIBS "${CAELIVERSE_UIKIT_FRAMEWORK}")
    elseif(APPLE)
        list(APPEND CAELIVERSE_BASE_SOURCES
            src/platform/macos/MacWindow.mm
        )
        find_library(CAELIVERSE_COCOA_FRAMEWORK Cocoa REQUIRED)
        list(APPEND CAELIVERSE_BASE_PLATFORM_LIBS "${CAELIVERSE_COCOA_FRAMEWORK}")
    elseif(UNIX)
        # Linux / FreeBSD 等: 同时编译 X11 与 Wayland 后端, 运行时按 XDG_SESSION_TYPE 选择
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(CAELIVERSE_WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
        pkg_check_modules(CAELIVERSE_XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
        pkg_check_modules(CAELIVERSE_WAYLAND_PROTOCOLS REQUIRED wayland-protocols)
        pkg_get_variable(CAELIVERSE_WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
        find_program(CAELIVERSE_WAYLAND_SCANNER NAMES wayland-scanner REQUIRED)

        set(CAELIVERSE_XDG_SHELL_XML "${CAELIVERSE_WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
        if(NOT EXISTS "${CAELIVERSE_XDG_SHELL_XML}")
            message(FATAL_ERROR "CaeliverseBase: xdg-shell.xml not found at ${CAELIVERSE_XDG_SHELL_XML}")
        endif()
        set(CAELIVERSE_WAYLAND_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/wayland")
        file(MAKE_DIRECTORY "${CAELIVERSE_WAYLAND_GEN_DIR}")
        set(CAELIVERSE_XDG_SHELL_HEADER "${CAELIVERSE_WAYLAND_GEN_DIR}/xdg-shell-client-protocol.h")
        set(CAELIVERSE_XDG_SHELL_CODE "${CAELIVERSE_WAYLAND_GEN_DIR}/xdg-shell-protocol.c")

        add_custom_command(
            OUTPUT "${CAELIVERSE_XDG_SHELL_HEADER}"
            COMMAND "${CAELIVERSE_WAYLAND_SCANNER}" client-header "${CAELIVERSE_XDG_SHELL_XML}" "${CAELIVERSE_XDG_SHELL_HEADER}"
            DEPENDS "${CAELIVERSE_XDG_SHELL_XML}"
            COMMENT "Generating xdg-shell client protocol header"
        )
        add_custom_command(
            OUTPUT "${CAELIVERSE_XDG_SHELL_CODE}"
            COMMAND "${CAELIVERSE_WAYLAND_SCANNER}" private-code "${CAELIVERSE_XDG_SHELL_XML}" "${CAELIVERSE_XDG_SHELL_CODE}"
            DEPENDS "${CAELIVERSE_XDG_SHELL_XML}"
            COMMENT "Generating xdg-shell protocol code"
        )

        list(APPEND CAELIVERSE_BASE_SOURCES
            src/platform/linux/LinuxDispatch.cpp
            src/platform/linux/X11Window.cpp
            src/platform/linux/WaylandWindow.cpp
            src/platform/linux/EvdevKeys.hpp
            src/platform/linux/LinuxBackends.hpp
            "${CAELIVERSE_XDG_SHELL_HEADER}"
            "${CAELIVERSE_XDG_SHELL_CODE}"
        )
        set_source_files_properties("${CAELIVERSE_XDG_SHELL_CODE}" PROPERTIES GENERATED TRUE)
        list(APPEND CAELIVERSE_BASE_PLATFORM_INCLUDE_DIRS "${CAELIVERSE_WAYLAND_GEN_DIR}")
        find_package(X11 REQUIRED)
        list(APPEND CAELIVERSE_BASE_PLATFORM_LIBS
            X11::X11
            PkgConfig::CAELIVERSE_WAYLAND_CLIENT
            PkgConfig::CAELIVERSE_XKBCOMMON
        )
    else()
        message(FATAL_ERROR "CaeliverseBase: unsupported platform '${CMAKE_SYSTEM_NAME}'.")
    endif()
endif()

if(APPLE)
    enable_language(OBJCXX)
endif()

add_library(CaeliverseBase STATIC ${CAELIVERSE_BASE_SOURCES})
add_library(Caeliverse::Base ALIAS CaeliverseBase)

target_include_directories(CaeliverseBase
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        ${CAELIVERSE_BASE_PLATFORM_INCLUDE_DIRS}
)

# MSVC 的 C++26 由 /std:c++latest 提供 (见根 CMakeLists.txt), 不走 CXX26 方言特性
if(NOT MSVC)
    target_compile_features(CaeliverseBase PUBLIC cxx_std_26)
endif()

if(APPLE)
    set_target_properties(CaeliverseBase PROPERTIES
        OBJCXX_STANDARD 26
        OBJCXX_STANDARD_REQUIRED ON
    )
    target_compile_options(CaeliverseBase PRIVATE
        "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>"
    )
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
elseif(CAELIVERSE_BASE_PLATFORM_LIBS)
    target_link_libraries(CaeliverseBase PRIVATE ${CAELIVERSE_BASE_PLATFORM_LIBS})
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
