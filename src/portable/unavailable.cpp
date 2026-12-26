#include <NinaUI>

// 允许未移植的平台编译和链接同一应用。初始化明确失败，不创建虚构的窗口或事件。
namespace NinaUI {
std::string local_to_utf8(std::string_view) {
    throw UIError(Error::backend_unavailable, "local encoding");
}
} // namespace NinaUI

namespace NinaUI::detail::platform {
namespace {
[[noreturn]] void unavailable() {
    throw UIError(Error::backend_unavailable, "NinaUI native UI");
}
} // namespace

void init(Abi_1_2_0_1) { unavailable(); }
Key translate_key(unsigned) noexcept { return Key::Unknown; }
void prepare_timers() {}
void shutdown() {}
void run() { unavailable(); }
void create(Node&, const std::string&) { unavailable(); }
void destroy(Node&) { unavailable(); }
void set_text(Node&, const std::string&) { unavailable(); }
std::string get_text(Node&) { unavailable(); }
void set_bounds(Node&, Rect) { unavailable(); }
void update_scroll(Node&) { unavailable(); }
int scroll_offset(const Node&) { unavailable(); }
void scroll_to(Node&, int) { unavailable(); }
void set_visible(Node&, bool) { unavailable(); }
void set_enabled(Node&, bool) { unavailable(); }
void set_value(Node&, int) { unavailable(); }
int get_value(Node&) { unavailable(); }
void replace_items(Node&, const std::vector<std::string>&, int) { unavailable(); }
void refresh_combo_items(Node&) { unavailable(); }
void redraw(Node&) { unavailable(); }
void redraw(Node&, Rect) { unavailable(); }
void set_backend(Node&, GraphicsBackend) { unavailable(); }
void set_button_paint(Node&, bool) { unavailable(); }
void set_control_theme(Node&, std::optional<ControlTheme>) { unavailable(); }
FontMetrics message_font(const Node&) { unavailable(); }
void set_control_paint(Node&, std::function<void(Canvas&, const ControlPaint&)>) { unavailable(); }
void set_draggable(Node&, bool) { unavailable(); }
void set_file_drop(Node&, bool) { unavailable(); }
void set_clipboard(const std::string&) { unavailable(); }
std::string get_clipboard() { unavailable(); }
void message(Node&, const std::string&, const std::string&) { unavailable(); }
std::string open_file(Node&) { unavailable(); }
void set_opacity(Node&, double) { unavailable(); }
bool dark_theme() { unavailable(); }
std::uint64_t start_timer(unsigned, std::function<void()>) { unavailable(); }
void stop_timer(std::uint64_t) { unavailable(); }
void request_display_frame(Node&) { unavailable(); }
void cancel_display_frame(Node&) noexcept {}
std::size_t append_menu(Node&, std::optional<std::size_t>, const std::string&) { unavailable(); }
void append_menu_item(Node&, std::size_t, std::size_t, const std::string&) { unavailable(); }
void enable_menu_item(Node&, std::size_t, bool) { unavailable(); }
bool create_view_control(Node&, const std::string&) { unavailable(); }
int view_value(Node&) { unavailable(); }
void set_view_value(Node&, int) { unavailable(); }
void update_view(Node&) { unavailable(); }
bool create_extra_control(Node&, const std::string&) { unavailable(); }
int extra_value(Node&) { unavailable(); }
void set_extra_value(Node&, int) { unavailable(); }
std::string extra_text(Node&) { unavailable(); }
void set_extra_text(Node&, const std::string&) { unavailable(); }
void update_extra(Node&) { unavailable(); }
void set_tooltip(Node&, const std::string&) { unavailable(); }
void style_rich_text(Node&, const TextSpan&) { unavailable(); }
std::optional<Color> choose_color(Node&, Color) { unavailable(); }
void extra_command(Node&, unsigned) { unavailable(); }
std::intptr_t extra_notify(Node&, void*) { unavailable(); }
bool create_chrome_control(Node&, const std::string&) { unavailable(); }
void set_status_text(Node&, const std::string&) { unavailable(); }
std::optional<std::size_t> popup_context(Node&, Point, const std::vector<ContextAction>&) { unavailable(); }
void attach_context(Node&) { unavailable(); }
} // namespace NinaUI::detail::platform
