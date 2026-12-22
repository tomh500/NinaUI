#include "backend.h"

namespace NinaUI::detail::platform {

int get_value(Node& node) {
    if (node.kind == Kind::TabView || node.kind == Kind::TableView || node.kind == Kind::TreeView) {
        return view_value(node);
    }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { return extra_value(node); }
    const auto window = hwnd(node);
    switch (node.kind) {
    case Kind::CheckBox:
    case Kind::RadioButton:
        return SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED;
    case Kind::ComboBox:
        return static_cast<int>(SendMessageW(window, CB_GETCURSEL, 0, 0));
    case Kind::ListBox:
        return static_cast<int>(SendMessageW(window, LB_GETCURSEL, 0, 0));
    case Kind::Slider:
        return static_cast<int>(SendMessageW(window, TBM_GETPOS, 0, 0));
    case Kind::ProgressBar:
        return static_cast<int>(SendMessageW(window, PBM_GETPOS, 0, 0));
    default:
        throw UIError(Error::unsupported, "get_value");
    }
}

void set_value(Node& node, int value) {
    if (node.kind == Kind::TabView || node.kind == Kind::TableView || node.kind == Kind::TreeView) {
        select_view(node, value);
        return;
    }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { set_extra_value(node, value); return; }
    const auto window = hwnd(node);
    switch (node.kind) {
    case Kind::RadioButton:
        // 原生 BS_AUTORADIOBUTTON 按窗口 Z 顺序分组，无法表达任意命名组。
        // 手动处理同一父窗口内组名相同的兄弟控件，使创建顺序不影响互斥行为。
        if (value) {
            for (const auto& entry : nodes) {
                const auto& peer = *entry.second;
                if (peer.kind == Kind::RadioButton && peer.parent == node.parent &&
                    peer.token != node.token && peer.group == node.group && !peer.destroying) {
                    SendMessageW(hwnd(peer), BM_SETCHECK, BST_UNCHECKED, 0);
                }
            }
        }
        [[fallthrough]];
    case Kind::CheckBox:
        SendMessageW(window, BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
        break;
    case Kind::ListBox:
    case Kind::ComboBox: {
        // -1 代表主动取消选择，此时两种控件都返回 -1，不能误报为设置失败。
        const UINT command = node.kind == Kind::ListBox ? LB_SETCURSEL : CB_SETCURSEL;
        if (SendMessageW(window, command, static_cast<WPARAM>(value), 0) < 0 && value != -1) {
            throw UIError(Error::invalid_argument, "set_value");
        }
        break;
    }
    case Kind::Slider:
        SendMessageW(window, TBM_SETPOS, TRUE, value);
        break;
    case Kind::ProgressBar:
        SendMessageW(window, PBM_SETPOS, static_cast<WPARAM>(value), 0);
        break;
    default:
        throw UIError(Error::unsupported, "set_value");
    }
}

void replace_items(Node& node, const std::vector<std::string>& items, int selected) {
    const bool combo = node.kind == Kind::ComboBox;
    const auto window = hwnd(node);
    const auto insert = combo ? CB_INSERTSTRING : LB_INSERTSTRING;
    const auto remove = combo ? CB_DELETESTRING : LB_DELETESTRING;
    const auto previous = get_value(node);
    const auto top = SendMessageW(window, combo ? CB_GETTOPINDEX : LB_GETTOPINDEX, 0, 0);
    // 只改动不同的区间。先插入再删除，转换失败或系统内存不足时可撤回新项。
    std::size_t begin = 0;
    while (begin < items.size() && begin < node.items.size() && items[begin] == node.items[begin]) {
        ++begin;
    }
    auto end = items.size();
    auto old_end = node.items.size();
    while (end > begin && old_end > begin && items[end - 1] == node.items[old_end - 1]) {
        --end;
        --old_end;
    }
    auto index = begin;
    try {
        for (; index < end; ++index) {
            const auto text = wide(items[index]);
            if (SendMessageW(window, insert, index, reinterpret_cast<LPARAM>(text.c_str())) < 0) {
                throw UIError(Error::native_failure, "insert item");
            }
        }
    } catch (...) {
        while (index > begin) {
            SendMessageW(window, remove, --index, 0);
        }
        set_value(node, previous);
        throw;
    }
    for (auto i = begin; i < old_end; ++i) {
        SendMessageW(window, remove, end, 0);
    }
    set_value(node, selected);
    if (top >= 0 && static_cast<std::size_t>(top) < items.size()) {
        SendMessageW(window, combo ? CB_SETTOPINDEX : LB_SETTOPINDEX, top, 0);
    }
}

std::wstring control_text(const Node& node, const std::string& text) {
    auto converted = wide(text);
    if (node.kind != Kind::TextBox || !node.multiline) {
        return converted;
    }
    // EDIT 使用 CRLF 表示换行。接受单独的 LF，原有 CRLF 不再重复插入 CR。
    std::wstring native;
    for (const auto ch : converted) {
        if (ch == L'\n' && (native.empty() || native.back() != L'\r')) {
            native += L'\r';
        }
        native += ch;
    }
    return native;
}

void set_text(Node& node, const std::string& text) {
    if (node.kind == Kind::StatusBar) { set_status_text(node, text); return; }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { set_extra_text(node, text); return; }
    if (node.kind == Kind::ComboBox || node.kind == Kind::ListBox) {
        const auto match = std::find(node.items.begin(), node.items.end(), text);
        if (match == node.items.end()) {
            throw UIError(Error::invalid_argument, "set_text");
        }
        set_value(node, static_cast<int>(match - node.items.begin()));
        return;
    }
    if (node.kind == Kind::ProgressBar || node.kind == Kind::Slider) {
        throw UIError(Error::unsupported, "set_text");
    }
    if (!SetWindowTextW(hwnd(node), control_text(node, text).c_str())) {
        throw UIError(Error::native_failure, "SetWindowTextW");
    }
}

std::string get_text(Node& node) {
    if (node.kind == Kind::StatusBar) { return node.group; }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { return extra_text(node); }
    if (node.kind == Kind::ComboBox || node.kind == Kind::ListBox) {
        const int index = get_value(node);
        if (index < 0) {
            return {};
        }
        if (static_cast<std::size_t>(index) >= node.items.size()) {
            throw UIError(Error::native_failure, "get_text");
        }
        return node.items[index];
    }
    if (node.kind == Kind::ProgressBar || node.kind == Kind::Slider) {
        throw UIError(Error::unsupported, "get_text");
    }
    SetLastError(ERROR_SUCCESS);
    const int length = GetWindowTextLengthW(hwnd(node));
    if (length == 0 && GetLastError() != ERROR_SUCCESS) {
        throw UIError(Error::native_failure, "GetWindowTextLengthW");
    }
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    SetLastError(ERROR_SUCCESS);
    const int count = GetWindowTextW(hwnd(node), text.data(), length + 1);
    if (!count && GetLastError() != ERROR_SUCCESS) {
        throw UIError(Error::native_failure, "GetWindowTextW");
    }
    text.resize(count);
    if (node.kind == Kind::TextBox && node.multiline) {
        std::size_t output = 0;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') {
                continue;
            }
            text[output++] = text[i];
        }
        text.resize(output);
    }
    return utf8(text);
}

namespace {
Rect control_pixels(const Node& node, Rect bounds, unsigned dpi) {
    if (!dpi || dpi > INT_MAX) {
        throw UIError(Error::invalid_argument, "control DPI");
    }
    // 先换算公共边界，再由两条边相减。若分别缩放左边和宽度，在 125% 等
    // 比例下相邻控件可能重叠或留缝。坐标与尺寸相加前就要提升到 64 位。
    const auto edge = [dpi](std::int64_t value) {
        const auto scaled = value * dpi;
        return (scaled + (scaled < 0 ? -48 : 48)) / 96;
    };
    const auto x = edge(bounds.position.x);
    const auto y = edge(bounds.position.y);
    const auto width = edge(std::int64_t{bounds.position.x} + bounds.size.width) - x;
    auto height = edge(std::int64_t{bounds.position.y} + bounds.size.height) - y;
    if (node.drop_down_rows) {
        // 选择区和列表项分别测量。总高度还包含列表上下边框，不能把行数当作 DIP。
        const auto row = SendMessageW(hwnd(node), CB_GETITEMHEIGHT, 0, 0);
        if (row <= 0 || row > UINT16_MAX || height > UINT16_MAX) {
            throw UIError(Error::invalid_argument, "drop_down_rows");
        }
        height += row * node.drop_down_rows + 2 * GetSystemMetrics(SM_CYBORDER);
    } else if (node.kind == Kind::ComboBox) {
        // Win32 的下拉框总高度包含弹出列表，收起时的高度则由原生控件按字体决定。
        height += edge(160);
    }
    // SetWindowPos 对超出范围的子窗口坐标和尺寸会静默截断，成功返回也无法
    // 证明缓存与实际命中区域一致。只在 Win32 适配层校验换算后的物理像素。
    if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX ||
        width <= 0 || width > UINT16_MAX || height <= 0 || height > UINT16_MAX) {
        throw UIError(Error::invalid_argument, "control bounds");
    }
    return {{static_cast<int>(x), static_cast<int>(y)}, {static_cast<int>(width), static_cast<int>(height)}};
}
} // namespace

void validate_control_bounds(const Node& child, Rect bounds, unsigned dpi) {
    (void)control_pixels(child, bounds, dpi);
}

void position_control(Node& node, Rect bounds, unsigned dpi, bool scrolling) {
    auto pixels = control_pixels(node, bounds, dpi);
    if (!scrolling && node.drop_down_rows) {
        // 折叠区的原生边距随主题变化。以当前外框减选择区得到实际差值，避免硬编码边框。
        RECT outer{};
        const auto window = hwnd(node);
        const auto field = SendMessageW(window, CB_GETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
        const auto row = SendMessageW(window, CB_GETITEMHEIGHT, 0, 0);
        if (field <= 0 || !GetWindowRect(window, &outer)) {
            throw UIError(Error::native_failure, "combo metrics");
        }
        const auto border = (std::max<LRESULT>)(0, outer.bottom - outer.top - field);
        const auto collapsed = pixels.size.height - row * node.drop_down_rows - 2 * GetSystemMetrics(SM_CYBORDER);
        const auto desired = (std::max)(row, collapsed - border);
        if (desired != field && SendMessageW(window, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), desired) == CB_ERR) {
            throw UIError(Error::native_failure, "CB_SETITEMHEIGHT");
        }
        pixels.size.height += static_cast<int>(desired + border - collapsed);
    }
    if (auto parent = find(node.parent); parent && parent->scrollable) {
        // 所有子窗口减去同一个物理偏移，保持分数 DPI 下相邻控件的公共边界。
        const auto shift = (std::int64_t{scroll_offset(*parent)} * dpi + 48) / 96;
        pixels.position.y = static_cast<int>((std::max<std::int64_t>)(INT16_MIN, pixels.position.y - shift));
    }
    UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
    if (scrolling) {
        // 滚动只改变位置。避免系统在相邻控件移动时复制尚未刷新的像素。
        flags |= SWP_NOSIZE | SWP_NOCOPYBITS | SWP_NOREDRAW;
    }
    if (!SetWindowPos(hwnd(node), nullptr, pixels.position.x, pixels.position.y,
                      pixels.size.width, pixels.size.height, flags)) {
        throw UIError(Error::native_failure, "SetWindowPos");
    }
}

// 给系统控件增加销毁通知，保留原生窗口过程处理绘制、辅助功能与键盘输入。
// 不覆盖控件自己的 GWLP_USERDATA，避免破坏第三方扩展及通用控件使用的内部数据。
LRESULT CALLBACK control_proc(HWND window, UINT msg, WPARAM first, LPARAM second,
                                     UINT_PTR id, DWORD_PTR token) noexcept {
    if (msg != WM_NCDESTROY) {
        try {
            auto node = find(token);
            if (node && !node->destroying && hwnd(*node) == window) {
                bool handled = false;
                const auto result = chrome_message(*node, msg, first, second, handled);
                if (handled) { return result; }
            }
            if (msg == WM_SETFOCUS && node && !node->destroying && hwnd(*node) == window) {
                reveal_control(*node);
                if (node->destroying || hwnd(*node) != window) {
                    return 0;
                }
            }
            if (node && !node->destroying && node->button_paint && hwnd(*node) == window) {
                return button_message(*node, msg, first, second);
            }
            if (node && !node->destroying && node->control_paint && hwnd(*node) == window) {
                return control_paint_message(*node, msg, first, second);
            }
        } catch (...) {
            capture_exception();
            return 0;
        }
        return DefSubclassProc(window, msg, first, second);
    }
    RemoveWindowSubclass(window, control_proc, id);
    const auto node = find(token);
    const auto result = DefSubclassProc(window, msg, first, second);
    if (node && hwnd(*node) == window) {
        node->handle = nullptr;
        node->data.reset();
        if (!node->destroying) {
            lost(token);
        }
    }
    return result;
}

void route_control(std::uint64_t parent, HWND window, UINT msg, WPARAM first) {
    DWORD_PTR token = 0;
    if (!GetWindowSubclass(window, control_proc, 1, &token)) {
        return;
    }
    const auto node = find(token);
    if (!node || node->destroying || node->updating || node->parent != parent || hwnd(*node) != window) {
        return;
    }
    if (msg == WM_HSCROLL) {
        // TB_ENDTRACK 仅表示拖动过程结束，最后的实际值已由之前的位置消息通知。
        if (node->kind == Kind::Slider && LOWORD(first) != TB_ENDTRACK) {
            dispatch(token, Event::Change);
        }
        return;
    }
    const auto code = HIWORD(first);
    if (node->kind == Kind::Toolbar && code == 0 && LOWORD(first) && LOWORD(first) <= node->items.size()) {
        node->selection = LOWORD(first) - 1;
        dispatch(node->token, Event::Change);
        return;
    }
    if (node->kind == Kind::Switch || node->kind == Kind::NumberBox || node->kind == Kind::RichText) {
        extra_command(*node, code);
        return;
    }
    if ((node->kind == Kind::TextBox && code == EN_CHANGE) ||
        (node->kind == Kind::ComboBox && code == CBN_SELCHANGE) ||
        (node->kind == Kind::ListBox && code == LBN_SELCHANGE)) {
        dispatch(token, Event::Change);
        return;
    }
    if (code == BN_CLICKED && (node->kind == Kind::Button || node->kind == Kind::Label ||
                               node->kind == Kind::CheckBox || node->kind == Kind::RadioButton)) {
        if (node->kind == Kind::RadioButton && !get_value(*node)) {
            set_value(*node, 1);
            dispatch(token, Event::Change);
        } else if (node->kind == Kind::CheckBox) {
            dispatch(token, Event::Change);
        }
        // Change 回调可能销毁控件乃至整个窗口。只传递原序号，避免使用失效的 HWND。
        if (find(token)) {
            dispatch(token, Event::Click);
        }
    }
}

void create_control(Node& node, const std::string& text) {
    if (create_view_control(node, text) || create_extra_control(node, text) || create_chrome_control(node, text)) {
        return;
    }
    const auto parent = find(node.parent);
    if (!parent || !parent->handle || parent->destroying) {
        throw UIError(Error::invalid_object, "create_control");
    }
    const wchar_t* class_name = L"BUTTON";
    DWORD style = WS_CHILD | WS_TABSTOP;
    DWORD extended = 0;
    switch (node.kind) {
    case Kind::Button:
        style |= BS_PUSHBUTTON;
        break;
    case Kind::Label:
        class_name = L"STATIC";
        style = WS_CHILD | SS_NOTIFY | SS_LEFT | SS_NOPREFIX;
        break;
    case Kind::TextBox:
        class_name = L"EDIT";
        style |= node.multiline ? ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL
                                : ES_AUTOHSCROLL;
        extended = WS_EX_CLIENTEDGE;
        break;
    case Kind::CheckBox:
        style |= BS_AUTOCHECKBOX;
        break;
    case Kind::RadioButton:
        style |= BS_RADIOBUTTON;
        break;
    case Kind::ComboBox:
        class_name = L"COMBOBOX";
        style |= CBS_DROPDOWNLIST | WS_VSCROLL;
        if (node.drop_down_rows) {
            style |= CBS_NOINTEGRALHEIGHT;
        }
        break;
    case Kind::ListBox:
        class_name = L"LISTBOX";
        style |= LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL;
        extended = WS_EX_CLIENTEDGE;
        break;
    case Kind::Slider:
        class_name = TRACKBAR_CLASSW;
        style |= TBS_HORZ;
        break;
    case Kind::ProgressBar:
        class_name = PROGRESS_CLASSW;
        style = WS_CHILD;
        break;
    default:
        throw UIError(Error::unsupported, "create_control");
    }
    if (!node.enabled) {
        style |= WS_DISABLED;
    }
    const auto label = control_text(node, text);
    const auto native = CreateWindowExW(extended, class_name, label.c_str(), style, 0, 0, 1, 1,
                                        hwnd(*parent), reinterpret_cast<HMENU>(node.token),
                                        GetModuleHandleW(nullptr), nullptr);
    if (!native) {
        throw UIError(Error::creation_failed, "CreateWindowExW(control)");
    }
    node.handle = native;
    try {
        if (!SetWindowSubclass(native, control_proc, 1, node.token)) {
            throw UIError(Error::creation_failed, "SetWindowSubclass");
        }
        const auto dpi = window_dpi(hwnd(*parent));
        if (parent->control_theme) {
            apply_control_theme(node, true);
        }
        apply_font(node, dpi);
        position_control(node, node.bounds, dpi);
        if (node.kind == Kind::ComboBox || node.kind == Kind::ListBox) {
            const UINT command = node.kind == Kind::ComboBox ? CB_ADDSTRING : LB_ADDSTRING;
            for (const auto& item : node.items) {
                const auto content = wide(item);
                if (SendMessageW(native, command, 0, reinterpret_cast<LPARAM>(content.c_str())) < 0) {
                    throw UIError(Error::creation_failed, "add item");
                }
            }
            set_value(node, -1);
        } else if (node.kind == Kind::Slider) {
            // 分别设置上下限，避免 TBM_SETRANGE 将两个数截断为 16 位。
            SendMessageW(native, TBM_SETRANGEMIN, FALSE, node.minimum);
            SendMessageW(native, TBM_SETRANGEMAX, FALSE, node.maximum);
            set_value(node, node.minimum);
        } else if (node.kind == Kind::ProgressBar) {
            SendMessageW(native, PBM_SETRANGE32, static_cast<WPARAM>(node.minimum), node.maximum);
            set_value(node, node.minimum);
        }
        if (node.visible) {
            ShowWindow(native, SW_SHOWNOACTIVATE);
        }
    } catch (...) {
        node.destroying = true;
        DestroyWindow(native);
        node.handle = nullptr;
        node.data.reset();
        throw;
    }
}

} // namespace NinaUI::detail::platform
