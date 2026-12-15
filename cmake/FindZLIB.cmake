# 覆盖 CMake 内置 FindZLIB:
# 如果 thirdparty/zlib-ng 已经提供了 zlib 兼容目标, 直接复用它, 避免在
# 未安装系统 zlib 的平台上查找失败; 否则回退到 CMake 自带的 FindZLIB。

if(TARGET zlib AND TARGET ZLIB::ZLIB)
    set(ZLIB_FOUND TRUE)
    set(ZLIB_LIBRARIES ZLIB::ZLIB)
    # libpng 的代码生成脚本会在配置期直接消费 ZLIB_INCLUDE_DIRS,
    # 这里给出不带生成表达式的真实目录 (zlib.h / zconf.h 位于构建目录)
    get_target_property(_caeliverse_zlib_src zlib SOURCE_DIR)
    get_target_property(_caeliverse_zlib_bin zlib BINARY_DIR)
    set(ZLIB_INCLUDE_DIRS "${_caeliverse_zlib_bin}" "${_caeliverse_zlib_src}")
    set(ZLIB_INCLUDE_DIR "${_caeliverse_zlib_bin}")
    unset(_caeliverse_zlib_src)
    unset(_caeliverse_zlib_bin)
    return()
endif()

include("${CMAKE_ROOT}/Modules/FindZLIB.cmake")
