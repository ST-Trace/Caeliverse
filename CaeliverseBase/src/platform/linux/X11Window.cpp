// X11 后端 (Linux / FreeBSD 等类 Unix 系统)。
// 依赖 libX11; 窗口装饰/最大化/全屏/最小化通过 EWMH 窗口管理器协议请求。
// 触摸事件暂未接入 XInput2, 仅支持鼠标/键盘/文本; IME 组合串暂未实现 (普通文本由 Xutf8LookupString 提供)。
// Win32 语义对标见 CaeliverseBase/API.md。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "platform/linux/EvdevKeys.hpp"
#include "platform/linux/LinuxBackends.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <utility>

namespace Caeliverse::Base {
namespace {

Modifiers ModifiersFromState(unsigned int state) noexcept {
    Modifiers mods = static_cast<Modifiers>(0);
    if ((state & ShiftMask) != 0) mods |= Modifiers::Shift;
    if ((state & ControlMask) != 0) mods |= Modifiers::Control;
    if ((state & Mod1Mask) != 0) mods |= Modifiers::Alt;
    if ((state & Mod4Mask) != 0) mods |= Modifiers::Super;
    if ((state & LockMask) != 0) mods |= Modifiers::CapsLock;
    if ((state & Mod2Mask) != 0) mods |= Modifiers::NumLock;
    return mods;
}

class X11Backend final : public PlatformBackend {
public:
    explicit X11Backend(WindowState& state) : _state(state) {}
    ~X11Backend() override { Cleanup(); }

    Result<bool> Initialize(const WindowDesc& desc) {
        _display = XOpenDisplay(nullptr);
        if (_display == nullptr) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0,
                                         "XOpenDisplay failed (DISPLAY unset or X server unreachable)"});
        }
        _threadId = std::this_thread::get_id();
        XrmInitialize();
        _screen = DefaultScreen(_display);
        _root = RootWindow(_display, _screen);

        _wmDeleteWindow = XInternAtom(_display, "WM_DELETE_WINDOW", False);
        _netWmName = XInternAtom(_display, "_NET_WM_NAME", False);
        _utf8String = XInternAtom(_display, "UTF8_STRING", False);
        _netWmState = XInternAtom(_display, "_NET_WM_STATE", False);
        _netWmStateFullscreen = XInternAtom(_display, "_NET_WM_STATE_FULLSCREEN", False);
        _netWmStateMaxVert = XInternAtom(_display, "_NET_WM_STATE_MAXIMIZED_VERT", False);
        _netWmStateMaxHorz = XInternAtom(_display, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
        _netWmStateHidden = XInternAtom(_display, "_NET_WM_STATE_HIDDEN", False);
        _motifWmHints = XInternAtom(_display, "_MOTIF_WM_HINTS", False);
        _wmState = XInternAtom(_display, "WM_STATE", False);

        _scale = QueryScale();

        const int pixelW = std::max(1, static_cast<int>(std::lround(static_cast<float>(desc.width) * _scale)));
        const int pixelH = std::max(1, static_cast<int>(std::lround(static_cast<float>(desc.height) * _scale)));

        XSetWindowAttributes attrs{};
        attrs.background_pixel = BlackPixel(_display, _screen);
        attrs.border_pixel = 0;
        attrs.event_mask = StructureNotifyMask | KeyPressMask | KeyReleaseMask | ButtonPressMask |
                           ButtonReleaseMask | PointerMotionMask | EnterWindowMask | LeaveWindowMask |
                           FocusChangeMask | PropertyChangeMask | ExposureMask;

        _window = XCreateWindow(_display, _root, 0, 0, static_cast<unsigned int>(pixelW),
                                static_cast<unsigned int>(pixelH), 0, CopyFromParent, InputOutput,
                                CopyFromParent, CWBackPixel | CWBorderPixel | CWEventMask, &attrs);
        if (_window == 0) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "XCreateWindow failed"});
        }

        // 窗口管理器关闭协议 (WM_DELETE_WINDOW)
        Atom protocols[] = {_wmDeleteWindow};
        XSetWMProtocols(_display, _window, protocols, 1);

        XSizeHints hints{};
        hints.flags = PSize | PMinSize;
        hints.x = 0;
        hints.y = 0;
        hints.width = pixelW;
        hints.height = pixelH;
        hints.min_width = 1;
        hints.min_height = 1;
        XSetWMNormalHints(_display, _window, &hints);

        if (!desc.resizable) {
            XSizeHints fixed{};
            fixed.flags = PMinSize | PMaxSize;
            fixed.min_width = fixed.max_width = pixelW;
            fixed.min_height = fixed.max_height = pixelH;
            XSetWMNormalHints(_display, _window, &fixed);
        }

        if (!desc.decorated) {
            // Motif hints: 去掉窗口管理器装饰 (无边框)
            unsigned long motif[5] = {2ul /* MWM_HINTS_DECORATIONS */, 0ul, 0ul, 0ul, 0ul};
            XChangeProperty(_display, _window, _motifWmHints, _motifWmHints, 32, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(motif), 5);
        }

        ApplyTitle(desc.title);

        XkbSetDetectableAutoRepeat(_display, True, nullptr);

        // 主显示器工作区居中 (仅在没有窗口管理器时是实际位置, 有 WM 时由 WM 摆放)
        const int screenW = DisplayWidth(_display, _screen);
        const int screenH = DisplayHeight(_display, _screen);
        _lastX = static_cast<float>(screenW - pixelW) / 2.0f / _scale;
        _lastY = static_cast<float>(screenH - pixelH) / 2.0f / _scale;
        _haveWindowPos = true;

        _state._scale = _scale;
        _state._pixelWidth = pixelW;
        _state._pixelHeight = pixelH;
        _state._logicalWidth = desc.width;
        _state._logicalHeight = desc.height;
        _state._visible = desc.visible;
        _state._fullscreen = desc.fullscreen;
        _state._open = true;

        // 文本翻译 (非 IME 组合): 尽量创建 XIM/XIC 以支持本地字符编码
        XSetLocaleModifiers("");
        _xim = XOpenIM(_display, nullptr, nullptr, nullptr);
        if (_xim != nullptr) {
            _xic = XCreateIC(_xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, _window,
                             XNFocusWindow, _window, nullptr);
        }

        if (desc.visible) {
            XMapWindow(_display, _window);
        }
        if (desc.fullscreen) {
            SendWmState(_netWmStateFullscreen, true);
        }
        XFlush(_display);

        // 吸收创建阶段 WM 立即产生的初始 ConfigureNotify / MapNotify, 避免第一次 Poll 推送伪事件
        for (int i = 0; i < 3; ++i) {
            XSync(_display, False);
            while (XPending(_display) > 0) {
                XEvent event{};
                XNextEvent(_display, &event);
                HandleEvent(event, true);
            }
        }
        // 用实际窗口尺寸刷新一次初始状态
        XWindowAttributes actual{};
        if (XGetWindowAttributes(_display, _window, &actual) == 0) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "XGetWindowAttributes failed"});
        }
        _state._pixelWidth = actual.width;
        _state._pixelHeight = actual.height;
        _state.UpdateLogicalSizeFromPixels();
        _state._open = true;
        return true;
    }

    bool CloseNative() override {
        if (_display == nullptr) return false;
        if (std::this_thread::get_id() != _threadId) return false;
        if (_window != 0) {
            XDestroyWindow(_display, _window);
            _window = 0;
        }
        Cleanup();
        return true;
    }

    void Pump() override {
        if (_display == nullptr) return;
        while (XPending(_display) > 0) {
            XEvent event{};
            XNextEvent(_display, &event);
            HandleEvent(event, false);
        }
        XFlush(_display);
    }

    void SetTitle(std::string_view title) override {
        if (_window == 0) return;
        ApplyTitle(title);
        XFlush(_display);
    }

    void SetSize(int width, int height) override {
        if (_window == 0) return;
        if (_state._maximized || _state._fullscreen) return;
        const int pixelW = std::max(1, static_cast<int>(std::lround(static_cast<float>(width) * _scale)));
        const int pixelH = std::max(1, static_cast<int>(std::lround(static_cast<float>(height) * _scale)));
        XResizeWindow(_display, _window, static_cast<unsigned int>(pixelW), static_cast<unsigned int>(pixelH));
        XFlush(_display);
    }

    void Show() override {
        if (_window == 0) return;
        XMapRaised(_display, _window);
        XFlush(_display);
        if (!_state._visible) {
            _state._visible = true;
            _state.PushSimpleEvent(EventType::Shown);
        }
    }

    void Hide() override {
        if (_window == 0) return;
        XUnmapWindow(_display, _window);
        XFlush(_display);
        if (_state._visible) {
            _state._visible = false;
            _state.PushSimpleEvent(EventType::Hidden);
        }
    }

    void Focus() override {
        if (_window == 0) return;
        if (_state._minimized) {
            XMapRaised(_display, _window);
        }
        XRaiseWindow(_display, _window);
        XSetInputFocus(_display, _window, RevertToParent, CurrentTime);
        XFlush(_display);
    }

    void Minimize() override {
        if (_window == 0) return;
        XIconifyWindow(_display, _window, _screen);
        XFlush(_display);
    }

    void Maximize() override {
        if (_window == 0 || _state._fullscreen) return;
        SendWmState(_netWmStateMaxVert, true);
        SendWmState(_netWmStateMaxHorz, true);
        XFlush(_display);
        if (!_state._maximized) {
            _state._maximized = true;
            _state.PushSimpleEvent(EventType::Maximized);
        }
    }

    void Restore() override {
        if (_window == 0) return;
        if (_state._fullscreen) {
            SetFullscreenImpl(false);
            return;
        }
        if (_state._maximized) {
            SendWmState(_netWmStateMaxVert, false);
            SendWmState(_netWmStateMaxHorz, false);
        }
        if (_state._minimized) {
            XMapRaised(_display, _window);
        }
        XFlush(_display);
    }

    void SetFullscreen(bool fullscreen) override { SetFullscreenImpl(fullscreen); }

    void SetTextInputEnabled(bool /*enabled*/) override {
        // X11 未接入 IME 组合, 仅保留开关状态 (公共层维护 _state._textInputEnabled)。
    }

    NativeWindowHandle NativeHandle() const override {
        NativeWindowHandle handle{};
        if (_display != nullptr && _window != 0) {
            handle.platform = NativePlatform::X11;
            handle.window = nullptr;
            handle.display = static_cast<void*>(_display);
            handle.windowId = static_cast<std::uintptr_t>(_window);
        }
        return handle;
    }

private:
    float QueryScale() const {
        double dpi = 0.0;
        if (char* resources = XResourceManagerString(_display); resources != nullptr) {
            XrmDatabase db = XrmGetStringDatabase(resources);
            if (db != nullptr) {
                XrmValue value{};
                char* type = nullptr;
                if (XrmGetResource(db, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr != nullptr) {
                    dpi = std::strtod(value.addr, nullptr);
                }
                XrmDestroyDatabase(db);
            }
        }
        if (dpi <= 0.0) {
            const int widthMm = DisplayWidthMM(_display, _screen);
            if (widthMm > 0) {
                dpi = static_cast<double>(DisplayWidth(_display, _screen)) * 25.4 / static_cast<double>(widthMm);
            }
        }
        if (dpi < 48.0 || dpi > 480.0) dpi = 96.0;
        return static_cast<float>(dpi / 96.0);
    }

    void ApplyTitle(std::string_view title) {
        XStoreName(_display, _window, std::string(title).c_str());
        XChangeProperty(_display, _window, _netWmName, _utf8String, 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
    }

    void SendWmState(Atom stateAtom, bool add) {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.window = _window;
        event.xclient.message_type = _netWmState;
        event.xclient.format = 32;
        event.xclient.data.l[0] = add ? 1 : 0; // _NET_WM_STATE_ADD / _REMOVE
        event.xclient.data.l[1] = static_cast<long>(stateAtom);
        event.xclient.data.l[2] = 0;
        event.xclient.data.l[3] = 1; // source: normal application
        XSendEvent(_display, _root, False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
    }

    void SetFullscreenImpl(bool enable) {
        if (_window == 0 || _state._fullscreen == enable) return;
        _state._fullscreen = enable;
        SendWmState(_netWmStateFullscreen, enable);
        XFlush(_display);
    }

    bool ReadAtomState(Atom property, Atom atom) const {
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long count = 0;
        unsigned long remaining = 0;
        unsigned char* data = nullptr;
        bool found = false;
        if (XGetWindowProperty(_display, _window, property, 0, 1024, False, XA_ATOM, &actualType, &actualFormat,
                               &count, &remaining, &data) == Success &&
            data != nullptr) {
            const auto* atoms = reinterpret_cast<Atom*>(data);
            for (unsigned long i = 0; i < count; ++i) {
                if (atoms[i] == atom) {
                    found = true;
                    break;
                }
            }
            XFree(data);
        }
        return found;
    }

    bool IsIconicState() const {
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long count = 0;
        unsigned long remaining = 0;
        unsigned char* data = nullptr;
        bool iconic = false;
        if (XGetWindowProperty(_display, _window, _wmState, 0, 2, False, AnyPropertyType, &actualType,
                               &actualFormat, &count, &remaining, &data) == Success &&
            data != nullptr && count > 0 && actualFormat == 32) {
            iconic = reinterpret_cast<long*>(data)[0] == IconicState;
            XFree(data);
        }
        return iconic;
    }

    void UpdateWmState(bool silent) {
        if (_window == 0) return;
        const bool minimized = IsIconicState();
        const bool maximized = ReadAtomState(_netWmState, _netWmStateMaxVert) ||
                               ReadAtomState(_netWmState, _netWmStateMaxHorz);
        const bool fullscreen = ReadAtomState(_netWmState, _netWmStateFullscreen);

        if (minimized != _state._minimized) {
            _state._minimized = minimized;
            if (!silent) {
                if (minimized) {
                    _state.PushSimpleEvent(EventType::Minimized);
                } else {
                    _state.PushSimpleEvent(EventType::Restored);
                }
            }
        }
        if (maximized != _state._maximized) {
            _state._maximized = maximized;
            if (!silent) {
                if (maximized) {
                    _state.PushSimpleEvent(EventType::Maximized);
                } else if (!_state._minimized) {
                    _state.PushSimpleEvent(EventType::Restored);
                }
            }
        }
        if (fullscreen != _state._fullscreen) {
            _state._fullscreen = fullscreen;
        }
    }

    void UpdateWindowPosition(bool silent) {
        if (_window == 0) return;
        ::Window child = 0;
        int x = 0;
        int y = 0;
        if (XTranslateCoordinates(_display, _window, _root, 0, 0, &x, &y, &child) == 0) return;
        const float logicalX = static_cast<float>(x) / _scale;
        const float logicalY = static_cast<float>(y) / _scale;
        if (_haveWindowPos && logicalX == _lastX && logicalY == _lastY) return;
        _haveWindowPos = true;
        _lastX = logicalX;
        _lastY = logicalY;
        if (!silent) {
            Event e;
            e.type = EventType::Moved;
            e.x = logicalX;
            e.y = logicalY;
            _state.PushEvent(std::move(e));
        }
    }

    void UpdateSizeFromConfigure(const XConfigureEvent& event, bool silent) {
        const int pixelW = std::max(1, event.width);
        const int pixelH = std::max(1, event.height);
        if (pixelW == _state._pixelWidth && pixelH == _state._pixelHeight) {
            UpdateWindowPosition(silent);
            return;
        }
        _state._pixelWidth = pixelW;
        _state._pixelHeight = pixelH;
        _state.UpdateLogicalSizeFromPixels();
        if (!silent) _state.PushResizedEvent();
        UpdateWindowPosition(silent);
    }

    void HandleKey(XKeyEvent& keyEvent, bool press) {
        const std::uint32_t evdev = keyEvent.keycode >= 8 ? static_cast<std::uint32_t>(keyEvent.keycode - 8) : 0;
        const Key key = Detail::KeyFromEvdev(evdev);
        if (key == Key::Unknown) return;

        if (!press) {
            // 检测自动重复: 可检测自动重复模式下, 重复前的 KeyRelease 与紧随的 KeyPress 同 time/keycode
            if (XEventsQueued(_display, QueuedAfterReading) > 0) {
                XEvent next{};
                XPeekEvent(_display, &next);
                if (next.type == KeyPress && next.xkey.keycode == keyEvent.keycode &&
                    next.xkey.time == keyEvent.time) {
                    return;
                }
            }
            _keysDown.erase(keyEvent.keycode);
            Event e;
            e.type = EventType::KeyUp;
            e.key = key;
            e.modifiers = ModifiersFromState(keyEvent.state);
            _state.PushEvent(std::move(e));
            return;
        }

        const bool isRepeat = _keysDown.contains(keyEvent.keycode);
        _keysDown.insert(keyEvent.keycode);
        Event e;
        e.type = EventType::KeyDown;
        e.key = key;
        e.modifiers = ModifiersFromState(keyEvent.state);
        e.repeat = isRepeat;
        _state.PushEvent(std::move(e));

        // 文本 (不经 IME 组合; 普通键由 XIC 按当前键盘布局翻译成 UTF-8)
        char buffer[64]{};
        KeySym keysym = NoSymbol;
        if (_xic != nullptr) {
            Status status = 0;
            const int length = Xutf8LookupString(_xic, &keyEvent, buffer, static_cast<int>(sizeof(buffer)), &keysym,
                                                 &status);
            if (length > 0) {
                PushUtf8Text(_state, std::string_view(buffer, static_cast<std::size_t>(length)));
            }
        } else {
            const int length = XLookupString(&keyEvent, buffer, static_cast<int>(sizeof(buffer)), &keysym, nullptr);
            if (length > 0) {
                std::string utf8;
                for (int i = 0; i < length; ++i) {
                    Detail::AppendUtf8CodePoint(utf8, static_cast<unsigned char>(buffer[i]));
                }
                PushUtf8Text(_state, utf8);
            }
        }
    }

    void HandleButtonPress(const XButtonEvent& event) {
        const float x = static_cast<float>(event.x) / _scale;
        const float y = static_cast<float>(event.y) / _scale;
        _mouseX = x;
        _mouseY = y;
        _hasMousePos = true;

        if (event.button >= 4 && event.button <= 7) {
            Event e;
            e.type = EventType::MouseWheel;
            e.x = x;
            e.y = y;
            e.modifiers = ModifiersFromState(event.state);
            if (event.button == 4) e.deltaY = 1.0f;
            else if (event.button == 5) e.deltaY = -1.0f;
            else if (event.button == 6) e.deltaX = -1.0f;
            else e.deltaX = 1.0f;
            _state.PushEvent(std::move(e));
            return;
        }

        MouseButton button = MouseButton::Unknown;
        switch (event.button) {
        case Button1: button = MouseButton::Left; break;
        case Button2: button = MouseButton::Middle; break;
        case Button3: button = MouseButton::Right; break;
        case 8: button = MouseButton::Back; break;
        case 9: button = MouseButton::Forward; break;
        default: return;
        }
        Event e;
        e.type = EventType::MouseButtonDown;
        e.button = button;
        e.x = x;
        e.y = y;
        e.modifiers = ModifiersFromState(event.state);
        _state.PushEvent(std::move(e));
    }

    void HandleButtonRelease(const XButtonEvent& event) {
        if (event.button >= 4 && event.button <= 7) return;
        MouseButton button = MouseButton::Unknown;
        switch (event.button) {
        case Button1: button = MouseButton::Left; break;
        case Button2: button = MouseButton::Middle; break;
        case Button3: button = MouseButton::Right; break;
        case 8: button = MouseButton::Back; break;
        case 9: button = MouseButton::Forward; break;
        default: return;
        }
        const float x = static_cast<float>(event.x) / _scale;
        const float y = static_cast<float>(event.y) / _scale;
        _mouseX = x;
        _mouseY = y;
        _hasMousePos = true;
        Event e;
        e.type = EventType::MouseButtonUp;
        e.button = button;
        e.x = x;
        e.y = y;
        e.modifiers = ModifiersFromState(event.state);
        _state.PushEvent(std::move(e));
    }

    void HandleMotion(const XMotionEvent& event) {
        const float x = static_cast<float>(event.x) / _scale;
        const float y = static_cast<float>(event.y) / _scale;
        Event e;
        e.type = EventType::MouseMoved;
        e.x = x;
        e.y = y;
        e.modifiers = ModifiersFromState(event.state);
        if (_hasMousePos) {
            e.deltaX = x - _mouseX;
            e.deltaY = y - _mouseY;
        }
        _mouseX = x;
        _mouseY = y;
        _hasMousePos = true;
        _state.PushEvent(std::move(e));
    }

    void HandleEvent(XEvent& event, bool silent) {
        switch (event.type) {
        case ClientMessage:
            if (static_cast<Atom>(event.xclient.data.l[0]) == _wmDeleteWindow) {
                _state._shouldClose = true;
                if (!silent) _state.PushSimpleEvent(EventType::CloseRequested);
            }
            break;
        case ConfigureNotify:
            UpdateSizeFromConfigure(event.xconfigure, silent);
            break;
        case MapNotify:
            if (!_state._visible) {
                _state._visible = true;
                if (!silent) _state.PushSimpleEvent(EventType::Shown);
            }
            break;
        case UnmapNotify:
            UpdateWmState(silent);
            if (!_state._minimized && _state._visible) {
                _state._visible = false;
                if (!silent) _state.PushSimpleEvent(EventType::Hidden);
            }
            break;
        case PropertyNotify:
            if (event.xproperty.atom == _netWmState || event.xproperty.atom == _wmState) {
                UpdateWmState(silent);
            }
            break;
        case FocusIn:
            if (!_state._focused) {
                _state._focused = true;
                if (_xic != nullptr) XSetICFocus(_xic);
                if (!silent) _state.PushSimpleEvent(EventType::FocusGained);
            }
            break;
        case FocusOut:
            if (_state._focused) {
                _state._focused = false;
                if (_xic != nullptr) XUnsetICFocus(_xic);
                _keysDown.clear();
                if (!silent) _state.PushSimpleEvent(EventType::FocusLost);
            }
            break;
        case KeyPress:
            HandleKey(event.xkey, true);
            break;
        case KeyRelease:
            HandleKey(event.xkey, false);
            break;
        case ButtonPress:
            HandleButtonPress(event.xbutton);
            break;
        case ButtonRelease:
            HandleButtonRelease(event.xbutton);
            break;
        case MotionNotify:
            HandleMotion(event.xmotion);
            break;
        case EnterNotify:
            _mouseX = static_cast<float>(event.xcrossing.x) / _scale;
            _mouseY = static_cast<float>(event.xcrossing.y) / _scale;
            _hasMousePos = false;
            _state.PushSimpleEvent(EventType::MouseEntered);
            break;
        case LeaveNotify:
            _hasMousePos = false;
            _state.PushSimpleEvent(EventType::MouseExited);
            break;
        case DestroyNotify:
            _window = 0;
            _state._open = false;
            _state._focused = false;
            break;
        default:
            break;
        }
    }

    void Cleanup() {
        if (_xic != nullptr) {
            XDestroyIC(_xic);
            _xic = nullptr;
        }
        if (_xim != nullptr) {
            XCloseIM(_xim);
            _xim = nullptr;
        }
        if (_display != nullptr) {
            if (_window != 0) {
                XDestroyWindow(_display, _window);
                _window = 0;
            }
            XCloseDisplay(_display);
            _display = nullptr;
        }
    }

    WindowState& _state;
    Display* _display = nullptr;
    int _screen = 0;
    ::Window _window = 0;
    ::Window _root = 0;
    std::thread::id _threadId;

    Atom _wmDeleteWindow = 0;
    Atom _netWmName = 0;
    Atom _utf8String = 0;
    Atom _netWmState = 0;
    Atom _netWmStateFullscreen = 0;
    Atom _netWmStateMaxVert = 0;
    Atom _netWmStateMaxHorz = 0;
    Atom _netWmStateHidden = 0;
    Atom _motifWmHints = 0;
    Atom _wmState = 0;

    XIM _xim = nullptr;
    XIC _xic = nullptr;

    std::set<int> _keysDown;
    float _mouseX = 0.0f;
    float _mouseY = 0.0f;
    bool _hasMousePos = false;
    bool _haveWindowPos = false;
    float _lastX = 0.0f;
    float _lastY = 0.0f;
    float _scale = 1.0f;
};

} // namespace

Result<std::unique_ptr<PlatformBackend>> CreateX11Backend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<X11Backend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
