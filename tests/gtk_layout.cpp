#include <NinaUI>
#include <nina/native.h>
#include <gtk/gtk.h>
#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace ui = NinaUI;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check_bounds(GtkWidget* widget, GtkWidget* reference, int x, int y, int width, int height) {
    // GtkEntry 等控件有主题边框，get_width 只给出内部内容宽度。
    graphene_rect_t bounds{};
    check(gtk_widget_compute_bounds(widget, reference, &bounds), "GTK coordinate conversion");
    // GTK 坐标经过单精度矩阵变换，允许小于百分之一逻辑像素的舍入误差。
    auto near = [](float actual, int expected) { return std::abs(actual - expected) < 0.01f; };
    if (!near(bounds.origin.x, x) || !near(bounds.origin.y, y) ||
        !near(bounds.size.width, width) || !near(bounds.size.height, height)) {
        std::cerr << G_OBJECT_TYPE_NAME(widget) << " expected (" << x << ", " << y << ") "
                  << width << "x" << height << ", got (" << bounds.origin.x << ", " << bounds.origin.y
                  << ") " << bounds.size.width << "x" << bounds.size.height << '\n';
        throw std::runtime_error("GTK control bounds");
    }
}

struct WidthChange {
    std::function<void()> callback;
    bool called = false;
    std::exception_ptr error{};
};

void width_changed(GObject*, GParamSpec*, gpointer data) noexcept {
    auto& state = *static_cast<WidthChange*>(data);
    if (state.called) {
        return;
    }
    state.called = true;
    try {
        state.callback();
    } catch (...) {
        state.error = std::current_exception();
    }
}

void during_width_change(GtkWidget* widget, std::function<void()> callback, std::function<void()> resize) {
    // 回调可能销毁控件。仅为断开原生信号额外持有一个引用。
    std::unique_ptr<GtkWidget, decltype(&g_object_unref)> hold(GTK_WIDGET(g_object_ref(widget)), g_object_unref);
    WidthChange state{std::move(callback)};
    const auto handler = g_signal_connect(widget, "notify::width-request", G_CALLBACK(width_changed), &state);
    try {
        resize();
    } catch (...) {
        state.error = std::current_exception();
    }
    g_signal_handler_disconnect(widget, handler);
    if (state.error) {
        std::rethrow_exception(state.error);
    }
    check(state.called, "missing GTK width notification");
}

void exercise() {
    ui::Application app;
    ui::Window window("GTK layout", {720, 320});
    ui::Button button(window, "确定");
    ui::TextBox editor(window, "输入");
    button.size(240, 56);
    editor.size(240, 56);
    button.on_paint([](ui::Canvas&, const ui::ButtonPaint&) {});
    ui::column(window, {button, editor}, {16, 8});
    ui::MenuBar(window).add_menu("文件").add_item("打开");

    ui::set_size(window, {500, 260});
    check(button.size().width == 468 && editor.size().width == 468, "hidden window layout");
    auto* root = GTK_WINDOW(ui::native::handle(window));
    auto* content = gtk_window_get_child(root);
    auto* bar = gtk_widget_get_first_child(content);
    auto* overlay = gtk_widget_get_last_child(content);
    check(GTK_IS_POPOVER_MENU_BAR(bar) && GTK_IS_OVERLAY(overlay), "GTK client hierarchy");
    auto* canvas = gtk_overlay_get_child(GTK_OVERLAY(overlay));
    auto* native_button = GTK_WIDGET(ui::native::handle(button));
    auto* face = gtk_button_get_child(GTK_BUTTON(native_button));
    check(GTK_IS_DRAWING_AREA(face) && !gtk_widget_get_can_target(face) &&
          gtk_widget_get_can_target(native_button), "button hit target");
    // 只给隐藏窗口的内容分配空间，触发 GTK 自己的 resize 信号，不创建桌面窗口。
    for (int width : {500, 1200, 360, 760}) {
        int minimum = 0;
        gtk_widget_measure(content, GTK_ORIENTATION_HORIZONTAL, -1, &minimum, nullptr, nullptr, nullptr);
        check(minimum <= width, "old control sizes prevent shrinking");
        gtk_widget_allocate(content, width, 320, -1, nullptr);
        check(!gtk_widget_get_mapped(GTK_WIDGET(root)), "window became visible");
        int menu_height = 0;
        gtk_widget_measure(bar, GTK_ORIENTATION_VERTICAL, width, nullptr, &menu_height, nullptr, nullptr);
        check(menu_height > 0 && window.size().height == 320 - menu_height, "menu client height");
        check(window.size().width == width && button.size().width == width - 32, "GTK resize");
        check_bounds(canvas, content, 0, menu_height, width, 320 - menu_height);
        check_bounds(native_button, canvas, 16, 16, width - 32, 56);
        check_bounds(face, canvas, 16, 16, width - 32, 56);
        check_bounds(GTK_WIDGET(ui::native::handle(editor)), canvas, 16, 80, width - 32, 56);
    }
    ui::row(window, {ui::fixed(button, 164), editor}, {16, 8});
    gtk_widget_allocate(content, 640, 320, -1, nullptr);
    check_bounds(face, canvas, 16, 16, 164, 56);
    check_bounds(GTK_WIDGET(ui::native::handle(editor)), canvas, 188, 16, 436, 56);
    ui::grid(window, 2, {editor, button}, {16, 8});
    gtk_widget_allocate(content, 680, 320, -1, nullptr);
    check_bounds(face, canvas, 344, 16, 320, 56);
    check_bounds(GTK_WIDGET(ui::native::handle(editor)), canvas, 16, 16, 320, 56);

    // 改动原生宽度请求会同步通知订阅者，旧布局恢复执行后不能覆盖新位置。
    auto install_row = [&] { ui::row(window, {ui::fixed(button, 172), editor}, {12, 8}); };
    auto install_column = [&] { ui::column(window, {button, editor}, {36, 8}); };
    for (int pass = 0; pass < 2; ++pass) {
        // 第一轮替换为新的位置，第二轮恢复修改前的几何，均须校验 GTK 实际分配。
        during_width_change(native_button, install_column, install_row);
        check(button.position().x == 36, "layout change during GTK notification");
        gtk_widget_allocate(content, 680, 320, -1, nullptr);
        check_bounds(face, canvas, 36, 36, 608, 56);
    }
    int clicks = 0;
    button.on_click([&] { ++clicks; });
    g_signal_emit_by_name(native_button, "clicked");
    check(clicks == 1, "button lost native click after layout change");
    during_width_change(native_button, [&] { button.destroy(); },
                        [&] { ui::column(window, {button, editor}, {16, 8}); });
    check(!button.valid(), "button survived destruction during resize");
    check(editor.position().y == 16, "removed control left a gap");
    window.size(560, 300);
    check(editor.size().width == 528, "surviving control layout");
    during_width_change(GTK_WIDGET(ui::native::handle(editor)), [&] { window.destroy(); },
                        [&] { window.size(610, 300); });
    check(!editor.valid(), "child outlived GTK window");
}
} // namespace

int main() {
    try {
        exercise();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
