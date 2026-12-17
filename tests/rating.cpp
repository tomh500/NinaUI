#include "../examples/tutorials/rating.h"
#include <nina/native.h>

#include "surface.h"
#include <exception>
#include <iostream>
#include <memory>

#ifndef _WIN32
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;

namespace {
using nina_test::check;

// 只向本进程的隐藏窗口投递主键按下，不操作用户的光标或焦点。
void press(ui::Window& window, ui::Point point) {
#ifdef _WIN32
    auto handle = static_cast<HWND>(ui::native::handle(window));
    const auto dpi = GetDpiForWindow(handle);
    check(dpi > 0 && !IsWindowVisible(handle), "expected hidden Win32 window");
    SendMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON,
                 MAKELPARAM(MulDiv(point.x, dpi, 96), MulDiv(point.y, dpi, 96)));
#else
    auto node = ui::detail::Access::node(window);
    auto* container = GTK_WIDGET(node->container);
    check(!gtk_widget_get_mapped(container), "expected hidden GTK window");
    std::unique_ptr<GListModel, decltype(&g_object_unref)> controllers(
        gtk_widget_observe_controllers(container), g_object_unref);
    for (guint i = 0; i < g_list_model_get_n_items(controllers.get()); ++i) {
        std::unique_ptr<GObject, decltype(&g_object_unref)> item(
            G_OBJECT(g_list_model_get_item(controllers.get(), i)), g_object_unref);
        if (GTK_IS_GESTURE_CLICK(item.get()) &&
            gtk_gesture_single_get_button(GTK_GESTURE_SINGLE(item.get())) == GDK_BUTTON_PRIMARY) {
            g_signal_emit_by_name(item.get(), "pressed", 1, double(point.x), double(point.y));
            return;
        }
    }
    throw std::runtime_error("missing primary click gesture");
#endif
}

void exercise() {
    ui::Application app;
    tutorial::Rating rating;
    ui::Window window("评分", {360, 160});
    rating.attach(window);
    auto verify = [&](int score) {
        check(!ui::detail::pending, "rating callback failed");
        check(rating.caption() == "你的评分    " + std::to_string(score) + " / 5", "rating caption");
        auto pixels = nina_test::render(window.backend(), [&](ui::detail::Painter& painter) {
            ui::detail::paint(*ui::detail::Access::node(window), painter);
        }, 360, 160);
        for (auto& pixel : pixels) {
            pixel &= 0xFFFFFF;
        }
        for (int i = 1; i <= 5; ++i) {
            const auto expected = i <= score ? 0x0A897Eu : 0xCBD8E6u;
            check(pixels[98 * 360 + i * 60] == expected, "rating dot color");
        }
        constexpr auto background = 0xF4F8FCu;
        for (int x : {157, 202, 210}) {
            check(pixels[98 * 360 + x] == background, "gap painted as a dot");
        }
        for (int x : {158, 201}) {
            check(pixels[98 * 360 + x] != background, "missing dot edge");
        }
        pixels.resize(64 * 360);
        return pixels;
    };

    // 比较同一进程的文字区域，不依赖具体字体、抗锯齿模式或跨平台的像素一致性。
    const auto empty = verify(0);
    press(window, {180, 98});
    const auto third = verify(3);
    check(third != empty, "score text did not repaint");
    press(window, {210, 98});
    check(verify(3) == third, "gap changed score");
    press(window, {180, 98});
    check(verify(0) == empty, "second press did not clear score");

    press(window, {201, 98});  // 右侧最后一个有颜色的像素。
    verify(3);
    press(window, {202, 98});  // 右侧第一个背景像素。
    verify(3);
    press(window, {200, 118}); // 在外接矩形内但不在圆内。
    verify(3);
    press(window, {158, 98});
    verify(0);
    press(window, {157, 98});
    verify(0);
    press(window, {300, 98});
    verify(5);
    press(window, {60, 98});
    verify(1);
    check(!window.visible(), "rating window became visible");
    window.destroy();
    app.run();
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
