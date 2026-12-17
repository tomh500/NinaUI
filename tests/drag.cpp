#include <NinaUI>
#include <nina/native.h>
#include <iostream>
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

// 仅向测试控件发送原生消息或手势信号，不移动桌面指针。
class Pointer {
public:
    explicit Pointer(const ui::Widget& widget) {
#ifdef _WIN32
        handle = static_cast<HWND>(ui::native::handle(widget));
        SendMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, coordinates({}));
#else
        auto* handle = GTK_WIDGET(ui::native::handle(widget));
        auto* controllers = gtk_widget_observe_controllers(handle);
        for (guint index = 0; index < g_list_model_get_n_items(controllers); ++index) {
            auto* item = g_list_model_get_item(controllers, index);
            if (GTK_IS_GESTURE_DRAG(item)) {
                gesture = GTK_GESTURE(item);
                break;
            }
            g_object_unref(item);
        }
        g_object_unref(controllers);
        check(gesture != nullptr, "no drag gesture");
        g_signal_emit_by_name(gesture, "drag-begin", 8.0, 8.0);
#endif
    }

    Pointer(const Pointer&) = delete;
    Pointer& operator=(const Pointer&) = delete;

    ~Pointer() {
#ifndef _WIN32
        g_object_unref(gesture);
#endif
    }

    void move(ui::Point shift) {
#ifdef _WIN32
        SendMessageW(handle, WM_MOUSEMOVE, MK_LBUTTON, coordinates(shift));
#else
        offset = shift;
        g_signal_emit_by_name(gesture, "drag-update", double(shift.x), double(shift.y));
#endif
    }

    void release() {
#ifdef _WIN32
        SendMessageW(handle, WM_LBUTTONUP, 0, coordinates({}));
        check(GetCapture() != handle, "capture retained");
#else
        g_signal_emit_by_name(gesture, "drag-end", double(offset.x), double(offset.y));
#endif
    }

    void cancel() {
#ifdef _WIN32
        SendMessageW(handle, WM_CANCELMODE, 0, 0);
#else
        g_signal_emit_by_name(gesture, "cancel", nullptr);
#endif
    }

private:
#ifdef _WIN32
    HWND handle = nullptr;
    LPARAM coordinates(ui::Point shift) const {
        const auto dpi = GetDpiForWindow(handle);
        return MAKELPARAM(MulDiv(8 + shift.x, dpi, 96), MulDiv(8 + shift.y, dpi, 96));
    }
#else
    GtkGesture* gesture = nullptr;
    ui::Point offset{};
#endif
};

void exercise(ui::Widget& widget) {
    int clicks = 0;
    widget.position(20, 20).size(140, 36).on_click([&] { ++clicks; });
    check(!widget.draggable(), "draggable by default");
    widget.draggable(true).draggable(true);
    check(widget.draggable(), "not draggable");
    Pointer click(widget);
    click.release();
    check(clicks == 1, "short click");
    Pointer drag(widget);
    drag.move({40, 60});
    check(widget.position().x == 60 && widget.position().y == 80, "drag location");
    drag.move({1000, 1000});
    check(widget.position().x == 220 && widget.position().y == 204, "upper bound");
    drag.move({-1000, -1000});
    check(widget.position().x == 0 && widget.position().y == 0, "lower bound");
    drag.release();
    check(clicks == 1 && widget.position().x == 0 && widget.position().y == 0, "click after drag");
    Pointer cancelled(widget);
    cancelled.cancel();
    cancelled.move({60, 80});
    cancelled.release();
    check(clicks == 1 && widget.position().x == 0, "cancel drag");
    widget.enabled(false);
    Pointer inactive(widget);
    inactive.move({40, 60});
    inactive.release();
    check(clicks == 1 && widget.position().x == 0, "disabled drag");
    widget.enabled(true);
    Pointer again(widget);
    again.release();
    check(clicks == 2, "normal click after drag");
    Pointer interrupted(widget);
    interrupted.move({40, 40});
    widget.draggable(false).draggable(false);
    check(!widget.draggable(), "disable drag");
    interrupted.move({200, 100});
    interrupted.release();
    check(clicks == 2 && widget.position().x == 40, "drag after removal");
    widget.position(0, 0);
    widget.on_click({});
}
} // namespace

int main() {
    try {
        ui::Application app;
        ui::Window window("Drag", {360, 240});
        ui::Button button(window, "Button");
        ui::Label label(window, "Label");
        ui::TextBox entry(window);
        try {
            entry.draggable(true);
            throw std::runtime_error("text selection conflict");
        } catch (const ui::UIError& error) {
            check(error.code() == ui::make_error_code(ui::Error::unsupported), "wrong error");
        }
        exercise(button);
        exercise(label);
        button.draggable(true);
        ui::Button moved(std::move(button));
        Pointer drag(moved);
        drag.move({60, 40});
        check(moved.position().x == 60 && moved.position().y == 40, "moved wrapper");
        window.destroy();
        check(!moved.valid(), "parent lifetime");
#ifdef _WIN32
        check(!GetCapture(), "capture after destruction");
#else
        drag.release();
#endif
        app.run(); // 即使已没有窗口，也会重新抛出原生回调内保存的异常。
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
