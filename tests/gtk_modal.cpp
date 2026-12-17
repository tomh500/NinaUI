#include <NinaUI>
#include <nina/native.h>
#include <gtk/gtk.h>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace ui = NinaUI;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// 注册表失效不代表 GTK 已销毁窗口。用额外引用固定地址，直接核对顶层窗口列表。
bool listed(GtkWindow* target) {
    auto* windows = gtk_window_get_toplevels();
    const auto count = g_list_model_get_n_items(windows);
    for (guint index = 0; index < count; ++index) {
        auto* item = g_list_model_get_item(windows, index);
        const bool found = item == target;
        g_object_unref(item);
        if (found) {
            return true;
        }
    }
    return false;
}

enum class Loop { Modal, Nested, Host };

void destroy_during_paint(Loop loop) {
    ui::init();
    ui::Window window("Modal parent", {240, 120});
    ui::Button button(window, "Child");
    auto* handle = GTK_WINDOW(ui::native::handle(window));
    std::unique_ptr<GtkWindow, decltype(&g_object_unref)> native(GTK_WINDOW(g_object_ref(handle)), g_object_unref);
    check(listed(native.get()), "missing GTK window");
    bool painted = false;
    window.on_paint([&](ui::Canvas&) {
        window.destroy();
        if (loop == Loop::Nested) {
            // 尚处于外层快照。嵌套等待不得提前执行上面登记的销毁任务。
            ui::Window other("Nested parent");
            const auto timer = ui::start_timer(30, [&] { other.destroy(); });
            ui::message(other, "Automatic cancellation", "Nested wait");
            ui::stop_timer(timer);
        }
        painted = listed(native.get());
    });
    window.show();
    if (loop == Loop::Modal) {
        // 不调用 run。消息框自己的等待循环负责推进首帧并在父窗口销毁后取消等待。
        ui::message(window, "Automatic cancellation", "Closing the parent during paint");
    } else if (loop == Loop::Nested) {
        ui::run();
    } else {
        // 宿主直接驱动 GLib 时由 shutdown 兜底清理。
        while (window.valid()) {
            g_main_context_iteration(nullptr, true);
        }
    }
    const bool before_shutdown = listed(native.get());
    check(!window.valid() && !button.valid(), "modal parent or child retained");
    ui::shutdown();
    check(painted, "parent removed during GTK snapshot or paint skipped");
    check(!listed(native.get()), "native parent leaked after shutdown");
    check(loop == Loop::Host || !before_shutdown, "native parent retained after event loop returned");
}
} // namespace

int main() {
    try {
        destroy_during_paint(Loop::Modal);
        destroy_during_paint(Loop::Nested);
        destroy_during_paint(Loop::Host);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
