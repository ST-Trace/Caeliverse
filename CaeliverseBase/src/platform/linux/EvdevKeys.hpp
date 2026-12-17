#pragma once

// Linux evdev 键码 (input-event-codes.h, 与 wl_keyboard / X11 keycode-8 同源) -> 物理 Key。
// 只包含创建所需的最小映射; 头文件式实现, 避免依赖内核头文件。

#include <cstdint>

#include <Caeliverse/Base/KeyCode.hpp>

namespace Caeliverse::Base::Detail {

inline Key KeyFromEvdev(std::uint32_t code) noexcept {
    switch (code) {
    case 1: return Key::Escape;
    case 2: return Key::Digit1;
    case 3: return Key::Digit2;
    case 4: return Key::Digit3;
    case 5: return Key::Digit4;
    case 6: return Key::Digit5;
    case 7: return Key::Digit6;
    case 8: return Key::Digit7;
    case 9: return Key::Digit8;
    case 10: return Key::Digit9;
    case 11: return Key::Digit0;
    case 12: return Key::Minus;
    case 13: return Key::Equal;
    case 14: return Key::Backspace;
    case 15: return Key::Tab;
    case 16: return Key::Q;
    case 17: return Key::W;
    case 18: return Key::E;
    case 19: return Key::R;
    case 20: return Key::T;
    case 21: return Key::Y;
    case 22: return Key::U;
    case 23: return Key::I;
    case 24: return Key::O;
    case 25: return Key::P;
    case 26: return Key::LeftBracket;
    case 27: return Key::RightBracket;
    case 28: return Key::Enter;
    case 29: return Key::LeftControl;
    case 30: return Key::A;
    case 31: return Key::S;
    case 32: return Key::D;
    case 33: return Key::F;
    case 34: return Key::G;
    case 35: return Key::H;
    case 36: return Key::J;
    case 37: return Key::K;
    case 38: return Key::L;
    case 39: return Key::Semicolon;
    case 40: return Key::Apostrophe;
    case 41: return Key::Grave;
    case 42: return Key::LeftShift;
    case 43: return Key::Backslash;
    case 44: return Key::Z;
    case 45: return Key::X;
    case 46: return Key::C;
    case 47: return Key::V;
    case 48: return Key::B;
    case 49: return Key::N;
    case 50: return Key::M;
    case 51: return Key::Comma;
    case 52: return Key::Period;
    case 53: return Key::Slash;
    case 54: return Key::RightShift;
    case 55: return Key::NumpadMultiply;
    case 56: return Key::LeftAlt;
    case 57: return Key::Space;
    case 58: return Key::CapsLock;
    case 59: return Key::F1;
    case 60: return Key::F2;
    case 61: return Key::F3;
    case 62: return Key::F4;
    case 63: return Key::F5;
    case 64: return Key::F6;
    case 65: return Key::F7;
    case 66: return Key::F8;
    case 67: return Key::F9;
    case 68: return Key::F10;
    case 69: return Key::NumLock;
    case 70: return Key::ScrollLock;
    case 71: return Key::Numpad7;
    case 72: return Key::Numpad8;
    case 73: return Key::Numpad9;
    case 74: return Key::NumpadSubtract;
    case 75: return Key::Numpad4;
    case 76: return Key::Numpad5;
    case 77: return Key::Numpad6;
    case 78: return Key::NumpadAdd;
    case 79: return Key::Numpad1;
    case 80: return Key::Numpad2;
    case 81: return Key::Numpad3;
    case 82: return Key::Numpad0;
    case 83: return Key::NumpadDecimal;
    case 87: return Key::F11;
    case 88: return Key::F12;
    case 96: return Key::NumpadEnter;
    case 97: return Key::RightControl;
    case 98: return Key::NumpadDivide;
    case 99: return Key::PrintScreen;
    case 100: return Key::RightAlt;
    case 102: return Key::Home;
    case 103: return Key::Up;
    case 104: return Key::PageUp;
    case 105: return Key::Left;
    case 106: return Key::Right;
    case 107: return Key::End;
    case 108: return Key::Down;
    case 109: return Key::PageDown;
    case 110: return Key::Insert;
    case 111: return Key::Delete;
    case 119: return Key::Pause;
    case 125: return Key::LeftSuper;
    case 126: return Key::RightSuper;
    case 127: return Key::Menu;
    case 139: return Key::Menu;
    case 158: return Key::Unknown; // KEY_BACK: 鼠标侧键, 不属于键盘 Key
    case 159: return Key::Unknown;
    case 183: return Key::F13;
    case 184: return Key::F14;
    case 185: return Key::F15;
    case 186: return Key::F16;
    case 187: return Key::F17;
    case 188: return Key::F18;
    case 189: return Key::F19;
    case 190: return Key::F20;
    case 191: return Key::F21;
    case 192: return Key::F22;
    case 193: return Key::F23;
    case 194: return Key::F24;
    default: return Key::Unknown;
    }
}

} // namespace Caeliverse::Base::Detail
