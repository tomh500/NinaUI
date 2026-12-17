#include <nina/core/key.h>
#include <gdk/gdk.h>

namespace NinaUI::detail::platform {

Key translate_key(unsigned native) noexcept {
    // GDK 传入应用键盘布局和修饰键后的 keyval。仅合并拉丁字母的大小写，
    // 避免把非拉丁字符、输入法组合键或未映射的符号误报为命令键。
    if (native >= GDK_KEY_a && native <= GDK_KEY_z) {
        native = GDK_KEY_A + (native - GDK_KEY_a);
    }
    if (native >= GDK_KEY_A && native <= GDK_KEY_Z) {
        return static_cast<Key>(static_cast<unsigned>(Key::A) + (native - GDK_KEY_A));
    }
    if (native >= GDK_KEY_0 && native <= GDK_KEY_9) {
        return static_cast<Key>(static_cast<unsigned>(Key::Digit0) + (native - GDK_KEY_0));
    }
    if (native >= GDK_KEY_KP_0 && native <= GDK_KEY_KP_9) {
        return static_cast<Key>(static_cast<unsigned>(Key::Digit0) + (native - GDK_KEY_KP_0));
    }
    if (native >= GDK_KEY_F1 && native <= GDK_KEY_F12) {
        return static_cast<Key>(static_cast<unsigned>(Key::F1) + (native - GDK_KEY_F1));
    }
    if (native >= GDK_KEY_KP_F1 && native <= GDK_KEY_KP_F4) {
        return static_cast<Key>(static_cast<unsigned>(Key::F1) + (native - GDK_KEY_KP_F1));
    }
    switch (native) {
    case GDK_KEY_Return:
    case GDK_KEY_ISO_Enter:
    case GDK_KEY_KP_Enter: return Key::Enter;
    case GDK_KEY_Escape: return Key::Escape;
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab:
    case GDK_KEY_KP_Tab: return Key::Tab;
    case GDK_KEY_space:
    case GDK_KEY_KP_Space: return Key::Space;
    case GDK_KEY_BackSpace: return Key::Backspace;
    case GDK_KEY_Delete:
    case GDK_KEY_KP_Delete: return Key::Delete;
    case GDK_KEY_Insert:
    case GDK_KEY_KP_Insert: return Key::Insert;
    case GDK_KEY_Home:
    case GDK_KEY_KP_Home: return Key::Home;
    case GDK_KEY_End:
    case GDK_KEY_KP_End: return Key::End;
    case GDK_KEY_Page_Up:
    case GDK_KEY_KP_Page_Up: return Key::PageUp;
    case GDK_KEY_Page_Down:
    case GDK_KEY_KP_Page_Down: return Key::PageDown;
    case GDK_KEY_Left:
    case GDK_KEY_KP_Left: return Key::Left;
    case GDK_KEY_Up:
    case GDK_KEY_KP_Up: return Key::Up;
    case GDK_KEY_Right:
    case GDK_KEY_KP_Right: return Key::Right;
    case GDK_KEY_Down:
    case GDK_KEY_KP_Down: return Key::Down;
    default: return Key::Unknown;
    }
}
} // namespace NinaUI::detail::platform
