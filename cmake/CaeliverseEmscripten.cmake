# CaeliverseEmscripten.cmake
# Emscripten (Web) 目标的公共构建配置。
#
# 使用最小自定义 HTML shell (assets/web_shell.html) 取代 emcc 默认 shell:
# 默认 shell 自带 emscripten logo、下载状态、Resize canvas / Lock pointer / Fullscreen 工具条
# 与 <textarea id="output">, 其中 Fullscreen 按钮走旧的 Module.requestFullscreen (libbrowser),
# 会与 CaeliverseBase Web 后端基于 HTML5 Fullscreen API 的实现冲突并破坏 canvas 尺寸。

if(EMSCRIPTEN)
    set(CAELIVERSE_WEB_SHELL_FILE "${CMAKE_SOURCE_DIR}/CaeliverseBase/assets/web_shell.html")
    if(NOT EXISTS "${CAELIVERSE_WEB_SHELL_FILE}")
        message(FATAL_ERROR "CaeliverseBase: web shell file not found: ${CAELIVERSE_WEB_SHELL_FILE}")
    endif()
endif()

function(caeliverse_configure_emscripten_shell target)
    if(EMSCRIPTEN)
        target_link_options(${target} PRIVATE "--shell-file=${CAELIVERSE_WEB_SHELL_FILE}")
    endif()
endfunction()
