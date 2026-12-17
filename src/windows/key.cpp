#include <nina/core/key.h>
#include <windows.h>

namespace NinaUI::detail::platform {

Key translate_key(unsigned native) noexcept {
    // WM_KEYDOWN 的字母虚拟键码使用大写 ASCII。小写码段与数字小键盘等键重叠。
    if (native >= 'A' && native <= 'Z') {
        return static_cast<Key>(static_cast<unsigned>(Key::A) + (native - 'A'));
    }
    if (native >= '0' && native <= '9') {
        return static_cast<Key>(static_cast<unsigned>(Key::Digit0) + (native - '0'));
    }
    if (native >= VK_NUMPAD0 && native <= VK_NUMPAD9) {
        return static_cast<Key>(static_cast<unsigned>(Key::Digit0) + (native - VK_NUMPAD0));
    }
    if (native >= VK_F1 && native <= VK_F12) {
        return static_cast<Key>(static_cast<unsigned>(Key::F1) + (native - VK_F1));
    }
    switch (native) {
    case VK_RETURN: return Key::Enter;
    case VK_ESCAPE: return Key::Escape;
    case VK_TAB: return Key::Tab;
    case VK_SPACE: return Key::Space;
    case VK_BACK: return Key::Backspace;
    case VK_DELETE: return Key::Delete;
    case VK_INSERT: return Key::Insert;
    case VK_HOME: return Key::Home;
    case VK_END: return Key::End;
    case VK_PRIOR: return Key::PageUp;
    case VK_NEXT: return Key::PageDown;
    case VK_LEFT: return Key::Left;
    case VK_UP: return Key::Up;
    case VK_RIGHT: return Key::Right;
    case VK_DOWN: return Key::Down;
    default: return Key::Unknown;
    }
}
} // namespace NinaUI::detail::platform
