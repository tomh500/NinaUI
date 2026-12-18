#include <NinaUI>
#include <nina/native.h>
#include <iostream>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <windows.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

namespace {
void check(bool condition, const char* reason) {
    if (!condition) {
        throw std::runtime_error(reason);
    }
}

void click(ui::Button& button) {
#ifdef _WIN32
    SendMessageW(static_cast<HWND>(ui::native::handle(button)), BM_CLICK, 0, 0);
#else
    g_signal_emit_by_name(ui::native::handle(button), "clicked");
#endif
}

void verify_geometry(ui::Button& button, const ui::ButtonPaint& state) {
    check(state.bounds.position.x == 0 && state.bounds.position.y == 0, "nonlocal origin");
    const auto size = state.bounds.size;
    check(size.width == button.size().width && size.height == button.size().height, "local bounds");
#ifdef _WIN32
    auto handle = static_cast<HWND>(ui::native::handle(button));
    RECT rect{};
    check(GetClientRect(handle, &rect), "button rect");
    auto dpi = GetDpiForWindow(handle);
    const auto origin = button.position();
    check(MulDiv(origin.x + size.width, dpi, 96) - MulDiv(origin.x, dpi, 96) == rect.right &&
          MulDiv(origin.y + size.height, dpi, 96) - MulDiv(origin.y, dpi, 96) == rect.bottom,
          "Win32 paint and click dimensions differ");
#else
    auto* handle = GTK_WIDGET(ui::native::handle(button));
    check(GTK_IS_BUTTON(handle), "lost GtkButton");
    check(gtk_widget_get_width(handle) == size.width && gtk_widget_get_height(handle) == size.height,
          "GTK paint and click dimensions differ");
    check(gtk_widget_pick(handle, 1, 1, GTK_PICK_INSENSITIVE) == handle &&
          gtk_widget_pick(handle, size.width - 1, size.height - 1, GTK_PICK_INSENSITIVE) == handle,
          "GTK button does not own corner hit tests");
#endif
}

#ifdef _WIN32
// 在内存位图中打印原生按钮。四边各留一像素，检查既无漏绘也无越界。
struct PrintSurface {
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap;
    HGDIOBJ previous;
    PrintSurface(int width, int height)
        : bitmap(CreateBitmap(width + 2, height + 2, 1, 32, nullptr)),
          previous(dc && bitmap ? SelectObject(dc, bitmap) : nullptr) {}
    ~PrintSurface() {
        if (previous) {
            SelectObject(dc, previous);
        }
        if (bitmap) {
            DeleteObject(bitmap);
        }
        if (dc) {
            DeleteDC(dc);
        }
    }
};

void hidden_button(Backend backend) {
    ui::Window window("Offscreen", {420, 220});
    ui::Button button(window, "绘图范围");
    const auto handle = static_cast<HWND>(ui::native::handle(button));
    int frames = 0;
    button.on_paint([&](ui::Canvas& canvas, const ui::ButtonPaint& state) {
        verify_geometry(button, state);
        canvas.fill_rect(state.bounds, {24, 102, 180});
        ++frames;
    }, backend);
    for (int i = 0; i < 4; ++i) {
        button.position(8 + i, 12 + i).size(148 + i, 32 + i);
        RECT client{};
        check(GetClientRect(handle, &client) != FALSE, "button print bounds");
        PrintSurface surface(client.right, client.bottom);
        check(surface.previous && PatBlt(surface.dc, 0, 0, client.right + 2, client.bottom + 2, BLACKNESS) &&
              SetViewportOrgEx(surface.dc, 1, 1, nullptr), "button print surface");
        SendMessageW(handle, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(surface.dc), PRF_CLIENT);
        if (ui::detail::pending) {
            std::rethrow_exception(ui::detail::pending);
        }
        check(frames == i + 1 && !IsWindowVisible(handle), "hidden paint cycle");
        for (int x : {-1, 0, int(client.right / 2), int(client.right - 1), int(client.right)}) {
            for (int y : {-1, 0, int(client.bottom / 2), int(client.bottom - 1), int(client.bottom)}) {
                const bool inside = x >= 0 && y >= 0 && x < client.right && y < client.bottom;
                const auto pixel = GetPixel(surface.dc, x, y);
                if (pixel != (inside ? RGB(24, 102, 180) : RGB(0, 0, 0))) {
                    std::cerr << "backend " << int(backend) << " frame " << i << " pixel " << x << ',' << y
                              << " returned " << pixel << '\n';
                    throw std::runtime_error("drawing and hit area differ");
                }
            }
        }
    }
}
#endif

void exercise(ui::Application& app, Backend backend) {
    ui::Window window("Button paint", {400, 260});
    ui::Button first(window, "按钮");
    first.position(60, 40).size(160, 40).draggable(true);
    auto* handle = ui::native::handle(first);
    ui::Button button(std::move(first));
    int frames = 0;
    int clicks = 0;
    bool disabled = false;
    button.on_click([&] { ++clicks; });
    button.on_paint([&](ui::Canvas& canvas, const ui::ButtonPaint& state) {
        verify_geometry(button, state);
        check(state.text == button.text(), "stale label");
        check(state.backend != Backend::Auto && (backend == Backend::Auto || state.backend == backend),
              "backend substitution");
        canvas.fill_rounded_rect(state.bounds, 6, {10, 98, 180});
        canvas.font({"Sans", 14, false, ui::TextAlign::Center}).draw_text(state.bounds, state.text,
                                                                       ui::colors::white);
        if (++frames < 3) {
            check(canvas.frame_time() == ui::frame_time(canvas), "unstable paint timestamp");
            canvas.request_frame(ui::FrameClock::Display);
            ui::cancel_frame(canvas);
            canvas.request_frame();
            canvas.request_frame();
        } else {
            disabled = !state.enabled;
            app.quit();
        }
    }, backend);
    window.show();
    app.run();
    check(frames >= 3, "missing frames");
    click(button);
    check(clicks == 1, "paint replaced click handling");
    button.position(16, 32).size(240, 56).text("更改").enabled(false);
    button.redraw();
    app.run();
    check(disabled && ui::native::handle(button) == handle, "control identity or disabled state");
    button.enabled(true);
    button.on_paint({});
    check(button.text() == "更改" && button.draggable(), "restore native button");
    click(button);
    check(clicks == 2, "click lost after unbinding");
    struct PaintError {};
    button.on_paint([](ui::Canvas&, const ui::ButtonPaint&) { throw PaintError{}; }, backend);
    try {
        app.run();
        throw std::runtime_error("lost paint error");
    } catch (const PaintError&) {
    }
    button.on_paint([&](ui::Canvas& canvas, const ui::ButtonPaint&) {
        canvas.request_frame();
        window.destroy();
    }, backend);
    app.run();
    check(!window.valid() && !button.valid(), "destruction during paint");
}
} // namespace

int main(int argc, char** argv) {
    try {
        ui::Application app;
        if (argc == 2 && std::string_view(argv[1]) == "--hidden-only") {
#ifdef _WIN32
            hidden_button(Backend::GDI);
            hidden_button(Backend::GDIPlus);
            return 0;
#else
            return 1;
#endif
        }
        ui::start_timer(10000, [] { throw std::runtime_error("button paint timeout"); });
        for (auto backend : {Backend::Auto, Backend::GDI, Backend::GDIPlus, Backend::Direct2D, Backend::Cairo}) {
            if (ui::supports(backend)) {
                std::cout << "Button backend " << static_cast<int>(backend) << std::endl;
                exercise(app, backend);
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
