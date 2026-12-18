# Caeliverse

**An AI-made game engine, built for AI collaboration.**

Caeliverse is a cross-platform game engine designed from day one for a workflow in which humans and AI agents design, write, review, and evolve the codebase together. Every module is small, documented, and self-contained enough to be understood from its API reference without loading the whole repository into context.

## Design Goals

- **Classic lighting, plus real-time lighting.** Keep the battle-tested offline pipeline — light probes and lightmap baking — while also supporting real-time lighting. Both paths share one scene and renderer architecture.
- **Mainstream libraries, freely trimmable.** Depend on proven, mainstream graphics and platform libraries (Vulkan, WebGPU, ANGLE, MoltenVK, and friends). Every backend and module is modular so you can include only what a project needs and strip the rest.
- **Cross-platform by construction.** Windows, macOS, Linux (X11 / Wayland, including FreeBSD), Android, iOS, and the Web are first-class targets. Game code is written once against a platform-neutral API; native handles and platform details stay behind the engine boundary.
- **Native GPU handles, no hidden renderer lock-in.** The portability layer exposes native window handles for OpenGL, Vulkan, OpenGL ES (via ANGLE), WebGPU, and Metal (planned; MoltenVK as the Vulkan-to-Metal bridge until a native backend exists).
- **AI-native collaboration.** Conventions and module API docs are treated as part of the source code. An agent should be able to read the docs, edit the right files, and verify with the build and tests using only minimal context.

## Project Status

Early development. The repository currently contains the CMake skeleton and the first module, **CaeliverseBase**.

| Area | Status |
|---|---|
| Build system (CMake 4+, C++26 presets) | Done (MSVC presets + Web/Emscripten preset, build and test presets) |
| `CaeliverseBase` public API (Window, Events, IME, NativeWindowHandle) | Done |
| Win32 backend (Windows) | Implemented and tested (doctest via `Caeliverse::DoctestMain`) |
| X11 / Wayland backends (Linux, FreeBSD) | Implemented, not yet compiled on target |
| macOS (Cocoa) / iOS (UIKit) / Android (NDK) backends | Implemented, not yet compiled on target |
| Web (Emscripten) backend (`<canvas>` + HTML5 events) | Implemented and tested (headless Edge/Chromium, doctest); no IME yet |
| CPU software-rendered scene (FreeType text + GDI / canvas 2D present) | Implemented in demo and in Win32 / Web window tests; stub on other platforms |
| Android APK export (GameActivity + Gradle + NDK) | Designed, not implemented |
| `CaeliverseRHI` — WebGPU device layer (wgpu-native v29.0.1.1, not a submodule) | Device creation, swapchain and clear-frame loop; Win32 tested, other platforms pending |
| RHI draw API, 2D layer / renderer | Not started |

See [docs/Current.md](docs/Current.md) for the detailed progress list and [docs/Question.md](docs/Question.md) for open decisions and known gaps.

## Repository Layout

```text
Caeliverse/
├── CMakeLists.txt               # Root project: C++26 toolchain setup and module wiring
├── CMakePresets.json            # msvc-x64 / web configure presets, build presets and test presets
├── cmake/                       # Project CMake modules (FindZLIB.cmake, CaeliverseFreetype.cmake, ...)
├── thirdparty/                  # Git submodule dependencies + CMake integration (wgpu-native is NOT here)
├── CaeliverseBase/              # Cross-platform portability layer (Win32 and Web tested; X11/Wayland, macOS, Android, iOS implemented but unverified)
│   ├── API.md                   # Complete module API reference and implementation contract
│   ├── assets/                  # LiberationSansBold.ttf (SIL OFL 1.1) for the CPU-rendered test scene
│   ├── include/Caeliverse/Base/ # Public headers (no platform types)
│   ├── src/shared/              # Platform-independent code (UTF conversions, shared window state)
│   ├── src/platform/            # win32, linux (X11/Wayland), macos, android, ios, web (Emscripten canvas)
│   ├── examples/                # CaeliverseWindowDemo + CPU software scene (software_scene.*, software_present_*)
│   └── tests/                   # doctest suites: win32 PostMessage tests; web browser tests (run_web_tests.py)
├── CaeliverseRHI/               # RHI device layer; WebGPU backend via wgpu-native (Win32 tested, not a submodule)
│   ├── API.md                   # Module API reference + wgpu-native integration contract
│   ├── include/Caeliverse/RHI/  # Public headers (Device, ClearColor, DeviceDesc)
│   ├── src/webgpu/              # WebGPU backend + per-platform surface adapter
│   ├── examples/                # CaeliverseWebGPUDemo
│   └── tests/                   # CaeliverseRHITests
└── docs/                        # Target, current progress, open questions, conventions, portability
```

## Building

Requirements on Windows:

- Git (third-party dependencies are git submodules; run `git submodule update --init --depth 1` after cloning)
- CMake 4.0 or newer
- Visual Studio 2026 Build Tools with the v145 toolset (MSVC 14.52) and the "Desktop development with C++" workload
- No extra SDK for WebGPU: the first configure downloads the pinned wgpu-native prebuilt release (`v29.0.1.1`, verified by SHA256) into `build/<preset>/_deps/wgpu-native/`. For offline or restricted networks, extract the release yourself and pass `-DWGPUNative_ROOT=<extracted dir>`, or configure with `-DCAELIVERSE_BUILD_RHI=OFF`.

```bash
git submodule update --init --depth 1
cmake --preset msvc-x64
cmake --build --preset msvc-x64-debug
ctest --preset msvc-x64-debug

cmake --build --preset msvc-x64-release
ctest --preset msvc-x64-release
```

CMake options: `CAELIVERSE_BUILD_EXAMPLES` (default `ON`), `CAELIVERSE_BUILD_TESTS` (default `ON`), `CAELIVERSE_BUILD_RHI` (default `ON`, `OFF` under Emscripten) and `CAELIVERSE_BUILD_THIRDPARTY` (default `ON`, `OFF` under Emscripten — third-party libraries are not wired for Web builds yet, except FreeType which is built on demand for the software-rendered font scene). The per-platform defaults are decided before the options are declared, so Emscripten builds reliably default both to `OFF`. `thirdparty/CMakeLists.txt` snapshots and restores the CMake cache around subprojects so their internal switches do not leak into the project cache.

Tests use [doctest](https://github.com/doctest/doctest) (`Caeliverse::DoctestMain` on Win32 and RHI; a custom `main()` with doctest's no-exceptions mode on Web). The Win32 suite contains 11 test cases / 243 assertions and the Web suite 12 test cases / 479 assertions, including a CPU software-rendered scene test (background RGB cycle over 60 s; centered text `"Caeliverse Window Test"` cycling color and width over 5 s, rasterized with FreeType and presented via GDI or canvas 2D).

MSVC does not yet expose a `/std:c++26` switch or a CMake `CXX26` dialect mapping, so the root project uses `/std:c++latest` together with `/utf-8` for MSVC and `CMAKE_CXX_STANDARD 26` for other compilers.

### Web build (Emscripten)

Requirements: Emscripten SDK (`emcc` 7.0.5 verified; e.g. `source /path/to/emsdk/emsdk_env.sh` so `EMSDK` is set), Ninja, and — for the automated browser test — Python 3 plus a Chromium-based browser (Edge, Chrome or Chromium; override with `--browser` or `CAELIVERSE_BROWSER`).

```bash
cmake --preset web            # uses $env{EMSDK}; add -DCMAKE_MAKE_PROGRAM=<ninja> if Ninja is not on PATH
cmake --build --preset web
ctest --preset web
# equivalent manual configure:
# emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release
# outputs: build/web/bin/CaeliverseWindowDemo.html and CaeliverseBaseWebTests.html (+ .js/.wasm/.data)
```

The `.data` files hold the preloaded LiberationSansBold font for the software-rendered scene and must be served alongside the `.html/.js/.wasm`. Serve the files over HTTP (for example `python -m http.server` or `emrun`); browsers refuse to fetch `.wasm` from `file://`. On the web the browser owns the event loop, so host code must drive polling from `emscripten_set_main_loop` / `emscripten_set_main_loop_arg` (see `CaeliverseBase/examples/window_demo.cpp`). Web windows are `<canvas>` elements chosen by `WindowDesc::canvasSelector` (default `#canvas`); `NativeHandle().window` is a backend-owned UTF-8 selector string for that canvas. Full Web semantics and limitations are documented in `CaeliverseBase/API.md` §3.5 (`Minimize`/`Maximize` are no-ops, no IME composition yet, one window per page recommended, fullscreen requires a user gesture, touch pressure is always 0).

## Quick Example

The same code runs on every platform; platform details stay behind the public API.

```cpp
#include <Caeliverse/Base/Base.hpp>

using namespace Caeliverse::Base;

int main() {
    auto created = Window::Create({
        .title = "Caeliverse",
        .width = 1280,
        .height = 720,
    });
    if (!created) {
        // created.error().code / message / systemCode
        return 1;
    }

    Window window = std::move(*created);
    NativeWindowHandle native = window.NativeHandle(); // hand to the render layer

    while (window.IsOpen() && !window.ShouldClose()) {
        Event event;
        while (window.PollEvent(event)) { // never blocks
            switch (event.type) {
            case EventType::CloseRequested: window.Close(); break;
            case EventType::Resized:        renderer.Resize(event.pixelWidth, event.pixelHeight); break;
            case EventType::KeyDown:        if (event.key == Key::Escape) window.Close(); break;
            case EventType::TextInput:      textField.Append(event.text); break; // UTF-8
            default: break;
            }
        }
        renderFrame();
    }
}
```

## Third-Party Libraries

Dependencies live under `thirdparty/` as pinned git submodules and are wired into the build by `thirdparty/CMakeLists.txt`: Quill (logging), doctest (unit testing), JoltPhysics (physics), kcp (reliable UDP), Asio (networking), Glaze (JSON), libpng, libjpeg-turbo, zlib-ng, and FreeType (CPU font rasterization for the software-rendered test scene). They are built as static libraries (header-only where applicable) and exposed through `Caeliverse::*` alias targets. See [thirdparty/README.md](thirdparty/README.md) for versions, target names, and integration notes.

The WebGPU implementation, **wgpu-native** (`v29.0.1.1`), is intentionally **not** a git submodule and is not vendored under `thirdparty/`. `cmake/FindWGPUNative.cmake` either uses a local `WGPUNative_ROOT` or downloads the official prebuilt archive into the build tree (SHA256-checked, never committed). No Dawn or webgpu-headers checkout is required.

## Documentation

| File | What it covers |
|---|---|
|---|---|
| [docs/Target.md](docs/Target.md) | Project goals, architecture decisions, module boundaries |
| [docs/Current.md](docs/Current.md) | What is implemented, environment notes, next steps |
| [docs/Question.md](docs/Question.md) | Open decisions, unimplemented features, resolved pitfalls |
| [docs/Conventions.md](docs/Conventions.md) | Code style, module API documentation rules, git workflow |
| [docs/portability.md](docs/portability.md) | Platform layout, native handle ↔ graphics API mapping, Android APK export design |
| [CaeliverseBase/API.md](CaeliverseBase/API.md) | Every public type and function: inputs, returns, purpose, behavior |
| [CaeliverseRHI/API.md](CaeliverseRHI/API.md) | WebGPU device layer API, wgpu-native integration, platform surface support, limitations |
| [thirdparty/README.md](thirdparty/README.md) | Third-party submodules, pinned versions, CMake targets, integration notes |

## Working with AI Agents

1. Read `README.md`, then `docs/Current.md` and `docs/Question.md` to understand the current state.
2. Before touching a module, read its `API.md` (for the portability layer: `CaeliverseBase/API.md`) and `docs/Conventions.md`.
3. Follow the naming rules: **PascalCase** for classes and functions, **`_` + camelCase** for private data members.
4. When changing public API or observable behavior, update the module's `API.md` and the progress docs in the same change.
5. Build and run the relevant tests before reporting results.

## Repository and Commits

- Remote: `git@github.com:ST-Trace/Caeliverse.git` (SSH)
- Work is kept in the working tree for review; **do not commit or push on every change** — only when explicitly requested.

## License

Licensed under the [Apache License 2.0](LICENSE).
