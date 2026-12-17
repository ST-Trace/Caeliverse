#pragma once

#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <Caeliverse/Base/Window.hpp>

namespace Caeliverse::Base {

// 非 Win32 后端共享的窗口状态。窗口语义 (队列 / 标志 / 尺寸 / DPI) 在这里统一维护，
// 平台后端只负责把原生事件翻译成 Event、更新这些字段并实现 PlatformBackend 的操作。
struct WindowState {
    std::deque<Event> _queue;

    bool _creating = true;
    bool _open = false;
    bool _shouldClose = false;
    bool _visible = false;
    bool _focused = false;
    bool _minimized = false;
    bool _maximized = false;
    bool _fullscreen = false;
    bool _textInputEnabled = true;

    int _logicalWidth = 0;
    int _logicalHeight = 0;
    int _pixelWidth = 0;
    int _pixelHeight = 0;
    float _scale = 1.0f;

    void PushEvent(Event event) {
        if (_creating) return;
        _queue.push_back(std::move(event));
    }

    void PushSimpleEvent(EventType type) {
        Event e;
        e.type = type;
        PushEvent(std::move(e));
    }

    void PushResizedEvent() {
        Event e;
        e.type = EventType::Resized;
        e.width = _logicalWidth;
        e.height = _logicalHeight;
        e.pixelWidth = _pixelWidth;
        e.pixelHeight = _pixelHeight;
        e.scale = _scale;
        PushEvent(std::move(e));
    }

    void PushScaleChangedEvent() {
        Event e;
        e.type = EventType::ScaleChanged;
        e.width = _logicalWidth;
        e.height = _logicalHeight;
        e.pixelWidth = _pixelWidth;
        e.pixelHeight = _pixelHeight;
        e.scale = _scale;
        PushEvent(std::move(e));
    }

    // 依据物理像素与 scale 重新计算逻辑尺寸。
    void UpdateLogicalSizeFromPixels() {
        _logicalWidth = static_cast<int>(std::lround(static_cast<float>(_pixelWidth) / _scale));
        _logicalHeight = static_cast<int>(std::lround(static_cast<float>(_pixelHeight) / _scale));
    }
};

// 把一段 UTF-8 文本拆成标量 (码点) 逐个发 TextInput, 过滤控制字符 (<0x20, 0x7F)。
// 用于后端从系统键盘布局拿到已翻译文本的场合 (X11 Xutf8LookupString / Wayland xkb / Web)。
inline void PushUtf8Text(WindowState& state, std::string_view utf8) {
    std::size_t i = 0;
    while (i < utf8.size()) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        std::size_t len = 1;
        if ((lead & 0x80u) == 0) len = 1;
        else if ((lead & 0xE0u) == 0xC0u) len = 2;
        else if ((lead & 0xF0u) == 0xE0u) len = 3;
        else if ((lead & 0xF8u) == 0xF0u) len = 4;
        if (i + len > utf8.size()) len = 1;
        const std::string_view chunk = utf8.substr(i, len);
        i += len;

        std::uint32_t cp = 0;
        if (len == 1) cp = lead;
        else if (len == 2) cp = ((lead & 0x1Fu) << 6) | (static_cast<unsigned char>(chunk[1]) & 0x3Fu);
        else if (len == 3) cp = ((lead & 0x0Fu) << 12) | ((static_cast<unsigned char>(chunk[1]) & 0x3Fu) << 6) |
                                (static_cast<unsigned char>(chunk[2]) & 0x3Fu);
        else cp = ((lead & 0x07u) << 18) | ((static_cast<unsigned char>(chunk[1]) & 0x3Fu) << 12) |
                  ((static_cast<unsigned char>(chunk[2]) & 0x3Fu) << 6) | (static_cast<unsigned char>(chunk[3]) & 0x3Fu);

        if (cp < 0x20 || cp == 0x7F) continue;
        Event e;
        e.type = EventType::TextInput;
        e.text.assign(chunk.data(), chunk.size());
        state.PushEvent(std::move(e));
    }
}

// 平台后端接口。Window 的公共语义由 src/shared/WindowCommon.cpp 统一实现，
// 后端只需遵循本接口。线程约束: 所有方法必须在创建线程 (UI 线程) 调用。
class PlatformBackend {
public:
    virtual ~PlatformBackend() = default;

    // 销毁原生窗口。返回 true 表示已销毁/解绑，由公共层复位状态并置 ShouldClose；
    // 失败或非 UI 线程返回 false (窗口保持打开)。
    virtual bool CloseNative() = 0;
    // 非阻塞泵取一次原生事件并更新 WindowState。
    virtual void Pump() = 0;

    virtual void SetTitle(std::string_view title) = 0;
    virtual void SetSize(int width, int height) = 0;
    virtual void Show() = 0;
    virtual void Hide() = 0;
    virtual void Focus() = 0;
    virtual void Minimize() = 0;
    virtual void Maximize() = 0;
    virtual void Restore() = 0;
    virtual void SetFullscreen(bool fullscreen) = 0;
    virtual void SetTextInputEnabled(bool enabled) = 0;

    [[nodiscard]] virtual NativeWindowHandle NativeHandle() const = 0;
};

// 由各平台源文件提供 (Linux 分发器按会话环境变量选择 Wayland / X11)。
Result<std::unique_ptr<PlatformBackend>> CreatePlatformBackend(WindowState& state, const WindowDesc& desc);

} // namespace Caeliverse::Base
