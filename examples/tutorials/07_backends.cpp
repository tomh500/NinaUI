#include <NinaUI>

#include <vector>

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

int main() {
    ui::Application app;
    ui::Window window("选择绘图后端", {420, 244});

    // 下拉框的第 i 项和 backends[i] 对应。只列出当前平台支持的后端。
    std::vector<Backend> backends;
    ui::WidgetOptions menu;
    menu.position = {20, 20};
    menu.size = {220, 36};
    auto add = [&](Backend backend, const char* name) {
        if (ui::supports(backend)) {
            backends.push_back(backend);
            menu.items.push_back(name);
        }
    };
    add(Backend::Auto, "自动选择");
    add(Backend::GDI, "GDI");
    add(Backend::GDIPlus, "GDI+");
    add(Backend::Direct2D, "Direct2D");
    add(Backend::Cairo, "Cairo");

    ui::ComboBox choice(window, menu);
    choice.value(0);
    choice.on_change([&] {
        const int index = choice.value();
        if (index >= 0) {
            // 切换成功会自动重绘。运行时设备初始化仍可能失败。
            try {
                window.backend(backends.at(static_cast<std::size_t>(index)));
            } catch (const ui::UIError& error) {
                choice.value(0);
                window.backend(Backend::Auto);
                ui::message(window, "切换失败，已恢复自动选择", error.what());
            }
        }
    });

    // 让所有后端执行相同的绘制操作，观察圆边、斜线和文字。
    window.on_paint([&window](ui::Canvas& canvas) {
        const char* name = "Auto";
        switch (window.backend()) {
        case Backend::GDI: name = "GDI"; break;
        case Backend::GDIPlus: name = "GDI+"; break;
        case Backend::Direct2D: name = "Direct2D"; break;
        case Backend::Cairo: name = "Cairo"; break;
        case Backend::Auto: break;
        }
        canvas.fill_rect({{20, 76}, {380, 148}}, {23, 44, 67});
        canvas.stroke_width(3);
        canvas.draw_circle({98, 150}, 48, {99, 216, 198});
        canvas.draw_line({62, 172}, {134, 128}, {255, 194, 108});
        canvas.font({"Sans", 26, true});
        canvas.draw_text({{182, 130}, {200, 48}}, name, ui::colors::white);
    });
    window.show();
    return app.run();
}
