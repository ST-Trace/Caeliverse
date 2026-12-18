# CaeliverseRHI
# 渲染硬件接口层 (当前仅 WebGPU / wgpu-native 后端): 图形设备与交换链最小帧循环
#
# 公共头文件位于 include/Caeliverse/RHI, 不出现任何 WebGPU / wgpu-native 类型;
# WebGPU 实现位于 src/webgpu/, 只有该目录的源文件包含 <webgpu/webgpu.h>。
# wgpu-native 不作为 git submodule 引入, 由 cmake/FindWGPUNative.cmake 查找或按需下载。

if(ANDROID OR (APPLE AND CMAKE_SYSTEM_NAME STREQUAL "iOS"))
    message(WARNING "CaeliverseRHI: WebGPU 移动端 (Android/iOS) 尚未接入, 跳过 CaeliverseRHI。")
    return()
endif()
if(EMSCRIPTEN)
    # 浏览器端 WebGPU 应直接使用浏览器 navigator.gpu (不走 wgpu-native); 尚未接入, 跳过。
    message(STATUS "CaeliverseRHI: Web (Emscripten) 浏览器 WebGPU 尚未接入, 跳过 CaeliverseRHI。")
    return()
endif()

find_package(WGPUNative)
if(NOT WGPUNative_FOUND)
    message(FATAL_ERROR "CaeliverseRHI: ${WGPUNative_NOT_FOUND_MESSAGE}")
endif()

set(CAELIVERSE_RHI_SOURCES
    src/webgpu/WebGPUDevice.cpp
)

add_library(CaeliverseRHI STATIC ${CAELIVERSE_RHI_SOURCES})
add_library(Caeliverse::RHI ALIAS CaeliverseRHI)

target_include_directories(CaeliverseRHI
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# MSVC 的 C++26 由 /std:c++latest 提供 (见根 CMakeLists.txt), 不走 CXX26 方言特性
if(NOT MSVC)
    target_compile_features(CaeliverseRHI PUBLIC cxx_std_26)
endif()

target_link_libraries(CaeliverseRHI
    PUBLIC
        Caeliverse::Base
    PRIVATE
        WGPUNative::wgpu_native
)

if(WIN32)
    # wgpu-native 以 DLL + 导入库分发; 头文件按 dllimport 声明函数
    target_compile_definitions(CaeliverseRHI PRIVATE WGPU_SHARED_LIBRARY)
endif()

# 动态库 (Windows: wgpu_native.dll; 其他: libwgpu_native.so/.dylib) 不在系统搜索路径内。
# 该函数把运行库复制到可执行文件旁 (Windows), 或添加构建期 rpath (Unix)。
function(caeliverse_rhi_copy_runtime target)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:WGPUNative::wgpu_native>"
                "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    elseif(WGPUNative_RUNTIME_DIR)
        set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "${WGPUNative_RUNTIME_DIR}")
    endif()
endfunction()

if(CAELIVERSE_BUILD_EXAMPLES)
    add_executable(CaeliverseWebGPUDemo examples/webgpu_demo.cpp)
    target_link_libraries(CaeliverseWebGPUDemo PRIVATE Caeliverse::RHI)
    caeliverse_rhi_copy_runtime(CaeliverseWebGPUDemo)
endif()

if(CAELIVERSE_BUILD_TESTS)
    if(TARGET Caeliverse::DoctestMain)
        add_executable(CaeliverseRHITests tests/webgpu_tests.cpp)
        target_link_libraries(CaeliverseRHITests PRIVATE Caeliverse::RHI Caeliverse::DoctestMain)
        target_compile_definitions(CaeliverseRHITests PRIVATE DOCTEST_CONFIG_SUPER_FAST_ASSERTS)
        caeliverse_rhi_copy_runtime(CaeliverseRHITests)
        add_test(NAME CaeliverseRHI.WebGPU COMMAND CaeliverseRHITests)
    else()
        message(STATUS "CaeliverseRHI: Caeliverse::DoctestMain 不可用 (需 thirdparty/doctest 子模块), 跳过 RHI 测试。")
    endif()
endif()
