cmake_minimum_required(VERSION 4.0)

project(Caeliverse
    VERSION 0.1.0
    DESCRIPTION "AI Based GameEngine"
    LANGUAGES C CXX
)

# 全局语言标准: C++26
# 目前 CMake 尚未给 MSVC 提供 CXX26 方言映射, 因此 MSVC 直接使用 /std:c++latest;
# 其他编译器 (GCC 14+ / Clang 17+ 等) 走 CMake 标准机制。
if(MSVC)
    # /utf-8: 源码与执行字符集均按 UTF-8, 避免中文注释在 936 代码页下被误解析
    add_compile_options(
        "$<$<COMPILE_LANGUAGE:CXX>:/std:c++latest>"
        "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>"
    )
else()
    set(CMAKE_CXX_STANDARD 26)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

# 统一产物输出目录, 多配置生成器会自动追加 /<Config>
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# 第三方依赖统一放在 thirdparty/ 下, 由 thirdparty/CMakeLists.txt 统一配置
# 自写 CMake 模块 (例如优先复用 zlib-ng 的 FindZLIB.cmake) 放在 cmake/
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(CAELIVERSE_BUILD_EXAMPLES "Build Caeliverse example programs" ON)
option(CAELIVERSE_BUILD_TESTS "Build Caeliverse tests" ON)
# 第三方库 (zlib-ng / libpng / libjpeg-turbo / FreeType / Jolt / kcp / ...) 目前尚未全部适配
# Emscripten 构建: Web 构建默认只编 CaeliverseBase 的浏览器窗口后端, 跳过 thirdparty 与 RHI。
# 注意: 必须先按平台决定默认值再声明 option(), 否则已存在的 cache 条目会让后一次 option() 失效。
if(EMSCRIPTEN)
    option(CAELIVERSE_BUILD_THIRDPARTY "Build third-party libraries under thirdparty/" OFF)
    option(CAELIVERSE_BUILD_RHI "Build CaeliverseRHI (WebGPU device layer on wgpu-native)" OFF)
else()
    option(CAELIVERSE_BUILD_THIRDPARTY "Build third-party libraries under thirdparty/" ON)
    option(CAELIVERSE_BUILD_RHI "Build CaeliverseRHI (WebGPU device layer on wgpu-native)" ON)
endif()

if(CAELIVERSE_BUILD_TESTS)
    enable_testing()
endif()

if(CAELIVERSE_BUILD_THIRDPARTY)
    add_subdirectory(thirdparty)
endif()
add_subdirectory(CaeliverseBase)
if(CAELIVERSE_BUILD_RHI)
    add_subdirectory(CaeliverseRHI)
endif()
