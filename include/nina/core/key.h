#pragma once

namespace NinaUI {

/// @brief 窗口收到的常用逻辑按键。字母不区分大小写，数字键盘与主键盘的同名键共用一个值。
/// @note 按键用于导航和命令。获取输入法提交的文字请读取 TextBox 的文本。
enum class Key {
    Unknown, ///< 当前平台的键值没有可移植的对应项。
    Enter, Escape, Tab, Space, Backspace, Delete, Insert,
    Home, End, PageUp, PageDown, Left, Up, Right, Down,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9
};

namespace detail::platform {
Key translate_key(unsigned native) noexcept;
} // namespace detail::platform
} // namespace NinaUI
