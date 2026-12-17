// iOS 后端 (UIKit, Objective-C++)。
// Base 不运行 UIApplicationMain: 宿主需有自己的 UIApplicationDelegate / SceneDelegate, 在 UI 线程调用 Window::Create。
// 覆盖: 创建 UIWindow + 根 UIView、显示/隐藏/关闭请求、布局/缩放、焦点、触摸(多点)、
// 硬件键盘 (UIKey / USB HID usage)、原生句柄 UIView*/UIWindow*。移动端始终全屏。
// 暂不实现: 软键盘与 IME (UITextInput)、SurfaceLost/Restored (UIView 生命周期内持续有效)。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#import <UIKit/UIKit.h>

#include <algorithm>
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

Key KeyFromHidUsage(UIKeyboardHIDUsage usage) noexcept {
    switch (usage) {
    case UIKeyboardHIDUsageKeyboardA: return Key::A;
    case UIKeyboardHIDUsageKeyboardB: return Key::B;
    case UIKeyboardHIDUsageKeyboardC: return Key::C;
    case UIKeyboardHIDUsageKeyboardD: return Key::D;
    case UIKeyboardHIDUsageKeyboardE: return Key::E;
    case UIKeyboardHIDUsageKeyboardF: return Key::F;
    case UIKeyboardHIDUsageKeyboardG: return Key::G;
    case UIKeyboardHIDUsageKeyboardH: return Key::H;
    case UIKeyboardHIDUsageKeyboardI: return Key::I;
    case UIKeyboardHIDUsageKeyboardJ: return Key::J;
    case UIKeyboardHIDUsageKeyboardK: return Key::K;
    case UIKeyboardHIDUsageKeyboardL: return Key::L;
    case UIKeyboardHIDUsageKeyboardM: return Key::M;
    case UIKeyboardHIDUsageKeyboardN: return Key::N;
    case UIKeyboardHIDUsageKeyboardO: return Key::O;
    case UIKeyboardHIDUsageKeyboardP: return Key::P;
    case UIKeyboardHIDUsageKeyboardQ: return Key::Q;
    case UIKeyboardHIDUsageKeyboardR: return Key::R;
    case UIKeyboardHIDUsageKeyboardS: return Key::S;
    case UIKeyboardHIDUsageKeyboardT: return Key::T;
    case UIKeyboardHIDUsageKeyboardU: return Key::U;
    case UIKeyboardHIDUsageKeyboardV: return Key::V;
    case UIKeyboardHIDUsageKeyboardW: return Key::W;
    case UIKeyboardHIDUsageKeyboardX: return Key::X;
    case UIKeyboardHIDUsageKeyboardY: return Key::Y;
    case UIKeyboardHIDUsageKeyboardZ: return Key::Z;
    case UIKeyboardHIDUsageKeyboard1: return Key::Digit1;
    case UIKeyboardHIDUsageKeyboard2: return Key::Digit2;
    case UIKeyboardHIDUsageKeyboard3: return Key::Digit3;
    case UIKeyboardHIDUsageKeyboard4: return Key::Digit4;
    case UIKeyboardHIDUsageKeyboard5: return Key::Digit5;
    case UIKeyboardHIDUsageKeyboard6: return Key::Digit6;
    case UIKeyboardHIDUsageKeyboard7: return Key::Digit7;
    case UIKeyboardHIDUsageKeyboard8: return Key::Digit8;
    case UIKeyboardHIDUsageKeyboard9: return Key::Digit9;
    case UIKeyboardHIDUsageKeyboard0: return Key::Digit0;
    case UIKeyboardHIDUsageKeyboardReturnOrEnter: return Key::Enter;
    case UIKeyboardHIDUsageKeyboardEscape: return Key::Escape;
    case UIKeyboardHIDUsageKeyboardDeleteOrBackspace: return Key::Backspace;
    case UIKeyboardHIDUsageKeyboardTab: return Key::Tab;
    case UIKeyboardHIDUsageKeyboardSpacebar: return Key::Space;
    case UIKeyboardHIDUsageKeyboardHyphen: return Key::Minus;
    case UIKeyboardHIDUsageKeyboardEqualSign: return Key::Equal;
    case UIKeyboardHIDUsageKeyboardOpenBracket: return Key::LeftBracket;
    case UIKeyboardHIDUsageKeyboardCloseBracket: return Key::RightBracket;
    case UIKeyboardHIDUsageKeyboardBackslash: return Key::Backslash;
    case UIKeyboardHIDUsageKeyboardSemicolon: return Key::Semicolon;
    case UIKeyboardHIDUsageKeyboardQuote: return Key::Apostrophe;
    case UIKeyboardHIDUsageKeyboardGraveAccentAndTilde: return Key::Grave;
    case UIKeyboardHIDUsageKeyboardComma: return Key::Comma;
    case UIKeyboardHIDUsageKeyboardPeriod: return Key::Period;
    case UIKeyboardHIDUsageKeyboardSlash: return Key::Slash;
    case UIKeyboardHIDUsageKeyboardCapsLock: return Key::CapsLock;
    case UIKeyboardHIDUsageKeyboardF1: return Key::F1;
    case UIKeyboardHIDUsageKeyboardF2: return Key::F2;
    case UIKeyboardHIDUsageKeyboardF3: return Key::F3;
    case UIKeyboardHIDUsageKeyboardF4: return Key::F4;
    case UIKeyboardHIDUsageKeyboardF5: return Key::F5;
    case UIKeyboardHIDUsageKeyboardF6: return Key::F6;
    case UIKeyboardHIDUsageKeyboardF7: return Key::F7;
    case UIKeyboardHIDUsageKeyboardF8: return Key::F8;
    case UIKeyboardHIDUsageKeyboardF9: return Key::F9;
    case UIKeyboardHIDUsageKeyboardF10: return Key::F10;
    case UIKeyboardHIDUsageKeyboardF11: return Key::F11;
    case UIKeyboardHIDUsageKeyboardF12: return Key::F12;
    case UIKeyboardHIDUsageKeyboardPrintScreen: return Key::PrintScreen;
    case UIKeyboardHIDUsageKeyboardScrollLock: return Key::ScrollLock;
    case UIKeyboardHIDUsageKeyboardPause: return Key::Pause;
    case UIKeyboardHIDUsageKeyboardInsert: return Key::Insert;
    case UIKeyboardHIDUsageKeyboardHome: return Key::Home;
    case UIKeyboardHIDUsageKeyboardPageUp: return Key::PageUp;
    case UIKeyboardHIDUsageKeyboardDeleteForward: return Key::Delete;
    case UIKeyboardHIDUsageKeyboardEnd: return Key::End;
    case UIKeyboardHIDUsageKeyboardPageDown: return Key::PageDown;
    case UIKeyboardHIDUsageKeyboardRightArrow: return Key::Right;
    case UIKeyboardHIDUsageKeyboardLeftArrow: return Key::Left;
    case UIKeyboardHIDUsageKeyboardDownArrow: return Key::Down;
    case UIKeyboardHIDUsageKeyboardUpArrow: return Key::Up;
    case UIKeyboardHIDUsageKeypadNumLock: return Key::NumLock;
    case UIKeyboardHIDUsageKeypadSlash: return Key::NumpadDivide;
    case UIKeyboardHIDUsageKeypadAsterisk: return Key::NumpadMultiply;
    case UIKeyboardHIDUsageKeypadHyphen: return Key::NumpadSubtract;
    case UIKeyboardHIDUsageKeypadPlus: return Key::NumpadAdd;
    case UIKeyboardHIDUsageKeypadEnter: return Key::NumpadEnter;
    case UIKeyboardHIDUsageKeypad1: return Key::Numpad1;
    case UIKeyboardHIDUsageKeypad2: return Key::Numpad2;
    case UIKeyboardHIDUsageKeypad3: return Key::Numpad3;
    case UIKeyboardHIDUsageKeypad4: return Key::Numpad4;
    case UIKeyboardHIDUsageKeypad5: return Key::Numpad5;
    case UIKeyboardHIDUsageKeypad6: return Key::Numpad6;
    case UIKeyboardHIDUsageKeypad7: return Key::Numpad7;
    case UIKeyboardHIDUsageKeypad8: return Key::Numpad8;
    case UIKeyboardHIDUsageKeypad9: return Key::Numpad9;
    case UIKeyboardHIDUsageKeypad0: return Key::Numpad0;
    case UIKeyboardHIDUsageKeypadPeriod: return Key::NumpadDecimal;
    case UIKeyboardHIDUsageKeyboardLeftControl: return Key::LeftControl;
    case UIKeyboardHIDUsageKeyboardLeftShift: return Key::LeftShift;
    case UIKeyboardHIDUsageKeyboardLeftAlt: return Key::LeftAlt;
    case UIKeyboardHIDUsageKeyboardLeftGUI: return Key::LeftSuper;
    case UIKeyboardHIDUsageKeyboardRightControl: return Key::RightControl;
    case UIKeyboardHIDUsageKeyboardRightShift: return Key::RightShift;
    case UIKeyboardHIDUsageKeyboardRightAlt: return Key::RightAlt;
    case UIKeyboardHIDUsageKeyboardRightGUI: return Key::RightSuper;
    default: return Key::Unknown;
    }
}

Modifiers ModifiersFromKeyFlags(UIKeyModifierFlags flags) noexcept {
    Modifiers mods = static_cast<Modifiers>(0);
    if ((flags & UIKeyModifierShift) != 0) mods |= Modifiers::Shift;
    if ((flags & UIKeyModifierControl) != 0) mods |= Modifiers::Control;
    if ((flags & UIKeyModifierAlternate) != 0) mods |= Modifiers::Alt;
    if ((flags & UIKeyModifierCommand) != 0) mods |= Modifiers::Super;
    if ((flags & UIKeyModifierAlphaShift) != 0) mods |= Modifiers::CapsLock;
    if ((flags & UIKeyModifierNumericPad) != 0) mods |= Modifiers::NumLock;
    return mods;
}

UIWindowScene* FindWindowScene() {
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        if (scene.activationState == UISceneActivationStateForegroundActive) {
            return (UIWindowScene*)scene;
        }
    }
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if ([scene isKindOfClass:[UIWindowScene class]]) {
            return (UIWindowScene*)scene;
        }
    }
    return nil;
}

} // namespace

} // namespace Caeliverse::Base

// ---- Objective-C 类声明 ----

@interface CaeliverseIosView : UIView {
@public
    void* _backend;
}
- (instancetype)initWithFrame:(CGRect)frame backend:(void*)backend;
@end

namespace Caeliverse::Base {

class IosBackend final : public PlatformBackend {
public:
    explicit IosBackend(WindowState& state) : _state(state) {}
    ~IosBackend() override { ReleaseNative(); }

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

    void OnLayout();
    void OnTouchesBegan(NSSet<UITouch*>* touches);
    void OnTouchesMoved(NSSet<UITouch*>* touches);
    void OnTouchesEnded(NSSet<UITouch*>* touches);
    void OnTouchesCancelled(NSSet<UITouch*>* touches);
    void OnPressesBegan(NSSet<UIPress*>* presses);
    void OnPressesEnded(NSSet<UIPress*>* presses);

private:
    void RefreshMetrics(bool emitEvents);
    void ReleaseNative();
    void OnBecameActive();
    void OnWillResignActive();

    WindowState& _state;
    std::thread::id _threadId;

    UIWindow* _window = nil;
    UIViewController* _controller = nil;
    CaeliverseIosView* _view = nil;

    id _activeObserver = nil;
    id _resignObserver = nil;

    std::unordered_map<const void*, std::int32_t> _touchIds;
    std::unordered_map<const void*, std::pair<float, float>> _touchPositions;
    std::int32_t _nextTouchId = 1;
};

} // namespace Caeliverse::Base

@implementation CaeliverseIosView

- (instancetype)initWithFrame:(CGRect)frame backend:(void*)backend {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _backend = backend;
        self.multipleTouchEnabled = YES;
        self.userInteractionEnabled = YES;
        self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        self.backgroundColor = [UIColor blackColor];
        self.opaque = YES;
    }
    return self;
}

- (BOOL)canBecomeFirstResponder {
    return YES;
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    if (self.window != nil) {
        [self becomeFirstResponder];
    }
}

- (void)layoutSubviews {
    [super layoutSubviews];
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnLayout();
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnTouchesBegan(touches);
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnTouchesMoved(touches);
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnTouchesEnded(touches);
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    (void)event;
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnTouchesCancelled(touches);
}

- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnPressesBegan(presses);
}

- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnPressesEnded(presses);
}

- (void)pressesCancelled:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    static_cast<Caeliverse::Base::IosBackend*>(_backend)->OnPressesEnded(presses);
}

@end

namespace Caeliverse::Base {

Result<bool> IosBackend::Initialize(const WindowDesc& desc) {
    if (![NSThread isMainThread]) {
        return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "iOS window must be created on the main thread"});
    }
    _threadId = std::this_thread::get_id();

    @autoreleasepool {
        UIApplication* app = [UIApplication sharedApplication];
        if (app == nil) {
            return std::unexpected(Error{ErrorCode::PlatformFailure, 0, "UIApplication is unavailable"});
        }

        UIWindowScene* scene = FindWindowScene();
        if (scene != nil) {
            _window = [[UIWindow alloc] initWithWindowScene:scene];
            _window.frame = scene.screen.bounds;
        } else {
            // 无 Scene 的旧式 App; iOS 13+ 若尚未连接 Scene 可能创建不可见窗口, 应在 Scene 连接后调用 Create
            _window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        }
        if (_window == nil) {
            return std::unexpected(Error{ErrorCode::WindowCreationFailed, 0, "UIWindow allocation failed"});
        }

        const CGRect bounds = _window.bounds;
        _view = [[CaeliverseIosView alloc] initWithFrame:bounds backend:this];
        _controller = [[UIViewController alloc] init];
        _controller.view = _view;
        _window.rootViewController = _controller;
        _window.backgroundColor = [UIColor blackColor];

        const std::string titleUtf8(desc.title);
        NSString* title = [[NSString alloc] initWithBytes:titleUtf8.data()
                                                  length:titleUtf8.size()
                                                encoding:NSUTF8StringEncoding];
        if (title != nil) _controller.title = title;

        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        _activeObserver = [center addObserverForName:UIApplicationDidBecomeActiveNotification
                                              object:nil
                                               queue:[NSOperationQueue mainQueue]
                                          usingBlock:^(__unused NSNotification* note) { OnBecameActive(); }];
        _resignObserver = [center addObserverForName:UIApplicationWillResignActiveNotification
                                              object:nil
                                               queue:[NSOperationQueue mainQueue]
                                          usingBlock:^(__unused NSNotification* note) { OnWillResignActive(); }];

        _state._open = true;
        _state._fullscreen = true; // 移动端始终全屏
        _state._visible = desc.visible;
        _state._focused = app.applicationState == UIApplicationStateActive;
        RefreshMetrics(false);

        if (desc.visible) {
            _window.hidden = NO;
            [_window makeKeyAndVisible];
            [_view becomeFirstResponder];
        } else {
            _window.hidden = YES;
        }
    }
    return true;
}

void IosBackend::ReleaseNative() {
    if (_activeObserver != nil || _resignObserver != nil) {
        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        if (_activeObserver != nil) [center removeObserver:_activeObserver];
        if (_resignObserver != nil) [center removeObserver:_resignObserver];
        _activeObserver = nil;
        _resignObserver = nil;
    }
    if (_window != nil) {
        _window.hidden = YES;
        _window.rootViewController = nil;
        _window = nil;
    }
    _controller = nil;
    _view = nil;
    _touchIds.clear();
    _touchPositions.clear();
}

bool IosBackend::CloseNative() {
    if (![NSThread isMainThread]) return false;
    if (_window == nil) return false;
    @autoreleasepool {
        ReleaseNative();
    }
    return true;
}

void IosBackend::Pump() {
    // UIKit 事件由主运行循环派发; 这里只需确保当前线程的队列/布局更新完成。
    // 触摸/键盘/生命周期事件均通过回调直接写入事件队列。
}

void IosBackend::SetTitle(std::string_view title) {
    if (_controller == nil) return;
    const std::string text(title);
    NSString* nsTitle = [[NSString alloc] initWithBytes:text.data()
                                                 length:text.size()
                                               encoding:NSUTF8StringEncoding];
    if (nsTitle != nil) _controller.title = nsTitle;
}

void IosBackend::SetSize(int /*width*/, int /*height*/) {}
void IosBackend::Focus() {}
void IosBackend::Minimize() {}
void IosBackend::Maximize() {}
void IosBackend::Restore() {}
void IosBackend::SetFullscreen(bool /*fullscreen*/) {}
void IosBackend::SetTextInputEnabled(bool /*enabled*/) {}

void IosBackend::Show() {
    if (_window == nil) return;
    _window.hidden = NO;
    [_window makeKeyAndVisible];
    if (!_state._visible) {
        _state._visible = true;
        _state.PushSimpleEvent(EventType::Shown);
    }
}

void IosBackend::Hide() {
    if (_window == nil) return;
    _window.hidden = YES;
    if (_state._visible) {
        _state._visible = false;
        _state.PushSimpleEvent(EventType::Hidden);
    }
}

NativeWindowHandle IosBackend::NativeHandle() const {
    NativeWindowHandle handle{};
    if (_window != nil && _view != nil) {
        handle.platform = NativePlatform::iOS;
        handle.window = (__bridge void*)_view;
        handle.display = (__bridge void*)_window;
        handle.windowId = 0;
    }
    return handle;
}

void IosBackend::RefreshMetrics(bool emitEvents) {
    if (_view == nil) return;
    const CGRect bounds = _view.bounds;
    UIScreen* screen = _view.window.screen != nil ? _view.window.screen : UIScreen.mainScreen;
    float scale = screen != nil ? static_cast<float>(screen.nativeScale) : 1.0f;
    if (!(scale > 0.0f)) scale = 1.0f;

    const int newLogicalW = static_cast<int>(std::lround(static_cast<double>(bounds.size.width)));
    const int newLogicalH = static_cast<int>(std::lround(static_cast<double>(bounds.size.height)));
    const int newPixelW = static_cast<int>(std::lround(static_cast<double>(bounds.size.width) * scale));
    const int newPixelH = static_cast<int>(std::lround(static_cast<double>(bounds.size.height) * scale));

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

void IosBackend::OnLayout() {
    RefreshMetrics(true);
}

void IosBackend::OnBecameActive() {
    if (_window == nil) return;
    if (!_state._focused) {
        _state._focused = true;
        _state.PushSimpleEvent(EventType::FocusGained);
    }
}

void IosBackend::OnWillResignActive() {
    if (_window == nil) return;
    if (_state._focused) {
        _state._focused = false;
        _state.PushSimpleEvent(EventType::FocusLost);
    }
    // 失焦时取消所有未完成触摸
    for (const auto& [key, id] : _touchIds) {
        const auto pos = _touchPositions.find(key);
        Event e;
        e.type = EventType::TouchCancelled;
        e.touchId = id;
        if (pos != _touchPositions.end()) {
            e.x = pos->second.first;
            e.y = pos->second.second;
        }
        _state.PushEvent(std::move(e));
    }
    _touchIds.clear();
    _touchPositions.clear();
}

void IosBackend::OnTouchesBegan(NSSet<UITouch*>* touches) {
    for (UITouch* touch in touches) {
        const void* key = (__bridge const void*)touch;
        const std::int32_t id = _nextTouchId++;
        _touchIds[key] = id;
        const CGPoint point = [touch locationInView:_view];
        const float x = static_cast<float>(point.x);
        const float y = static_cast<float>(point.y);
        _touchPositions[key] = {x, y};

        const float maxForce = static_cast<float>(touch.maximumPossibleForce);
        const float pressure = maxForce > 0.0f ? static_cast<float>(touch.force) / maxForce : 0.0f;
        Event e;
        e.type = EventType::TouchBegan;
        e.touchId = id;
        e.x = x;
        e.y = y;
        e.pressure = std::clamp(pressure, 0.0f, 1.0f);
        _state.PushEvent(std::move(e));
    }
}

void IosBackend::OnTouchesMoved(NSSet<UITouch*>* touches) {
    for (UITouch* touch in touches) {
        const void* key = (__bridge const void*)touch;
        const auto idIt = _touchIds.find(key);
        if (idIt == _touchIds.end()) continue;
        const CGPoint point = [touch locationInView:_view];
        const float x = static_cast<float>(point.x);
        const float y = static_cast<float>(point.y);
        Event e;
        e.type = EventType::TouchMoved;
        e.touchId = idIt->second;
        e.x = x;
        e.y = y;
        const auto posIt = _touchPositions.find(key);
        if (posIt != _touchPositions.end()) {
            e.deltaX = x - posIt->second.first;
            e.deltaY = y - posIt->second.second;
            posIt->second = {x, y};
        }
        const float maxForce = static_cast<float>(touch.maximumPossibleForce);
        e.pressure = maxForce > 0.0f ? std::clamp(static_cast<float>(touch.force) / maxForce, 0.0f, 1.0f) : 0.0f;
        _state.PushEvent(std::move(e));
    }
}

void IosBackend::OnTouchesEnded(NSSet<UITouch*>* touches) {
    for (UITouch* touch in touches) {
        const void* key = (__bridge const void*)touch;
        const auto idIt = _touchIds.find(key);
        if (idIt == _touchIds.end()) continue;
        const CGPoint point = [touch locationInView:_view];
        Event e;
        e.type = EventType::TouchEnded;
        e.touchId = idIt->second;
        e.x = static_cast<float>(point.x);
        e.y = static_cast<float>(point.y);
        _state.PushEvent(std::move(e));
        _touchIds.erase(idIt);
        _touchPositions.erase(key);
    }
}

void IosBackend::OnTouchesCancelled(NSSet<UITouch*>* touches) {
    for (UITouch* touch in touches) {
        const void* key = (__bridge const void*)touch;
        const auto idIt = _touchIds.find(key);
        if (idIt == _touchIds.end()) continue;
        const CGPoint point = [touch locationInView:_view];
        Event e;
        e.type = EventType::TouchCancelled;
        e.touchId = idIt->second;
        e.x = static_cast<float>(point.x);
        e.y = static_cast<float>(point.y);
        _state.PushEvent(std::move(e));
        _touchIds.erase(idIt);
        _touchPositions.erase(key);
    }
}

void IosBackend::OnPressesBegan(NSSet<UIPress*>* presses) {
    for (UIPress* press in presses) {
        UIKey* key = press.key;
        if (key == nil) continue;
        const Key mapped = KeyFromHidUsage(key.keyCode);
        if (mapped == Key::Unknown) continue;
        Event e;
        e.type = EventType::KeyDown;
        e.key = mapped;
        e.modifiers = ModifiersFromKeyFlags(key.modifierFlags);
        _state.PushEvent(std::move(e));

        if ((key.modifierFlags & (UIKeyModifierCommand | UIKeyModifierControl)) != 0) continue;
        NSString* chars = key.characters;
        if (chars == nil) continue;
        const char* utf8 = [chars UTF8String];
        if (utf8 == nullptr) continue;
        PushUtf8Text(_state, std::string_view(utf8, std::strlen(utf8)));
    }
}

void IosBackend::OnPressesEnded(NSSet<UIPress*>* presses) {
    for (UIPress* press in presses) {
        UIKey* key = press.key;
        if (key == nil) continue;
        const Key mapped = KeyFromHidUsage(key.keyCode);
        if (mapped == Key::Unknown) continue;
        Event e;
        e.type = EventType::KeyUp;
        e.key = mapped;
        e.modifiers = ModifiersFromKeyFlags(key.modifierFlags);
        _state.PushEvent(std::move(e));
    }
}

Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc) {
    auto backend = std::make_unique<IosBackend>(state);
    auto result = backend->Initialize(desc);
    if (!result) return std::unexpected(std::move(result.error()));
    return std::unique_ptr<PlatformBackend>(std::move(backend));
}

} // namespace Caeliverse::Base
