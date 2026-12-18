# thirdparty 第三方依赖

本目录以 **git submodule** 引入引擎用到的第三方库，统一固定在各自的稳定 release tag（浅克隆），由根目录的 `thirdparty/CMakeLists.txt` 接入构建。子模块目录内不做任何修改，所有构建选项都在 `thirdparty/CMakeLists.txt` 中设置。**唯一的例外是 WebGPU 实现 wgpu-native**：它有意不放在本目录、也不作为 submodule，见 §5。

## 1. 依赖清单

| 目录 | 版本 | 用途 | 上游 target | 统一别名（推荐使用） |
|---|---|---|---|---|
| `quill/` | v14.1.0 | 异步低延迟日志（header-only） | `quill` / `quill::quill` | `Caeliverse::Quill` |
| `doctest/` | v2.5.3 | 单元测试框架（header-only） | `doctest` / `doctest::doctest`、`doctest_with_main` | `Caeliverse::Doctest`、`Caeliverse::DoctestMain` |
| `JoltPhysics/` | v5.7.0 | 刚体物理引擎 | `Jolt` / `Jolt::Jolt` | `Caeliverse::Jolt` |
| `kcp/` | 2.1.1 | 可靠 UDP 协议（单文件 C 库） | `kcp` | `Caeliverse::Kcp` |
| `asio/` | asio-1-39-0 | 异步网络 / I/O（header-only） | `asio`（本仓库手写） | `Caeliverse::Asio` |
| `glaze/` | v9.1.0 | JSON / 序列化（header-only，C++23） | `glaze_glaze` / `glaze::glaze` | `Caeliverse::Glaze` |
| `libpng/` | v1.6.59 | PNG 编解码 | `png_static` | `Caeliverse::Png` |
| `libjpeg-turbo/` | 3.2.1 | JPEG 编解码（核心 libjpeg API） | `jpeg-static` | `Caeliverse::Jpeg` |
| `zlib-ng/` | 2.2.5 | 压缩（zlib 兼容 API） | `zlib` / `zlibstatic`，同时作为 `ZLIB::ZLIB` | `Caeliverse::Zlib` |
| `freetype/` | VER-2-14-3 | 字体光栅化（CPU 软件渲染文字） | `freetype` | `Caeliverse::Freetype` |

## 2. CMake 使用

根 `CMakeLists.txt` 在 `CaeliverseBase` 之前调用 `add_subdirectory(thirdparty)`（受 `CAELIVERSE_BUILD_THIRDPARTY` 控制，默认 ON，**Emscripten 下默认 OFF**：这些库尚未适配 Web 构建，Web 构建当前只编 `CaeliverseBase` 的浏览器窗口后端），所有依赖默认按静态库构建并加入默认构建目标（`ALL`），关闭了各库自带的测试、示例、工具与安装规则。子模块保持上游默认开关，但按需覆盖：

```cmake
# 在引擎模块中按需链接统一别名即可
target_link_libraries(CaeliverseBase PRIVATE
    Caeliverse::Quill
    # ...
)
```

全部依赖都以 header-only 或静态库形式提供，消费方无需关心上游 target 名；需要传递选项或更细粒度依赖时再使用上表「上游 target」列。

另外，根 `CMakeLists.txt` 用 `if(EMSCRIPTEN)` 决定 `CAELIVERSE_BUILD_THIRDPARTY` 与 `CAELIVERSE_BUILD_RHI` 的默认值（均 OFF），且这两个 `option()` 放在平台判断之后声明——否则此前已存在的缓存条目会让后声明的 `option()` 不生效。Emscripten 精简构建下若示例/测试需要软件渲染文字，`CaeliverseBase/CMakeLists.txt` 会直接 `include(cmake/CaeliverseFreetype.cmake)` 按需单独构建 FreeType（同样导出 `Caeliverse::Freetype`）。

**缓存隔离**：zlib-ng / libpng / libjpeg-turbo / Jolt / doctest 等子项目会通过 `option()` 或自身 CMake 把大量内部开关（`ZLIB_COMPAT`、`PNG_TESTS`、`JPH_USE_DX12`、`QUILL_BUILD_TESTS`、`DOCTEST_WITH_TESTS`、`ENABLE_INSTALL` 等）写入工程 `CMakeCache.txt`。`thirdparty/CMakeLists.txt` 在引入任何子项目前调用 `caeliverse_thirdparty_cache_begin()` 快照全部 `CACHE_VARIABLES`（类型与值），末尾调用 `caeliverse_thirdparty_cache_end()`：子项目改写过的已有条目恢复原值（类型不是 `BOOL/FILEPATH/PATH/STRING/INTERNAL` 时按 `STRING` 写回），子项目新建的条目从 cache 删除，使工程 cache 只保留自身选项与标准 CMake 变量。

## 3. 特殊处理

- **zlib-ng**：`ZLIB_COMPAT=ON`，提供 zlib 兼容头文件与 API。`thirdparty/CMakeLists.txt` 在配置后创建 `ZLIB::ZLIB` 别名；`cmake/FindZLIB.cmake` 覆盖 CMake 内置模块，检测到该目标时直接复用（并给出真实 include 目录，供 libpng 代码生成脚本使用），否则回退内置查找。
- **libpng**：只构建静态库 `png_static`（关闭 `PNG_SHARED` / `PNG_TESTS` / `PNG_TOOLS` / `PNG_FRAMEWORK`），通过 `ZLIB::ZLIB` 链接 zlib-ng。
- **libjpeg-turbo**：上游 CMake 明确禁止 `add_subdirectory()`，因此使用 `ExternalProject_Add()` 在 `build/<preset>/thirdparty/libjpeg-turbo-build` 独立构建，再按配置（Debug/Release/RelWithDebInfo/MinSizeRel）直接导入为 `jpeg-static` / `Caeliverse::Jpeg`（不执行安装步骤，避免多配置互相覆盖；通过 `CaeliverseJpeg` 接口目标保证构建顺序，头文件取自源码 `src/` 与嵌套构建目录中生成的 `jconfig.h`）。
  - `WITH_CRT_DLL=ON`：与本项目一致使用动态 MSVC CRT。
  - `WITH_SIMD`：x86 需要 NASM，未找到时自动关闭（本机未装 NASM，当前为纯 C 实现）。
  - `WITH_TURBOJPEG=OFF`：TurboJPEG 静态库内部嵌入了自带的 zlib 对象，与 zlib-ng 同时链接会出现重复符号（`z_errmsg` 等）。当前只提供核心 libjpeg API；若以后需要 TurboJPEG，需改为基于外部 zlib/系统 zlib 的集成。
- **JoltPhysics**：只构建库本体；`ENABLE_ALL_WARNINGS=OFF`、`INTERPROCEDURAL_OPTIMIZATION=OFF`、`USE_STATIC_MSVC_RUNTIME_LIBRARY=OFF`、`ENABLE_INSTALL=OFF`。GPU compute 后端（DX12/VK/MTL）默认关闭、仅启用 CPU compute，避免在 Base 阶段引入图形 SDK 依赖；后续 RHI 就绪后可按需打开。
- **kcp**：上游 CMake 未设置 include 目录，默认 `BUILD_TESTING` 下还会构建 `kcp_test`。这里临时关闭 `BUILD_TESTING`，并以 `$<BUILD_INTERFACE:...>` 将 `thirdparty/kcp` 加到 `kcp` 目标。
- **asio**：上游仓库没有 CMake，此处手写 `INTERFACE` target：`ASIO_STANDALONE`、`asio/include`、`Threads::Threads`，Windows 下额外链接 `ws2_32` 与 `mswsock`。
- **quill / doctest / glaze**：使用上游 CMake，关闭安装、自带测试、示例与基准；doctest 保留 `doctest_with_main` 静态库（`Caeliverse::DoctestMain`，定义 `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN`），已被 Win32 / RHI / Web 三套测试实际采用（Web 无异常模式下改用 `DOCTEST_CONFIG_IMPLEMENT` 自定义 `main`）。
- **freetype**：接入逻辑集中在 `cmake/CaeliverseFreetype.cmake`（被 `thirdparty/CMakeLists.txt` 与 `CaeliverseBase/CMakeLists.txt` 共用，目标 `Caeliverse::Freetype` 已存在时直接返回避免重复 `add_subdirectory`）。只保留核心 TTF/OTF 光栅化：`FT_DISABLE_ZLIB=ON`（使用内置 zlib，不引入系统/子模块 zlib）、`FT_DISABLE_BZIP2=ON`、`FT_DISABLE_PNG=ON`、`FT_DISABLE_HARFBUZZ=ON`、`FT_DISABLE_BROTLI=ON`、`SKIP_INSTALL_ALL=ON`。字体资源为 `CaeliverseBase/assets/LiberationSansBold.ttf`（SIL OFL 1.1）。

## 4. 拉取与更新

`.gitmodules` 记录了 `shallow = true`（含 `freetype`），各子模块由 gitlink 固定到具体 commit。当前共 10 个子模块；`freetype/` 在 tag `VER-2-14-3`（commit `0a0221a`）。

```bash
# 首次克隆（二选一）
git clone --recurse-submodules --shallow-submodules git@github.com:ST-Trace/Caeliverse.git
# 已有仓库
git submodule update --init --depth 1

# 查看各子模块当前 commit / 标签
git submodule status
```

升级某个库时，在对应子模块内检出目标 tag 并提交根仓库的 gitlink，同时更新本文件与 `docs/Current.md`：

```bash
git -C thirdparty/quill fetch --depth 1 origin tag v14.1.0
git -C thirdparty/quill checkout v14.1.0
```

子模块 URL 统一使用 HTTPS，便于无 SSH 配置的环境拉取公开依赖。

## 5. 不作为 submodule 的依赖

- **wgpu-native（WebGPU）**：有意不放在 `thirdparty/`，也不作为 git submodule / FetchContent 子项目引入；仓库只用 `cmake/FindWGPUNative.cmake` 固定版本 `v29.0.1.1` 与各平台 SHA256。配置时优先使用 `WGPUNative_ROOT`（CMake 变量或环境变量），否则下载官方预编译 zip 并解压到 `build/<preset>/_deps/wgpu-native/`，只链接动态库并把运行库复制到可执行文件旁。接入细节与平台支持见 `CaeliverseRHI/API.md` §1.1。
