#include <NinaModern>
#include <nina/native.h>
#include <iostream>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;

namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

#ifdef _WIN32
POINT physical(HWND button, ui::Point point) {
    const auto dpi = GetDpiForWindow(button);
    return {MulDiv(point.x, dpi, 96), MulDiv(point.y, dpi, 96)};
}

bool hit(const ui::Button& save, ui::Point point) {
    const auto button = static_cast<HWND>(ui::native::handle(save));
    const auto parent = GetParent(button);
    check(!IsWindowVisible(parent), "visible test window");
    return ChildWindowFromPointEx(parent, physical(button, point), CWP_SKIPDISABLED) == button;
}

void pointer(const ui::Button& save, ui::Point from, ui::Point to) {
    const auto button = static_cast<HWND>(ui::native::handle(save));
    const auto parent = GetParent(button);
    const auto target = ChildWindowFromPointEx(parent, physical(button, from), CWP_SKIPDISABLED);
    check(target == button || target == parent, "unexpected child at test point");
    // 按下后即使控件移动，松开时仍须按新位置换算局部坐标。全程不移动桌面指针。
    auto local = [&](ui::Point point) {
        auto location = physical(button, point);
        MapWindowPoints(parent, target, &location, 1);
        return MAKELPARAM(location.x, location.y);
    };
    SendMessageW(target, WM_LBUTTONDOWN, MK_LBUTTON, local(from));
    if (from.x != to.x || from.y != to.y) {
        check(GetCapture() == button, "drag did not capture");
        SendMessageW(target, WM_MOUSEMOVE, MK_LBUTTON, local(to));
    }
    SendMessageW(target, WM_LBUTTONUP, 0, local(to));
    check(GetCapture() != button, "capture survived release");
}

void clear_name(ui::TextBox& name) {
    check(SetWindowTextW(static_cast<HWND>(ui::native::handle(name)), L"") != FALSE, "edit name");
}
#else
bool hit(const ui::Button& save, ui::Point point) {
    auto* button = GTK_WIDGET(ui::native::handle(save));
    auto* window = GTK_WINDOW(gtk_widget_get_root(button));
    auto* content = gtk_window_get_child(window);
    // 隐藏窗口没有合成器触发的布局周期。只分配子树，再检查按钮和画面的真实位置。
    gtk_widget_allocate(content, 500, 286, -1, nullptr);
    check(!gtk_widget_get_mapped(GTK_WIDGET(window)), "visible test window");
    auto* face = gtk_button_get_child(GTK_BUTTON(button));
    check(GTK_IS_DRAWING_AREA(face) && !gtk_widget_get_can_target(face) &&
          gtk_widget_get_can_target(button), "painting intercepted input");
    // gtk_widget_pick 会跳过未映射的控件。换算到本地坐标后调用该控件自身的命中函数。
    auto contains = [&](GtkWidget* widget) {
        const graphene_point_t location{float(point.x), float(point.y)};
        graphene_point_t local{};
        check(gtk_widget_compute_point(content, widget, &location, &local), "GTK coordinates");
        return GTK_WIDGET_GET_CLASS(widget)->contains(widget, local.x, local.y);
    };
    const bool inside = contains(button);
    check(inside == contains(face), "painting and target bounds differ");
    return inside && gtk_widget_is_sensitive(button);
}

void pointer(const ui::Button& save, ui::Point from, ui::Point to) {
    if (!hit(save, from)) {
        return;
    }
    auto* button = GTK_WIDGET(ui::native::handle(save));
    std::unique_ptr<GListModel, decltype(&g_object_unref)> controllers(
        gtk_widget_observe_controllers(button), g_object_unref);
    for (guint index = 0; index < g_list_model_get_n_items(controllers.get()); ++index) {
        std::unique_ptr<void, decltype(&g_object_unref)> item(
            g_list_model_get_item(controllers.get(), index), g_object_unref);
        if (GTK_IS_GESTURE_DRAG(item.get())) {
            auto* gesture = GTK_GESTURE_DRAG(item.get());
            const auto origin = save.position();
            const double dx = to.x - from.x;
            const double dy = to.y - from.y;
            g_signal_emit_by_name(gesture, "drag-begin", double(from.x - origin.x), double(from.y - origin.y));
            if (dx || dy) {
                g_signal_emit_by_name(gesture, "drag-update", dx, dy);
            }
            g_signal_emit_by_name(gesture, "drag-end", dx, dy);
            check(!(gtk_widget_get_state_flags(button) & GTK_STATE_FLAG_ACTIVE), "pressed after release");
            return;
        }
    }
    throw std::runtime_error("no drag controller");
}

void clear_name(ui::TextBox& name) {
    gtk_editable_set_text(GTK_EDITABLE(ui::native::handle(name)), "");
}
#endif

void exercise() {
    ui::Application app;
    ui::Window window("我的工作区", {500, 286});
    ui::TextBox name(window, "Nina");
    name.position(36, 108).size(428, 36);
    ui::Button save(window, "保存更改");
    save.position(338, 214).size(130, 42).draggable(true);
    const auto original = ui::native::handle(save);
    ui::modern::apply(save);
    std::string saved = name.text();
    name.text("新工作区 🌱");
    constexpr ui::Point kOld{403, 235};
    constexpr ui::Point kNew{101, 235};
    int saves = 0;
    int step = 0;
    // 每轮消息循环处理完上次输入，再发下一次。这样能发现拖动松手时误排队的 Click。
    const auto timer = ui::start_timer(20, [&] {
        switch (++step) {
        case 1:
            check(hit(save, kOld) && !hit(save, kNew), "initial target");
            pointer(save, kOld, kNew);
            break;
        case 2:
            check(!saves && saved == "Nina", "drag saved the draft");
            check(ui::native::handle(save) == original && save.draggable(), "native button replaced");
            check(save.position().x == 36 && save.position().y == 214, "drag position");
            check(!hit(save, kOld) && hit(save, kNew), "target did not move");
            check(!hit(save, {35, 235}) && hit(save, {37, 235}) &&
                  hit(save, {164, 235}) && !hit(save, {167, 235}), "new target edges");
            pointer(save, kOld, kOld);
            break;
        case 3:
            check(!saves && saved == "Nina", "stale target");
            pointer(save, kNew, kNew);
            break;
        case 4:
            check(saves == 1 && saved == "新工作区 🌱", "single click at new location");
            clear_name(name);
            break;
        case 5:
            check(name.text().empty() && !save.enabled() && !hit(save, kNew), "empty name kept save active");
            pointer(save, kNew, kNew);
            break;
        case 6:
            check(saves == 1 && saved == "新工作区 🌱", "disabled save");
            app.quit();
            break;
        }
    });
    while (app.wait_event()) {
        if (save.clicked()) {
            ++saves;
            saved = name.text();
            window.redraw();
        }
        save.enabled(!name.text().empty());
    }
    ui::stop_timer(timer);
    check(step == 6, "event loop ended early");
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
