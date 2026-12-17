# FindWGPUNative.cmake
#
# 查找 wgpu-native (Rust 版 WebGPU 实现的 C API 发行包, 提供 <webgpu/webgpu.h> 与动态库)。
#
# 它**不作为 git submodule 引入** (也不使用 Dawn):
#   1. 若设置了 WGPUNative_ROOT (CMake 变量或环境变量), 直接使用该目录;
#   2. 否则若 CAELIVERSE_WGPU_NATIVE_AUTO_DOWNLOAD=ON, 把固定版本的官方预编译 zip
#      下载并解压到 <build>/_deps/wgpu-native/v<version>/<asset>/ (位于构建目录, 不入库);
#   3. 下载失败时说明原因并给出可操作提示 (手动下载 + 设置 WGPUNative_ROOT)。
#
# 发行包布局 (上游 make package):
#   include/webgpu/webgpu.h, include/webgpu/wgpu.h
#   lib/wgpu_native.dll + wgpu_native.dll.lib    (Windows MSVC, 同时含静态库 wgpu_native.lib)
#   lib/wgpu_native.dll + libwgpu_native.dll.a   (Windows GNU)
#   lib/libwgpu_native.so (+ .a)                 (Linux)
#   lib/libwgpu_native.dylib (+ .a)              (macOS)
# 这里统一使用动态库 (导入库/共享库), 不链接体积很大的静态库。
#
# 输出:
#   WGPUNative_FOUND
#   WGPUNative_ROOT          实际使用的目录
#   WGPUNative_RUNTIME_DIR   动态库所在目录
#   WGPUNative::wgpu_native  SHARED IMPORTED 目标 (名字加 :: 表示全局可见)
#
# 支持的平台: Windows x64 (MSVC / GNU), Windows ARM64 (MSVC), Linux x64 / ARM64,
# macOS x64 / ARM64。Android / iOS 发行包布局不同, 尚未接入。

include_guard(GLOBAL)

set(CAELIVERSE_WGPU_NATIVE_VERSION "29.0.1.1" CACHE STRING "wgpu-native pinned release version (without leading v)")
option(CAELIVERSE_WGPU_NATIVE_AUTO_DOWNLOAD "Download the pinned wgpu-native prebuilt release into the build tree when missing" ON)

if(TARGET WGPUNative::wgpu_native)
    set(WGPUNative_FOUND TRUE)
    return()
endif()

# ---- 1. 平台 -> 官方资产名 + SHA256 (固定版本 v29.0.1.1) ----
set(_cael_asset "")
set(_cael_sha256 "")
if(WIN32)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|x86_64|X86_64)$")
        if(MSVC)
            set(_cael_asset "wgpu-windows-x86_64-msvc-release.zip")
            set(_cael_sha256 "7e67d7445c42aeb85e30f88930fd8d7d83ee769e3390aeb1ada75ebf3cf78132")
        else()
            set(_cael_asset "wgpu-windows-x86_64-gnu-release.zip")
            set(_cael_sha256 "d471e3614733c1d4ddd61bfd19868356477d0d37bf531bf8c6cb64a7f579bd2a")
        endif()
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64|AARCH64)$" AND MSVC)
        set(_cael_asset "wgpu-windows-aarch64-msvc-release.zip")
        set(_cael_sha256 "4a876421a8c1e5fe72f849b3722214280fe485cb1c56f77f8b0c82414be5b29f")
    endif()
elseif(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
        set(_cael_asset "wgpu-macos-aarch64-release.zip")
        set(_cael_sha256 "a5797a37b1adf720bcd5dcffb291edbbd5b7b14be0a3874c28e6393a655a7a3e")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        set(_cael_asset "wgpu-macos-x86_64-release.zip")
        set(_cael_sha256 "8e2f7378548ddd0e2cf21e7d864dda46e953f0af724855a33778b85ead206d41")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        set(_cael_asset "wgpu-linux-x86_64-release.zip")
        set(_cael_sha256 "95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
        set(_cael_asset "wgpu-linux-aarch64-release.zip")
        set(_cael_sha256 "015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a")
    endif()
endif()

# ---- 2. 解析 wgpu-native 目录 ----
set(_cael_root "")
if(WGPUNative_ROOT)
    set(_cael_root "${WGPUNative_ROOT}")
elseif(DEFINED ENV{WGPUNative_ROOT} AND NOT "$ENV{WGPUNative_ROOT}" STREQUAL "")
    set(_cael_root "$ENV{WGPUNative_ROOT}")
endif()

if(NOT _cael_root)
    if(_cael_asset STREQUAL "")
        set(WGPUNative_FOUND FALSE)
        set(WGPUNative_NOT_FOUND_MESSAGE
            "WGPUNative: 当前平台 (${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR}) 没有预置下载配置; "
            "请手动下载并解压 wgpu-native 发行包, 然后设置 -DWGPUNative_ROOT=<目录> "
            "(目录需包含 include/webgpu/webgpu.h 与 lib/)。")
        return()
    endif()

    string(REGEX REPLACE "\\.zip$" "" _cael_asset_stem "${_cael_asset}")
    set(_cael_cache_root "${CMAKE_BINARY_DIR}/_deps/wgpu-native/v${CAELIVERSE_WGPU_NATIVE_VERSION}")
    set(_cael_root "${_cael_cache_root}/${_cael_asset_stem}")

    if(NOT EXISTS "${_cael_root}/include/webgpu/webgpu.h")
        if(NOT CAELIVERSE_WGPU_NATIVE_AUTO_DOWNLOAD)
            set(WGPUNative_FOUND FALSE)
            set(WGPUNative_NOT_FOUND_MESSAGE
                "WGPUNative: 未找到 wgpu-native (${_cael_root}) 且 CAELIVERSE_WGPU_NATIVE_AUTO_DOWNLOAD=OFF; "
                "请手动解压 wgpu-native 发行包并设置 -DWGPUNative_ROOT=<目录>。")
            return()
        endif()

        set(_cael_zip "${_cael_cache_root}/${_cael_asset}")
        if(NOT EXISTS "${_cael_zip}")
            file(MAKE_DIRECTORY "${_cael_cache_root}")
            message(STATUS "WGPUNative: downloading ${_cael_asset} (v${CAELIVERSE_WGPU_NATIVE_VERSION}) ...")
            file(DOWNLOAD
                "https://github.com/gfx-rs/wgpu-native/releases/download/v${CAELIVERSE_WGPU_NATIVE_VERSION}/${_cael_asset}"
                "${_cael_zip}"
                EXPECTED_HASH SHA256=${_cael_sha256}
                STATUS _cael_download_status
                LOG _cael_download_log)
            list(GET _cael_download_status 0 _cael_download_code)
            list(GET _cael_download_status 1 _cael_download_message)
            if(NOT _cael_download_code EQUAL 0)
                file(REMOVE "${_cael_zip}")
                set(WGPUNative_FOUND FALSE)
                set(WGPUNative_NOT_FOUND_MESSAGE
                    "WGPUNative: 下载 ${_cael_asset} 失败 (${_cael_download_code}: ${_cael_download_message})。"
                    "可手动下载 https://github.com/gfx-rs/wgpu-native/releases/tag/v${CAELIVERSE_WGPU_NATIVE_VERSION} "
                    "中的 ${_cael_asset}, 解压后设置 -DWGPUNative_ROOT=<解压目录>, 或关闭 CAELIVERSE_BUILD_RHI。")
                return()
            endif()
        endif()

        message(STATUS "WGPUNative: extracting ${_cael_zip}")
        file(ARCHIVE_EXTRACT INPUT "${_cael_zip}" DESTINATION "${_cael_root}")
    endif()
endif()

# ---- 3. 校验并创建导入目标 ----
set(_cael_include_dir "${_cael_root}/include")
set(_cael_runtime_dir "${_cael_root}/lib")
set(_cael_header "${_cael_include_dir}/webgpu/webgpu.h")

if(NOT EXISTS "${_cael_header}")
    set(WGPUNative_FOUND FALSE)
    set(WGPUNative_NOT_FOUND_MESSAGE
        "WGPUNative: 在 '${_cael_root}' 下未找到 include/webgpu/webgpu.h; "
        "请设置 WGPUNative_ROOT 为 wgpu-native 发行包解压目录 (含 include/ 与 lib/)。")
    return()
endif()

set(_cael_implib "")
set(_cael_dll "")
set(_cael_shared_lib "")
if(WIN32)
    if(MSVC)
        set(_cael_implib "${_cael_runtime_dir}/wgpu_native.dll.lib")
    else()
        set(_cael_implib "${_cael_runtime_dir}/libwgpu_native.dll.a")
    endif()
    set(_cael_dll "${_cael_runtime_dir}/wgpu_native.dll")
    if(NOT EXISTS "${_cael_implib}" OR NOT EXISTS "${_cael_dll}")
        set(WGPUNative_FOUND FALSE)
        set(WGPUNative_NOT_FOUND_MESSAGE
            "WGPUNative: 在 '${_cael_runtime_dir}' 下未找到 wgpu_native.dll 或导入库 (${_cael_implib})。")
        return()
    endif()
elseif(APPLE)
    set(_cael_shared_lib "${_cael_runtime_dir}/libwgpu_native.dylib")
else()
    set(_cael_shared_lib "${_cael_runtime_dir}/libwgpu_native.so")
endif()

if(NOT WIN32 AND NOT EXISTS "${_cael_shared_lib}")
    set(WGPUNative_FOUND FALSE)
    set(WGPUNative_NOT_FOUND_MESSAGE "WGPUNative: 在 '${_cael_runtime_dir}' 下未找到 ${_cael_shared_lib}。")
    return()
endif()

add_library(WGPUNative::wgpu_native SHARED IMPORTED GLOBAL)
set_target_properties(WGPUNative::wgpu_native PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${_cael_include_dir}"
)
if(WIN32)
    set_target_properties(WGPUNative::wgpu_native PROPERTIES
        IMPORTED_IMPLIB "${_cael_implib}"
        IMPORTED_LOCATION "${_cael_dll}"
    )
else()
    set_target_properties(WGPUNative::wgpu_native PROPERTIES
        IMPORTED_LOCATION "${_cael_shared_lib}"
    )
endif()

set(WGPUNative_ROOT "${_cael_root}" CACHE INTERNAL "Resolved wgpu-native distribution directory")
set(WGPUNative_RUNTIME_DIR "${_cael_runtime_dir}" CACHE INTERNAL "Resolved wgpu-native runtime library directory")
set(WGPUNative_FOUND TRUE)
