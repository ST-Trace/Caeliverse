# thirdparty: 统一接入以 git submodule 引入的第三方库
#
# 约定:
# - 全部按静态库构建, 关闭各库自带的测试 / 示例 / 安装规则;
# - 消费方优先链接 Caeliverse::<Name> 别名, 不直接依赖上游 target 命名;
# - 子模块目录保持只读, 所有构建选项都在本文件中设置。

# 第三方依赖统一放在 thirdparty/ 下, 由本文件统一配置
# 子项目内部开关隔离:
# zlib-ng / libpng / Jolt / doctest 等通过 option() 或自身 CMakeLists 会把大量内部开关
# (PNG_*, ZLIB_*, JPH_*, CMAKE_THREAD_* 等) 写进工程 CMakeCache, 泄漏到后续 CaeliverseBase /
# CaeliverseRHI 和下次配置。这里在引入所有子项目前快照整个 cache, 全部配置完成后还原:
# 本文件之前已存在的条目恢复为原值, 子项目新建的条目删除, 使 cache 只保留工程自身的配置。
function(caeliverse_thirdparty_cache_begin)
    get_cmake_property(_vars CACHE_VARIABLES)
    set_property(GLOBAL PROPERTY CAELIVERSE_THIRDPARTY_CACHE_VARS "${_vars}")
    foreach(_v IN LISTS _vars)
        get_property(_type CACHE "${_v}" PROPERTY TYPE)
        get_property(_value CACHE "${_v}" PROPERTY VALUE)
        set_property(GLOBAL PROPERTY "CAELIVERSE_THIRDPARTY_OLD_TYPE_${_v}" "${_type}")
        set_property(GLOBAL PROPERTY "CAELIVERSE_THIRDPARTY_OLD_VALUE_${_v}" "${_value}")
    endforeach()
endfunction()

function(caeliverse_thirdparty_cache_end)
    get_cmake_property(_vars CACHE_VARIABLES)
    get_property(_old_vars GLOBAL PROPERTY CAELIVERSE_THIRDPARTY_CACHE_VARS)
    foreach(_v IN LISTS _vars)
        list(FIND _old_vars "${_v}" _index)
        if(_index GREATER -1)
            get_property(_type GLOBAL PROPERTY "CAELIVERSE_THIRDPARTY_OLD_TYPE_${_v}")
            get_property(_value GLOBAL PROPERTY "CAELIVERSE_THIRDPARTY_OLD_VALUE_${_v}")
            get_property(_current CACHE "${_v}" PROPERTY VALUE)
            if(NOT "${_current}" STREQUAL "${_value}")
                if(NOT _type MATCHES "^(BOOL|FILEPATH|PATH|STRING|INTERNAL)$")
                    set(_type STRING)
                endif()
                set("${_v}" "${_value}" CACHE "${_type}" "Restored after thirdparty configuration" FORCE)
            endif()
        else()
            unset("${_v}" CACHE)
        endif()
    endforeach()
endfunction()

caeliverse_thirdparty_cache_begin()

find_package(Threads REQUIRED)

# 所有子项目默认构建静态库 (zlib-ng / Jolt / kcp 等会读取该变量)
set(BUILD_SHARED_LIBS OFF)

# ----------------------------------------------------------------------------
# zlib-ng: zlib 兼容 API 的压缩库 (ZLIB_COMPAT=ON), 供 libpng 与引擎共用
# 上游 target: zlib (别名 zlibstatic), 同时作为 ZLIB::ZLIB
# ----------------------------------------------------------------------------
set(ZLIB_COMPAT ON CACHE BOOL "zlib-ng 提供 zlib 兼容 API / 头文件" FORCE)
set(ZLIB_ENABLE_TESTS OFF CACHE BOOL "关闭 zlib-ng 测试" FORCE)
set(ZLIBNG_ENABLE_TESTS OFF CACHE BOOL "关闭 zlib-ng 专有测试" FORCE)
set(WITH_GTEST OFF CACHE BOOL "关闭 zlib-ng gtest" FORCE)
set(WITH_FUZZERS OFF CACHE BOOL "关闭 zlib-ng fuzz" FORCE)
set(WITH_BENCHMARKS OFF CACHE BOOL "关闭 zlib-ng 基准测试" FORCE)
set(WITH_BENCHMARK_APPS OFF CACHE BOOL "关闭 zlib-ng 基准程序" FORCE)

add_subdirectory(zlib-ng)

add_library(ZLIB::ZLIB ALIAS zlib)
add_library(Caeliverse::Zlib ALIAS zlib)

# ----------------------------------------------------------------------------
# libpng: 依赖 ZLIB::ZLIB (由上面的 zlib-ng 提供, 见 cmake/FindZLIB.cmake)
# 上游 target: png_static
# ----------------------------------------------------------------------------
set(PNG_SHARED OFF CACHE BOOL "关闭 libpng 动态库" FORCE)
set(PNG_STATIC ON CACHE BOOL "构建 libpng 静态库" FORCE)
set(PNG_TESTS OFF CACHE BOOL "关闭 libpng 测试" FORCE)
set(PNG_TOOLS OFF CACHE BOOL "关闭 libpng 命令行工具" FORCE)
set(PNG_FRAMEWORK OFF CACHE BOOL "关闭 libpng framework" FORCE)

add_subdirectory(libpng)

add_library(Caeliverse::Png ALIAS png_static)

# ----------------------------------------------------------------------------
# libjpeg-turbo: JPEG 编解码 (核心 libjpeg API, 不依赖外部 zlib)
# 上游明确禁止 add_subdirectory(), 要求使用 ExternalProject_Add() 独立构建,
# 再由这里按配置导入静态库 target: jpeg-static
# ----------------------------------------------------------------------------
include(ExternalProject)
# CMake 4.5+: ExternalProject 默认把 CMAKE_INSTALL_PREFIX 指向构建树内的 INSTALL_DIR,
# 避免外部项目误装到系统前缀 (这里已禁用安装步骤, 仅消除 CMP0225 作者警告)
if(POLICY CMP0225)
    cmake_policy(SET CMP0225 NEW)
endif()

set(CAELIVERSE_JPEG_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/libjpeg-turbo-build")

set(CAELIVERSE_JPEG_CMAKE_ARGS
    -DENABLE_SHARED=OFF
    -DENABLE_STATIC=ON
    # TurboJPEG 静态库内嵌了自带的 zlib 对象, 与 zlib-ng 同时链接会产生重复符号,
    # 因此只提供核心 libjpeg API (jpeg-static); 需要 TurboJPEG 时另行接入系统 zlib。
    -DWITH_TURBOJPEG=OFF
    -DWITH_TOOLS=OFF
    -DWITH_TESTS=OFF
    -DWITH_FUZZ=OFF
    # 与本项目一致使用动态 MSVC CRT (上游默认 OFF 会强制静态 CRT 导致链接不匹配)
    -DWITH_CRT_DLL=ON
)
if(CMAKE_BUILD_TYPE)
    list(APPEND CAELIVERSE_JPEG_CMAKE_ARGS -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE})
endif()
# x86 SIMD 需要 nasm; 未安装时退回纯 C 实现
find_program(CAELIVERSE_NASM_EXECUTABLE NAMES nasm)
if(NOT CAELIVERSE_NASM_EXECUTABLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|i[3-6]86)$")
    list(APPEND CAELIVERSE_JPEG_CMAKE_ARGS -DWITH_SIMD=OFF)
endif()

if(MSVC)
    set(CAELIVERSE_JPEG_LIB_NAME "jpeg-static")
else()
    set(CAELIVERSE_JPEG_LIB_NAME "jpeg")
endif()
set(CAELIVERSE_JPEG_LIB_FILE
    "${CMAKE_STATIC_LIBRARY_PREFIX}${CAELIVERSE_JPEG_LIB_NAME}${CMAKE_STATIC_LIBRARY_SUFFIX}")

# 不执行安装: 直接从嵌套构建目录按配置导入静态库, 支持多配置生成器 (Debug/Release 互不覆盖)
get_property(CAELIVERSE_IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
set(CAELIVERSE_JPEG_LIBRARIES "")
set(CAELIVERSE_JPEG_LIB_PROPERTIES "")
if(CAELIVERSE_IS_MULTI_CONFIG)
    set(CAELIVERSE_JPEG_CONFIGURATIONS "")
    foreach(_cfg Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${_cfg}" _CFG)
        set(_lib "${CAELIVERSE_JPEG_BUILD_DIR}/${_cfg}/${CAELIVERSE_JPEG_LIB_FILE}")
        list(APPEND CAELIVERSE_JPEG_LIBRARIES "${_lib}")
        list(APPEND CAELIVERSE_JPEG_LIB_PROPERTIES "IMPORTED_LOCATION_${_CFG}" "${_lib}")
        list(APPEND CAELIVERSE_JPEG_CONFIGURATIONS "${_cfg}")
    endforeach()
else()
    set(_lib "${CAELIVERSE_JPEG_BUILD_DIR}/${CAELIVERSE_JPEG_LIB_FILE}")
    list(APPEND CAELIVERSE_JPEG_LIBRARIES "${_lib}")
    list(APPEND CAELIVERSE_JPEG_LIB_PROPERTIES "IMPORTED_LOCATION" "${_lib}")
endif()

# 嵌套构建目录在构建期才生成头文件, 预先建目录满足 imported target 的生成期检查
file(MAKE_DIRECTORY "${CAELIVERSE_JPEG_BUILD_DIR}")

ExternalProject_Add(libjpeg_turbo_ext
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libjpeg-turbo"
    BINARY_DIR "${CAELIVERSE_JPEG_BUILD_DIR}"
    CMAKE_ARGS ${CAELIVERSE_JPEG_CMAKE_ARGS}
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS ${CAELIVERSE_JPEG_LIBRARIES}
)

# 头文件: 源码目录 (jpeglib.h 等) + 嵌套构建目录 (生成的 jconfig.h)
add_library(jpeg-static STATIC IMPORTED GLOBAL)
set_target_properties(jpeg-static PROPERTIES
    ${CAELIVERSE_JPEG_LIB_PROPERTIES}
    INTERFACE_INCLUDE_DIRECTORIES
        "${CMAKE_CURRENT_SOURCE_DIR}/libjpeg-turbo/src;${CAELIVERSE_JPEG_BUILD_DIR}"
)
if(CAELIVERSE_IS_MULTI_CONFIG)
    set_property(TARGET jpeg-static PROPERTY IMPORTED_CONFIGURATIONS
        "${CAELIVERSE_JPEG_CONFIGURATIONS}")
endif()

# 包装一层以确保消费方在编译/链接前完成 libjpeg-turbo 的独立构建
add_library(CaeliverseJpeg INTERFACE)
add_dependencies(CaeliverseJpeg libjpeg_turbo_ext)
target_link_libraries(CaeliverseJpeg INTERFACE jpeg-static)
add_library(Caeliverse::Jpeg ALIAS CaeliverseJpeg)

# ----------------------------------------------------------------------------
# quill: 异步低延迟日志库 (header-only)
# 上游 target: quill, 别名 quill::quill
# ----------------------------------------------------------------------------
set(QUILL_ENABLE_INSTALL OFF CACHE BOOL "关闭 quill 安装规则" FORCE)
set(QUILL_BUILD_TESTS OFF CACHE BOOL "关闭 quill 测试" FORCE)
set(QUILL_BUILD_EXAMPLES OFF CACHE BOOL "关闭 quill 示例" FORCE)
set(QUILL_BUILD_BENCHMARKS OFF CACHE BOOL "关闭 quill 基准测试" FORCE)

add_subdirectory(quill)

add_library(Caeliverse::Quill ALIAS quill)

# ----------------------------------------------------------------------------
# doctest: 单元测试框架 (header-only, 附带 with_main 静态库)
# 上游 target: doctest / doctest_with_main, 别名 doctest::doctest / doctest::doctest_with_main
# ----------------------------------------------------------------------------
set(DOCTEST_NO_INSTALL ON CACHE BOOL "关闭 doctest 安装规则" FORCE)
set(DOCTEST_WITH_TESTS OFF CACHE BOOL "关闭 doctest 自带测试" FORCE)
set(DOCTEST_WITH_MAIN_IN_STATIC_LIB ON CACHE BOOL "提供带 main 的 doctest 静态库" FORCE)

add_subdirectory(doctest)

add_library(Caeliverse::Doctest ALIAS doctest)
add_library(Caeliverse::DoctestMain ALIAS doctest_with_main)

# ----------------------------------------------------------------------------
# JoltPhysics: 刚体物理引擎
# 上游 target: Jolt, 别名 Jolt::Jolt
# 物理库暂时关闭 GPU compute 后端 (DX12/VK/MTL), 仅保留 CPU compute,
# 避免在 Base 阶段引入图形 SDK 依赖; 后续 RHI 就绪后可按需打开。
# ----------------------------------------------------------------------------
set(ENABLE_INSTALL OFF CACHE BOOL "关闭 Jolt 安装规则" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "关闭 Jolt 全警告 + Werror" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "不覆盖本项目的编译参数" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "关闭 Jolt LTO (加快构建)" FORCE)
set(JPH_BUILD_SHARED_LIBS OFF CACHE BOOL "构建 Jolt 静态库" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "Jolt 使用动态 MSVC CRT" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "关闭 Jolt DX12 compute" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "关闭 Jolt Vulkan compute" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "关闭 Jolt Metal compute" FORCE)
set(JPH_USE_CPU_COMPUTE ON CACHE BOOL "启用 Jolt CPU compute" FORCE)

add_subdirectory(JoltPhysics/Build)

add_library(Caeliverse::Jolt ALIAS Jolt)

# ----------------------------------------------------------------------------
# kcp: 可靠 UDP 协议 (单文件 C 库, 上游 CMake 不导出 include 目录)
# 上游 target: kcp
# ----------------------------------------------------------------------------
# 临时关闭 BUILD_TESTING, 避免 kcp 的 CMakeLists 构建 kcp_test
set(BUILD_TESTING OFF)
add_subdirectory(kcp)
unset(BUILD_TESTING)

target_include_directories(kcp PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/kcp>")
add_library(Caeliverse::Kcp ALIAS kcp)

# ----------------------------------------------------------------------------
# glaze: 高性能 JSON / 序列化库 (header-only)
# 上游 target: glaze_glaze, 别名 glaze::glaze
# ----------------------------------------------------------------------------
set(glaze_INSTALL OFF CACHE BOOL "关闭 glaze 安装规则" FORCE)
set(glaze_BUILD_EXAMPLES OFF CACHE BOOL "关闭 glaze 示例" FORCE)

add_subdirectory(glaze)

add_library(Caeliverse::Glaze ALIAS glaze_glaze)

# ----------------------------------------------------------------------------
# asio: 异步网络 / I/O (header-only, 上游无 CMake, 这里提供 INTERFACE target)
# ----------------------------------------------------------------------------
add_library(asio INTERFACE)
add_library(Caeliverse::Asio ALIAS asio)
target_compile_features(asio INTERFACE cxx_std_17)
target_compile_definitions(asio INTERFACE ASIO_STANDALONE)
target_include_directories(asio SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/asio/include"
)
target_link_libraries(asio INTERFACE Threads::Threads)
if(WIN32)
    target_link_libraries(asio INTERFACE ws2_32 mswsock)
endif()

# ----------------------------------------------------------------------------
# freetype: 字体光栅化 (CPU 软件渲染文字用)
# 接入细节与选项集中在 cmake/CaeliverseFreetype.cmake (Emscripten 精简构建共用)
# ----------------------------------------------------------------------------
include("${CMAKE_SOURCE_DIR}/cmake/CaeliverseFreetype.cmake")

# 还原第三方子项目改写的 cache, 避免内部开关泄漏到整个工程与后续配置
caeliverse_thirdparty_cache_end()
