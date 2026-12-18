#include "backend.h"

#include <cstring>

namespace NinaUI::detail::platform {

// 剪贴板需要实际的拥有者 HWND。使用消息窗口使无可见窗口时仍可写入，
// 同时让 SetTimer 使用我们分配的、不复用的 ID，避免已排队的 WM_TIMER 命中新回调。
inline thread_local HWND message_window = nullptr;
inline thread_local std::unordered_map<UINT_PTR, std::function<void()>> timers;

HWND auxiliary_window() {
    if (!message_window) {
        message_window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                         nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!message_window) {
            throw UIError(Error::creation_failed, "HWND_MESSAGE");
        }
    }
    return message_window;
}

void CALLBACK timer_proc(HWND window, UINT, UINT_PTR id, DWORD) noexcept {
    try {
        const auto item = timers.find(id);
        if (window == message_window && item != timers.end()) {
            // 计时器允许在回调内注销自身，调用前复制函数对象以保留捕获变量。
            auto callback = item->second;
            callback();
        }
    } catch (...) {
        capture_exception();
    }
}

std::uint64_t start_timer(unsigned milliseconds, std::function<void()> callback) {
    if (milliseconds == 0 || milliseconds > USER_TIMER_MAXIMUM || !callback) {
        throw UIError(Error::invalid_argument, "start_timer");
    }
    const auto window = auxiliary_window();
    const auto id = static_cast<UINT_PTR>(next_token++);
    timers.emplace(id, std::move(callback));
    if (!SetTimer(window, id, milliseconds, timer_proc)) {
        timers.erase(id);
        throw UIError(Error::creation_failed, "SetTimer");
    }
    return id;
}

void stop_timer(std::uint64_t id) {
    const auto item = timers.find(id);
    if (item != timers.end()) {
        KillTimer(message_window, id);
        // 先完成容器修改，再析构捕获对象。析构函数可能再次调用 stop_timer。
        auto retired = timers.extract(item);
    }
}

void release_auxiliary() {
    if (message_window) {
        while (!timers.empty()) {
            stop_timer(timers.begin()->first);
        }
        DestroyWindow(message_window);
        message_window = nullptr;
    }
}

struct ClipboardSession {
    ClipboardSession() {
        if (!OpenClipboard(auxiliary_window())) {
            throw UIError(Error::native_failure, "OpenClipboard");
        }
    }

    ~ClipboardSession() {
        CloseClipboard();
    }
};

struct ClipboardMemory {
    HGLOBAL handle;

    ~ClipboardMemory() {
        if (handle) {
            GlobalFree(handle);
        }
    }
};

struct MemoryLock {
    HGLOBAL memory;
    void* data;

    explicit MemoryLock(HGLOBAL allocation) : memory(allocation), data(GlobalLock(allocation)) {
        if (!data) {
            throw UIError(Error::native_failure, "GlobalLock");
        }
    }

    ~MemoryLock() {
        GlobalUnlock(memory);
    }
};

void set_clipboard(const std::string& text) {
    const auto content = wide(text);
    const auto bytes = (content.size() + 1) * sizeof(wchar_t);
    ClipboardMemory memory{GlobalAlloc(GMEM_MOVEABLE, bytes)};
    if (!memory.handle) {
        throw UIError(Error::creation_failed, "GlobalAlloc");
    }
    {
        MemoryLock locked(memory.handle);
        std::memcpy(locked.data, content.c_str(), bytes);
    }
    ClipboardSession session;
    if (!EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT, memory.handle)) {
        throw UIError(Error::native_failure, "SetClipboardData");
    }
    // 成功后这块内存改由系统持有，不能再通过 GlobalFree 释放。
    memory.handle = nullptr;
}

std::string get_clipboard() {
    ClipboardSession session;
    auto memory = static_cast<HGLOBAL>(GetClipboardData(CF_UNICODETEXT));
    if (!memory) {
        throw UIError(Error::native_failure, "GetClipboardData");
    }
    MemoryLock locked(memory);
    auto* begin = static_cast<const wchar_t*>(locked.data);
    auto* end = begin + GlobalSize(memory) / sizeof(wchar_t);
    // 其他进程提供的数据不一定包含结束符，不直接按 C 风格字符串读取。
    const auto* terminator = std::find(begin, end, L'\0');
    if (terminator == end) {
        throw UIError(Error::invalid_argument, "CF_UNICODETEXT");
    }
    return utf8(std::wstring(begin, terminator));
}

void message(Node& parent, const std::string& title, const std::string& text) {
    if (!MessageBoxW(hwnd(parent), wide(text).c_str(), wide(title).c_str(), MB_OK | MB_ICONINFORMATION)) {
        throw UIError(Error::native_failure, "MessageBoxW");
    }
}

std::string open_file(Node& parent) {
    // 使用 Unicode 公共对话框。OFN_NOCHANGEDIR 避免用户选文件后改变宿主进程的相对路径解析。
    std::vector<wchar_t> buffer(32768);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd(parent);
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError() != 0) {
            throw UIError(Error::native_failure, "GetOpenFileNameW");
        }
        return {};
    }
    return utf8(buffer.data());
}

void set_opacity(Node& node, double opacity) {
    if (!(opacity >= 0.0 && opacity <= 1.0)) {
        throw UIError(Error::invalid_argument, "opacity");
    }
    const auto window = hwnd(node);
    const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!(style & WS_EX_LAYERED)) {
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(window, GWL_EXSTYLE, style | WS_EX_LAYERED) &&
            GetLastError() != ERROR_SUCCESS) {
            throw UIError(Error::native_failure, "WS_EX_LAYERED");
        }
    }
    const auto alpha = static_cast<BYTE>(opacity * 255.0 + 0.5);
    if (!SetLayeredWindowAttributes(window, 0, alpha, LWA_ALPHA)) {
        throw UIError(Error::native_failure, "SetLayeredWindowAttributes");
    }
}

bool dark_theme() {
    // 只查询当前用户的应用主题偏好，不修改系统主题，也不强制原生控件更换配色。
    constexpr auto key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    DWORD light = 1;
    DWORD length = sizeof(light);
    const auto status = RegGetValueW(HKEY_CURRENT_USER, key, L"AppsUseLightTheme", RRF_RT_REG_DWORD,
                                     nullptr, &light, &length);
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) {
        return false;
    }
    if (status != ERROR_SUCCESS) {
        throw UIError(Error::native_failure, "RegGetValueW");
    }
    return light == 0;
}

void prepare_timers() {
    prepare_frames();
    (void)timers.size();
}

} // namespace NinaUI::detail::platform
