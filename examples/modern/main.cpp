#include <NinaModern>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::Application app;
    ui::WindowOptions options;
    options.title = "NinaUI   ·   我的工作区";
    options.size = {496, 310};
    options.backend = ui::drawing_backend();
    options.resizable = false;
    ui::Window window(options);
    ui::modern::ThemeOptions appearance;
    ui::modern::set_theme(appearance);
    ui::modern::apply(window);
    // 样式值与业务事件分离。未指定的颜色继续使用全局明暗主题。
    ui::modern::ButtonStyle defaults;
    defaults.normal.radius = 8;
    defaults.hovered.border = ui::Color{91, 128, 220};
    ui::modern::set_style(window, defaults);
    ui::modern::ButtonStyle save_style;
    save_style.normal.font = ui::FontOptions{"Sans", 14, true, ui::TextAlign::Center};
    save_style.pressed.radius = 6;
    auto file = ui::MenuBar(window).add_menu("文件");
    auto reset = file.add_item("还原并清除按钮覆盖");
    auto restyle = file.add_item("应用保存按钮样式");
    auto close = file.add_item("关闭");

    ui::TextBox name(window, "Nina");
    name.position(164, 112).size(300, 34);
    ui::Button cancel(window, "还原");
    ui::Button save(window, "保存更改");
    cancel.position(240, 241).size(94, 44);
    save.position(341, 241).size(126, 44).draggable(true);
    ui::modern::apply(cancel, ui::modern::Style::Standard);
    ui::modern::set_style(save, save_style);

    ui::ComboBox modes(window);
    modes.items({"跟随系统", "浅色", "深色"}).value(0).position(164, 166).size(300, 34);
    modes.on_change([&] {
        const auto index = modes.value();
        appearance.mode = index == 1 ? ui::modern::ThemeMode::Light :
            index == 2 ? ui::modern::ThemeMode::Dark : ui::modern::ThemeMode::System;
        ui::modern::set_theme(appearance);
    });
    // 系统检测留在 UI 线程。退出前停止，避免回调晚于窗口的生命周期。
    const auto theme_timer = ui::start_timer(500, [] { ui::modern::refresh_system_theme(); });
    std::string saved = name.text();
    window.on_paint([&](ui::Canvas& canvas) {
        const auto palette = ui::modern::theme();
        canvas.fill_rect({{0, 0}, options.size}, palette.surface);
        const bool dark = palette.surface.red < 128;
        const ui::Color muted = dark ? ui::Color{175, 186, 206} : ui::Color{88, 101, 124};
        const ui::Color line = dark ? ui::Color{53, 61, 77} : ui::Color{229, 233, 241};
        ui::fill_gradient(canvas, {{32, 26}, {46, 46}}, {91, 134, 255}, {44, 74, 201}, 13);
        canvas.fill_rounded_rect({{43, 38}, {10, 22}}, 3, ui::colors::white);
        canvas.fill_rounded_rect({{56, 38}, {11, 9}}, 3, {200, 221, 255});
        canvas.fill_rounded_rect({{56, 50}, {11, 10}}, 3, ui::colors::white);
        canvas.font({"Sans", 21, true}).draw_text({{94, 22}, {360, 32}}, "工作区设置", palette.foreground);
        canvas.fill_circle({99, 64}, 4, dark ? ui::Color{68, 205, 160} : ui::Color{11, 142, 105});
        canvas.font({"Sans", 13}).draw_text({{110, 54}, {350, 23}}, "已保存  ·  " + saved, muted);
        canvas.draw_line({32, 93}, {464, 93}, line);
        canvas.font({"Sans", 15}).draw_text({{32, 118}, {126, 25}}, "工作区名称", palette.foreground);
        canvas.draw_text({{32, 171}, {126, 25}}, "外观模式", palette.foreground);
        canvas.draw_line({32, 221}, {464, 221}, line);
    });
    window.show();
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        ui::start_timer(350, [&] { app.quit(); });
    }
    while (app.wait_event()) {
        if (close.clicked()) {
            break;
        }
        if (restyle.clicked()) {
            ui::modern::set_style(save, save_style);
        }
        if (save.clicked()) {
            saved = name.text();
            window.redraw();
        }
        if (cancel.clicked() || reset.clicked()) {
            name.text(saved);
            ui::modern::clear_style(save);
            save.position(341, 241);
        }
        save.enabled(!name.text().empty());
    }
    ui::stop_timer(theme_timer);
}
