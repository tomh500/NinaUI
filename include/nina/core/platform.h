#pragma once

#include "context.h"

// 平台契约只传递标准 C++ 类型。每个构建仅编译一套系统实现，调用方不必引入 SDK 头文件。
namespace NinaUI::detail::platform {
// 版本化入口使旧头文件与新静态库混用时在链接期失败。
struct Abi_1_2_0_1 {};
void init(Abi_1_2_0_1);
void shutdown();
void run();
void create(Node& node, const std::string& text);
void destroy(Node& node);
void set_text(Node& node, const std::string& text);
std::string get_text(Node& node);
void set_bounds(Node& node, Rect bounds);
void update_scroll(Node& window);
int scroll_offset(const Node& window);
void scroll_to(Node& window, int offset);
void set_visible(Node& node, bool visible);
void set_enabled(Node& node, bool enabled);
void set_value(Node& node, int value);
int get_value(Node& node);
void replace_items(Node& node, const std::vector<std::string>& items, int selected);
void refresh_combo_items(Node& node);
void redraw(Node& node);
void redraw(Node& node, Rect area);
void set_backend(Node& node, GraphicsBackend backend);
void set_button_paint(Node& node, bool enabled);
void set_control_theme(Node& window, std::optional<ControlTheme> theme);
void set_modern_inputs(Node& window, const ControlTheme& theme, Color border, Color accent, bool motion);
#ifdef _WIN32
Point slider_thumb(const Node& node);
#else
void clear_modern_input(Node& node);
#endif
FontMetrics message_font(const Node& window);
void set_control_paint(Node& node, std::function<void(Canvas&, const ControlPaint&)> callback);
void set_draggable(Node& node, bool enabled);
void set_file_drop(Node& node, bool enabled);
void set_clipboard(const std::string& text);
std::string get_clipboard();
void message(Node& parent, const std::string& title, const std::string& text);
std::string open_file(Node& parent);
void set_opacity(Node& node, double opacity);
bool dark_theme();
std::uint64_t start_timer(unsigned milliseconds, std::function<void()> callback);
void stop_timer(std::uint64_t token);
void request_display_frame(Node& node);
void cancel_display_frame(Node& node) noexcept;
void prepare_timers();
} // namespace NinaUI::detail::platform
