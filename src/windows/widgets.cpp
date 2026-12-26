#include "backend.h"
#include <nina/widgets/extras.h>
#include <richedit.h>
#include <cerrno>
#include <cstdlib>
#include <cwchar>
#include <limits>

namespace NinaUI::detail {
struct ExtraState {
    HWND spin = nullptr;
    HWND tooltip = nullptr;
    HMODULE rich_module = nullptr;
    std::wstring tooltip_text;
    std::wstring display_text;
    ~ExtraState() {
        // HWND 均由其所属控件销毁，DLL 必须在原生富文本窗口释放后卸载。
        if (rich_module) {
            FreeLibrary(rich_module);
        }
    }
};
}
namespace NinaUI::detail::platform {
LRESULT CALLBACK control_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR) noexcept;
namespace {
struct QuietUpdate {
    Node& node;
    bool previous;
    explicit QuietUpdate(Node& value) : node(value), previous(value.updating) { node.updating = true; }
    ~QuietUpdate() { node.updating = previous; }
};

std::shared_ptr<ExtraState> state(Node& node) {
    if (!node.extra) {
        node.extra = std::make_shared<ExtraState>();
    }
    return node.extra;
}

// Tooltip 的原生 owner 可能先于目标的 WM_NCDESTROY 自动释放它。
// 在 tooltip 自身销毁时清空记录，避免稍后误用已被系统复用的 HWND。
LRESULT CALLBACK tooltip_proc(HWND window, UINT message, WPARAM first, LPARAM second,
                              UINT_PTR id, DWORD_PTR token) noexcept {
    if (message == WM_NCDESTROY) {
        if (auto node = find(token); node && node->extra && node->extra->tooltip == window) {
            node->extra->tooltip = nullptr;
        }
        RemoveWindowSubclass(window, tooltip_proc, id);
    }
    return DefSubclassProc(window, message, first, second);
}

// 列使用原生客户区的物理宽度，自动扣除边框和可见的滚动条。
void fit_virtual_list_column(HWND window) noexcept {
    RECT client{};
    if (GetClientRect(window, &client)) {
        const int width = client.right - client.left;
        if (ListView_GetColumnWidth(window, 0) != width) {
            ListView_SetColumnWidth(window, 0, width);
        }
    }
}

LRESULT CALLBACK extra_proc(HWND window, UINT message, WPARAM first, LPARAM second,
                            UINT_PTR id, DWORD_PTR token) noexcept {
    try {
        auto node = find(token);
        if (node && node->kind == Kind::VirtualList &&
            (message == WM_SIZE || message == WM_DPICHANGED_AFTERPARENT)) {
            // 先让 ListView 完成原生布局，再读取实际客户区。
            const auto result = DefSubclassProc(window, message, first, second);
            if (!node->destroying && hwnd(*node) == window) {
                fit_virtual_list_column(window);
            }
            return result;
        }
        if (node && node->extra) {
            auto saved = node->extra;
            if (message == WM_SIZE && saved->spin) {
                const int width = physical(20, window_dpi(window));
                SendMessageW(window, EM_SETMARGINS, EC_RIGHTMARGIN, MAKELPARAM(0, width));
                MoveWindow(saved->spin, (std::max)(0, static_cast<int>(LOWORD(second)) - width), 0,
                           width, HIWORD(second), TRUE);
            }
            if (message == WM_NCDESTROY) {
                if (saved->tooltip) {
                    DestroyWindow(std::exchange(saved->tooltip, nullptr));
                }
                saved->spin = nullptr;
                RemoveWindowSubclass(window, extra_proc, id);
            }
        }
    } catch (...) {
        capture_exception();
    }
    return DefSubclassProc(window, message, first, second);
}

void attach_extra(Node& node) {
    if (!SetWindowSubclass(hwnd(node), extra_proc, 2, node.token)) {
        throw UIError(Error::creation_failed, "extra subclass");
    }
}

std::wstring text_of(HWND window) {
    SetLastError(ERROR_SUCCESS);
    const auto length = GetWindowTextLengthW(window);
    if ((!length && GetLastError() != ERROR_SUCCESS) || length == INT_MAX) {
        throw UIError(Error::native_failure, "GetWindowTextLengthW");
    }
    std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
    SetLastError(ERROR_SUCCESS);
    const int copied = GetWindowTextW(window, value.data(), length + 1);
    if (!copied && GetLastError() != ERROR_SUCCESS) {
        throw UIError(Error::native_failure, "GetWindowTextW");
    }
    value.resize(copied);
    return value;
}

bool extra_kind(Kind kind) {
    return kind == Kind::Switch || kind == Kind::NumberBox || kind == Kind::RichText ||
        kind == Kind::VirtualList || kind == Kind::DatePicker;
}
} // namespace

bool create_extra_control(Node& node, const std::string& text) {
    if (!extra_kind(node.kind)) {
        return false;
    }
    INITCOMMONCONTROLSEX classes{sizeof(INITCOMMONCONTROLSEX), ICC_DATE_CLASSES | ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS};
    if (!InitCommonControlsEx(&classes)) {
        throw UIError(Error::creation_failed, "extra common controls");
    }
    auto parent = require(node.parent);
    auto saved = state(node);
    DWORD flags = WS_CHILD | WS_TABSTOP;
    DWORD extended = 0;
    const wchar_t* class_name = L"BUTTON";
    switch (node.kind) {
    case Kind::Switch:
        flags |= BS_AUTOCHECKBOX | BS_PUSHLIKE;
        break;
    case Kind::NumberBox:
        if (node.minimum >= node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox range");
        }
        class_name = L"EDIT";
        extended = WS_EX_CLIENTEDGE;
        flags |= ES_AUTOHSCROLL;
        break;
    case Kind::RichText:
        saved->rich_module = LoadLibraryW(L"Msftedit.dll");
        if (!saved->rich_module) {
            throw UIError(Error::creation_failed, "Msftedit.dll");
        }
        class_name = MSFTEDIT_CLASS;
        flags |= ES_MULTILINE | ES_WANTRETURN | WS_VSCROLL | ES_AUTOVSCROLL;
        extended = WS_EX_CLIENTEDGE;
        break;
    case Kind::VirtualList:
        class_name = WC_LISTVIEWW;
        flags |= LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_NOCOLUMNHEADER | WS_VSCROLL;
        extended = WS_EX_CLIENTEDGE;
        break;
    case Kind::DatePicker:
        class_name = DATETIMEPICK_CLASSW;
        flags |= DTS_SHORTDATEFORMAT;
        break;
    default:
        return false;
    }
    const auto label = wide(text);
    const auto native = CreateWindowExW(extended, class_name, label.c_str(), flags, 0, 0, 1, 1,
        hwnd(*parent), reinterpret_cast<HMENU>(node.token), GetModuleHandleW(nullptr), nullptr);
    if (!native) {
        throw UIError(Error::creation_failed, "create extra control");
    }
    node.handle = native;
    try {
        if (!SetWindowSubclass(native, control_proc, 1, node.token)) {
            throw UIError(Error::creation_failed, "control subclass");
        }
        attach_extra(node);
        if (node.kind == Kind::NumberBox) {
            saved->spin = CreateWindowExW(0, UPDOWN_CLASSW, nullptr,
                WS_CHILD | WS_VISIBLE | UDS_ARROWKEYS | UDS_SETBUDDYINT | UDS_NOTHOUSANDS,
                0, 0, 1, 1, native, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!saved->spin) {
                throw UIError(Error::creation_failed, "NumberBox up-down");
            }
            SendMessageW(saved->spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(native), 0);
            SendMessageW(saved->spin, UDM_SETRANGE32, node.minimum, node.maximum);
            SendMessageW(saved->spin, UDM_SETPOS32, 0, node.minimum);
            if (!text.empty()) {
                set_extra_text(node, text);
            }
        } else if (node.kind == Kind::VirtualList) {
            LVCOLUMNW column{};
            column.mask = LVCF_WIDTH;
            if (SendMessageW(native, LVM_INSERTCOLUMNW, 0, reinterpret_cast<LPARAM>(&column)) < 0) {
                throw UIError(Error::creation_failed, "VirtualList column");
            }
            update_extra(node);
        } else if (node.kind == Kind::RichText) {
            SendMessageW(native, EM_SETEVENTMASK, 0, ENM_CHANGE);
        }
        const auto dpi = window_dpi(hwnd(*parent));
        apply_font(node, dpi);
        position_control(node, node.bounds, dpi);
        EnableWindow(native, node.enabled);
        ShowWindow(native, node.visible ? SW_SHOWNOACTIVATE : SW_HIDE);
    } catch (...) {
        node.destroying = true;
        DestroyWindow(native);
        node.handle = nullptr;
        throw;
    }
    return true;
}

int extra_value(Node& node) {
    if (node.kind == Kind::Switch) {
        return SendMessageW(hwnd(node), BM_GETCHECK, 0, 0) == BST_CHECKED;
    }
    if (node.kind == Kind::NumberBox) {
        const auto value = text_of(hwnd(node));
        wchar_t* end = nullptr;
        errno = 0;
        const auto number = std::wcstoll(value.c_str(), &end, 10);
        if (value.empty() || *end || errno == ERANGE || number < node.minimum || number > node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox incomplete input");
        }
        return static_cast<int>(number);
    }
    if (node.kind == Kind::VirtualList) {
        return static_cast<int>(SendMessageW(hwnd(node), LVM_GETNEXTITEM, static_cast<WPARAM>(-1), LVNI_SELECTED));
    }
    if (node.kind == Kind::DatePicker) {
        SYSTEMTIME date{};
        if (SendMessageW(hwnd(node), DTM_GETSYSTEMTIME, 0, reinterpret_cast<LPARAM>(&date)) != GDT_VALID) {
            throw UIError(Error::native_failure, "DatePicker date");
        }
        return date.wYear * 10000 + date.wMonth * 100 + date.wDay;
    }
    throw UIError(Error::unsupported, "extra_value");
}

void set_extra_value(Node& node, int value) {
    QuietUpdate quiet(node);
    if (node.kind == Kind::Switch) {
        if (value != 0 && value != 1) {
            throw UIError(Error::invalid_argument, "Switch value");
        }
        SendMessageW(hwnd(node), BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
    } else if (node.kind == Kind::NumberBox) {
        if (value < node.minimum || value > node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox value");
        }
        SendMessageW(node.extra->spin, UDM_SETPOS32, 0, value);
    } else if (node.kind == Kind::VirtualList) {
        if (value < -1 || value >= static_cast<int>(node.items.size())) {
            throw UIError(Error::invalid_argument, "VirtualList selection");
        }
        LVITEMW item{};
        item.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
        SendMessageW(hwnd(node), LVM_SETITEMSTATE, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(&item));
        if (value >= 0) {
            item.state = LVIS_SELECTED | LVIS_FOCUSED;
            SendMessageW(hwnd(node), LVM_SETITEMSTATE, value, reinterpret_cast<LPARAM>(&item));
            SendMessageW(hwnd(node), LVM_ENSUREVISIBLE, value, FALSE);
        }
    } else if (node.kind == Kind::DatePicker) {
        SYSTEMTIME date{};
        date.wYear = static_cast<WORD>(value / 10000);
        date.wMonth = static_cast<WORD>(value / 100 % 100);
        date.wDay = static_cast<WORD>(value % 100);
        FILETIME converted{};
        if (value < 16010101 || value > 99991231 || !SystemTimeToFileTime(&date, &converted) ||
            !SendMessageW(hwnd(node), DTM_SETSYSTEMTIME, GDT_VALID, reinterpret_cast<LPARAM>(&date))) {
            throw UIError(Error::invalid_argument, "DatePicker date");
        }
    } else {
        throw UIError(Error::unsupported, "set_extra_value");
    }
}

std::string extra_text(Node& node) {
    if (node.kind == Kind::VirtualList) {
        const int selected = extra_value(node);
        return selected < 0 ? std::string{} : node.items[selected];
    }
    if (node.kind == Kind::RichText) {
        GETTEXTLENGTHEX length_options{GTL_NUMCHARS | GTL_PRECISE, 1200};
        const auto length = SendMessageW(hwnd(node), EM_GETTEXTLENGTHEX,
            reinterpret_cast<WPARAM>(&length_options), 0);
        if (length < 0 || static_cast<unsigned long long>(length) >= (std::numeric_limits<DWORD>::max)() / sizeof(wchar_t)) {
            throw UIError(Error::native_failure, "RichText length");
        }
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        GETTEXTEX options{};
        options.cb = static_cast<DWORD>(text.size() * sizeof(wchar_t));
        options.flags = GT_RAWTEXT;
        options.codepage = 1200;
        const auto copied = SendMessageW(hwnd(node), EM_GETTEXTEX,
            reinterpret_cast<WPARAM>(&options), reinterpret_cast<LPARAM>(text.data()));
        if (copied < 0 || copied > length) {
            throw UIError(Error::native_failure, "RichText text");
        }
        text.resize(static_cast<std::size_t>(copied));
        // RichEdit 原生位置按 UTF-16 和单个 CR 计数。公开文本使用 LF，
        // 保持每个换行一个码元，避免 WM_GETTEXT 的 CRLF 扩展破坏样式索引。
        std::replace(text.begin(), text.end(), L'\r', L'\n');
        return utf8(text);
    }
    return utf8(text_of(hwnd(node)));
}

void set_extra_text(Node& node, const std::string& text) {
    QuietUpdate quiet(node);
    if (node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) {
        throw UIError(Error::unsupported, "set_extra_text");
    }
    const auto converted = wide(text);
    if (node.kind == Kind::NumberBox) {
        wchar_t* end = nullptr;
        errno = 0;
        auto number = std::wcstoll(converted.c_str(), &end, 10);
        if (converted.empty() || *end || errno == ERANGE || number < node.minimum || number > node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox text");
        }
        set_extra_value(node, static_cast<int>(number));
        return;
    }
    if (!SetWindowTextW(hwnd(node), converted.c_str())) {
        throw UIError(Error::native_failure, "extra text");
    }
}

void update_extra(Node& node) {
    if (node.kind != Kind::VirtualList || node.items.size() > INT_MAX) {
        throw UIError(Error::invalid_argument, "update_extra");
    }
    // 先验证所有 UTF-8，避免 owner-data 回调在绘制过程中才遇到坏字符串。
    for (const auto& item : node.items) {
        (void)wide(item);
    }
    QuietUpdate quiet(node);
    set_extra_value(node, -1);
    if (!SendMessageW(hwnd(node), LVM_SETITEMCOUNT, node.items.size(), 0)) {
        throw UIError(Error::native_failure, "VirtualList item count");
    }
    fit_virtual_list_column(hwnd(node));
    InvalidateRect(hwnd(node), nullptr, TRUE);
}

void set_tooltip(Node& node, const std::string& text) {
    auto converted = wide(text);
    auto saved = state(node);
    if (!saved->tooltip && !text.empty()) {
        attach_extra(node);
        saved->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
            CW_USEDEFAULT, CW_USEDEFAULT, hwnd(node), nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!saved->tooltip) {
            throw UIError(Error::creation_failed, "tooltip");
        }
        if (!SetWindowSubclass(saved->tooltip, tooltip_proc, 3, node.token)) {
            DestroyWindow(std::exchange(saved->tooltip, nullptr));
            throw UIError(Error::creation_failed, "tooltip subclass");
        }
        saved->tooltip_text = std::move(converted);
        TOOLINFOW info{sizeof(TOOLINFOW)};
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = hwnd(node);
        info.uId = reinterpret_cast<UINT_PTR>(hwnd(node));
        info.lpszText = saved->tooltip_text.data();
        if (!SendMessageW(saved->tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info))) {
            DestroyWindow(std::exchange(saved->tooltip, nullptr));
            throw UIError(Error::creation_failed, "tooltip tool");
        }
    } else if (saved->tooltip) {
        saved->tooltip_text = std::move(converted);
        TOOLINFOW info{sizeof(TOOLINFOW)};
        info.hwnd = hwnd(node);
        info.uId = reinterpret_cast<UINT_PTR>(hwnd(node));
        info.lpszText = saved->tooltip_text.data();
        SendMessageW(saved->tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&info));
        SendMessageW(saved->tooltip, TTM_ACTIVATE, !text.empty(), 0);
    }
}

void style_rich_text(Node& node, const TextSpan& span) {
    if (node.kind != Kind::RichText || span.foreground.alpha != 255) {
        throw UIError(Error::invalid_argument, "RichText style");
    }
    const auto text = extra_text(node);
    if (span.begin > text.size() || span.length > text.size() - span.begin) {
        throw UIError(Error::invalid_argument, "RichText range");
    }
    // wide 严格检查 UTF-8，截断在多字节字符中间的端点因此会被拒绝。
    const auto begin = wide(text.substr(0, span.begin)).size();
    const auto length = wide(text.substr(span.begin, span.length)).size();
    if (begin + length > static_cast<std::size_t>((std::numeric_limits<LONG>::max)())) {
        throw UIError(Error::invalid_argument, "RichText range too large");
    }
    QuietUpdate quiet(node);
    CHARRANGE previous{};
    SendMessageW(hwnd(node), EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&previous));
    CHARRANGE selected{static_cast<LONG>(begin), static_cast<LONG>(begin + length)};
    SendMessageW(hwnd(node), EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&selected));
    CHARFORMAT2W format{};
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR | CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE;
    format.dwEffects = (span.bold ? CFE_BOLD : 0) | (span.italic ? CFE_ITALIC : 0) |
        (span.underline ? CFE_UNDERLINE : 0);
    format.crTextColor = RGB(span.foreground.red, span.foreground.green, span.foreground.blue);
    const auto result = SendMessageW(hwnd(node), EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
    SendMessageW(hwnd(node), EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&previous));
    if (!result) {
        throw UIError(Error::native_failure, "RichText format");
    }
}

void extra_command(Node& node, unsigned code) {
    if (node.updating || node.destroying) {
        return;
    }
    if ((node.kind == Kind::Switch && code == BN_CLICKED) ||
        ((node.kind == Kind::NumberBox || node.kind == Kind::RichText) && code == EN_CHANGE)) {
        dispatch(node.token, Event::Change);
    }
}

std::intptr_t extra_notify(Node& node, void* notification) {
    auto* header = static_cast<NMHDR*>(notification);
    if (node.kind == Kind::VirtualList && header->code == LVN_GETDISPINFOW) {
        auto* info = static_cast<NMLVDISPINFOW*>(notification);
        if ((info->item.mask & LVIF_TEXT) && info->item.iItem >= 0 &&
            info->item.iItem < static_cast<int>(node.items.size())) {
            auto saved = state(node);
            saved->display_text = wide(node.items[info->item.iItem]);
            if (info->item.pszText && info->item.cchTextMax > 0) {
                lstrcpynW(info->item.pszText, saved->display_text.c_str(), info->item.cchTextMax);
            }
        }
    } else if (!node.updating && !node.destroying &&
               ((node.kind == Kind::DatePicker && header->code == DTN_DATETIMECHANGE) ||
                (node.kind == Kind::VirtualList && header->code == LVN_ITEMCHANGED &&
                 ((static_cast<NMLISTVIEW*>(notification)->uOldState ^
                   static_cast<NMLISTVIEW*>(notification)->uNewState) & LVIS_SELECTED)))) {
        dispatch(node.token, Event::Change);
    }
    return 0;
}
std::optional<Color> choose_color(Node& parent, Color initial) {
    // 自定义色仅在本次对话框内有效，系统调用同步完成后才释放栈上缓冲区。
    COLORREF custom[16]{};
    CHOOSECOLORW options{sizeof(CHOOSECOLORW)};
    options.hwndOwner = hwnd(parent);
    options.rgbResult = RGB(initial.red, initial.green, initial.blue);
    options.lpCustColors = custom;
    options.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&options)) {
        return Color{GetRValue(options.rgbResult), GetGValue(options.rgbResult),
                     GetBValue(options.rgbResult), initial.alpha};
    }
    if (CommDlgExtendedError()) {
        throw UIError(Error::native_failure, "ChooseColorW");
    }
    return std::nullopt;
}
} // namespace NinaUI::detail::platform
