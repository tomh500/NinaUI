#include "backend.h"
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

namespace NinaUI::detail::platform {

void set_file_drop(Node& node, bool enabled) {
    DragAcceptFiles(hwnd(node), enabled ? TRUE : FALSE);
}

void receive_files(Node& node, WPARAM data) {
    const auto drop = reinterpret_cast<HDROP>(data);
    if (!drop) {
        return;
    }
    // 收到 WM_DROPFILES 后接收方负责结束本批投放。禁用、转换失败或回调关闭
    // 窗口时也必须释放 HDROP。只取得路径，绝不代替应用读写文件。
    struct DropGuard {
        HDROP handle;
        ~DropGuard() { DragFinish(handle); }
    } guard{drop};
    if (node.destroying || !node.file_drop_enabled || !node.enabled || !IsWindowEnabled(hwnd(node))) {
        return;
    }

    const UINT count = DragQueryFileW(drop, UINT_MAX, nullptr, 0);
    std::vector<std::string> paths;
    for (UINT index = 0; index < count; ++index) {
        const auto length = DragQueryFileW(drop, index, nullptr, 0);
        if (!length || length > INT_MAX) {
            return;
        }
        // 用系统给出的实际长度，包括独立的终止零空间，不按 MAX_PATH 截断。
        std::wstring path(static_cast<std::size_t>(length) + 1, L'\0');
        if (DragQueryFileW(drop, index, path.data(), length + 1) != length) {
            return;
        }
        path.resize(length);
        try {
            paths.push_back(utf8(path));
        } catch (const UIError& error) {
            if (error.code() == make_error_code(Error::invalid_argument)) {
                return;
            }
            throw;
        }
    }
    dispatch_files(node.token, std::move(paths));
}
} // namespace NinaUI::detail::platform
