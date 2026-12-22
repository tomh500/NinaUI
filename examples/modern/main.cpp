#include <NinaModern>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::Application app;
    ui::WindowOptions options;
    options.title = "NinaUI   ·   我的工作区";
    options.size = {500, 286};
    options.resizable = false;
    ui::Window window(options);
    ui::modern::ThemeOptions appearance;
    ui::modern::set_theme(appearance);
    ui::modern::apply(window);
    // 样式值与业务事件分离。未指定的颜色继续使用全局明暗主题。
    ui::modern::ButtonStyle defaults;
    defaults.normal.radius = 10;
    defaults.normal.font = ui::FontOptions{"Sans", 14, true, ui::TextAlign::Center};
    defaults.hovered.border = ui::Color{70, 145, 205};
    ui::modern::set_style(window, defaults);
    ui::modern::ButtonStyle save_style;
    save_style.hovered.background = ui::Color{28, 120, 200};
    save_style.hovered.foreground = ui::colors::white;
    save_style.pressed.background = ui::Color{20, 92, 160};
    auto file = ui::MenuBar(window).add_menu("文件");
    auto reset = file.add_item("还原并清除按钮覆盖");
    auto restyle = file.add_item("应用保存按钮样式");
    auto close = file.add_item("关闭");

    ui::TextBox name(window, "Nina");
    name.position(36, 108).size(428, 36);
    ui::Button cancel(window, "还原");
    ui::Button save(window, "保存更改");
    cancel.position(220, 214).size(108, 42);
    save.position(338, 214).size(130, 42).draggable(true);
    ui::modern::apply(cancel, ui::modern::Style::Standard);
    ui::modern::set_style(save, save_style);

    ui::ComboBox modes(window);
    modes.items({"跟随系统", "浅色", "深色"}).value(0).position(320, 156).size(144, 30);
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
        canvas.font({"Sans", 23, true}).draw_text({{34, 27}, {420, 42}}, "工作区名称", palette.foreground);
        canvas.font({"Sans", 14}).draw_text({{35, 72}, {424, 30}},
                                             "按钮继承窗口样式。还原后清除保存按钮的局部悬停颜色。", palette.foreground);
        canvas.fill_circle({42, 174}, 5, {15, 132, 94});
        canvas.draw_text({{56, 162}, {250, 25}}, "已保存   " + saved, palette.foreground);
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
            save.position(338, 214);
        }
        save.enabled(!name.text().empty());
    }
    ui::stop_timer(theme_timer);
}
