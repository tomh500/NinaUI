#include <NinaUI>
#include <nina/native.h>
#include <gtk/gtk.h>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace ui = NinaUI;

namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

graphene_rect_t bounds(GtkWidget* widget, GtkWidget* reference) {
    graphene_rect_t rect{};
    check(gtk_widget_compute_bounds(widget, reference, &rect), "widget outside form");
    return rect;
}

// 向标签的原生拖动控制器发送位移，不移动桌面指针。起步与松手之间改变表单偏移。
void drag_scrolled_label(ui::Window& window) {
    window.scroll_to(100);
    ui::Label label(window, "拖动");
    label.size(80, 40).position(20, 120).draggable(true);
    auto* widget = GTK_WIDGET(ui::native::handle(label));
    std::unique_ptr<GListModel, decltype(&g_object_unref)> controllers(
        gtk_widget_observe_controllers(widget), g_object_unref);
    for (guint i = 0; i < g_list_model_get_n_items(controllers.get()); ++i) {
        std::unique_ptr<GObject, decltype(&g_object_unref)> item(
            G_OBJECT(g_list_model_get_item(controllers.get(), i)), g_object_unref);
        if (GTK_IS_GESTURE_DRAG(item.get())) {
            g_signal_emit_by_name(item.get(), "drag-begin", 5.0, 5.0);
            g_signal_emit_by_name(item.get(), "drag-update", 24.0, 16.0);
            check(label.position().y == 136, "drag jumped after scrolling");
            window.scroll_to(150);
            g_signal_emit_by_name(item.get(), "drag-update", 24.0, 16.0);
            check(label.position().y == 186, "drag lost pointer while scrolling");
            g_signal_emit_by_name(item.get(), "drag-update", 0.0, -500.0);
            check(label.position().y == 150, "drag escaped above viewport");
            g_signal_emit_by_name(item.get(), "drag-end", 0.0, 500.0);
            check(label.position().y == 150 + window.size().height - 40, "drag escaped below viewport");
            return;
        }
    }
    throw std::runtime_error("missing drag controller");
}

void exercise() {
    ui::Application app;
    ui::WindowOptions options;
    options.size = {500, 240};
    options.scrollable = true;
    ui::Window window(options);
    ui::MenuBar(window).add_menu("文件").add_item("保存");
    std::vector<ui::Label> labels;
    std::vector<ui::TextBox> fields;
    std::vector<ui::LayoutItem> rows;
    for (int i = 0; i < 12; ++i) {
        labels.emplace_back(window, "项目 " + std::to_string(i + 1));
        fields.emplace_back(window, "输入");
        fields.back().size(160, 48);
        rows.push_back(ui::row({ui::fixed(labels.back(), 96), fields.back()}));
    }
    ui::column(window, rows);
    auto& last = fields.back();
    const int bottom = last.position().y + last.size().height;
    ui::scroll_into_view(last);
    check(ui::scroll_offset(window) == bottom - 240, "hidden scroll before allocation");
    auto* root = GTK_WINDOW(ui::native::handle(window));
    auto* content = gtk_window_get_child(root);
    auto* menu = gtk_widget_get_first_child(content);
    auto* overlay = gtk_widget_get_last_child(content);
    auto* canvas = gtk_overlay_get_child(GTK_OVERLAY(overlay));
    auto* first_field = GTK_WIDGET(ui::native::handle(fields.front()));
    auto* last_field = GTK_WIDGET(ui::native::handle(last));
    auto* scroll = gtk_widget_get_ancestor(last_field, GTK_TYPE_SCROLLED_WINDOW);
    check(GTK_IS_POPOVER_MENU_BAR(menu) && scroll, "missing menu or scroll area");
    auto* adjustment = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));

    // 只分配隐藏客户区，不显示窗口或向桌面发送输入。
    auto allocate = [&](int width, int height) {
        int menu_height = 0;
        gtk_widget_measure(menu, GTK_ORIENTATION_VERTICAL, width, nullptr, &menu_height, nullptr, nullptr);
        gtk_widget_allocate(content, width, height + menu_height, -1, nullptr);
        check(!gtk_widget_get_mapped(GTK_WIDGET(root)), "form became visible");
        check(window.size().height == height && gtk_adjustment_get_page_size(adjustment) == height,
              "unexpected scroll page");
        check(bounds(canvas, content).origin.y == menu_height && bounds(menu, content).origin.y == 0,
              "menu or canvas scrolled");
        const auto rect = bounds(last_field, canvas);
        check(std::abs(rect.origin.y - (last.position().y - ui::scroll_offset(window))) < 0.01,
              "native offset and content coordinates disagree");
    };
    auto visible = [&](GtkWidget* field) {
        const auto rect = bounds(field, canvas);
        return rect.origin.y >= 0 && rect.origin.y + rect.size.height <= window.size().height;
    };
    allocate(500, 240);
    check(visible(last_field), "initial offset lost");
    ui::scroll_to(window, 0);
    allocate(500, 240);
    check(visible(first_field) && !visible(last_field), "scroll to first field");
    check(gtk_widget_grab_focus(last_field), "last field cannot take focus");
    allocate(500, 240);
    check(visible(last_field), "focus did not reveal last field");
    allocate(340, 110);
    check(visible(last_field), "focused field lost on shrink");
    check(gtk_widget_grab_focus(first_field), "first field cannot take focus");
    allocate(340, 110);
    check(visible(first_field), "reverse focus did not reveal first field");
    auto* focus = gtk_window_get_focus(root);
    last.scroll_into_view();
    allocate(340, 110);
    check(visible(last_field) && gtk_window_get_focus(root) == focus, "explicit scroll stole focus");
    gtk_adjustment_set_value(adjustment, 100);
    allocate(340, 110);
    check(window.scroll_offset() == 100, "native scroll not reflected");
    drag_scrolled_label(window);
    allocate(340, 960);
    check(window.scroll_offset() == 0 && visible(last_field), "expanded form still offset");
    gtk_window_set_focus(root, nullptr);
    allocate(340, 32);
    window.scroll_to(INT32_MAX);
    allocate(340, 32);
    check(window.scroll_offset() == bottom + 16 - 32, "tiny viewport lost bottom margin");
    allocate(340, 160);
    fields.front().destroy();
    labels.front().destroy();
    allocate(340, 160);
    check(last.position().y == bottom - 48 - 58 && visible(last_field), "removed row kept space");
    ui::clear_layout(window);
    allocate(340, 160);
    check(window.scroll_offset() == 0 && gtk_adjustment_get_upper(adjustment) == 160,
          "cleared form kept scroll range");
    window.destroy();
    check(!last.valid() && !ui::detail::pending, "form lifetime");
}
} // namespace

int main() {
    try {
        exercise();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
