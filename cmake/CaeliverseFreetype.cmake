# FreeType 接入 (thirdparty/freetype 子模块, 固定 VER-2-14-3):
# - thirdparty/CMakeLists.txt 在完整第三方构建 (CAELIVERSE_BUILD_THIRDPARTY=ON) 中 include 本文件;
# - CaeliverseBase 在 Emscripten 精简构建或关闭 thirdparty 时, 若示例/测试需要软件渲染文字,
#   也会直接 include 本文件按需构建 FreeType。
# 只启用核心 TTF/OTF 渲染, 关闭全部外部依赖与安装规则; 导出 Caeliverse::Freetype。
# 已存在该目标时直接返回, 避免重复 add_subdirectory。

if(TARGET Caeliverse::Freetype)
    return()
endif()

set(FT_DISABLE_ZLIB ON CACHE BOOL "FreeType 使用内置 zlib / 不引入系统 zlib" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "关闭 FreeType bzip2 压缩字体支持" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "关闭 FreeType PNG 位图支持" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "关闭 FreeType HarfBuzz 自动微调" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "关闭 FreeType WOFF2/brotli 支持" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "关闭 FreeType 安装规则" FORCE)

add_subdirectory("${CMAKE_SOURCE_DIR}/thirdparty/freetype" "${CMAKE_BINARY_DIR}/thirdparty/freetype")

add_library(Caeliverse::Freetype ALIAS freetype)
