#include "backend.h"

#include <memory>
#include <utility>

namespace NinaUI::detail::platform {
namespace {
gboolean receive_files(GtkDropTarget* target, const GValue* value, double, double, gpointer data) noexcept {
    try {
        const auto token = token_from(data);
        auto node = find(token);
        // 旧控制器可能仍由 GTK 的一次投放持有。解绑、重绑或销毁窗口后不再转发。
        if (!node || node->destroying || node->file_drop_target != target ||
            !gtk_widget_is_sensitive(GTK_WIDGET(node->handle)) || !G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
            return false;
        }
        auto* list = static_cast<GdkFileList*>(g_value_get_boxed(value));
        if (!list) {
            return false;
        }

        // get_files 只交出链表节点，GFile 仍由 GValue 持有。先整批校验，
        // 防止混合投放中仅交付一部分路径却向拖放源报告全部成功。
        std::unique_ptr<GSList, decltype(&g_slist_free)> files(gdk_file_list_get_files(list), g_slist_free);
        std::vector<std::string> paths;
        for (auto* item = files.get(); item; item = item->next) {
            auto* file = G_FILE(item->data);
            if (!file || !g_file_is_native(file)) {
                return false;
            }
            NativeString path(g_file_get_path(file), g_free);
            if (!path || !g_path_is_absolute(path.get())) {
                return false;
            }
            NativeString encoded(g_filename_to_utf8(path.get(), -1, nullptr, nullptr, nullptr), g_free);
            if (!encoded) {
                return false;
            }
            paths.emplace_back(encoded.get());
        }
        return !paths.empty() && dispatch_files(token, std::move(paths));
    } catch (...) {
        capture_exception();
        return false;
    }
}
} // namespace

void set_file_drop(Node& node, bool enable) {
    if (enable == (node.file_drop_target != nullptr)) {
        return;
    }
    auto* window = GTK_WIDGET(node.handle);
    if (enable) {
        // 窗口接管控制器。只接收复制请求，绝不要求源端删除文件。
        auto* target = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
        g_signal_connect(target, "drop", G_CALLBACK(receive_files), token_data(node));
        node.file_drop_target = target;
        gtk_widget_add_controller(window, GTK_EVENT_CONTROLLER(target));
    } else {
        auto* target = std::exchange(node.file_drop_target, nullptr);
        gtk_widget_remove_controller(window, GTK_EVENT_CONTROLLER(target));
    }
}
} // namespace NinaUI::detail::platform
