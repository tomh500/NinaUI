#include "backend.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "advapi32.lib")
// 随静态后端带入绘图和图像解码依赖，避免应用项目逐项填写 SDK 库。
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#ifdef NINA_WINDOWS_VISUAL_STYLES
// InitCommonControlsEx 只注册控件类。把依赖写入引用 init 的程序清单，
// 让系统在创建首个窗口之前选择支持视觉主题的 Common Controls v6。
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' " \
                        "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#endif

namespace NinaUI {
std::string local_to_utf8(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > INT_MAX || text.find('\0') != std::string_view::npos) {
        throw UIError(Error::invalid_argument, "local encoding");
    }
    const int size = static_cast<int>(text.size());
    const int count = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
    if (!count) {
        throw UIError(Error::invalid_argument, "local encoding");
    }
    std::wstring wide_text(count, L'\0');
    if (!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, text.data(), size, wide_text.data(), count)) {
        throw UIError(Error::native_failure, "local encoding");
    }
    return detail::platform::utf8(wide_text);
}
} // namespace NinaUI

namespace NinaUI::detail::platform {

// Win32 的宽字符接口使用 UTF-16。先查询所需长度再分配，避免把 UTF-8 字节数当作字符数。
// W 系列接口以零结尾；若调用者传入内嵌零，必须拒绝以免静默截断标题或文件路径。
std::wstring wide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > INT_MAX || text.find('\0') != std::string::npos) {
        throw UIError(Error::invalid_argument, "UTF-8");
    }
    const int bytes = static_cast<int>(text.size());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, nullptr, 0);
    if (!count) {
        throw UIError(Error::invalid_argument, "MultiByteToWideChar (invalid UTF-8)");
    }
    std::wstring result(count, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, result.data(), count)) {
        throw UIError(Error::native_failure, "MultiByteToWideChar");
    }
    return result;
}

std::string utf8(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > INT_MAX) {
        throw UIError(Error::invalid_argument, "UTF-16");
    }
    const int count = static_cast<int>(text.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), count,
                                         nullptr, 0, nullptr, nullptr);
    if (!bytes) {
        throw UIError(Error::invalid_argument, "WideCharToMultiByte");
    }
    std::string result(bytes, '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), count, result.data(), bytes,
                             nullptr, nullptr)) {
        throw UIError(Error::native_failure, "WideCharToMultiByte");
    }
    return result;
}

HWND hwnd(const Node& node) {
    return static_cast<HWND>(node.handle);
}

// 较早的 Windows 10 没有全部按显示器 DPI 接口。动态探测导出符号以免进程在加载阶段就失败。
// 用线程级上下文，使嵌入已有宿主的应用在退出 NinaUI 后能恢复原来的缩放策略。
unsigned window_dpi(HWND window) {
    if (dpi_api.get_dpi) {
        const UINT dpi = dpi_api.get_dpi(window);
        if (dpi) {
            return dpi;
        }
    }
    HDC screen = GetDC(nullptr);
    if (!screen) {
        return 96;
    }
    const int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<unsigned>(dpi) : 96u;
}

int physical(int value, unsigned dpi) {
    return MulDiv(value, static_cast<int>(dpi), 96);
}

int logical(int value, unsigned dpi) {
    return MulDiv(value, 96, static_cast<int>(dpi));
}

} // namespace NinaUI::detail::platform


namespace NinaUI::detail::platform {

inline constexpr wchar_t kClassName[] = L"NinaUI.Window.1.0";
namespace {
thread_local std::unordered_map<HMONITOR, std::chrono::nanoseconds> display_periods;
}

// WM_PAINT 中取得的 DC 属于 BeginPaint，必须对应 EndPaint。即使用户绘制代码抛出异常，
// 也要结束绘制并确认更新区域，避免消息循环反复收到同一无效区域。
struct PaintScope {
    HWND window;
    PAINTSTRUCT info{};
    HDC dc = BeginPaint(window, &info);

    ~PaintScope() {
        if (dc) {
            EndPaint(window, &info);
        }
    }
};

void refresh_children(Node& window, unsigned dpi) {
    std::vector<std::uint64_t> children;
    for (const auto& entry : nodes) {
        if (entry.second->parent == window.token) {
            children.push_back(entry.first);
        }
    }
    for (auto token : children) {
        auto child = find(token);
        if (!child || child->destroying || !child->handle || window.destroying) {
            continue;
        }
        // 子视口的 data 保存滚动状态，不能用字体覆盖。按外框重新定位后再更新其子控件。
        if (child->viewport) {
            position_control(*child, *child->viewport, dpi);
            refresh_children(*child, dpi);
        } else {
            apply_font(*child, dpi);
            if (!child->destroying) {
                position_control(*child, child->bounds, dpi);
            }
        }
    }
}

void refresh_dpi(Node& window, const RECT& suggested) {
    const auto native = hwnd(window);
    if (!SetWindowPos(native, nullptr, suggested.left, suggested.top,
                      suggested.right - suggested.left, suggested.bottom - suggested.top,
                      SWP_NOZORDER | SWP_NOACTIVATE)) {
        throw UIError(Error::native_failure, "WM_DPICHANGED");
    }
    refresh_children(window, window_dpi(native));
}

LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM first, LPARAM second) noexcept {
    try {
        // CreateWindowExW 返回之前就会递送 WM_NCCREATE。只在系统槽位保存稳定序号，
        // 每次进入窗口过程再查注册表，避免用户回调关闭窗口后解引用旧的包装对象。
        if (msg == WM_NCCREATE) {
            auto* creation = reinterpret_cast<CREATESTRUCTW*>(second);
            auto* current = static_cast<Node*>(creation->lpCreateParams);
            SetLastError(ERROR_SUCCESS);
            SetWindowLongPtrW(window, GWLP_USERDATA, static_cast<LONG_PTR>(current->token));
            if (GetLastError() != ERROR_SUCCESS) {
                return FALSE;
            }
            current->handle = window;
        }
        const auto token = static_cast<std::uint64_t>(GetWindowLongPtrW(window, GWLP_USERDATA));
        const auto current = find(token);
        if (!current || hwnd(*current) != window) {
            return DefWindowProcW(window, msg, first, second);
        }
        if (msg == WM_NCDESTROY) {
            // 销毁也可从原生扩展接口发起。窗口最后一条消息是清除关联的可靠时机。
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            current->handle = nullptr;
            current->drawing.reset();
            if (!current->destroying) {
                lost(token);
            }
            return DefWindowProcW(window, msg, first, second);
        }
        if (msg == WM_DROPFILES) {
            receive_files(*current, first);
            return 0;
        }
        if (current->destroying) {
            return DefWindowProcW(window, msg, first, second);
        }
        switch (msg) {
        case WM_CONTEXTMENU: {
            bool handled = false;
            const auto result = chrome_message(*current, msg, first, second, handled);
            if (handled) { return result; }
            break;
        }
        case WM_NOTIFY: {
            const auto* header = reinterpret_cast<NMHDR*>(second);
            if (!header) { break; }
            std::shared_ptr<Node> source;
            for (const auto& entry : nodes) {
                if (!entry.second->destroying && entry.second->parent == token && hwnd(*entry.second) == header->hwndFrom) {
                    source = entry.second;
                    break;
                }
            }
            if (source && (source->kind == Kind::VirtualList || source->kind == Kind::DatePicker)) {
                return extra_notify(*source, reinterpret_cast<void*>(second));
            }
            return view_notification(*current, second);
        }
        case WM_DISPLAYCHANGE:
            display_periods.clear();
            break;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
        case WM_CTLCOLORLISTBOX:
            if (current->control_theme) {
                const auto brush = control_color(*current, reinterpret_cast<HDC>(first),
                                                reinterpret_cast<HWND>(second));
                if (brush) {
                    return brush;
                }
            }
            break;
        case WM_CLOSE:
            dispatch(token, Event::Close);
            return 0;
        case WM_MOUSEWHEEL:
        case WM_VSCROLL:
            if (current->scrollable && (msg == WM_MOUSEWHEEL || !second)) {
                scroll_message(*current, msg, first);
                return 0;
            }
            break;
        case WM_SIZE: {
            // 最小化时客户区会变为零。保留还原前的逻辑尺寸，防止下次布局以零为基准。
            RECT client{};
            if (first != SIZE_MINIMIZED && GetClientRect(window, &client)) {
                const auto dpi = window_dpi(window);
                current->bounds.size = {logical(client.right, dpi), logical(client.bottom, dpi)};
                if (auto layout = current->layout) {
                    layout(current->bounds.size);
                } else if (current->scrollable && !current->updating) {
                    update_scroll(*current);
                }
            }
            return 0;
        }
        case WM_MOVE: {
            RECT outer{};
            if (!current->parent && !IsIconic(window) && GetWindowRect(window, &outer)) {
                const auto dpi = window_dpi(window);
                current->bounds.position = {logical(outer.left, dpi), logical(outer.top, dpi)};
            }
            return 0;
        }
        case WM_DPICHANGED:
            refresh_dpi(*current, *reinterpret_cast<const RECT*>(second));
            return 0;
        case WM_MEASUREITEM: {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(second);
            if (item && item->CtlType == ODT_COMBOBOX) {
                item->itemHeight = physical(20, window_dpi(window));
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM:
            if (second && draw_combo_item(token, *reinterpret_cast<DRAWITEMSTRUCT*>(second))) {
                return TRUE;
            }
            break;
        case WM_COMMAND:
        case WM_HSCROLL:
            if (msg == WM_COMMAND && !second && HIWORD(first) == 0 && current->menu) {
                menu_command(*current, LOWORD(first));
                return 0;
            }
            if (second) {
                route_control(token, reinterpret_cast<HWND>(second), msg, first);
                return 0;
            }
            break;
        case WM_ERASEBKGND:
            // 自绘窗口在离屏目标上填充背景，不能提前把系统底色显示给用户。
            if (current->paint) {
                return TRUE;
            }
            break;
        case WM_PAINT:
            if (current->paint) {
                PaintScope paint{window};
                if (!paint.dc) {
                    throw UIError(Error::native_failure, "BeginPaint");
                }
                graphics::render_buffered(*current, paint.dc, &paint.info.rcPaint);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (auto callback = current->mouse) {
                const auto dpi = window_dpi(window);
                callback({logical(static_cast<short>(LOWORD(second)), dpi),
                          logical(static_cast<short>(HIWORD(second)), dpi)});
                return 0;
            }
            break;
        case WM_KEYDOWN:
            if (current->logical_key || current->key) {
                dispatch_key(*current, static_cast<unsigned>(first));
                return 0;
            }
            break;
        }
    } catch (...) {
        // C++ 异常不得越过系统回调 ABI。交由核心层在 run() 回到 C++ 时重新抛出。
        capture_exception();
        return 0;
    }
    return DefWindowProcW(window, msg, first, second);
}

void init(Abi_1_2_0_1) {
    INITCOMMONCONTROLSEX controls{sizeof(INITCOMMONCONTROLSEX), ICC_BAR_CLASSES | ICC_PROGRESS_CLASS |
        ICC_TAB_CLASSES | ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_DATE_CLASSES | ICC_UPDOWN_CLASS};
    if (!InitCommonControlsEx(&controls)) {
        throw UIError(Error::native_failure, "InitCommonControlsEx");
    }
    WNDCLASSEXW spec{};
    spec.cbSize = sizeof(spec);
    spec.hInstance = GetModuleHandleW(nullptr);
    spec.lpszClassName = kClassName;
    spec.lpfnWndProc = window_proc;
    spec.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    spec.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    spec.style = CS_HREDRAW | CS_VREDRAW;
    if (!RegisterClassExW(&spec)) {
        throw UIError(Error::creation_failed, "RegisterClassExW");
    }
    if (dpi_api.set_thread) {
        dpi_api.previous = dpi_api.set_thread(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        if (!dpi_api.previous) {
            dpi_api.previous = dpi_api.set_thread(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
        }
    }
}

namespace {
using Clock = std::chrono::steady_clock;
thread_local HANDLE frame_alarm = nullptr;
thread_local std::unordered_map<std::uint64_t, Clock::time_point> deadlines;

// 共用一个单次闹钟。相同刷新率使用相同时间网格，避免各个动画积累各自的绘制耗时。
void wait_for_work(Clock::time_point next) {
    DWORD count = 0;
    if (next != (Clock::time_point::max)()) {
        const auto remaining = std::chrono::duration_cast<std::chrono::nanoseconds>(next - Clock::now());
        if (remaining.count() <= 0) {
            return;
        }
        LARGE_INTEGER due{};
        due.QuadPart = -(remaining.count() + 99) / 100;
        if (!SetWaitableTimer(frame_alarm, &due, 0, nullptr, nullptr, FALSE)) {
            throw UIError(Error::native_failure, "SetWaitableTimer");
        }
        count = 1;
    }
    // 同时等待输入和帧截止时间。收到输入后重新计算，以便立即响应取消和跨屏操作。
    const auto result = MsgWaitForMultipleObjectsEx(count, count ? &frame_alarm : nullptr,
                                                    INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    if (result == WAIT_FAILED) {
        throw UIError(Error::native_failure, "MsgWaitForMultipleObjectsEx");
    }
}

Clock::time_point dispatch_frames() {
    auto next = (Clock::time_point::max)();
    if (deadlines.empty()) {
        return next;
    }
    const auto now = Clock::now();
    for (auto it = deadlines.begin(); it != deadlines.end();) {
        if (it->second > now) {
            next = (std::min)(next, it->second);
            ++it;
            continue;
        }
        auto node = find(it->first);
        it = deadlines.erase(it);
        if (node && !node->destroying) {
            node->display_frame = 0;
            redraw(*node);
        }
    }
    return next;
}
} // namespace

void prepare_frames() {
    (void)deadlines.size();
    (void)display_periods.size();
}

static std::chrono::nanoseconds display_period(HWND window) {
    const auto screen = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    if (const auto found = display_periods.find(screen); found != display_periods.end()) {
        return found->second;
    }
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!GetMonitorInfoW(screen, &monitor) ||
        !EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) ||
        mode.dmDisplayFrequency <= 1 || mode.dmDisplayFrequency > 1000000) {
        throw UIError(Error::unsupported, "display refresh rate");
    }
    const auto interval = std::chrono::nanoseconds(1000000000LL / mode.dmDisplayFrequency);
    display_periods.emplace(screen, interval);
    return interval;
}

void request_display_frame(Node& node) {
    const auto interval = display_period(hwnd(node));
    if (!frame_alarm) {
        const auto access = TIMER_MODIFY_STATE | SYNCHRONIZE;
        frame_alarm = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, access);
        if (!frame_alarm && GetLastError() == ERROR_INVALID_PARAMETER) {
            // 早期 Windows 10 只能使用普通精度的可等待计时器。
            frame_alarm = CreateWaitableTimerExW(nullptr, nullptr, 0, access);
        }
        if (!frame_alarm) {
            throw UIError(Error::creation_failed, "CreateWaitableTimerExW");
        }
    }
    const auto now = Clock::now();
    deadlines[node.token] = now + interval - now.time_since_epoch() % interval;
    node.display_frame = node.token;
}

void cancel_display_frame(Node& node) noexcept {
    deadlines.erase(node.token);
    node.display_frame = 0;
    if (deadlines.empty() && frame_alarm) {
        CancelWaitableTimer(frame_alarm);
    }
}

void shutdown() {
    deadlines.clear();
    display_periods.clear();
    if (frame_alarm) {
        CloseHandle(std::exchange(frame_alarm, nullptr));
    }
    release_auxiliary();
    graphics::release_gdiplus();
    UnregisterClassW(kClassName, GetModuleHandleW(nullptr));
    if (dpi_api.previous) {
        dpi_api.set_thread(dpi_api.previous);
        dpi_api.previous = nullptr;
    }
}

// 只把普通 Tab 和 Shift+Tab 交给系统的对话框导航。它按窗口内的 WS_TABSTOP
// 顺序移动焦点，跳过隐藏或禁用控件，并通过 WM_GETDLGCODE 尊重控件的按键请求。
// 其他键继续走原来的消息路径，避免 Enter 和 Escape 被解释为确认或取消。
bool navigate_tab(MSG& msg, bool control, bool alt) {
    if (msg.message != WM_KEYDOWN || msg.wParam != VK_TAB || !msg.hwnd ||
        msg.hwnd != GetFocus() || control || alt) {
        return false;
    }
    const auto root = GetAncestor(msg.hwnd, GA_ROOT);
    const auto token = static_cast<std::uint64_t>(GetWindowLongPtrW(root, GWLP_USERDATA));
    const auto current = find(token);
    // 消息队列可能还服务宿主程序的其他窗口，不能替它们处理按键。
    if (!current || current->kind != Kind::Window || current->destroying || hwnd(*current) != root) {
        return false;
    }
    // 无可用停靠点时，系统仍可能返回第一个已禁用的控件。此时将 Tab 留给窗口。
    const auto first = GetNextDlgTabItem(root, nullptr, FALSE);
    if (!first || !IsWindowVisible(first) || !IsWindowEnabled(first) ||
        !(GetWindowLongPtrW(first, GWL_STYLE) & WS_TABSTOP)) {
        return false;
    }
    return IsDialogMessageW(root, &msg) != FALSE;
}

void run() {
    // 正常退出只改变核心状态。宿主显式投递的 WM_QUIT 仍按约定返回其退出码。
    MSG msg{};
    while (!quitting && (!waiting || notifications.empty())) {
        dispatch_frames();
        if (!PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            // PeekMessageW 也会处理同步消息，期间可能登记动画或请求退出。
            if (!quitting && (!waiting || notifications.empty())) {
                const auto next = dispatch_frames();
                wait_for_work(next);
            }
            continue;
        }
        if (msg.message == WM_QUIT) {
            exit_code = static_cast<int>(msg.wParam);
            quitting = true;
            break;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB &&
            navigate_tab(msg, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_MENU) < 0)) {
            // IsDialogMessageW 已经分派过该按键，不能再次翻译成 WM_CHAR。
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

void redraw(Node& node) {
    if (!InvalidateRect(hwnd(node), nullptr, node.paint ? FALSE : TRUE)) {
        throw UIError(Error::native_failure, "InvalidateRect");
    }
}

void redraw(Node& node, Rect area) {
    const auto window = hwnd(node);
    RECT client{};
    if (!GetClientRect(window, &client)) {
        throw UIError(Error::native_failure, "GetClientRect");
    }
    // 先扩宽再加，分数 DPI 下起点向下、终点向上取整，避免漏掉边缘像素。
    const std::int64_t dpi = window_dpi(window);
    const auto edge = [dpi](std::int64_t value, LONG limit, int bias) {
        const auto pixels = (std::max<std::int64_t>(0, value) * dpi + bias) / 96;
        return static_cast<LONG>(std::min<std::int64_t>(pixels, limit));
    };
    const std::int64_t x = area.position.x;
    const std::int64_t y = area.position.y;
    RECT dirty{edge(x, client.right, 0), edge(y, client.bottom, 0),
               edge(x + area.size.width, client.right, 95), edge(y + area.size.height, client.bottom, 95)};
    if (!IsRectEmpty(&dirty) && !InvalidateRect(window, &dirty, node.paint ? FALSE : TRUE)) {
        throw UIError(Error::native_failure, "InvalidateRect");
    }
}

void set_backend(Node& node, GraphicsBackend backend) {
    graphics::select_backend(node, backend);
    redraw(node);
}

void set_bounds(Node& node, Rect bounds) {
    const auto window = hwnd(node);
    const auto dpi = window_dpi(window);
    if (node.kind != Kind::Window || node.viewport) {
        position_control(node, bounds, dpi);
        return;
    }
    // 对外约定客户区尺寸，系统则要求包含边框和标题栏的外部尺寸。
    const auto style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE));
    const auto extended = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
    RECT outer{0, 0, physical(bounds.size.width, dpi), physical(bounds.size.height, dpi)};
    const BOOL has_menu = GetMenu(window) != nullptr;
    const BOOL adjusted = dpi_api.adjust ? dpi_api.adjust(&outer, style, has_menu, extended, dpi)
                                         : AdjustWindowRectEx(&outer, style, has_menu, extended);
    if (!adjusted || !SetWindowPos(window, nullptr, physical(bounds.position.x, dpi),
                                   physical(bounds.position.y, dpi), outer.right - outer.left,
                                   outer.bottom - outer.top, SWP_NOACTIVATE | SWP_NOZORDER)) {
        throw UIError(Error::native_failure, "set_bounds");
    }
    // AdjustWindowRectEx 只为一行菜单留空间。换行由系统根据实际字体、DPI 和
    // 新宽度决定，在同步的 WM_SIZE 返回后测量差值，避免每次追加菜单都缩小客户区。
    if (!has_menu || node.destroying || hwnd(node) != window || IsZoomed(window) || IsIconic(window)) {
        return;
    }
    RECT client{};
    if (!GetClientRect(window, &client) || !GetWindowRect(window, &outer)) {
        throw UIError(Error::native_failure, "menu bounds");
    }
    const auto difference = physical(bounds.size.height, window_dpi(window)) - client.bottom;
    if (difference > 0 && !SetWindowPos(window, nullptr, 0, 0, outer.right - outer.left,
                                        outer.bottom - outer.top + difference,
                                        SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER)) {
        throw UIError(Error::native_failure, "menu height");
    }
}

void set_visible(Node& node, bool visible) {
    // ShowWindow 的返回值表示之前是否可见，不是调用成功与否。
    ShowWindow(hwnd(node), visible ? SW_SHOW : SW_HIDE);
    // WM_SHOWWINDOW 先于样式修改。外层调用返回时，内层的显隐请求可能已经被覆盖。
    while (!node.destroying && node.handle && node.visible != visible) {
        visible = node.visible;
        ShowWindow(hwnd(node), visible ? SW_SHOW : SW_HIDE);
    }
}

void set_enabled(Node& node, bool enabled) {
    EnableWindow(hwnd(node), enabled);
}

void destroy(Node& node) {
    if (node.handle && !DestroyWindow(hwnd(node))) {
        throw UIError(Error::native_failure, "DestroyWindow");
    }
    node.handle = nullptr;
    node.drawing.reset();
    node.data.reset();
}

void create(Node& node, const std::string& text) {
    if (node.kind != Kind::Window) {
        create_control(node, text);
        return;
    }
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    DWORD extended = 0;
    HWND parent = nullptr;
    if (node.viewport) {
        // WS_EX_CONTROLPARENT 让根窗口的对话框导航进入视口，原生子窗口负责裁剪。
        style = WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
        extended = WS_EX_CONTROLPARENT;
        parent = hwnd(*require(node.parent));
    }
    if (!node.resizable) {
        style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }
    // 首次创建时还不能查询此窗口所在显示器的 DPI。保持隐藏，等 HWND 有效后再调整尺寸。
    const auto requested = node.bounds;
    const auto title = wide(text);
    HWND window = CreateWindowExW(extended, kClassName, title.c_str(), style, requested.position.x,
                                  requested.position.y, requested.size.width, requested.size.height,
                                  parent, nullptr, GetModuleHandleW(nullptr), &node);
    if (!window) {
        throw UIError(Error::creation_failed, "CreateWindowExW");
    }
    node.handle = window;
    try {
        set_bounds(node, requested);
        if (node.viewport) {
            update_scroll(node);
        }
        set_backend(node, node.backend);
        if (node.control_theme) {
            set_control_theme(node, node.control_theme);
        }
        if (!node.enabled) {
            set_enabled(node, false);
        }
        if (node.visible) {
            set_visible(node, true);
        }
    } catch (...) {
        node.destroying = true;
        destroy(node);
        throw;
    }
}

} // namespace NinaUI::detail::platform
