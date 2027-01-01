#include <NinaUI>
#include "surface.h"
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

void button_faces() {
    ui::Window window("Faces");
    ui::ButtonFace face{{20, 96, 180}};
    auto button = ui::create_button(window, "保存", face);
    const auto node = ui::detail::Access::node(button);
    ui::ButtonPaint state;
    state.bounds = {{}, {120, 40}};
    state.text = button.text();
    state.backend = node->backend;
    const auto draw = [&] {
        return nina_test::render(state.backend, [&](ui::detail::Painter& target) {
            ui::detail::paint_button(*node, target, state);
        }, 120, 40);
    };
    const auto sample = [&] { return draw().at(20 * 120 + 15) & 0xffffffu; };
    face.background = {220, 30, 20};
    check(sample() == 0x1460b4, "button did not retain its face by value");
    state.hovered = true;
    check(sample() != 0x1460b4, "missing hover color");
    state.pressed = true;
    const auto pressed = sample();
    state.enabled = false;
    check(pressed != 0x1460b4 && sample() != pressed, "missing active or disabled color");
    state.hovered = state.pressed = false;
    state.enabled = true;
    face.radius = INT32_MAX;
    face.gradient_end = ui::Color{0, 48, 240};
    face.border = ui::Color{110, 90, 130};
    int icons = 0;
    face.icon = ui::ButtonGraphic{{16, 16}, ui::Drawing([&](ui::Canvas& canvas) {
        ++icons;
        canvas.fill_circle({8, 8}, 6, ui::colors::white);
    })};
    ui::set_drawing(button, face);
    state.focused = true;
    const auto pixels = draw();
    check(icons == 1 && (pixels.at(0) & 0xffffffu) == 0xffffffu &&
          (pixels.at(9 * 120 + 36) & 255) < (pixels.at(30 * 120 + 36) & 255),
          "rounded gradient or icon");
    state.bounds.size = {8, 6};
    draw();
    check(icons == 1, "tiny face attempted to draw icon");
    ui::clear_drawing(button);
    check(!node->button_paint && button.text() == "保存", "native label lost after face");
}

void drawing_composition() {
    ui::Window window("Composition", {320, 160});
    int icons = 0;
    int frames = 0;
    ui::ButtonGraphic icon{{20, 10}, ui::Drawing([&](ui::Canvas& canvas) {
        ++icons;
        canvas.fill_rect({{-30, -30}, {80, 70}}, {0, 148, 72});
    })};
    auto button = ui::create_button(window, "组合", [&](ui::ButtonCanvas& g) {
        ++frames;
        check(ui::text(g) == "组合" && ui::enabled(g) && ui::pressed(g) && !ui::hovered(g) &&
              ui::focused(g) && ui::bounds(g).size.width == 96, "ButtonCanvas state");
        ui::fill_round_rect(g, 0, {24, 40, 56});
        ui::draw_graphic(g, {{16, 8}, {32, 16}}, icon);
        struct Interrupted {};
        try {
            ui::ButtonGraphic failing{{12, 12}, ui::Drawing([](ui::Canvas& canvas) {
                canvas.save();
                canvas.translate(80, 80);
                throw Interrupted{};
            })};
            g.draw_graphic(failing);
            throw std::runtime_error("lost graphic error");
        } catch (const Interrupted&) {}
        g.canvas().fill_rect({{72, 8}, {12, 12}}, {48, 80, 112});
    });
    auto node = ui::detail::Access::node(button);
    const auto handle = node->handle;
    ui::ButtonPaint state;
    state.bounds = {{0, 0}, {96, 32}};
    state.text = button.text();
    state.focused = state.pressed = true;
    const auto draw = [&] {
        return nina_test::render(node->backend, [&](ui::detail::Painter& painter) {
            ui::detail::paint_button(*node, painter, state);
        }, state.bounds.size.width, state.bounds.size.height);
    };
    const auto pixels = draw();
    const auto rgb = [&](int x, int y) { return pixels.at(y * 96 + x) & 0xffffffu; };
    check(frames == 1 && icons == 1 && rgb(20, 16) == 0x009448 && rgb(12, 16) == 0x182838 &&
          rgb(52, 16) == 0x182838 && rgb(78, 14) == 0x305070, "graphic clip or state restoration");

    ui::set_drawing(button, [&](auto& g) { ui::draw_icon_text(g, icon, ui::colors::black, 20, 6); });
    state.bounds.size.width = 51;
    draw();
    check(icons == 1, "narrow button did not reserve its label");
    state.bounds.size.width = 52;
    draw();
    check(icons == 2, "icon missing at exact size limit");
    ui::set_drawing(button, icon);
    draw();
    ui::set_drawing(button, icon.drawing);
    draw();
    ui::clear_drawing(button);
    check(icons == 4 && !node->button_paint && handle == node->handle && button.text() == "组合",
          "changing graphic replaced native identity");
    auto sized = ui::create_button(window, "图形", icon);
    check(sized.size().width == 20 && sized.size().height == 10, "button ignored graphic design size");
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
        drawing_composition();
        button_faces();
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
