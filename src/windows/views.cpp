#include "backend.h"
#include <nina/widgets/views.h>

namespace NinaUI::detail::platform {
LRESULT CALLBACK control_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

int view_value(Node& node) {
    if (node.kind == Kind::TabView) {
        return TabCtrl_GetCurSel(hwnd(node));
    }
    if (node.kind == Kind::TableView) {
        return ListView_GetNextItem(hwnd(node), -1, LVNI_SELECTED);
    }
    const auto item = TreeView_GetSelection(hwnd(node));
    if (!item) {
        return -1;
    }
    TVITEMW value{};
    value.mask = TVIF_PARAM;
    value.hItem = item;
    if (!SendMessageW(hwnd(node), TVM_GETITEMW, 0, reinterpret_cast<LPARAM>(&value))) {
        throw UIError(Error::native_failure, "tree selection");
    }
    return static_cast<int>(value.lParam);
}

void set_view_value(Node& node, int selected) {
    ViewUpdate guard(node);
    const auto native = hwnd(node);
    if (node.kind == Kind::TabView) {
        TabCtrl_SetCurSel(native, selected);
    } else if (node.kind == Kind::TableView) {
        ListView_SetItemState(native, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        if (selected >= 0) {
            ListView_SetItemState(native, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(native, selected, FALSE);
        }
    } else {
        auto item = selected < 0 ? nullptr : static_cast<HTREEITEM>(node.view->tree_handles.at(selected));
        TreeView_SelectItem(native, item);
        if (item) {
            TreeView_EnsureVisible(native, item);
        }
    }
    node.view->selected = selected;
    sync_tab_pages(node);
}

void update_view(Node& node) {
    ViewUpdate guard(node);
    const auto native = hwnd(node);
    auto& state = *node.view;
    // 先完成所有 UTF-8 转换，转换错误不会清空已有的原生内容。
    std::vector<std::wstring> texts;
    if (node.kind == Kind::TabView) {
        for (const auto& title : state.tabs) { texts.push_back(wide(title)); }
        TabCtrl_DeleteAllItems(native);
        for (std::size_t index = 0; index < texts.size(); ++index) {
            TCITEMW item{};
            item.mask = TCIF_TEXT;
            item.pszText = texts[index].data();
            if (SendMessageW(native, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item)) == -1) {
                throw UIError(Error::native_failure, "insert tab");
            }
        }
    } else if (node.kind == Kind::TableView) {
        for (const auto& column : state.columns) { texts.push_back(wide(column.title)); }
        for (const auto& row : state.rows) {
            for (const auto& cell : row) { texts.push_back(wide(cell)); }
        }
        ListView_DeleteAllItems(native);
        while (ListView_DeleteColumn(native, 0)) {}
        for (std::size_t index = 0; index < state.columns.size(); ++index) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT | LVCF_WIDTH;
            column.pszText = texts[index].data();
            column.cx = physical(state.columns[index].width, window_dpi(native));
            if (SendMessageW(native, LVM_INSERTCOLUMNW, index, reinterpret_cast<LPARAM>(&column)) == -1) {
                throw UIError(Error::native_failure, "insert column");
            }
        }
        std::size_t text_index = state.columns.size();
        for (std::size_t row = 0; row < state.rows.size(); ++row) {
            for (std::size_t col = 0; col < state.columns.size(); ++col) {
                LVITEMW item{};
                item.mask = LVIF_TEXT;
                item.iItem = static_cast<int>(row);
                item.iSubItem = static_cast<int>(col);
                item.pszText = texts[text_index++].data();
                const auto message = col == 0 ? LVM_INSERTITEMW : LVM_SETITEMW;
                const auto result = SendMessageW(native, message, 0, reinterpret_cast<LPARAM>(&item));
                if ((col == 0 && result == -1) || (col != 0 && !result)) {
                    throw UIError(Error::native_failure, "insert table cell");
                }
            }
        }
    } else {
        for (const auto& item : state.tree) { texts.push_back(wide(item.text)); }
        std::vector<void*> handles(state.tree.size());
        TreeView_DeleteAllItems(native);
        for (std::size_t index = 0; index < state.tree.size(); ++index) {
            const auto parent = state.tree[index].parent;
            TVINSERTSTRUCTW item{};
            item.hParent = parent < 0 ? TVI_ROOT : static_cast<HTREEITEM>(handles[parent]);
            item.hInsertAfter = TVI_LAST;
            item.item.mask = TVIF_TEXT | TVIF_PARAM;
            item.item.pszText = texts[index].data();
            item.item.lParam = static_cast<LPARAM>(index);
            const auto handle = reinterpret_cast<HTREEITEM>(SendMessageW(native, TVM_INSERTITEMW, 0,
                                                                          reinterpret_cast<LPARAM>(&item)));
            if (!handle) { throw UIError(Error::native_failure, "insert tree item"); }
            handles[index] = handle;
        }
        state.tree_handles = std::move(handles);
    }
    set_view_value(node, state.selected);
}

bool create_view_control(Node& node, const std::string&) {
    const wchar_t* class_name = nullptr;
    DWORD style = WS_CHILD | WS_TABSTOP;
    switch (node.kind) {
    case Kind::TabView: class_name = WC_TABCONTROLW; break;
    case Kind::TableView: class_name = WC_LISTVIEWW; style |= LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS; break;
    case Kind::TreeView: class_name = WC_TREEVIEWW; style |= TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS; break;
    default: return false;
    }
    const auto parent = require(node.parent);
    if (!node.view) { node.view = std::make_shared<ViewState>(); }
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES};
    if (!InitCommonControlsEx(&common)) { throw UIError(Error::creation_failed, "InitCommonControlsEx"); }
    if (!node.enabled) { style |= WS_DISABLED; }
    const auto native = CreateWindowExW(0, class_name, L"", style, 0, 0, 1, 1, hwnd(*parent),
                                       reinterpret_cast<HMENU>(node.token), GetModuleHandleW(nullptr), nullptr);
    if (!native) { throw UIError(Error::creation_failed, "create view"); }
    node.handle = native;
    try {
        if (!SetWindowSubclass(native, control_proc, 1, node.token)) {
            throw UIError(Error::creation_failed, "view subclass");
        }
        if (node.kind == Kind::TableView) {
            ListView_SetExtendedListViewStyle(native, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        }
        const auto dpi = window_dpi(hwnd(*parent));
        apply_font(node, dpi);
        position_control(node, node.bounds, dpi);
        update_view(node);
        ShowWindow(native, node.visible ? SW_SHOW : SW_HIDE);
    } catch (...) {
        DestroyWindow(native);
        node.handle = nullptr;
        throw;
    }
    return true;
}

LRESULT view_notification(Node& parent, LPARAM notification) {
    const auto* header = reinterpret_cast<NMHDR*>(notification);
    if (!header) { return 0; }
    // 不借用包装对象地址，原生句柄只在当前父窗口的存活节点中匹配。
    for (const auto& entry : nodes) {
        auto node = entry.second;
        if (node->parent != parent.token || node->handle != header->hwndFrom || !node->view ||
            node->updating || node->destroying) { continue; }
        const bool changed = (node->kind == Kind::TabView && header->code == TCN_SELCHANGE) ||
            (node->kind == Kind::TableView && header->code == LVN_ITEMCHANGED) ||
            (node->kind == Kind::TreeView && header->code == TVN_SELCHANGEDW);
        if (changed) {
            const auto selected = view_value(*node);
            if (selected != node->view->selected) {
                node->view->selected = selected;
                sync_tab_pages(*node);
                dispatch(node->token, Event::Change);
            }
        }
        return 0;
    }
    return 0;
}
} // namespace NinaUI::detail::platform
