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

## Working with AI Agents

1. Read `README.md`, then `docs/Current.md` and `docs/Question.md` to understand the current state.
2. Before touching a module, read its `API.md` (for the portability layer: `CaeliverseBase/API.md`) and `docs/Conventions.md`.
3. Follow the naming rules: **PascalCase** for classes and functions, **`_` + camelCase** for private data members.
4. When changing public API or observable behavior, update the module's `API.md` and the progress docs in the same change.
5. Build and run the relevant tests before reporting results.

## License

Licensed under the [Apache License 2.0](LICENSE).
