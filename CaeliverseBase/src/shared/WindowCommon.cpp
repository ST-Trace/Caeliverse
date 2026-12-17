// 非 Win32 平台的 Window 公共实现: 校验参数、管理状态与事件队列、转发平台操作。
// Win32 仍使用独立的 src/platform/win32/Win32Window.cpp (行为与测试保持原样)。

#include <Caeliverse/Base/Window.hpp>

#include "shared/WindowBackend.hpp"

#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace Caeliverse::Base {

struct Window::Impl {
    WindowState _state;
    std::unique_ptr<PlatformBackend> _backend;
};

Result<Window> Window::Create(const WindowDesc& desc) {
    if (desc.width <= 0 || desc.height <= 0) {
        return std::unexpected(Error{ErrorCode::InvalidArgument, 0, "Window size must be positive"});
    }

    auto impl = std::make_unique<Impl>();
    auto backend = CreatePlatformBackend(impl->_state, desc);
    if (!backend) return std::unexpected(std::move(backend.error()));
    impl->_backend = std::move(*backend);

    impl->_state._creating = false;
    impl->_state._queue.clear(); // 丢弃创建阶段的初始状态事件，初始状态通过 getter 查询
    return Window(std::move(impl));
}

Window::Window(std::unique_ptr<Impl> impl) noexcept : _impl(std::move(impl)) {}

Window::~Window() {
    if (_impl) Close();
}

Window::Window(Window&& other) noexcept = default;
Window& Window::operator=(Window&& other) noexcept = default;

bool Window::PollEvent(Event& out) {
    if (!_impl) return false;
    if (_impl->_state._open && _impl->_backend) _impl->_backend->Pump();
    if (_impl->_state._queue.empty()) return false;
    out = std::move(_impl->_state._queue.front());
    _impl->_state._queue.pop_front();
    return true;
}

std::vector<Event> Window::PollEvents() {
    std::vector<Event> events;
    if (!_impl) return events;
    if (_impl->_state._open && _impl->_backend) _impl->_backend->Pump();
    events.reserve(_impl->_state._queue.size());
    while (!_impl->_state._queue.empty()) {
        events.push_back(std::move(_impl->_state._queue.front()));
        _impl->_state._queue.pop_front();
    }
    return events;
}

void Window::SetTitle(std::string_view title) {
    if (!_impl || !_impl->_state._open || !_impl->_backend) return;
    _impl->_backend->SetTitle(title);
}

void Window::SetSize(int width, int height) {
    if (!_impl || !_impl->_state._open || !_impl->_backend) return;
    if (width <= 0 || height <= 0 || _impl->_state._fullscreen) return;
    _impl->_backend->SetSize(width, height);
}

void Window::Show() {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->Show();
}

void Window::Hide() {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->Hide();
}

void Window::Focus() {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->Focus();
}

void Window::Minimize() {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->Minimize();
}

void Window::Maximize() {
    if (!_impl || !_impl->_state._open || !_impl->_backend || _impl->_state._fullscreen) return;
    _impl->_backend->Maximize();
}

void Window::Restore() {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->Restore();
}

void Window::SetFullscreen(bool fullscreen) {
    if (_impl && _impl->_state._open && _impl->_backend) _impl->_backend->SetFullscreen(fullscreen);
}

void Window::Close() {
    if (!_impl) return;
    if (!_impl->_state._open) {
        _impl->_state._shouldClose = true;
        return;
    }
    if (!_impl->_backend || !_impl->_backend->CloseNative()) return;
    auto& s = _impl->_state;
    s._open = false;
    s._focused = false;
    s._visible = false;
    s._minimized = false;
    s._maximized = false;
    s._fullscreen = false;
    s._shouldClose = true;
}

void Window::SetTextInputEnabled(bool enabled) {
    if (!_impl || !_impl->_state._open || !_impl->_backend) return;
    if (_impl->_state._textInputEnabled == enabled) return;
    _impl->_state._textInputEnabled = enabled;
    _impl->_backend->SetTextInputEnabled(enabled);
}

bool Window::IsTextInputEnabled() const noexcept {
    return _impl ? _impl->_state._textInputEnabled : false;
}

bool Window::IsOpen() const noexcept {
    return _impl && _impl->_state._open;
}

bool Window::ShouldClose() const noexcept {
    return !_impl || _impl->_state._shouldClose;
}

void Window::SetShouldClose(bool value) noexcept {
    if (_impl) _impl->_state._shouldClose = value;
}

bool Window::IsVisible() const noexcept {
    return _impl && _impl->_state._visible;
}

bool Window::IsFocused() const noexcept {
    return _impl && _impl->_state._focused;
}

bool Window::IsMinimized() const noexcept {
    return _impl && _impl->_state._minimized;
}

bool Window::IsMaximized() const noexcept {
    return _impl && _impl->_state._maximized;
}

bool Window::IsFullscreen() const noexcept {
    return _impl && _impl->_state._fullscreen;
}

int Window::Width() const noexcept {
    return _impl ? _impl->_state._logicalWidth : 0;
}

int Window::Height() const noexcept {
    return _impl ? _impl->_state._logicalHeight : 0;
}

int Window::PixelWidth() const noexcept {
    return _impl ? _impl->_state._pixelWidth : 0;
}

int Window::PixelHeight() const noexcept {
    return _impl ? _impl->_state._pixelHeight : 0;
}

float Window::Scale() const noexcept {
    return _impl ? _impl->_state._scale : 1.0f;
}

NativeWindowHandle Window::NativeHandle() const noexcept {
    if (_impl && _impl->_state._open && _impl->_backend) return _impl->_backend->NativeHandle();
    return NativeWindowHandle{};
}

} // namespace Caeliverse::Base
