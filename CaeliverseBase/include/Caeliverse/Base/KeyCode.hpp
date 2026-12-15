#pragma once

#include <cstdint>

namespace Caeliverse::Base {

// 与键盘布局无关的物理按键, 以 US 布局命名
// (例如 AZERTY 键盘上打出 A 的键, 物理位置对应 US 布局的 Q, 上报 Key::Q)
enum class Key : std::uint16_t {
    Unknown = 0,

    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,

    Escape, Enter, Tab, Backspace, Space,
    Insert, Delete, Home, End, PageUp, PageDown,
    Left, Right, Up, Down,

    CapsLock, ScrollLock, NumLock, PrintScreen, Pause, Menu,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    F13, F14, F15, F16, F17, F18, F19, F20, F21, F22, F23, F24,

    Minus, Equal, LeftBracket, RightBracket, Backslash,
    Semicolon, Apostrophe, Grave, Comma, Period, Slash,

    Numpad0, Numpad1, Numpad2, Numpad3, Numpad4,
    Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
    NumpadMultiply, NumpadAdd, NumpadSubtract, NumpadDecimal, NumpadDivide, NumpadEnter,

    LeftShift, RightShift, LeftControl, RightControl,
    LeftAlt, RightAlt, LeftSuper, RightSuper,
};

enum class Modifiers : std::uint8_t {
    None = 0,
    Shift = 1u << 0,
    Control = 1u << 1,
    Alt = 1u << 2,
    Super = 1u << 3, // Windows 键 / Command 键
    CapsLock = 1u << 4,
    NumLock = 1u << 5,
};

constexpr Modifiers operator|(Modifiers a, Modifiers b) noexcept {
    return static_cast<Modifiers>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

constexpr Modifiers& operator|=(Modifiers& a, Modifiers b) noexcept {
    a = a | b;
    return a;
}

constexpr bool HasModifier(Modifiers set, Modifiers flag) noexcept {
    return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(flag)) != 0;
}

enum class MouseButton : std::uint8_t {
    Unknown = 0,
    Left,
    Right,
    Middle,
    Back,
    Forward,
};

} // namespace Caeliverse::Base
