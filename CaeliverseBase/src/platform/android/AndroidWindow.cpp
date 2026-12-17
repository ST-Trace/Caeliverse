// Android 后端 (纯 NDK, 基于 android_native_app_glue 的 android_app)。
// 宿主在 android_main 中调用 Caeliverse::Base::SetAndroidApp(app), 再在 UI 线程调用 Window::Create。
// 窗口由系统 Activity 全屏提供: 不创建原生窗口, 只接管其生命周期/表面/输入事件。
// 覆盖: 表面有效/失效 (SurfaceLost/SurfaceRestored)、焦点、尺寸/密度变化、按键、触摸、基础鼠标。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#include <android_native_app_glue.h>

#include <android/configuration.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <android/native_window.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace Caeliverse::Base {
namespace {

android_app* g_androidApp = nullptr;

Key AndroidKeyFromNative(std::int32_t code) noexcept {
    switch (code) {
    case AKEYCODE_0: return Key::Digit0;
    case AKEYCODE_1: return Key::Digit1;
    case AKEYCODE_2: return Key::Digit2;
    case AKEYCODE_3: return Key::Digit3;
    case AKEYCODE_4: return Key::Digit4;
    case AKEYCODE_5: return Key::Digit5;
    case AKEYCODE_6: return Key::Digit6;
    case AKEYCODE_7: return Key::Digit7;
    case AKEYCODE_8: return Key::Digit8;
    case AKEYCODE_9: return Key::Digit9;
    case AKEYCODE_A: return Key::A;
    case AKEYCODE_B: return Key::B;
    case AKEYCODE_C: return Key::C;
    case AKEYCODE_D: return Key::D;
    case AKEYCODE_E: return Key::E;
    case AKEYCODE_F: return Key::F;
    case AKEYCODE_G: return Key::G;
    case AKEYCODE_H: return Key::H;
    case AKEYCODE_I: return Key::I;
    case AKEYCODE_J: return Key::J;
    case AKEYCODE_K: return Key::K;
    case AKEYCODE_L: return Key::L;
    case AKEYCODE_M: return Key::M;
    case AKEYCODE_N: return Key::N;
    case AKEYCODE_O: return Key::O;
    case AKEYCODE_P: return Key::P;
    case AKEYCODE_Q: return Key::Q;
    case AKEYCODE_R: return Key::R;
    case AKEYCODE_S: return Key::S;
    case AKEYCODE_T: return Key::T;
    case AKEYCODE_U: return Key::U;
    case AKEYCODE_V: return Key::V;
    case AKEYCODE_W: return Key::W;
    case AKEYCODE_X: return Key::X;
    case AKEYCODE_Y: return Key::Y;
    case AKEYCODE_Z: return Key::Z;
    case AKEYCODE_COMMA: return Key::Comma;
    case AKEYCODE_PERIOD: return Key::Period;
    case AKEYCODE_SPACE: return Key::Space;
    case AKEYCODE_ENTER: return Key::Enter;
    case AKEYCODE_DEL: return Key::Backspace;
    case AKEYCODE_TAB: return Key::Tab;
    case AKEYCODE_GRAVE: return Key::Grave;
    case AKEYCODE_MINUS: return Key::Minus;
    case AKEYCODE_EQUALS: return Key::Equal;
    case AKEYCODE_LEFT_BRACKET: return Key::LeftBracket;
    case AKEYCODE_RIGHT_BRACKET: return Key::RightBracket;
    case AKEYCODE_BACKSLASH: return Key::Backslash;
    case AKEYCODE_SEMICOLON: return Key::Semicolon;
    case AKEYCODE_APOSTROPHE: return Key::Apostrophe;
    case AKEYCODE_SLASH: return Key::Slash;
    case AKEYCODE_PLUS: return Key::Equal;
    case AKEYCODE_AT: return Key::Digit2;
    case AKEYCODE_DPAD_UP: return Key::Up;
    case AKEYCODE_DPAD_DOWN: return Key::Down;
    case AKEYCODE_DPAD_LEFT: return Key::Left;
    case AKEYCODE_DPAD_RIGHT: return Key::Right;
    case AKEYCODE_MOVE_HOME: return Key::Home;
    case AKEYCODE_MOVE_END: return Key::End;
    case AKEYCODE_PAGE_UP: return Key::PageUp;
    case AKEYCODE_PAGE_DOWN: return Key::PageDown;
    case AKEYCODE_INSERT: return Key::Insert;
    case AKEYCODE_FORWARD_DEL: return Key::Delete;
    case AKEYCODE_ESCAPE: return Key::Escape;
    case AKEYCODE_SHIFT_LEFT: return Key::LeftShift;
    case AKEYCODE_SHIFT_RIGHT: return Key::RightShift;
    case AKEYCODE_ALT_LEFT: return Key::LeftAlt;
    case AKEYCODE_ALT_RIGHT: return Key::RightAlt;
    case AKEYCODE_CTRL_LEFT: return Key::LeftControl;
    case AKEYCODE_CTRL_RIGHT: return Key::RightControl;
    case AKEYCODE_META_LEFT: return Key::LeftSuper;
    case AKEYCODE_META_RIGHT: return Key::RightSuper;
    case AKEYCODE_CAPS_LOCK: return Key::CapsLock;
    case AKEYCODE_NUM_LOCK: return Key::NumLock;
    case AKEYCODE_SCROLL_LOCK: return Key::ScrollLock;
    case AKEYCODE_SYSRQ: return Key::PrintScreen;
    case AKEYCODE_BREAK: return Key::Pause;
    case AKEYCODE_MENU: return Key::Menu;
    case AKEYCODE_F1: return Key::F1;
    case AKEYCODE_F2: return Key::F2;
    case AKEYCODE_F3: return Key::F3;
    case AKEYCODE_F4: return Key::F4;
    case AKEYCODE_F5: return Key::F5;
    case AKEYCODE_F6: return Key::F6;
    case AKEYCODE_F7: return Key::F7;
    case AKEYCODE_F8: return Key::F8;
    case AKEYCODE_F9: return Key::F9;
    case AKEYCODE_F10: return Key::F10;
    case AKEYCODE_F11: return Key::F11;
    case AKEYCODE_F12: return Key::F12;
    case AKEYCODE_NUMPAD_0: return Key::Numpad0;
    case AKEYCODE_NUMPAD_1: return Key::Numpad1;
    case AKEYCODE_NUMPAD_2: return Key::Numpad2;
    case AKEYCODE_NUMPAD_3: return Key::Numpad3;
    case AKEYCODE_NUMPAD_4: return Key::Numpad4;
    case AKEYCODE_NUMPAD_5: return Key::Numpad5;
    case AKEYCODE_NUMPAD_6: return Key::Numpad6;
    case AKEYCODE_NUMPAD_7: return Key::Numpad7;
    case AKEYCODE_NUMPAD_8: return Key::Numpad8;
    case AKEYCODE_NUMPAD_9: return Key::Numpad9;
    case AKEYCODE_NUMPAD_DIVIDE: return Key::NumpadDivide;
    case AKEYCODE_NUMPAD_MULTIPLY: return Key::NumpadMultiply;
    case AKEYCODE_NUMPAD_SUBTRACT: return Key::NumpadSubtract;
    case AKEYCODE_NUMPAD_ADD: return Key::NumpadAdd;
    case AKEYCODE_NUMPAD_DOT: return Key::NumpadDecimal;
    case AKEYCODE_NUMPAD_ENTER: return Key::NumpadEnter;
    default: return Key::Unknown;
    }
}

Modifiers ModifiersFromMetaState(std::int32_t meta) noexcept {
    Modifiers mods = static_cast<Modifiers>(0);
    if ((meta & AMETA_SHIFT_ON) != 0) mods |= Modifiers::Shift;
    if ((meta & AMETA_ALT_ON) != 0) mods |= Modifiers::Alt;
    if ((meta & AMETA_CTRL_ON) != 0) mods |= Modifiers::Control;
    if ((meta & AMETA_META_ON) != 0) mods |= Modifiers::Super;
    if ((meta & AMETA_CAPS_LOCK_ON) != 0) mods |= Modifiers::CapsLock;
    if ((meta & AMETA_NUM_LOCK_ON) != 0) mods |= Modifiers::NumLock;
    return mods;
}

class AndroidBackend final : public PlatformBackend {
public:
    explicit AndroidBackend(WindowState& state) : _state(state) {}
    ~AndroidBackend() override { Unhook(); }

    Result<bool> Initialize(const WindowDesc& /*desc*/) {
        if (g_androidApp == nullptr) {
            return std::unexpected(Error{ErrorCode::UnsupportedPlatform, 0,
                                         "Android backend requires Caeliverse::Base::SetAndroidApp(android_app*) "
                                         "to be called from android_main before Window::Create()"});
        }
        _app = g_androidApp;
        _threadId = std::this_thread::get_id();

        if (_app->onAppCmd != nullptr || _app->onInputEvent != nullptr) {
            _prevOnAppCmd = _app->onAppCmd;
            _prevOnInputEvent = _app->onInputEvent;
        }
        _app->onAppCmd = &AndroidBackend::AppCmdThunk;
        _app->onInputEvent = &AndroidBackend::InputEventThunk;
        _activeBackend = this;
        _hooked = true;

        _state._open = true;
        _state._fullscreen = true; // 移动端始终全屏
        _state._visible = true;

        // 等待系统把原生表面交给 Activity (process_cmd 会调用我们的 onAppCmd 并设置 app->window)
        while (_app->window == nullptr && !_app->destroyRequested) {
            int events = 0;
            void* data = nullptr;
            const int ident = ALooper_pollOnce(-1, nullptr, &events, &data);
            if (ident == ALOOPER_POLL_ERROR && data == nullptr) break;
            if (data != nullptr) {
                auto* source = static_cast<android_poll_source*>(data);
                if (source->process != nullptr) source->process(_app, source);
            }
        }
        if (_app->window == nullptr) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0,
                                         "Android native window is unavailable (activity destroyed?)"});
        }
        _nativeWindow = _app->window;
        _state._open = true;
        _state._visible = true;
        _state._fullscreen = true;
        RefreshMetrics(false);
        return true;
    }

    bool CloseNative() override {
        if (std::this_thread::get_id() != _threadId) return false;
        if (_app == nullptr) return false;
        Unhook();
        _nativeWindow = nullptr;
        _activeTouches.clear();
        _activeMouseButtons = 0;
        return true;
    }

    void Pump() override {
        if (_app == nullptr) return;
        int events = 0;
        void* data = nullptr;
        const int ident = ALooper_pollOnce(0, nullptr, &events, &data);
        if (ident == ALOOPER_POLL_TIMEOUT || ident == ALOOPER_POLL_WAKE) return;

        for (;;) {
            if (ident == ALOOPER_POLL_ERROR) break;
            if (data != nullptr) {
                auto* source = static_cast<android_poll_source*>(data);
                if (source->process != nullptr) source->process(_app, source);
            }
            data = nullptr;
            const int next = ALooper_pollOnce(0, nullptr, &events, &data);
            if (next == ALOOPER_POLL_TIMEOUT || next == ALOOPER_POLL_WAKE) break;
            if (next == ALOOPER_POLL_ERROR) break;
        }

        if (_app->destroyRequested && !_destroyNotified) {
            _destroyNotified = true;
            _state._shouldClose = true;
            _state.PushSimpleEvent(EventType::CloseRequested);
        }
    }

    void SetTitle(std::string_view /*title*/) override {}
    void SetSize(int /*width*/, int /*height*/) override {}
    void Show() override {}
    void Hide() override {}
    void Focus() override {}
    void Minimize() override {}
    void Maximize() override {}
    void Restore() override {}
    void SetFullscreen(bool /*fullscreen*/) override {}
    void SetTextInputEnabled(bool /*enabled*/) override {}

    NativeWindowHandle NativeHandle() const override {
        NativeWindowHandle handle{};
        if (_nativeWindow != nullptr) {
            handle.platform = NativePlatform::Android;
            handle.window = static_cast<void*>(_nativeWindow);
            handle.display = nullptr;
            handle.windowId = 0;
        }
        return handle;
    }

private:
    static void AppCmdThunk(android_app* app, std::int32_t cmd) {
        if (_activeBackend != nullptr && _activeBackend->_app == app) {
            _activeBackend->HandleAppCmd(cmd);
            if (_activeBackend != nullptr && _activeBackend->_prevOnAppCmd != nullptr) {
                _activeBackend->_prevOnAppCmd(app, cmd);
            }
        }
    }

    static std::int32_t InputEventThunk(android_app* app, AInputEvent* event) {
        if (_activeBackend != nullptr && _activeBackend->_app == app) {
            const std::int32_t handled = _activeBackend->HandleInputEvent(event);
            if (_activeBackend != nullptr && _activeBackend->_prevOnInputEvent != nullptr) {
                const std::int32_t prev = _activeBackend->_prevOnInputEvent(app, event);
                return prev != 0 ? prev : handled;
            }
            return handled;
        }
        return 0;
    }

    float CurrentScale() const {
        if (_app == nullptr || _app->config == nullptr) return 1.0f;
        const std::int32_t density = AConfiguration_getDensity(_app->config);
        if (density <= 0 || density == ACONFIGURATION_DENSITY_ANY || density == ACONFIGURATION_DENSITY_NONE) {
            return 1.0f;
        }
        // Android 以 160 dpi 为 1.0 (dp); 与 Win32 的 96 dpi 基准不同, 见 API.md 平台说明
        return static_cast<float>(density) / 160.0f;
    }

    void RefreshMetrics(bool emitEvents) {
        if (_nativeWindow == nullptr) return;
        const int pixelW = ANativeWindow_getWidth(_nativeWindow);
        const int pixelH = ANativeWindow_getHeight(_nativeWindow);
        if (pixelW <= 0 || pixelH <= 0) return;

        const float scale = std::max(0.1f, CurrentScale());
        const bool scaleChanged = scale != _state._scale;
        const bool sizeChanged = pixelW != _state._pixelWidth || pixelH != _state._pixelHeight;

        _state._scale = scale;
        _state._pixelWidth = pixelW;
        _state._pixelHeight = pixelH;
        _state.UpdateLogicalSizeFromPixels();

        if (!emitEvents) return;
        if (scaleChanged) {
            _state.PushScaleChangedEvent();
        } else if (sizeChanged) {
            _state.PushResizedEvent();
        }
    }

    void HandleAppCmd(std::int32_t cmd) {
        switch (cmd) {
        case APP_CMD_INIT_WINDOW: {
            const bool hadSurface = _nativeWindow != nullptr;
            _nativeWindow = _app->window;
            if (_nativeWindow != nullptr) {
                RefreshMetrics(false);
                _state._open = true;
                _state._visible = true;
                if (_surfaceLost) {
                    _surfaceLost = false;
                    _state.PushSimpleEvent(EventType::SurfaceRestored);
                    _state.PushResizedEvent();
                } else if (hadSurface) {
                    _state.PushResizedEvent();
                }
            }
            break;
        }
        case APP_CMD_TERM_WINDOW:
            if (_nativeWindow != nullptr) {
                _nativeWindow = nullptr;
                _surfaceLost = true;
                _activeTouches.clear();
                _state.PushSimpleEvent(EventType::SurfaceLost);
                _state._focused = false;
            }
            break;
        case APP_CMD_WINDOW_REDRAW:
        case APP_CMD_CONTENT_RECT_CHANGED:
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            RefreshMetrics(true);
            break;
        case APP_CMD_GAINED_FOCUS:
            if (!_state._focused) {
                _state._focused = true;
                _state.PushSimpleEvent(EventType::FocusGained);
            }
            break;
        case APP_CMD_LOST_FOCUS:
            if (_state._focused) {
                _state._focused = false;
                _activeTouches.clear();
                _state.PushSimpleEvent(EventType::FocusLost);
            }
            break;
        default:
            break;
        }
    }

    std::int32_t HandleInputEvent(AInputEvent* event) {
        if (event == nullptr) return 0;
        const std::int32_t type = AInputEvent_getType(event);
        if (type == AINPUT_EVENT_TYPE_KEY) return HandleKeyEvent(event);
        if (type == AINPUT_EVENT_TYPE_MOTION) return HandleMotionEvent(event);
        return 0;
    }

    std::int32_t HandleKeyEvent(AInputEvent* event) {
        const std::int32_t action = AKeyEvent_getAction(event);
        const bool down = action == AKEY_EVENT_ACTION_DOWN;
        if (!down && action != AKEY_EVENT_ACTION_UP) return 0;
        const std::int32_t keyCode = AKeyEvent_getKeyCode(event);
        const Key key = AndroidKeyFromNative(keyCode);
        const std::int32_t meta = AKeyEvent_getMetaState(event);
        const std::int32_t repeatCount = AKeyEvent_getRepeatCount(event);
        if (key == Key::Unknown) return 0;

        Event e;
        e.type = down ? EventType::KeyDown : EventType::KeyUp;
        e.key = key;
        e.modifiers = ModifiersFromMetaState(meta);
        e.repeat = down && repeatCount > 0;
        _state.PushEvent(std::move(e));

        if (down && repeatCount == 0) {
            // 文本: 由 keycode + meta 取 Unicode (不含 IME 组合串)
            const std::int32_t unicode = AKeyEvent_getUnicodeChar(event, meta);
            if (unicode > 0 && !(unicode < 0x20 || unicode == 0x7F)) {
                std::string utf8;
                // unicode 可能是 UTF-16 码元或码点; 代理对不常见, 直接按码点编码
                std::uint32_t cp = static_cast<std::uint32_t>(unicode);
                if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
                char buf[4];
                int len = 0;
                if (cp < 0x80) { buf[len++] = static_cast<char>(cp); }
                else if (cp < 0x800) {
                    buf[len++] = static_cast<char>(0xC0 | (cp >> 6));
                    buf[len++] = static_cast<char>(0x80 | (cp & 0x3F));
                } else if (cp < 0x10000) {
                    buf[len++] = static_cast<char>(0xE0 | (cp >> 12));
                    buf[len++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    buf[len++] = static_cast<char>(0x80 | (cp & 0x3F));
                } else {
                    buf[len++] = static_cast<char>(0xF0 | (cp >> 18));
                    buf[len++] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                    buf[len++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    buf[len++] = static_cast<char>(0x80 | (cp & 0x3F));
                }
                Event textEvent;
                textEvent.type = EventType::TextInput;
                textEvent.text.assign(buf, static_cast<std::size_t>(len));
                _state.PushEvent(std::move(textEvent));
            }
        }
        return 1;
    }

    void PushTouch(std::int32_t action, std::int32_t pointerIndex, float x, float y, float pressure,
                   std::int32_t pointerId) {
        Event e;
        e.touchId = pointerId;
        e.x = x;
        e.y = y;
        e.pressure = std::clamp(pressure, 0.0f, 1.0f);

        if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            e.type = EventType::TouchBegan;
            _activeTouches[pointerId] = {x, y};
            _state.PushEvent(std::move(e));
        } else if (action == AMOTION_EVENT_ACTION_MOVE) {
            e.type = EventType::TouchMoved;
            const auto it = _activeTouches.find(pointerId);
            if (it != _activeTouches.end()) {
                e.deltaX = x - it->second.first;
                e.deltaY = y - it->second.second;
                it->second = {x, y};
            }
            _state.PushEvent(std::move(e));
        } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP) {
            e.type = EventType::TouchEnded;
            _activeTouches.erase(pointerId);
            _state.PushEvent(std::move(e));
        } else if (action == AMOTION_EVENT_ACTION_CANCEL) {
            e.type = EventType::TouchCancelled;
            _state.PushEvent(std::move(e));
        }
        (void)pointerIndex;
    }

    std::int32_t HandleMotionEvent(AInputEvent* event) {
        const std::int32_t source = AInputEvent_getSource(event);
        const bool isMouse = (source & AINPUT_SOURCE_MOUSE) == AINPUT_SOURCE_MOUSE ||
                             (source & AINPUT_SOURCE_STYLUS) == AINPUT_SOURCE_STYLUS;
        const float scale = std::max(0.1f, _state._scale);
        const std::int32_t actionWithIndex = AMotionEvent_getAction(event);
        const std::int32_t action = actionWithIndex & AMOTION_EVENT_ACTION_MASK;
        const std::int32_t pointerIndex =
            (actionWithIndex & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

        if (isMouse) {
            const std::int32_t meta = AMotionEvent_getMetaState(event);
            float x = 0.0f, y = 0.0f;
            if (AMotionEvent_getPointerCount(event) > 0) {
                x = static_cast<float>(AMotionEvent_getX(event, 0)) / scale;
                y = static_cast<float>(AMotionEvent_getY(event, 0)) / scale;
            }
            if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_BUTTON_PRESS) {
                Event e;
                e.type = EventType::MouseButtonDown;
                e.button = MouseButton::Left;
                e.x = x;
                e.y = y;
                e.modifiers = ModifiersFromMetaState(meta);
                _mouseX = x;
                _mouseY = y;
                _hasMousePos = true;
                _state.PushEvent(std::move(e));
                return 1;
            }
            if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_BUTTON_RELEASE) {
                Event e;
                e.type = EventType::MouseButtonUp;
                e.button = MouseButton::Left;
                e.x = x;
                e.y = y;
                e.modifiers = ModifiersFromMetaState(meta);
                _state.PushEvent(std::move(e));
                return 1;
            }
            if (action == AMOTION_EVENT_ACTION_HOVER_MOVE || action == AMOTION_EVENT_ACTION_MOVE) {
                Event e;
                e.type = EventType::MouseMoved;
                e.x = x;
                e.y = y;
                if (_hasMousePos) {
                    e.deltaX = x - _mouseX;
                    e.deltaY = y - _mouseY;
                }
                _mouseX = x;
                _mouseY = y;
                _hasMousePos = true;
                e.modifiers = ModifiersFromMetaState(meta);
                _state.PushEvent(std::move(e));
                const float vscroll = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
                const float hscroll = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
                if (vscroll != 0.0f || hscroll != 0.0f) {
                    Event w;
                    w.type = EventType::MouseWheel;
                    w.x = x;
                    w.y = y;
                    w.deltaX = hscroll;
                    w.deltaY = vscroll;
                    w.modifiers = ModifiersFromMetaState(meta);
                    _state.PushEvent(std::move(w));
                }
                return 1;
            }
            return 0;
        }

        const std::size_t pointerCount = AMotionEvent_getPointerCount(event);
        if (pointerCount == 0) return 0;

        if (action == AMOTION_EVENT_ACTION_CANCEL) {
            for (const auto& [id, pos] : _activeTouches) {
                Event e;
                e.type = EventType::TouchCancelled;
                e.touchId = id;
                e.x = pos.first;
                e.y = pos.second;
                _state.PushEvent(std::move(e));
            }
            _activeTouches.clear();
            return 1;
        }

        if (action == AMOTION_EVENT_ACTION_MOVE) {
            for (std::size_t i = 0; i < pointerCount; ++i) {
                const std::int32_t id = static_cast<std::int32_t>(AMotionEvent_getPointerId(event, i));
                const float x = static_cast<float>(AMotionEvent_getX(event, i)) / scale;
                const float y = static_cast<float>(AMotionEvent_getY(event, i)) / scale;
                const float pressure = AMotionEvent_getPressure(event, i);
                PushTouch(action, static_cast<std::int32_t>(i), x, y, pressure, id);
            }
            return 1;
        }

        const std::size_t index = std::min<std::size_t>(static_cast<std::size_t>(std::max(0, pointerIndex)),
                                                        pointerCount - 1);
        const std::int32_t id = static_cast<std::int32_t>(AMotionEvent_getPointerId(event, index));
        const float x = static_cast<float>(AMotionEvent_getX(event, index)) / scale;
        const float y = static_cast<float>(AMotionEvent_getY(event, index)) / scale;
        const float pressure = AMotionEvent_getPressure(event, index);
        PushTouch(action, static_cast<std::int32_t>(index), x, y, pressure, id);
        return 1;
    }

    void Unhook() {
        if (_hooked && _app != nullptr) {
            if (_app->onAppCmd == &AndroidBackend::AppCmdThunk) _app->onAppCmd = _prevOnAppCmd;
            if (_app->onInputEvent == &AndroidBackend::InputEventThunk) _app->onInputEvent = _prevOnInputEvent;
            _hooked = false;
        }
        if (_activeBackend == this) _activeBackend = nullptr;
        _app = nullptr;
    }

    WindowState& _state;
    std::thread::id _threadId;
    android_app* _app = nullptr;
    ANativeWindow* _nativeWindow = nullptr;
    bool _hooked = false;
    bool _surfaceLost = false;
    bool _destroyNotified = false;
    std::int32_t (*_prevOnAppCmd)(android_app*, int32_t) = nullptr;
    std::int32_t (*_prevOnInputEvent)(android_app*, AInputEvent*) = nullptr;

    std::map<std::int32_t, std::pair<float, float>> _activeTouches;
    float _mouseX = 0.0f;
    float _mouseY = 0.0f;
    bool _hasMousePos = false;

    static inline AndroidBackend* _activeBackend = nullptr;
};

} // namespace

void SetAndroidApp(void* androidApp) noexcept {
    g_androidApp = static_cast<android_app*>(androidApp);
}

Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<AndroidBackend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
