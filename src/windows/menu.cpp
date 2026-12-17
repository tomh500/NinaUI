#include "backend.h"

#include <type_traits>

namespace NinaUI::detail::platform {
namespace {
// SetMenu 成功后窗口拥有整棵菜单，销毁窗口时系统递归释放子菜单。
// 在所有权移交之前用局部守卫覆盖字符串转换、分配和系统调用的失败路径。
using NewMenu = std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)>;

struct WinMenus {
    HMENU root = nullptr;
    std::vector<HMENU> menus;
};

WinMenus& menus_of(Node& window) {
    return *static_cast<WinMenus*>(window.menu->native.get());
}

std::wstring menu_label(const std::string& text) {
    std::wstring label;
    // 单个 & 在原生菜单中引入助记键，双写以保留用户输入的字面字符。
    for (wchar_t ch : wide(text)) {
        if (ch == L'&') {
            label += L'&';
        }
        label += ch;
    }
    return label;
}
} // namespace

std::size_t append_menu(Node& window, std::optional<std::size_t> parent, const std::string& text) {
    const auto label = menu_label(text);
    const auto handle = hwnd(window);
    if (!window.menu->native) {
        // 有外部扩展安装的菜单时拒绝覆盖，避免夺取该菜单的所有权。
        if (GetMenu(handle)) {
            throw UIError(Error::unsupported, "existing native menu");
        }
        window.menu->native = std::make_shared<WinMenus>();
    }
    auto& menus = menus_of(window);
    if (GetMenu(handle) != menus.root) {
        throw UIError(Error::destroyed, "native menu replaced");
    }
    const auto bounds = window.bounds;
    const auto index = menus.menus.size();
    NewMenu root(menus.root ? nullptr : CreateMenu(), DestroyMenu);
    NewMenu child(CreatePopupMenu(), DestroyMenu);
    if ((!menus.root && !root) || !child) {
        throw UIError(Error::creation_failed, "CreateMenu");
    }
    const auto target = parent ? menus.menus[*parent] : (root ? root.get() : menus.root);
    menus.menus.push_back(child.get());
    if (!AppendMenuW(target, MF_POPUP | MF_STRING, reinterpret_cast<UINT_PTR>(child.get()), label.c_str())) {
        menus.menus.pop_back();
        throw UIError(Error::native_failure, "AppendMenuW");
    }
    child.release();
    if (root) {
        if (!SetMenu(handle, root.get())) {
            menus.menus.pop_back();
            throw UIError(Error::native_failure, "SetMenu");
        }
        menus.root = root.release();
    }
    if (!parent) {
        // 原生菜单占用非客户区。记录安装前的内容大小，在外框中为菜单重新留出高度。
        try {
            if (!DrawMenuBar(handle)) {
                throw UIError(Error::native_failure, "DrawMenuBar");
            }
            set_bounds(window, bounds);
        } catch (...) {
            DeleteMenu(target, static_cast<UINT>(GetMenuItemCount(target) - 1), MF_BYPOSITION);
            menus.menus.pop_back();
            if (!index && SetMenu(handle, nullptr)) {
                DestroyMenu(menus.root);
                menus.root = nullptr;
            }
            throw;
        }
    }
    return index;
}

void append_menu_item(Node& window, std::size_t parent, std::size_t command, const std::string& text) {
    // WM_COMMAND 的低 16 位为命令号。拒绝截断，避免把点击送给另一个菜单项。
    if (command > UINT16_MAX) {
        throw UIError(Error::unsupported, "WM_COMMAND menu capacity");
    }
    const auto label = menu_label(text);
    const auto& menus = menus_of(window);
    if (GetMenu(hwnd(window)) != menus.root) {
        throw UIError(Error::destroyed, "native menu replaced");
    }
    if (!AppendMenuW(menus.menus[parent], MF_STRING, command, label.c_str())) {
        throw UIError(Error::native_failure, "AppendMenuW");
    }
}

void enable_menu_item(Node& window, std::size_t command, bool enabled) {
    const auto& menus = menus_of(window);
    if (GetMenu(hwnd(window)) != menus.root) {
        throw UIError(Error::destroyed, "native menu replaced");
    }
    const auto parent = window.menu->commands[command - 1].parent;
    const auto flags = MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED);
    if (EnableMenuItem(menus.menus[parent], static_cast<UINT>(command), flags) == -1) {
        throw UIError(Error::native_failure, "EnableMenuItem");
    }
}
} // namespace NinaUI::detail::platform
