#pragma once

#include <nina/native.h>
#include <gtk/gtk.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
template <typename T>
using GtkDropRef = std::unique_ptr<T, decltype(&g_object_unref)>;

// 从真实窗口中找到接收文件的控制器。保留引用，允许回调中解绑或销毁窗口。
GtkDropRef<GtkDropTarget> file_target(NinaUI::Window& window) {
    auto* widget = GTK_WIDGET(NinaUI::native::handle(window));
    GtkDropRef<GListModel> controllers(gtk_widget_observe_controllers(widget), g_object_unref);
    GtkDropRef<GtkDropTarget> target(nullptr, g_object_unref);
    for (guint i = 0; i < g_list_model_get_n_items(controllers.get()); ++i) {
        GtkDropRef<GObject> item(G_OBJECT(g_list_model_get_item(controllers.get(), i)), g_object_unref);
        if (!GTK_IS_DROP_TARGET(item.get())) {
            continue;
        }
        auto* candidate = GTK_DROP_TARGET(item.get());
        auto* formats = gtk_drop_target_get_formats(candidate);
        if (formats && gdk_content_formats_contain_gtype(formats, GDK_TYPE_FILE_LIST)) {
            if (target || gtk_drop_target_get_actions(candidate) != GDK_ACTION_COPY) {
                throw std::runtime_error("duplicate GTK file target or unexpected drag action");
            }
            target.reset(GTK_DROP_TARGET(item.release()));
        }
    }
    return target;
}

// 构造本地 GFile 或仅作拒绝测试的 URI，不查询文件系统、不访问网络。
bool emit_gtk_drop(GtkDropTarget* target, const std::vector<std::string>& paths) {
    if (!target) {
        return false;
    }
    std::vector<GFile*> files;
    files.reserve(paths.size());
    for (const auto& path : paths) {
        files.push_back(g_uri_peek_scheme(path.c_str()) ? g_file_new_for_uri(path.c_str())
                                                        : g_file_new_for_path(path.c_str()));
    }
    GValue value = G_VALUE_INIT;
    g_value_init(&value, GDK_TYPE_FILE_LIST);
    if (!files.empty()) {
        g_value_take_boxed(&value, gdk_file_list_new_from_array(files.data(), files.size()));
        for (auto* file : files) {
            g_object_unref(file);
        }
    }
    gboolean accepted = false;
    g_signal_emit_by_name(target, "drop", &value, 12.0, 24.0, &accepted);
    g_value_unset(&value);
    return accepted;
}

bool deliver_gtk_drop(NinaUI::Window& window, const std::vector<std::string>& paths) {
    return emit_gtk_drop(file_target(window).get(), paths);
}

void deliver_drop(NinaUI::Window& window, const std::vector<std::string>& paths) {
    deliver_gtk_drop(window, paths);
}
} // namespace
