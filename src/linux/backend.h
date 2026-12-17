#pragma once

#include <NinaUI.h>
#include <gtk/gtk.h>

namespace NinaUI::detail::platform {
using NativeString = std::unique_ptr<char, decltype(&g_free)>;
void check_utf8(const std::string& text);
gpointer token_data(const Node& node);
std::uint64_t token_from(gpointer data);
void create_control(Node& node, const std::string& text);
int menu_window_height(Node& window, Size content);

// GtkDrawingArea 的绘制回调处于快照阶段。改动控件树的操作须等整帧结束再执行。
struct DrawingScope {
    inline static thread_local bool active = false;
    bool previous = std::exchange(active, true);
    ~DrawingScope() {
        active = previous;
    }
};
void after_drawing(std::function<void()> operation);
void iterate_context() noexcept;
} // namespace NinaUI::detail::platform
