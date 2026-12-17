// Wayland 后端 (Linux / FreeBSD 等类 Unix 系统)。
// 依赖 wayland-client、wayland-protocols (构建期用 wayland-scanner 生成 xdg-shell 代码) 与 xkbcommon。
// 覆盖: xdg-shell 顶层窗口、configure/resize、全屏/最大化/最小化(协议限制见 API.md)、
// 键盘 (evdev 物理键 + xkb 文本 + 客户端自动重复)、鼠标 (含滚轮)、触摸、输出缩放 (整数倍率)。
// 暂不实现: IME 预编辑 (text-input)、分数缩放、xdg-decoration 自绘边框。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#include "platform/linux/EvdevKeys.hpp"
#include "platform/linux/LinuxBackends.hpp"

#include "xdg-shell-client-protocol.h"

#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <set>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace Caeliverse::Base {
namespace {

constexpr std::uint32_t kXdgToplevelStateMaximized = 1;
constexpr std::uint32_t kXdgToplevelStateFullscreen = 2;
constexpr std::uint32_t kXdgToplevelStateActivated = 4;

Modifiers ModifiersFromXkb(xkb_state* state) noexcept {
    Modifiers mods = static_cast<Modifiers>(0);
    if (state == nullptr) return mods;
    auto active = [state](const char* name) {
        return xkb_state_mod_name_is_active(state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
    };
    if (active(XKB_MOD_NAME_SHIFT)) mods |= Modifiers::Shift;
    if (active(XKB_MOD_NAME_CTRL)) mods |= Modifiers::Control;
    if (active(XKB_MOD_NAME_ALT)) mods |= Modifiers::Alt;
    if (active(XKB_MOD_NAME_LOGO)) mods |= Modifiers::Super;
    if (active("Lock")) mods |= Modifiers::CapsLock;
    if (active("Mod2")) mods |= Modifiers::NumLock;
    return mods;
}

struct WaylandBackend;

struct OutputInfo {
    WaylandBackend* backend = nullptr;
    wl_output* proxy = nullptr;
    std::uint32_t version = 1;
    std::uint32_t scale = 1;
};

class WaylandBackend final : public PlatformBackend {
public:
    explicit WaylandBackend(WindowState& state) : _state(state) {}
    ~WaylandBackend() override { Cleanup(); }

    Result<bool> Initialize(const WindowDesc& desc) {
        if (const char* wlDisplay = std::getenv("WAYLAND_DISPLAY"); wlDisplay == nullptr || wlDisplay[0] == '\0') {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0,
                                         "WAYLAND_DISPLAY is not set (not a Wayland session)"});
        }
        _display = wl_display_connect(nullptr);
        if (_display == nullptr) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "wl_display_connect failed"});
        }
        _threadId = std::this_thread::get_id();
        _xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);

        InitListeners();

        _registry = wl_display_get_registry(_display);
        if (_registry == nullptr) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "wl_display_get_registry failed"});
        }
        wl_registry_add_listener(_registry, &_registryListener, this);
        if (wl_display_roundtrip(_display) < 0) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "Wayland registry roundtrip failed"});
        }
        // 第二轮获取 wl_seat 能力 (普通指针/触摸设备) 与输出初始信息
        if (wl_display_roundtrip(_display) < 0) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "Wayland seat roundtrip failed"});
        }
        if (_compositor == nullptr || _wmBase == nullptr) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Wayland compositor lacks wl_compositor or xdg_wm_base"});
        }

        _state._open = true;
        _state._fullscreen = desc.fullscreen;
        _state._visible = desc.visible;
        _state._scale = 1.0f;

        _surface = wl_compositor_create_surface(_compositor);
        if (_surface == nullptr) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "wl_compositor_create_surface failed"});
        }
        wl_surface_add_listener(_surface, &_surfaceListener, this);

        _xdgSurface = xdg_wm_base_get_xdg_surface(_wmBase, _surface);
        if (_xdgSurface == nullptr) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "xdg_wm_base_get_xdg_surface failed"});
        }
        xdg_surface_add_listener(_xdgSurface, &_xdgSurfaceListener, this);

        _xdgToplevel = xdg_surface_get_toplevel(_xdgSurface);
        if (_xdgToplevel == nullptr) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "xdg_surface_get_toplevel failed"});
        }
        xdg_toplevel_add_listener(_xdgToplevel, &_xdgToplevelListener, this);
        xdg_toplevel_set_app_id(_xdgToplevel, "caeliverse");
        ApplyTitle(desc.title);
        if (desc.fullscreen) xdg_toplevel_set_fullscreen(_xdgToplevel, nullptr);

        _state._logicalWidth = desc.width;
        _state._logicalHeight = desc.height;
        RefreshPixelSize();

        wl_surface_commit(_surface);
        if (!WaitForInitialConfigure()) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Timed out or failed waiting for initial xdg_surface configure"});
        }

        // 吸收创建阶段已到达的事件, 防止第一次 Poll 推送伪事件
        DrainInitialEvents();

        _state._open = true;
        return true;
    }

    bool CloseNative() override {
        if (std::this_thread::get_id() != _threadId) return false;
        if (_display == nullptr) return false;
        Cleanup();
        return true;
    }

    void Pump() override {
        if (_display == nullptr) return;
        wl_display_dispatch_pending(_display);
        if (wl_display_prepare_read(_display) == 0) {
            if (wl_display_flush(_display) < 0 && errno != EAGAIN) {
                wl_display_cancel_read(_display);
            } else {
                pollfd pfd{wl_display_get_fd(_display), POLLIN, 0};
                if (poll(&pfd, 1, 0) > 0) {
                    if (wl_display_read_events(_display) < 0) {
                        // 连接断开: 忽略, 后续事件停止
                    }
                } else {
                    wl_display_cancel_read(_display);
                }
            }
        }
        wl_display_dispatch_pending(_display);
        wl_display_flush(_display);
        ProcessKeyRepeat();
    }

    void SetTitle(std::string_view title) override {
        if (_xdgToplevel == nullptr) return;
        ApplyTitle(title);
        wl_display_flush(_display);
    }

    void SetSize(int /*width*/, int /*height*/) override {
        // xdg-shell 没有客户端发起 resize 的请求; 尺寸由合成器在 configure 中决定。
    }

    void Show() override {
        if (!_state._visible) {
            _state._visible = true;
            _state.PushSimpleEvent(EventType::Shown);
        }
    }

    void Hide() override {
        if (_state._visible) {
            _state._visible = false;
            _state.PushSimpleEvent(EventType::Hidden);
        }
    }

    void Focus() override {
        // Wayland 客户端不能请求聚焦/激活窗口。
    }

    void Minimize() override {
        if (_xdgToplevel == nullptr) return;
        xdg_toplevel_set_minimized(_xdgToplevel);
        if (!_state._minimized) {
            _state._minimized = true;
            _state.PushSimpleEvent(EventType::Minimized);
        }
        wl_display_flush(_display);
    }

    void Maximize() override {
        if (_xdgToplevel == nullptr || _state._fullscreen) return;
        xdg_toplevel_set_maximized(_xdgToplevel);
        wl_display_flush(_display);
    }

    void Restore() override {
        if (_xdgToplevel == nullptr) return;
        if (_state._fullscreen) {
            xdg_toplevel_unset_fullscreen(_xdgToplevel);
        }
        if (_state._maximized) {
            xdg_toplevel_unset_maximized(_xdgToplevel);
        }
        // xdg-shell 没有 unminimize 请求 (最小化后由合成器/用户恢复)。
        wl_display_flush(_display);
    }

    void SetFullscreen(bool fullscreen) override {
        if (_xdgToplevel == nullptr) return;
        if (fullscreen) xdg_toplevel_set_fullscreen(_xdgToplevel, nullptr);
        else xdg_toplevel_unset_fullscreen(_xdgToplevel);
        wl_display_flush(_display);
    }

    void SetTextInputEnabled(bool /*enabled*/) override {
        // 未接入 text-input / IME; 普通文本由 xkb 翻译直接上报。
    }

    NativeWindowHandle NativeHandle() const override {
        NativeWindowHandle handle{};
        if (_display != nullptr && _surface != nullptr) {
            handle.platform = NativePlatform::Wayland;
            handle.window = static_cast<void*>(_surface);
            handle.display = static_cast<void*>(_display);
            handle.windowId = 0;
        }
        return handle;
    }

    // ---- Wayland 回调 (由 C 监听器转发) ----
    void OnGlobal(wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version) {
        if (std::strcmp(interface, wl_compositor_interface.name) == 0) {
            _compositor = static_cast<wl_compositor*>(
                wl_registry_bind(registry, name, &wl_compositor_interface, std::min<std::uint32_t>(version, 4)));
        } else if (std::strcmp(interface, xdg_wm_base_interface.name) == 0) {
            _wmBase = static_cast<xdg_wm_base*>(
                wl_registry_bind(registry, name, &xdg_wm_base_interface, std::min<std::uint32_t>(version, 4)));
            xdg_wm_base_add_listener(_wmBase, &_wmBaseListener, this);
        } else if (std::strcmp(interface, wl_seat_interface.name) == 0) {
            _seatVersion = std::min<std::uint32_t>(version, 5);
            _seat = static_cast<wl_seat*>(wl_registry_bind(registry, name, &wl_seat_interface, _seatVersion));
            wl_seat_add_listener(_seat, &_seatListener, this);
        } else if (std::strcmp(interface, wl_output_interface.name) == 0) {
            auto info = std::make_unique<OutputInfo>();
            info->backend = this;
            info->version = std::min<std::uint32_t>(version, 2);
            info->proxy = static_cast<wl_output*>(
                wl_registry_bind(registry, name, &wl_output_interface, info->version));
            wl_output_add_listener(info->proxy, &_outputListener, info.get());
            _outputs.push_back(std::move(info));
        }
    }

    void OnSeatCapabilities(std::uint32_t capabilities) {
        const bool hasPointer = (capabilities & WL_SEAT_CAPABILITY_POINTER) != 0;
        const bool hasKeyboard = (capabilities & WL_SEAT_CAPABILITY_KEYBOARD) != 0;
        const bool hasTouch = (capabilities & WL_SEAT_CAPABILITY_TOUCH) != 0;

        if (hasPointer && _pointer == nullptr) {
            _pointer = wl_seat_get_pointer(_seat);
            _pointerVersion = _seatVersion;
            wl_pointer_add_listener(_pointer, &_pointerListener, this);
        } else if (!hasPointer && _pointer != nullptr) {
            DestroyPointer();
        }
        if (hasKeyboard && _keyboard == nullptr) {
            _keyboard = wl_seat_get_keyboard(_seat);
            _keyboardVersion = _seatVersion;
            wl_keyboard_add_listener(_keyboard, &_keyboardListener, this);
        } else if (!hasKeyboard && _keyboard != nullptr) {
            DestroyKeyboard();
        }
        if (hasTouch && _touch == nullptr) {
            _touch = wl_seat_get_touch(_seat);
            _touchVersion = _seatVersion;
            wl_touch_add_listener(_touch, &_touchListener, this);
        } else if (!hasTouch && _touch != nullptr) {
            DestroyTouch();
        }
    }

    void OnXdgSurfaceConfigure(std::uint32_t serial) {
        xdg_surface_ack_configure(_xdgSurface, serial);
        if (_pendingWidth > 0 && _pendingHeight > 0) {
            const int newLogicalW = _pendingWidth;
            const int newLogicalH = _pendingHeight;
            if (newLogicalW != _state._logicalWidth || newLogicalH != _state._logicalHeight) {
                _state._logicalWidth = newLogicalW;
                _state._logicalHeight = newLogicalH;
                RefreshPixelSize();
                _state.PushResizedEvent();
            }
        }
        _configured = true;
    }

    void OnToplevelConfigure(int32_t width, int32_t height, wl_array* states) {
        _pendingWidth = width;
        _pendingHeight = height;

        bool maximized = false;
        bool fullscreen = false;
        bool activated = false;
        if (states != nullptr) {
            const auto* begin = static_cast<const std::uint32_t*>(states->data);
            const std::size_t count = states->size / sizeof(std::uint32_t);
            for (std::size_t i = 0; i < count; ++i) {
                if (begin[i] == kXdgToplevelStateMaximized) maximized = true;
                else if (begin[i] == kXdgToplevelStateFullscreen) fullscreen = true;
                else if (begin[i] == kXdgToplevelStateActivated) activated = true;
            }
        }

        if (maximized != _state._maximized) {
            _state._maximized = maximized;
            if (maximized) {
                _state.PushSimpleEvent(EventType::Maximized);
            } else if (!_state._minimized) {
                _state.PushSimpleEvent(EventType::Restored);
            }
        }
        if (fullscreen != _state._fullscreen) _state._fullscreen = fullscreen;
        if (activated && _state._minimized) {
            _state._minimized = false;
            _state.PushSimpleEvent(EventType::Restored);
        }
    }

    void OnToplevelClose() {
        _state._shouldClose = true;
        _state.PushSimpleEvent(EventType::CloseRequested);
    }

    void OnOutputScale(OutputInfo* info, int32_t factor) {
        if (factor <= 0) return;
        info->scale = static_cast<std::uint32_t>(factor);
        if (_enteredOutputs.contains(info->proxy)) RecomputeScale();
    }

    void OnSurfaceEnter(wl_output* output) {
        _enteredOutputs.insert(output);
        RecomputeScale();
    }

    void OnSurfaceLeave(wl_output* output) {
        _enteredOutputs.erase(output);
        RecomputeScale();
    }

    void OnPointerEnter(wl_fixed_t sx, wl_fixed_t sy) {
        _pointerX = static_cast<float>(wl_fixed_to_double(sx));
        _pointerY = static_cast<float>(wl_fixed_to_double(sy));
        _hasPointerPos = false;
        _pointerInside = true;
        _state.PushSimpleEvent(EventType::MouseEntered);
    }

    void OnPointerLeave() {
        if (_pointerInside) _state.PushSimpleEvent(EventType::MouseExited);
        _pointerInside = false;
        _hasPointerPos = false;
    }

    void OnPointerMotion(wl_fixed_t sx, wl_fixed_t sy) {
        const float x = static_cast<float>(wl_fixed_to_double(sx));
        const float y = static_cast<float>(wl_fixed_to_double(sy));
        Event e;
        e.type = EventType::MouseMoved;
        e.x = x;
        e.y = y;
        if (_hasPointerPos) {
            e.deltaX = x - _pointerX;
            e.deltaY = y - _pointerY;
        }
        e.modifiers = ModifiersFromXkb(_xkbState);
        _pointerX = x;
        _pointerY = y;
        _hasPointerPos = true;
        _state.PushEvent(std::move(e));
    }

    void OnPointerButton(std::uint32_t button, std::uint32_t buttonState) {
        MouseButton mapped = MouseButton::Unknown;
        switch (button) {
        case 0x110: mapped = MouseButton::Left; break;   // BTN_LEFT
        case 0x111: mapped = MouseButton::Right; break;  // BTN_RIGHT
        case 0x112: mapped = MouseButton::Middle; break; // BTN_MIDDLE
        case 0x113: mapped = MouseButton::Back; break;   // BTN_SIDE
        case 0x114: mapped = MouseButton::Forward; break; // BTN_EXTRA
        default: return;
        }
        Event e;
        e.type = buttonState != 0 ? EventType::MouseButtonDown : EventType::MouseButtonUp;
        e.button = mapped;
        e.x = _pointerX;
        e.y = _pointerY;
        e.modifiers = ModifiersFromXkb(_xkbState);
        _state.PushEvent(std::move(e));
    }

    void OnPointerAxis(std::uint32_t axis, wl_fixed_t value) {
        const float delta = static_cast<float>(wl_fixed_to_double(value)) / 10.0f;
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
            _wheelY += delta;
        } else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) {
            _wheelX += delta;
        }
        if (_pointerVersion < 5) {
            EmitWheel();
        }
    }

    void OnPointerAxisDiscrete(std::uint32_t axis, int32_t discrete) {
        _wheelHasDiscrete = true;
        const float delta = static_cast<float>(discrete) / 120.0f;
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
            _wheelDiscreteY += delta;
        } else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) {
            _wheelDiscreteX += delta;
        }
    }

    void OnPointerFrame() { EmitWheel(); }

    void OnKeyboardKeymap(std::uint32_t format, int32_t fd, std::uint32_t size) {
        if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || size == 0) {
            close(fd);
            return;
        }
        void* data = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (data == MAP_FAILED) {
            close(fd);
            return;
        }
        if (_xkbContext != nullptr) {
            xkb_keymap* keymap = xkb_keymap_new_from_string(
                _xkbContext, static_cast<const char*>(data), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
            if (keymap != nullptr) {
                xkb_state* state = xkb_state_new(keymap);
                if (_xkbState != nullptr) xkb_state_unref(_xkbState);
                if (_xkbKeymap != nullptr) xkb_keymap_unref(_xkbKeymap);
                _xkbKeymap = keymap;
                _xkbState = state;
            }
        }
        munmap(data, size);
        close(fd);
    }

    void OnKeyboardEnter(wl_array* keys) {
        _keysDown.clear();
        if (keys != nullptr) {
            const auto* begin = static_cast<const std::uint32_t*>(keys->data);
            const std::size_t count = keys->size / sizeof(std::uint32_t);
            for (std::size_t i = 0; i < count; ++i) _keysDown.insert(begin[i]);
        }
        if (!_state._focused) {
            _state._focused = true;
            _state.PushSimpleEvent(EventType::FocusGained);
        }
    }

    void OnKeyboardLeave() {
        _keysDown.clear();
        StopKeyRepeat();
        if (_state._focused) {
            _state._focused = false;
            _state.PushSimpleEvent(EventType::FocusLost);
        }
    }

    void OnKeyboardKey(std::uint32_t key, std::uint32_t keyState) {
        const Key mapped = Detail::KeyFromEvdev(key);
        if (mapped == Key::Unknown) return;

        if (keyState == 0) {
            _keysDown.erase(key);
            if (_repeatActive && _repeatKey == key) StopKeyRepeat();
            Event e;
            e.type = EventType::KeyUp;
            e.key = mapped;
            e.modifiers = ModifiersFromXkb(_xkbState);
            _state.PushEvent(std::move(e));
            return;
        }

        const bool isRepeat = _keysDown.contains(key);
        _keysDown.insert(key);
        Event e;
        e.type = EventType::KeyDown;
        e.key = mapped;
        e.modifiers = ModifiersFromXkb(_xkbState);
        e.repeat = isRepeat;
        _state.PushEvent(std::move(e));

        PushKeyText(key);
        StartKeyRepeat(key);
    }

    void OnKeyboardModifiers(std::uint32_t depressed, std::uint32_t latched, std::uint32_t locked,
                             std::uint32_t group) {
        if (_xkbState != nullptr) {
            xkb_state_update_mask(_xkbState, depressed, latched, locked, 0, 0, group);
        }
    }

    void OnKeyboardRepeatInfo(int32_t rate, int32_t delay) {
        _repeatRate = rate;
        _repeatDelay = delay;
        if (_repeatRate <= 0) StopKeyRepeat();
    }

    void OnTouchDown(int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
        const float x = static_cast<float>(wl_fixed_to_double(sx));
        const float y = static_cast<float>(wl_fixed_to_double(sy));
        _touchPositions[id] = {x, y};
        Event e;
        e.type = EventType::TouchBegan;
        e.touchId = id;
        e.x = x;
        e.y = y;
        e.modifiers = ModifiersFromXkb(_xkbState);
        _state.PushEvent(std::move(e));
    }

    void OnTouchUp(int32_t id) {
        const auto it = _touchPositions.find(id);
        Event e;
        e.type = EventType::TouchEnded;
        e.touchId = id;
        if (it != _touchPositions.end()) {
            e.x = it->second.first;
            e.y = it->second.second;
            _touchPositions.erase(it);
        }
        e.modifiers = ModifiersFromXkb(_xkbState);
        _state.PushEvent(std::move(e));
    }

    void OnTouchMotion(int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
        const float x = static_cast<float>(wl_fixed_to_double(sx));
        const float y = static_cast<float>(wl_fixed_to_double(sy));
        Event e;
        e.type = EventType::TouchMoved;
        e.touchId = id;
        e.x = x;
        e.y = y;
        const auto it = _touchPositions.find(id);
        if (it != _touchPositions.end()) {
            e.deltaX = x - it->second.first;
            e.deltaY = y - it->second.second;
            it->second = {x, y};
        }
        e.modifiers = ModifiersFromXkb(_xkbState);
        _state.PushEvent(std::move(e));
    }

    void OnTouchCancel() {
        for (const auto& [id, pos] : _touchPositions) {
            Event e;
            e.type = EventType::TouchCancelled;
            e.touchId = id;
            e.x = pos.first;
            e.y = pos.second;
            e.modifiers = ModifiersFromXkb(_xkbState);
            _state.PushEvent(std::move(e));
        }
        _touchPositions.clear();
    }

private:
    void InitListeners() {
        _registryListener.global = &OnRegistryGlobal;
        _registryListener.global_remove = &OnRegistryGlobalRemove;

        _wmBaseListener.ping = &OnWmBasePing;

        _xdgSurfaceListener.configure = &OnXdgSurfaceConfigure;

        _xdgToplevelListener.configure = &OnToplevelConfigure;
        _xdgToplevelListener.close = &OnToplevelClose;

        _seatListener.capabilities = &OnSeatCapabilities;

        _outputListener.scale = &OnOutputScale;

        _surfaceListener.enter = &OnSurfaceEnter;
        _surfaceListener.leave = &OnSurfaceLeave;

        _pointerListener.enter = &OnPointerEnter;
        _pointerListener.leave = &OnPointerLeave;
        _pointerListener.motion = &OnPointerMotion;
        _pointerListener.button = &OnPointerButton;
        _pointerListener.axis = &OnPointerAxis;
        _pointerListener.frame = &OnPointerFrame;
        _pointerListener.axis_discrete = &OnPointerAxisDiscrete;

        _keyboardListener.keymap = &OnKeyboardKeymap;
        _keyboardListener.enter = &OnKeyboardEnter;
        _keyboardListener.leave = &OnKeyboardLeave;
        _keyboardListener.key = &OnKeyboardKey;
        _keyboardListener.modifiers = &OnKeyboardModifiers;
        _keyboardListener.repeat_info = &OnKeyboardRepeatInfo;

        _touchListener.down = &OnTouchDown;
        _touchListener.up = &OnTouchUp;
        _touchListener.motion = &OnTouchMotion;
        _touchListener.cancel = &OnTouchCancel;
    }

    void ApplyTitle(std::string_view title) {
        if (_xdgToplevel == nullptr) return;
        const std::string text(title);
        xdg_toplevel_set_title(_xdgToplevel, text.c_str());
    }

    void RefreshPixelSize() {
        _state._scale = _scale;
        _state._pixelWidth = std::max(1, static_cast<int>(std::lround(static_cast<float>(_state._logicalWidth) * _scale)));
        _state._pixelHeight = std::max(1, static_cast<int>(std::lround(static_cast<float>(_state._logicalHeight) * _scale)));
    }

    void RecomputeScale() {
        std::uint32_t maxScale = 1;
        for (const auto& output : _outputs) {
            if (_enteredOutputs.contains(output->proxy)) {
                maxScale = std::max(maxScale, output->scale);
            }
        }
        if (static_cast<float>(maxScale) == _scale) return;
        _scale = static_cast<float>(maxScale);
        RefreshPixelSize();
        _state.PushScaleChangedEvent();
    }

    bool WaitForInitialConfigure() {
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        while (!_configured) {
            wl_display_dispatch_pending(_display);
            if (_configured) break;
            if (wl_display_prepare_read(_display) != 0) {
                if (wl_display_dispatch(_display) < 0) return false;
                continue;
            }
            if (wl_display_flush(_display) < 0 && errno != EAGAIN) {
                wl_display_cancel_read(_display);
                return false;
            }
            pollfd pfd{wl_display_get_fd(_display), POLLIN, 0};
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0) {
                wl_display_cancel_read(_display);
                return false;
            }
            const int ready = poll(&pfd, 1, static_cast<int>(std::min<long long>(remaining, 1000)));
            if (ready > 0) {
                if (wl_display_read_events(_display) < 0) {
                    wl_display_cancel_read(_display);
                    return false;
                }
            } else {
                wl_display_cancel_read(_display);
                if (ready < 0 && errno != EINTR) return false;
            }
        }
        wl_display_dispatch_pending(_display);
        return true;
    }

    void DrainInitialEvents() {
        wl_display_dispatch_pending(_display);
        wl_display_flush(_display);
        // 已在 _configured 后收到的事件中可能还有 configure; 全部通过 _creating 抑制
    }

    void EmitWheel() {
        if (_wheelX == 0.0f && _wheelY == 0.0f && _wheelDiscreteX == 0.0f && _wheelDiscreteY == 0.0f &&
            !_wheelHasDiscrete) {
            return;
        }
        Event e;
        e.type = EventType::MouseWheel;
        e.x = _pointerX;
        e.y = _pointerY;
        e.modifiers = ModifiersFromXkb(_xkbState);
        if (_wheelHasDiscrete) {
            e.deltaX = _wheelDiscreteX;
            e.deltaY = _wheelDiscreteY;
        } else {
            e.deltaX = _wheelX;
            e.deltaY = _wheelY;
        }
        _wheelX = _wheelY = _wheelDiscreteX = _wheelDiscreteY = 0.0f;
        _wheelHasDiscrete = false;
        _state.PushEvent(std::move(e));
    }

    void PushKeyText(std::uint32_t key) {
        if (_xkbState == nullptr) return;
        char buffer[64]{};
        const int length = xkb_state_key_get_utf8(_xkbState, key + 8, buffer, sizeof(buffer));
        if (length <= 0) return;
        PushUtf8Text(_state, std::string_view(buffer, static_cast<std::size_t>(std::min<int>(length, static_cast<int>(sizeof(buffer) - 1)))));
    }

    void StartKeyRepeat(std::uint32_t key) {
        if (_repeatRate <= 0) {
            StopKeyRepeat();
            return;
        }
        _repeatActive = true;
        _repeatKey = key;
        _repeatNext = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(1, _repeatDelay));
    }

    void StopKeyRepeat() {
        _repeatActive = false;
        _repeatKey = 0;
    }

    void ProcessKeyRepeat() {
        if (!_repeatActive || _repeatRate <= 0 || _keyboard == nullptr) return;
        const auto now = std::chrono::steady_clock::now();
        const auto interval = std::chrono::milliseconds(std::max(1, 1000 / _repeatRate));
        int emitted = 0;
        while (now >= _repeatNext && emitted < 16) {
            const Key mapped = Detail::KeyFromEvdev(_repeatKey);
            if (mapped != Key::Unknown && _keysDown.contains(_repeatKey)) {
                Event e;
                e.type = EventType::KeyDown;
                e.key = mapped;
                e.modifiers = ModifiersFromXkb(_xkbState);
                e.repeat = true;
                _state.PushEvent(std::move(e));
            }
            _repeatNext += interval;
            ++emitted;
        }
        if (now > _repeatNext + interval * 8) _repeatNext = now + interval;
    }

    void DestroyPointer() {
        if (_pointer == nullptr) return;
        if (_pointerVersion >= 3) wl_pointer_release(_pointer);
        else wl_pointer_destroy(_pointer);
        _pointer = nullptr;
    }

    void DestroyKeyboard() {
        if (_keyboard == nullptr) return;
        if (_keyboardVersion >= 3) wl_keyboard_release(_keyboard);
        else wl_keyboard_destroy(_keyboard);
        _keyboard = nullptr;
        StopKeyRepeat();
    }

    void DestroyTouch() {
        if (_touch == nullptr) return;
        if (_touchVersion >= 3) wl_touch_release(_touch);
        else wl_touch_destroy(_touch);
        _touch = nullptr;
    }

    void Cleanup() {
        DestroyTouch();
        DestroyPointer();
        DestroyKeyboard();

        if (_xdgToplevel != nullptr) {
            xdg_toplevel_destroy(_xdgToplevel);
            _xdgToplevel = nullptr;
        }
        if (_xdgSurface != nullptr) {
            xdg_surface_destroy(_xdgSurface);
            _xdgSurface = nullptr;
        }
        if (_surface != nullptr) {
            wl_surface_destroy(_surface);
            _surface = nullptr;
        }
        if (_wmBase != nullptr) {
            xdg_wm_base_destroy(_wmBase);
            _wmBase = nullptr;
        }
        if (_seat != nullptr) {
            wl_seat_destroy(_seat);
            _seat = nullptr;
        }
        for (auto& output : _outputs) {
            if (output->proxy != nullptr) {
                if (output->version >= 3) wl_output_release(output->proxy);
                else wl_output_destroy(output->proxy);
                output->proxy = nullptr;
            }
        }
        _outputs.clear();
        if (_compositor != nullptr) {
            wl_compositor_destroy(_compositor);
            _compositor = nullptr;
        }
        if (_registry != nullptr) {
            wl_registry_destroy(_registry);
            _registry = nullptr;
        }
        if (_xkbState != nullptr) {
            xkb_state_unref(_xkbState);
            _xkbState = nullptr;
        }
        if (_xkbKeymap != nullptr) {
            xkb_keymap_unref(_xkbKeymap);
            _xkbKeymap = nullptr;
        }
        if (_xkbContext != nullptr) {
            xkb_context_unref(_xkbContext);
            _xkbContext = nullptr;
        }
        if (_display != nullptr) {
            wl_display_disconnect(_display);
            _display = nullptr;
        }
        _enteredOutputs.clear();
        _touchPositions.clear();
        _keysDown.clear();
    }

    // ---- C 监听器转发 ----
    static void OnRegistryGlobal(void* data, wl_registry* registry, std::uint32_t name, const char* interface,
                                 std::uint32_t version) {
        static_cast<WaylandBackend*>(data)->OnGlobal(registry, name, interface, version);
    }
    static void OnRegistryGlobalRemove(void*, wl_registry*, std::uint32_t) {}

    static void OnWmBasePing(void* data, xdg_wm_base* base, std::uint32_t serial) {
        xdg_wm_base_pong(base, serial);
        (void)data;
    }
    static void OnXdgSurfaceConfigure(void* data, xdg_surface*, std::uint32_t serial) {
        static_cast<WaylandBackend*>(data)->OnXdgSurfaceConfigure(serial);
    }
    static void OnToplevelConfigure(void* data, xdg_toplevel*, int32_t width, int32_t height, wl_array* states) {
        static_cast<WaylandBackend*>(data)->OnToplevelConfigure(width, height, states);
    }
    static void OnToplevelClose(void* data, xdg_toplevel*) {
        static_cast<WaylandBackend*>(data)->OnToplevelClose();
    }
    static void OnSeatCapabilities(void* data, wl_seat*, std::uint32_t capabilities) {
        static_cast<WaylandBackend*>(data)->OnSeatCapabilities(capabilities);
    }
    static void OnOutputScale(void* data, wl_output*, int32_t factor) {
        static_cast<OutputInfo*>(data)->backend->OnOutputScale(static_cast<OutputInfo*>(data), factor);
    }
    static void OnSurfaceEnter(void* data, wl_surface*, wl_output* output) {
        static_cast<WaylandBackend*>(data)->OnSurfaceEnter(output);
    }
    static void OnSurfaceLeave(void* data, wl_surface*, wl_output* output) {
        static_cast<WaylandBackend*>(data)->OnSurfaceLeave(output);
    }
    static void OnPointerEnter(void* data, wl_pointer*, std::uint32_t, wl_surface*, wl_fixed_t sx, wl_fixed_t sy) {
        static_cast<WaylandBackend*>(data)->OnPointerEnter(sx, sy);
    }
    static void OnPointerLeave(void* data, wl_pointer*, std::uint32_t, wl_surface*) {
        static_cast<WaylandBackend*>(data)->OnPointerLeave();
    }
    static void OnPointerMotion(void* data, wl_pointer*, std::uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
        static_cast<WaylandBackend*>(data)->OnPointerMotion(sx, sy);
    }
    static void OnPointerButton(void* data, wl_pointer*, std::uint32_t, std::uint32_t, std::uint32_t button,
                                std::uint32_t state) {
        static_cast<WaylandBackend*>(data)->OnPointerButton(button, state);
    }
    static void OnPointerAxis(void* data, wl_pointer*, std::uint32_t, std::uint32_t axis, wl_fixed_t value) {
        static_cast<WaylandBackend*>(data)->OnPointerAxis(axis, value);
    }
    static void OnPointerFrame(void* data, wl_pointer*) {
        static_cast<WaylandBackend*>(data)->OnPointerFrame();
    }
    static void OnPointerAxisDiscrete(void* data, wl_pointer*, std::uint32_t axis, int32_t discrete) {
        static_cast<WaylandBackend*>(data)->OnPointerAxisDiscrete(axis, discrete);
    }
    static void OnKeyboardKeymap(void* data, wl_keyboard*, std::uint32_t format, int32_t fd, std::uint32_t size) {
        static_cast<WaylandBackend*>(data)->OnKeyboardKeymap(format, fd, size);
    }
    static void OnKeyboardEnter(void* data, wl_keyboard*, std::uint32_t, wl_surface*, wl_array* keys) {
        static_cast<WaylandBackend*>(data)->OnKeyboardEnter(keys);
    }
    static void OnKeyboardLeave(void* data, wl_keyboard*, std::uint32_t, wl_surface*) {
        static_cast<WaylandBackend*>(data)->OnKeyboardLeave();
    }
    static void OnKeyboardKey(void* data, wl_keyboard*, std::uint32_t, std::uint32_t, std::uint32_t key,
                              std::uint32_t state) {
        static_cast<WaylandBackend*>(data)->OnKeyboardKey(key, state);
    }
    static void OnKeyboardModifiers(void* data, wl_keyboard*, std::uint32_t, std::uint32_t depressed,
                                    std::uint32_t latched, std::uint32_t locked, std::uint32_t group) {
        static_cast<WaylandBackend*>(data)->OnKeyboardModifiers(depressed, latched, locked, group);
    }
    static void OnKeyboardRepeatInfo(void* data, wl_keyboard*, int32_t rate, int32_t delay) {
        static_cast<WaylandBackend*>(data)->OnKeyboardRepeatInfo(rate, delay);
    }
    static void OnTouchDown(void* data, wl_touch*, std::uint32_t, std::uint32_t, wl_surface*, int32_t id,
                            wl_fixed_t sx, wl_fixed_t sy) {
        static_cast<WaylandBackend*>(data)->OnTouchDown(id, sx, sy);
    }
    static void OnTouchUp(void* data, wl_touch*, std::uint32_t, std::uint32_t, int32_t id) {
        static_cast<WaylandBackend*>(data)->OnTouchUp(id);
    }
    static void OnTouchMotion(void* data, wl_touch*, std::uint32_t, int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
        static_cast<WaylandBackend*>(data)->OnTouchMotion(id, sx, sy);
    }
    static void OnTouchFrame(void*, wl_touch*) {}
    static void OnTouchCancel(void* data, wl_touch*) {
        static_cast<WaylandBackend*>(data)->OnTouchCancel();
    }

    WindowState& _state;
    std::thread::id _threadId;

    wl_display* _display = nullptr;
    wl_registry* _registry = nullptr;
    wl_compositor* _compositor = nullptr;
    xdg_wm_base* _wmBase = nullptr;
    wl_seat* _seat = nullptr;
    std::uint32_t _seatVersion = 1;
    wl_surface* _surface = nullptr;
    xdg_surface* _xdgSurface = nullptr;
    xdg_toplevel* _xdgToplevel = nullptr;
    wl_pointer* _pointer = nullptr;
    std::uint32_t _pointerVersion = 1;
    wl_keyboard* _keyboard = nullptr;
    std::uint32_t _keyboardVersion = 1;
    wl_touch* _touch = nullptr;
    std::uint32_t _touchVersion = 1;

    std::vector<std::unique_ptr<OutputInfo>> _outputs;
    std::set<wl_output*> _enteredOutputs;

    // 监听器结构体必须与代理同生命周期
    wl_registry_listener _registryListener{};
    xdg_wm_base_listener _wmBaseListener{};
    xdg_surface_listener _xdgSurfaceListener{};
    xdg_toplevel_listener _xdgToplevelListener{};
    wl_seat_listener _seatListener{};
    wl_output_listener _outputListener{};
    wl_surface_listener _surfaceListener{};
    wl_pointer_listener _pointerListener{};
    wl_keyboard_listener _keyboardListener{};
    wl_touch_listener _touchListener{};

    xkb_context* _xkbContext = nullptr;
    xkb_keymap* _xkbKeymap = nullptr;
    xkb_state* _xkbState = nullptr;

    bool _configured = false;
    int _pendingWidth = 0;
    int _pendingHeight = 0;
    float _scale = 1.0f;
    bool _pointerInside = false;
    bool _hasPointerPos = false;
    float _pointerX = 0.0f;
    float _pointerY = 0.0f;
    float _wheelX = 0.0f;
    float _wheelY = 0.0f;
    float _wheelDiscreteX = 0.0f;
    float _wheelDiscreteY = 0.0f;
    bool _wheelHasDiscrete = false;

    std::set<std::uint32_t> _keysDown;
    bool _repeatActive = false;
    std::uint32_t _repeatKey = 0;
    int32_t _repeatRate = 0;
    int32_t _repeatDelay = 400;
    std::chrono::steady_clock::time_point _repeatNext{};

    std::map<int32_t, std::pair<float, float>> _touchPositions;
};

} // namespace

Result<std::unique_ptr<PlatformBackend>> CreateWaylandBackend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<WaylandBackend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
