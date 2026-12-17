// macOS Cocoa 后端 (Objective-C++)。
// 使用 NSWindow / NSView 自行管理窗口; 非阻塞事件泵使用 nextEventMatchingMask:untilDate:distantPast。
// 覆盖: 创建/显示/隐藏/关闭请求/尺寸/缩放/最小化/最大化/全屏/焦点/DPI(backing scale)/
// 键盘(硬件 keyCode -> 物理 Key, 文本取 characters)/鼠标(含滚轮)/触控板触摸(NSTouch)。
// 暂不实现 IME 组合 (不走 interpretKeyEvents, 直接取 characters)。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#import <Cocoa/Cocoa.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace Caeliverse::Base {

namespace {

Key KeyFromMacKeyCode(unsigned short code) noexcept {
    switch (code) {
    case 0: return Key::A;
    case 1: return Key::S;
    case 2: return Key::D;
    case 3: return Key::F;
    case 4: return Key::H;
    case 5: return Key::G;
    case 6: return Key::Z;
    case 7: return Key::X;
    case 8: return Key::C;
    case 9: return Key::V;
    case 11: return Key::B;
    case 12: return Key::Q;
    case 13: return Key::W;
    case 14: return Key::E;
    case 15: return Key::R;
    case 16: return Key::Y;
    case 17: return Key::T;
    case 18: return Key::Digit1;
    case 19: return Key::Digit2;
    case 20: return Key::Digit3;
    case 21: return Key::Digit4;
    case 22: return Key::Digit6;
    case 23: return Key::Digit5;
    case 24: return Key::Equal;
    case 25: return Key::Digit9;
    case 26: return Key::Digit7;
    case 27: return Key::Minus;
    case 28: return Key::Digit8;
    case 29: return Key::Digit0;
    case 30: return Key::RightBracket;
    case 31: return Key::O;
    case 32: return Key::U;
    case 33: return Key::LeftBracket;
    case 34: return Key::I;
    case 35: return Key::P;
    case 36: return Key::Enter;
    case 37: return Key::L;
    case 38: return Key::J;
    case 39: return Key::Apostrophe;
    case 40: return Key::K;
    case 41: return Key::Semicolon;
    case 42: return Key::Backslash;
    case 43: return Key::Comma;
    case 44: return Key::Slash;
    case 45: return Key::N;
    case 46: return Key::M;
    case 47: return Key::Period;
    case 48: return Key::Tab;
    case 49: return Key::Space;
    case 50: return Key::Grave;
    case 51: return Key::Backspace;
    case 52: return Key::NumpadEnter;
    case 53: return Key::Escape;
    case 54: return Key::RightSuper;
    case 55: return Key::LeftSuper;
    case 56: return Key::LeftShift;
    case 57: return Key::CapsLock;
    case 58: return Key::LeftAlt;
    case 59: return Key::LeftControl;
    case 60: return Key::RightShift;
    case 61: return Key::RightAlt;
    case 62: return Key::RightControl;
    case 64: return Key::F17;
    case 65: return Key::NumpadDecimal;
    case 67: return Key::NumpadMultiply;
    case 69: return Key::NumpadAdd;
    case 71: return Key::NumLock;
    case 75: return Key::NumpadDivide;
    case 76: return Key::NumpadEnter;
    case 78: return Key::NumpadSubtract;
    case 79: return Key::F18;
    case 80: return Key::F19;
    case 82: return Key::Numpad0;
    case 83: return Key::Numpad1;
    case 84: return Key::Numpad2;
    case 85: return Key::Numpad3;
    case 86: return Key::Numpad4;
    case 87: return Key::Numpad5;
    case 88: return Key::Numpad6;
    case 89: return Key::Numpad7;
    case 91: return Key::Numpad8;
    case 92: return Key::Numpad9;
    case 96: return Key::F5;
    case 97: return Key::F6;
    case 98: return Key::F7;
    case 99: return Key::F3;
    case 100: return Key::F8;
    case 101: return Key::F9;
    case 103: return Key::F11;
    case 109: return Key::F10;
    case 111: return Key::F12;
    case 105: return Key::F13;
    case 107: return Key::F14;
    case 113: return Key::F15;
    case 106: return Key::F16;
    case 90: return Key::F20;
    case 115: return Key::Home;
    case 116: return Key::PageUp;
    case 117: return Key::Delete;
    case 119: return Key::End;
    case 121: return Key::PageDown;
    case 122: return Key::F1;
    case 120: return Key::F2;
    case 118: return Key::F4;
    case 114: return Key::Insert;
    case 123: return Key::Left;
    case 124: return Key::Right;
    case 125: return Key::Down;
    case 126: return Key::Up;
    default: return Key::Unknown;
    }
}

Modifiers ModifiersFromEvent(NSEvent* event) noexcept {
    const NSEventModifierFlags flags = event.modifierFlags;
    Modifiers mods = static_cast<Modifiers>(0);
    if ((flags & NSEventModifierFlagShift) != 0) mods |= Modifiers::Shift;
    if ((flags & NSEventModifierFlagControl) != 0) mods |= Modifiers::Control;
    if ((flags & NSEventModifierFlagOption) != 0) mods |= Modifiers::Alt;
    if ((flags & NSEventModifierFlagCommand) != 0) mods |= Modifiers::Super;
    if ((flags & NSEventModifierFlagCapsLock) != 0) mods |= Modifiers::CapsLock;
    if ((flags & NSEventModifierFlagNumericPad) != 0) mods |= Modifiers::NumLock;
    return mods;
}

} // namespace

class MacBackend;

} // namespace Caeliverse::Base

// ---- Objective-C 类声明 ----

@interface CaeliverseMacWindowDelegate : NSObject <NSWindowDelegate> {
@public
    void* _backend;
}
- (instancetype)initWithBackend:(void*)backend;
@end

@interface CaeliverseMacView : NSView {
@public
    void* _backend;
    NSTrackingArea* _trackingArea;
}
- (instancetype)initWithFrame:(NSRect)frame backend:(void*)backend;
@end

namespace Caeliverse::Base {

class MacBackend final : public PlatformBackend {
public:
    explicit MacBackend(WindowState& state) : _state(state) {}
    ~MacBackend() override { ReleaseNative(); }

    Result<bool> Initialize(const WindowDesc& desc);
    bool CloseNative() override;
    void Pump() override;
    void SetTitle(std::string_view title) override;
    void SetSize(int width, int height) override;
    void Show() override;
    void Hide() override;
    void Focus() override;
    void Minimize() override;
    void Maximize() override;
    void Restore() override;
    void SetFullscreen(bool fullscreen) override;
    void SetTextInputEnabled(bool enabled) override;
    NativeWindowHandle NativeHandle() const override;

    // ---- 由 Objective-C 委托 / 视图回调 ----
    void OnWindowShouldClose();
    void OnWindowDidResize();
    void OnWindowDidMove();
    void OnWindowDidBecomeKey();
    void OnWindowDidResignKey();
    void OnWindowDidMiniaturize();
    void OnWindowDidDeminiaturize();
    void OnWindowDidEnterFullScreen();
    void OnWindowDidExitFullScreen();
    void OnWindowDidChangeBacking();
    void OnWindowDidChangeScreen();

    void HandleKeyDown(NSEvent* event);
    void HandleKeyUp(NSEvent* event);
    void HandleFlagsChanged(NSEvent* event);
    void HandleMouseButton(int buttonNumber, bool down, NSEvent* event);
    void HandleMouseMoved(NSEvent* event);
    void HandleMouseEntered();
    void HandleMouseExited();
    void HandleWheel(NSEvent* event);
    void HandleTouches(int phase, NSSet<NSTouch*>* touches);

private:
    void RefreshMetrics(bool emitEvents);
    void RefreshZoomState();
    std::pair<float, float> LogicalMousePosition(NSEvent* event) const;
    void ReleaseNative();

    WindowState& _state;
    std::thread::id _threadId;

    NSWindow* _window = nil;
    CaeliverseMacView* _view = nil;
    CaeliverseMacWindowDelegate* _delegate = nil;

    bool _hasMousePos = false;
    float _mouseX = 0.0f;
    float _mouseY = 0.0f;

    bool _capsLockOn = false;
    std::unordered_map<const void*, std::int32_t> _touchIds;
    std::unordered_map<const void*, std::pair<float, float>> _touchPositions;
    std::int32_t _nextTouchId = 1;
};

} // namespace Caeliverse::Base

// ---- Objective-C 实现 ----

@implementation CaeliverseMacWindowDelegate

- (instancetype)initWithBackend:(void*)backend {
    self = [super init];
    if (self != nil) _backend = backend;
    return self;
}

- (BOOL)windowShouldClose:(NSWindow*)sender {
    (void)sender;
    auto* self_ = static_cast<Caeliverse::Base::MacBackend*>(_backend);
    if (self_ != nullptr) self_->OnWindowShouldClose();
    return NO; // 与 Win32 一致: 只发 CloseRequested, 不自动销毁
}

- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidResize();
}

- (void)windowDidMove:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidMove();
}

- (void)windowDidBecomeKey:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidBecomeKey();
}

- (void)windowDidResignKey:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidResignKey();
}

- (void)windowDidMiniaturize:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidMiniaturize();
}

- (void)windowDidDeminiaturize:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidDeminiaturize();
}

- (void)windowDidEnterFullScreen:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidEnterFullScreen();
}

- (void)windowDidExitFullScreen:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidExitFullScreen();
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidChangeBacking();
}

- (void)windowDidChangeScreen:(NSNotification*)notification {
    (void)notification;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->OnWindowDidChangeScreen();
}

@end

@implementation CaeliverseMacView

- (instancetype)initWithFrame:(NSRect)frame backend:(void*)backend {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _backend = backend;
        _trackingArea = nil;
        self.wantsLayer = YES;
        self.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES; // 左上角原点, 与公共 API 坐标一致
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    (void)event;
    return YES;
}

- (BOOL)isOpaque {
    return YES;
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (self.window != nil) {
        self.window.acceptsMouseMovedEvents = YES;
        [self becomeFirstResponder];
#if MAC_OS_X_VERSION_MAX_ALLOWED >= 101200
        self.allowedTouchTypes = NSTouchTypeMaskIndirect | NSTouchTypeMaskDirect;
#endif
    }
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_trackingArea != nil) {
        [self removeTrackingArea:_trackingArea];
        _trackingArea = nil;
    }
    const NSTrackingAreaOptions options = NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                                         NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect;
    _trackingArea = [[NSTrackingArea alloc] initWithRect:self.bounds options:options owner:self userInfo:nil];
    [self addTrackingArea:_trackingArea];
}

// ---- 键盘 ----

- (void)keyDown:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleKeyDown(event);
}

- (void)keyUp:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleKeyUp(event);
}

- (void)flagsChanged:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleFlagsChanged(event);
}

// ---- 鼠标 ----

- (void)mouseDown:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(0, true, event);
}

- (void)mouseUp:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(0, false, event);
}

- (void)rightMouseDown:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(1, true, event);
}

- (void)rightMouseUp:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(1, false, event);
}

- (void)otherMouseDown:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(static_cast<int>(event.buttonNumber), true, event);
}

- (void)otherMouseUp:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseButton(static_cast<int>(event.buttonNumber), false, event);
}

- (void)mouseMoved:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseMoved(event);
}

- (void)mouseDragged:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseMoved(event);
}

- (void)rightMouseDragged:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseMoved(event);
}

- (void)otherMouseDragged:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseMoved(event);
}

- (void)mouseEntered:(NSEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseEntered();
}

- (void)mouseExited:(NSEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleMouseExited();
}

- (void)scrollWheel:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleWheel(event);
}

// ---- 触控板触摸 (间接) ----

- (void)touchesBeganWithEvent:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleTouches(0, [event touchesForView:self]);
}

- (void)touchesMovedWithEvent:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleTouches(1, [event touchesForView:self]);
}

- (void)touchesEndedWithEvent:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleTouches(2, [event touchesForView:self]);
}

- (void)touchesCancelledWithEvent:(NSEvent*)event {
    static_cast<Caeliverse::Base::MacBackend*>(_backend)->HandleTouches(3, [event touchesForView:self]);
}

@end

namespace Caeliverse::Base {

Result<bool> MacBackend::Initialize(const WindowDesc& desc) {
    _threadId = std::this_thread::get_id();

    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        if (app == nil) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "NSApplication is unavailable"});
        }
        if (![app isRunning]) {
            [app setActivationPolicy:NSApplicationActivationPolicyRegular];
            [app finishLaunching];
        }

        NSWindowStyleMask styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        if (desc.resizable) styleMask |= NSWindowStyleMaskResizable;
        if (!desc.decorated) styleMask = NSWindowStyleMaskBorderless;

        const NSRect contentRect = NSMakeRect(0, 0, static_cast<CGFloat>(desc.width), static_cast<CGFloat>(desc.height));
        _window = [[NSWindow alloc] initWithContentRect:contentRect
                                              styleMask:styleMask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
        if (_window == nil) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "NSWindow allocation failed"});
        }
        _window.releasedWhenClosed = NO;
        _window.opaque = YES;
        _window.backgroundColor = [NSColor blackColor];
        _window.acceptsMouseMovedEvents = YES;

        const std::string titleUtf8(desc.title);
        NSString* title = [[NSString alloc] initWithBytes:titleUtf8.data()
                                                  length:titleUtf8.size()
                                                encoding:NSUTF8StringEncoding];
        if (title != nil) _window.title = title;

        _view = [[CaeliverseMacView alloc] initWithFrame:contentRect backend:this];
        _window.contentView = _view;
        _delegate = [[CaeliverseMacWindowDelegate alloc] initWithBackend:this];
        _window.delegate = _delegate;
        [_window center];

        _threadId = std::this_thread::get_id();
        _state._open = true;
        _state._visible = desc.visible;
        _state._fullscreen = desc.fullscreen;
        _state._focused = false;
        RefreshMetrics(false);

        if (desc.fullscreen) {
            [_window toggleFullScreen:nil];
            _state._fullscreen = true;
        }
        if (desc.visible) {
            [NSApp activateIgnoringOtherApps:YES];
            [_window makeKeyAndOrderFront:nil];
            _state._focused = [_window isKeyWindow];
        }
        // 创建阶段产生的通知已更新状态; 丢弃事件由公共层清空队列完成
    }
    return true;
}

void MacBackend::ReleaseNative() {
    if (_window != nil) {
        _window.delegate = nil;
        [_window orderOut:nil];
        [_window close];
        _window = nil;
    }
    _view = nil;
    _delegate = nil;
}

bool MacBackend::CloseNative() {
    if (![NSThread isMainThread]) return false;
    if (_window == nil) return false;
    @autoreleasepool {
        ReleaseNative();
    }
    return true;
}

void MacBackend::Pump() {
    @autoreleasepool {
        for (;;) {
            NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                untilDate:[NSDate distantPast]
                                                   inMode:NSDefaultRunLoopMode
                                                  dequeue:YES];
            if (event == nil) break;
            [NSApp sendEvent:event];
        }
        [NSApp updateWindows];
    }
}

void MacBackend::SetTitle(std::string_view title) {
    if (_window == nil) return;
    const std::string text(title);
    NSString* nsTitle = [[NSString alloc] initWithBytes:text.data()
                                                 length:text.size()
                                               encoding:NSUTF8StringEncoding];
    if (nsTitle != nil) _window.title = nsTitle;
}

void MacBackend::SetSize(int width, int height) {
    if (_window == nil) return;
    if (_state._maximized || _window.isZoomed) {
        [_window zoom:nil];
    }
    [_window setContentSize:NSMakeSize(static_cast<CGFloat>(width), static_cast<CGFloat>(height))];
}

void MacBackend::Show() {
    if (_window == nil) return;
    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
    if (!_state._visible) {
        _state._visible = true;
        _state.PushSimpleEvent(EventType::Shown);
    }
}

void MacBackend::Hide() {
    if (_window == nil) return;
    [_window orderOut:nil];
    if (_state._visible) {
        _state._visible = false;
        _state.PushSimpleEvent(EventType::Hidden);
    }
}

void MacBackend::Focus() {
    if (_window == nil) return;
    if (_state._minimized || _window.isMiniaturized) {
        [_window deminiaturize:nil];
    }
    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
}

void MacBackend::Minimize() {
    if (_window == nil) return;
    [_window miniaturize:nil];
}

void MacBackend::Maximize() {
    if (_window == nil || _state._fullscreen) return;
    if (![_window isZoomed]) [_window zoom:nil];
}

void MacBackend::Restore() {
    if (_window == nil) return;
    if (_state._fullscreen || (_window.styleMask & NSWindowStyleMaskFullScreen) != 0) {
        [_window toggleFullScreen:nil];
        return;
    }
    if ([_window isMiniaturized]) {
        [_window deminiaturize:nil];
        return;
    }
    if ([_window isZoomed]) {
        [_window zoom:nil];
    }
}

void MacBackend::SetFullscreen(bool fullscreen) {
    if (_window == nil) return;
    const bool isFull = (_window.styleMask & NSWindowStyleMaskFullScreen) != 0;
    if (_state._fullscreen == fullscreen && isFull == fullscreen) return;
    _state._fullscreen = fullscreen;
    [_window toggleFullScreen:nil];
}

void MacBackend::SetTextInputEnabled(bool /*enabled*/) {
    // 未接入 IME 输入上下文; 键字符直接由 NSEvent.characters 提供。
}

NativeWindowHandle MacBackend::NativeHandle() const {
    NativeWindowHandle handle{};
    if (_window != nil && _view != nil) {
        handle.platform = NativePlatform::macOS;
        handle.window = (__bridge void*)_view;
        handle.display = (__bridge void*)_window;
        handle.windowId = 0;
    }
    return handle;
}

void MacBackend::RefreshMetrics(bool emitEvents) {
    if (_window == nil || _view == nil) return;
    const NSSize size = _view.bounds.size;
    float scale = static_cast<float>(_window.backingScaleFactor);
    if (!(scale > 0.0f)) scale = 1.0f;

    const int newLogicalW = static_cast<int>(std::lround(static_cast<double>(size.width)));
    const int newLogicalH = static_cast<int>(std::lround(static_cast<double>(size.height)));
    const int newPixelW = static_cast<int>(std::lround(static_cast<double>(size.width) * scale));
    const int newPixelH = static_cast<int>(std::lround(static_cast<double>(size.height) * scale));

    const bool scaleChanged = scale != _state._scale;
    const bool sizeChanged = newLogicalW != _state._logicalWidth || newLogicalH != _state._logicalHeight ||
                             newPixelW != _state._pixelWidth || newPixelH != _state._pixelHeight;

    _state._scale = scale;
    _state._logicalWidth = newLogicalW;
    _state._logicalHeight = newLogicalH;
    _state._pixelWidth = newPixelW;
    _state._pixelHeight = newPixelH;

    if (!emitEvents) return;
    if (scaleChanged) {
        _state.PushScaleChangedEvent();
    } else if (sizeChanged) {
        _state.PushResizedEvent();
    }
}

void MacBackend::RefreshZoomState() {
    if (_window == nil) return;
    const bool zoomed = _window.isZoomed;
    if (zoomed == _state._maximized) return;
    _state._maximized = zoomed;
    if (zoomed) {
        _state.PushSimpleEvent(EventType::Maximized);
    } else if (!_state._minimized) {
        _state.PushSimpleEvent(EventType::Restored);
    }
}

std::pair<float, float> MacBackend::LogicalMousePosition(NSEvent* event) const {
    if (_view == nil) return {0.0f, 0.0f};
    const NSPoint point = [_view convertPoint:event.locationInWindow fromView:nil];
    return {static_cast<float>(point.x), static_cast<float>(point.y)};
}

void MacBackend::OnWindowShouldClose() {
    _state._shouldClose = true;
    _state.PushSimpleEvent(EventType::CloseRequested);
}

void MacBackend::OnWindowDidResize() {
    RefreshMetrics(true);
    RefreshZoomState();
    if (_window != nil) {
        const bool fullscreen = (_window.styleMask & NSWindowStyleMaskFullScreen) != 0;
        _state._fullscreen = fullscreen;
    }
}

void MacBackend::OnWindowDidMove() {
    if (_window == nil) return;
    const NSRect frame = _window.frame;
    NSScreen* mainScreen = [NSScreen screens].firstObject;
    const CGFloat mainHeight = mainScreen != nil ? mainScreen.frame.size.height : 0.0;
    Event e;
    e.type = EventType::Moved;
    e.x = static_cast<float>(frame.origin.x);
    e.y = static_cast<float>(mainHeight - frame.origin.y - frame.size.height);
    _state.PushEvent(std::move(e));
}

void MacBackend::OnWindowDidBecomeKey() {
    if (!_state._focused) {
        _state._focused = true;
        _state.PushSimpleEvent(EventType::FocusGained);
    }
}

void MacBackend::OnWindowDidResignKey() {
    if (_state._focused) {
        _state._focused = false;
        _hasMousePos = false;
        _state.PushSimpleEvent(EventType::FocusLost);
    }
}

void MacBackend::OnWindowDidMiniaturize() {
    if (!_state._minimized) {
        _state._minimized = true;
        _state.PushSimpleEvent(EventType::Minimized);
    }
}

void MacBackend::OnWindowDidDeminiaturize() {
    if (_state._minimized) {
        _state._minimized = false;
        _state.PushSimpleEvent(EventType::Restored);
    }
    RefreshMetrics(true);
}

void MacBackend::OnWindowDidEnterFullScreen() {
    _state._fullscreen = true;
    RefreshMetrics(true);
}

void MacBackend::OnWindowDidExitFullScreen() {
    _state._fullscreen = false;
    RefreshMetrics(true);
}

void MacBackend::OnWindowDidChangeBacking() {
    RefreshMetrics(true);
}

void MacBackend::OnWindowDidChangeScreen() {
    RefreshMetrics(true);
}

void MacBackend::HandleKeyDown(NSEvent* event) {
    const unsigned short keyCode = event.keyCode;
    const Key key = KeyFromMacKeyCode(keyCode);
    if (key == Key::Unknown) return;

    Event e;
    e.type = EventType::KeyDown;
    e.key = key;
    e.modifiers = ModifiersFromEvent(event);
    e.repeat = [event isARepeat];
    _state.PushEvent(std::move(e));

    // Command/Control 组合通常是快捷键, 不产生文本 (与 Win32 行为接近)
    const NSEventModifierFlags flags = event.modifierFlags;
    if ((flags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0) return;
    NSString* chars = event.characters;
    if (chars == nil) return;
    const char* utf8 = [chars UTF8String];
    if (utf8 == nullptr) return;
    PushUtf8Text(_state, std::string_view(utf8, std::strlen(utf8)));
}

void MacBackend::HandleKeyUp(NSEvent* event) {
    const Key key = KeyFromMacKeyCode(event.keyCode);
    if (key == Key::Unknown) return;
    Event e;
    e.type = EventType::KeyUp;
    e.key = key;
    e.modifiers = ModifiersFromEvent(event);
    _state.PushEvent(std::move(e));
}

void MacBackend::HandleFlagsChanged(NSEvent* event) {
    const unsigned short keyCode = event.keyCode;
    const NSEventModifierFlags flags = event.modifierFlags;
    Key key = Key::Unknown;
    bool down = false;

    switch (keyCode) {
    case 54: // Right Command
        key = Key::RightSuper;
        down = (flags & 0x00000010u) != 0; // NX_DEVICERCMDKEYMASK
        break;
    case 55: // Left Command
        key = Key::LeftSuper;
        down = (flags & 0x00000008u) != 0; // NX_DEVICELCMDKEYMASK
        break;
    case 56: // Left Shift
        key = Key::LeftShift;
        down = (flags & 0x00000002u) != 0; // NX_DEVICELSHIFTKEYMASK
        break;
    case 60: // Right Shift
        key = Key::RightShift;
        down = (flags & 0x00000004u) != 0; // NX_DEVICERSHIFTKEYMASK
        break;
    case 59: // Left Control
        key = Key::LeftControl;
        down = (flags & 0x00000001u) != 0; // NX_DEVICELCTLKEYMASK
        break;
    case 62: // Right Control
        key = Key::RightControl;
        down = (flags & 0x00002000u) != 0; // NX_DEVICERCTLKEYMASK
        break;
    case 58: // Left Option
        key = Key::LeftAlt;
        down = (flags & 0x00000020u) != 0; // NX_DEVICELALTKEYMASK
        break;
    case 61: // Right Option
        key = Key::RightAlt;
        down = (flags & 0x00000040u) != 0; // NX_DEVICERALTKEYMASK
        break;
    case 57: { // Caps Lock
        key = Key::CapsLock;
        const bool newState = (flags & NSEventModifierFlagCapsLock) != 0;
        if (newState == _capsLockOn) return;
        _capsLockOn = newState;
        Event e;
        e.type = newState ? EventType::KeyDown : EventType::KeyUp;
        e.key = key;
        e.modifiers = ModifiersFromEvent(event);
        _state.PushEvent(std::move(e));
        return;
    }
    default:
        return;
    }

    Event e;
    e.type = down ? EventType::KeyDown : EventType::KeyUp;
    e.key = key;
    e.modifiers = ModifiersFromEvent(event);
    _state.PushEvent(std::move(e));
}

void MacBackend::HandleMouseButton(int buttonNumber, bool down, NSEvent* event) {
    MouseButton button = MouseButton::Unknown;
    switch (buttonNumber) {
    case 0: button = MouseButton::Left; break;
    case 1: button = MouseButton::Right; break;
    case 2: button = MouseButton::Middle; break;
    case 3: button = MouseButton::Back; break;
    case 4: button = MouseButton::Forward; break;
    default: return;
    }
    const auto [x, y] = LogicalMousePosition(event);
    _mouseX = x;
    _mouseY = y;
    _hasMousePos = true;
    Event e;
    e.type = down ? EventType::MouseButtonDown : EventType::MouseButtonUp;
    e.button = button;
    e.x = x;
    e.y = y;
    e.modifiers = ModifiersFromEvent(event);
    _state.PushEvent(std::move(e));
}

void MacBackend::HandleMouseMoved(NSEvent* event) {
    const auto [x, y] = LogicalMousePosition(event);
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
    e.modifiers = ModifiersFromEvent(event);
    _state.PushEvent(std::move(e));
}

void MacBackend::HandleMouseEntered() {
    _hasMousePos = false;
    _state.PushSimpleEvent(EventType::MouseEntered);
}

void MacBackend::HandleMouseExited() {
    _hasMousePos = false;
    _state.PushSimpleEvent(EventType::MouseExited);
}

void MacBackend::HandleWheel(NSEvent* event) {
    float deltaX = static_cast<float>(event.scrollingDeltaX);
    float deltaY = static_cast<float>(event.scrollingDeltaY);
    if ([event hasPreciseScrollingDeltas]) {
        deltaX /= 10.0f;
        deltaY /= 10.0f;
    }
    Event e;
    e.type = EventType::MouseWheel;
    e.x = _mouseX;
    e.y = _mouseY;
    e.deltaX = deltaX;
    e.deltaY = deltaY;
    e.modifiers = ModifiersFromEvent(event);
    _state.PushEvent(std::move(e));
}

void MacBackend::HandleTouches(int phase, NSSet<NSTouch*>* touches) {
    if (touches == nil || _view == nil) return;
    const NSSize bounds = _view.bounds.size;
    for (NSTouch* touch in touches) {
        const void* identity = (__bridge const void*)touch.identity;
        auto idIt = _touchIds.find(identity);
        if (idIt == _touchIds.end()) {
            if (phase == 2 || phase == 3) continue;
            idIt = _touchIds.emplace(identity, _nextTouchId++).first;
        }
        const std::int32_t touchId = idIt->second;

        const NSPoint normalized = [touch locationInView:_view];
        // NSTouch.locationInView: 对间接触摸返回归一化 0..1 设备坐标 (原点左下)
        const float x = static_cast<float>(normalized.x) * static_cast<float>(bounds.width);
        const float y = (1.0f - static_cast<float>(normalized.y)) * static_cast<float>(bounds.height);

        Event e;
        e.touchId = touchId;
        e.x = x;
        e.y = y;
        e.pressure = 0.0f;

        if (phase == 0) {
            _touchPositions[identity] = {x, y};
            e.type = EventType::TouchBegan;
            _state.PushEvent(std::move(e));
        } else if (phase == 1) {
            e.type = EventType::TouchMoved;
            const auto posIt = _touchPositions.find(identity);
            if (posIt != _touchPositions.end()) {
                e.deltaX = x - posIt->second.first;
                e.deltaY = y - posIt->second.second;
                posIt->second = {x, y};
            }
            _state.PushEvent(std::move(e));
        } else {
            e.type = phase == 2 ? EventType::TouchEnded : EventType::TouchCancelled;
            _state.PushEvent(std::move(e));
            _touchIds.erase(identity);
            _touchPositions.erase(identity);
        }
    }
}

Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<MacBackend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
