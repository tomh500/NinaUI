#include "backend.h"
#include <windowsx.h>

namespace NinaUI::detail::platform {
extern LRESULT CALLBACK control_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR) noexcept;

bool create_chrome_control(Node& node, const std::string& text) {
    if (node.kind != Kind::Splitter && node.kind != Kind::Toolbar && node.kind != Kind::StatusBar) {
        return false;
    }
    const auto parent = require(node.parent);
    const wchar_t* name = L"STATIC";
    DWORD style = WS_CHILD | WS_TABSTOP | SS_NOTIFY | SS_ETCHEDFRAME;
    if (node.kind == Kind::Toolbar) {
        name = TOOLBARCLASSNAMEW;
        style = WS_CHILD | WS_TABSTOP | CCS_NORESIZE | CCS_NOPARENTALIGN | CCS_NODIVIDER | TBSTYLE_FLAT;
    } else if (node.kind == Kind::StatusBar) {
        name = STATUSCLASSNAMEW;
        style = WS_CHILD | CCS_NORESIZE | CCS_NOPARENTALIGN;
    }
    auto window = CreateWindowExW(0, name, L"", style, 0, 0, 1, 1, hwnd(*parent),
                                  reinterpret_cast<HMENU>(node.token), GetModuleHandleW(nullptr), nullptr);
    if (!window) { throw UIError(Error::creation_failed, "chrome control"); }
    node.handle = window;
    try {
        if (!SetWindowSubclass(window, control_proc, 1, node.token)) {
            throw UIError(Error::creation_failed, "chrome subclass");
        }
        apply_font(node, window_dpi(hwnd(*parent)));
        if (node.kind == Kind::Toolbar) {
            SendMessageW(window, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
            for (std::size_t i = 0; i < node.items.size(); ++i) {
                auto label = wide(node.items[i]);
                label.push_back(L'\0'); // TB_ADDSTRING 的字符串块以两个零结束。
                const auto index = SendMessageW(window, TB_ADDSTRINGW, 0, reinterpret_cast<LPARAM>(label.c_str()));
                if (index < 0) { throw UIError(Error::creation_failed, "toolbar string"); }
                TBBUTTON button{};
                button.iBitmap = I_IMAGENONE;
                button.idCommand = static_cast<int>(i + 1);
                button.fsState = TBSTATE_ENABLED;
                button.fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
                button.iString = index;
                if (!SendMessageW(window, TB_ADDBUTTONSW, 1, reinterpret_cast<LPARAM>(&button))) {
                    throw UIError(Error::creation_failed, "toolbar button");
                }
            }
        } else if (node.kind == Kind::StatusBar) {
            set_status_text(node, text);
        }
        position_control(node, node.bounds, window_dpi(hwnd(*parent)));
        EnableWindow(window, node.enabled);
        ShowWindow(window, node.visible ? SW_SHOWNOACTIVATE : SW_HIDE);
    } catch (...) {
        node.destroying = true;
        DestroyWindow(window);
        node.handle = nullptr;
        throw;
    }
    return true;
}

void set_status_text(Node& node, const std::string& text) {
    const auto label = wide(text);
    if (!SendMessageW(hwnd(node), SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(label.c_str()))) {
        throw UIError(Error::native_failure, "status text");
    }
    node.group = text;
}

void attach_context(Node&) {
    // 所有窗口和控件共用既有窗口过程，无需再叠加一套生命周期管理。
}

LRESULT chrome_message(Node& node, UINT message, WPARAM first, LPARAM second, bool& handled) {
    if (message == WM_CONTEXTMENU && node.context_menu) {
        POINT point{GET_X_LPARAM(second), GET_Y_LPARAM(second)};
        if (point.x == -1 && point.y == -1) {
            point = {8, 8};
        } else {
            ScreenToClient(hwnd(node), &point);
        }
        auto callback = node.context_menu;
        const auto dpi = window_dpi(hwnd(node));
        handled = true;
        callback({logical(point.x, dpi), logical(point.y, dpi)});
        return 0;
    }
    if (node.kind != Kind::Splitter || !node.split) { return 0; }
    if (message == WM_SETCURSOR) {
        const bool horizontal = node.split->options.axis == SplitAxis::Horizontal;
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(horizontal ? 32644 : 32645)));
        handled = true;
        return TRUE;
    }
    if (message == WM_LBUTTONDOWN) {
        const bool horizontal = node.split->options.axis == SplitAxis::Horizontal;
        node.split->drag_offset = logical(horizontal ? GET_X_LPARAM(second) : GET_Y_LPARAM(second),
                                          window_dpi(hwnd(node)));
        SetFocus(hwnd(node));
        SetCapture(hwnd(node));
        handled = true;
    } else if (message == WM_LBUTTONUP) {
        if (GetCapture() == hwnd(node)) { ReleaseCapture(); }
        handled = true;
    } else if (message == WM_MOUSEMOVE && GetCapture() == hwnd(node) && (first & MK_LBUTTON)) {
        POINT point{GET_X_LPARAM(second), GET_Y_LPARAM(second)};
        MapWindowPoints(hwnd(node), GetParent(hwnd(node)), &point, 1);
        const auto dpi = window_dpi(hwnd(node));
        const bool horizontal = node.split->options.axis == SplitAxis::Horizontal;
        move_split(node, logical(horizontal ? point.x : point.y, dpi) - node.split->drag_offset, true);
        handled = true;
    } else if (message == WM_KEYDOWN && (first == VK_LEFT || first == VK_RIGHT ||
                                        first == VK_UP || first == VK_DOWN)) {
        const int delta = first == VK_LEFT || first == VK_UP ? -8 : 8;
        move_split(node, node.split->position + delta, true);
        handled = true;
    } else if (message == WM_GETDLGCODE) {
        handled = true;
        return DLGC_WANTARROWS;
    }
    return 0;
}

std::optional<std::size_t> popup_context(Node& node, Point position, const std::vector<ContextAction>& actions) {
    if (actions.empty()) { return {}; }
    const auto native = CreatePopupMenu();
    if (!native) { throw UIError(Error::creation_failed, "CreatePopupMenu"); }
    const std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)> menu(native, DestroyMenu);
    for (std::size_t i = 0; i < actions.size(); ++i) {
        const auto text = wide(actions[i].text);
        const UINT flags = MF_STRING | (actions[i].enabled ? MF_ENABLED : MF_GRAYED);
        if (!AppendMenuW(native, flags, i + 1, text.c_str())) {
            throw UIError(Error::creation_failed, "context item");
        }
    }
    const auto dpi = window_dpi(hwnd(node));
    POINT point{physical(position.x, dpi), physical(position.y, dpi)};
    if (!ClientToScreen(hwnd(node), &point)) { throw UIError(Error::native_failure, "context position"); }
    const auto selected = TrackPopupMenuEx(native, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                           point.x, point.y, hwnd(node), nullptr);
    return selected ? std::optional<std::size_t>(selected - 1) : std::nullopt;
}
} // namespace NinaUI::detail::platform
