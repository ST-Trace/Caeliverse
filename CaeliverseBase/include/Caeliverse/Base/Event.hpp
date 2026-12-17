#pragma once

#include <cstdint>
#include <string>

#include <Caeliverse/Base/KeyCode.hpp>

namespace Caeliverse::Base {

enum class EventType : std::uint8_t {
    None = 0,

    // 窗口生命周期 / 状态
    CloseRequested, // 用户点击关闭按钮 / Alt+F4; 窗口不会自动销毁, 由调用方 close() 或 setShouldClose(false) 决定
    Resized,        // 客户端区域尺寸变化 (width/height 逻辑, pixelWidth/pixelHeight 物理)
    Moved,          // 窗口左上角在屏幕上的逻辑坐标 (x/y)
    ScaleChanged,   // DPI 缩放变化 (scale, pixelWidth, pixelHeight)
    FocusGained,
    FocusLost,
    Shown,
    Hidden,
    Minimized,
    Maximized,
    Restored,
    SurfaceLost,     // 原生渲染表面失效 (如 Android 切后台); 之后 nativeHandle().window 为空
    SurfaceRestored, // 原生渲染表面重建完毕, 渲染层需要重建 surface/交换链

    // 键盘 (物理按键, 与输入法/布局无关)
    KeyDown, // key, modifiers, repeat
    KeyUp,   // key, modifiers

    // 文本 / IME (UTF-8)
    TextInput,         // text: 已提交的文本 (键盘字符或输入法上屏结果)
    CompositionUpdated, // text: 预编辑串 (空串表示组合结束/取消); cursor: 光标在 text 中的 UTF-8 字节偏移

    // 鼠标 (坐标为逻辑窗口坐标, 左上角为原点, 相对客户端区域)
    MouseButtonDown, // button, x, y, modifiers
    MouseButtonUp,   // button, x, y, modifiers
    MouseMoved,      // x, y, deltaX, deltaY, modifiers
    MouseWheel,      // deltaX/deltaY 为滚轮格数; deltaY 正值为向上/远离用户滚动; x/y 为光标位置
    MouseEntered,
    MouseExited,

    // 触摸 (坐标为逻辑窗口坐标, 左上角为原点, 相对客户端区域)
    TouchBegan,    // touchId, x, y, pressure
    TouchMoved,    // touchId, x, y, deltaX, deltaY, pressure
    TouchEnded,    // touchId, x, y
    TouchCancelled, // touchId, x, y
};

// 统一事件对象。按 type 读取对应字段:
//   Resized/Moved/ScaleChanged -> width, height, pixelWidth, pixelHeight, scale, x, y
//   KeyDown/KeyUp              -> key, modifiers, repeat
//   TextInput                  -> text
//   CompositionUpdated         -> text, cursor
//   Mouse*                     -> button, x, y, deltaX, deltaY, modifiers
struct Event {
    EventType type = EventType::None;

    // 窗口尺寸 / 位置 / DPI
    int width = 0;       // 逻辑尺寸 (DIP/point)
    int height = 0;
    int pixelWidth = 0;  // 物理像素 (帧缓冲/交换链尺寸)
    int pixelHeight = 0;
    float scale = 1.0f;  // 物理像素 = 逻辑 * scale
    float x = 0.0f;
    float y = 0.0f;

    // 键盘
    Key key = Key::Unknown;
    Modifiers modifiers = Modifiers::None;
    bool repeat = false;

    // 文本 / IME
    std::string text;
    int cursor = 0;

    // 鼠标
    MouseButton button = MouseButton::Unknown;
    float deltaX = 0.0f;
    float deltaY = 0.0f;

    // 触摸
    std::int32_t touchId = 0; // 平台触摸/指针标识 (同一指头整个生命周期保持稳定)
    float pressure = 0.0f;    // 0..1, 平台不支持时为 0
};

} // namespace Caeliverse::Base
