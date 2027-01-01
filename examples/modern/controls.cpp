#include <NinaModern>
#include <string_view>

namespace ui = NinaUI;
namespace style = ui::modern;

int main(int argc, char** argv) {
    ui::init();
    ui::WindowOptions options{"控件与动效", {460, 356}};
    options.backend = ui::drawing_backend();
    options.resizable = false;
    auto window = ui::create_window(options);
    style::apply(window);

    auto motion = ui::create_switch(window);
    auto hints = ui::create_check_box(window, "显示百分比");
    auto first = ui::create_radio_button(window, "线性");
    auto second = ui::create_radio_button(window, "缓出");
    auto amount = ui::create_slider(window);
    auto bar = ui::create_progress_bar(window);
    style::apply(motion).position(376, 74).size(50, 28).checked(true);
    style::apply(hints).position(32, 118).size(215, 30).checked(true);
    style::apply(first).position(258, 118).size(76, 30);
    style::apply(second).position(351, 118).size(76, 30).checked(true);
    style::apply(amount).position(28, 214).size(404, 34).value(68);
    style::apply(bar).position(32, 257).size(396, 12).value(68);
    auto reset = ui::create_button(window, "还原", style::primary);
    reset.position(323, 290).size(108, 42);

    ui::on_paint(window, [&](ui::Canvas& canvas) {
        const auto theme = style::theme();
        canvas.fill_rect({{}, options.size}, theme.surface);
        canvas.font({"Sans", 21, true}).draw_text({{32, 22}, {340, 40}}, "控件与动效", theme.foreground);
        canvas.font({"Sans", 15}).draw_text({{32, 78}, {220, 28}}, "启用动画", theme.foreground);
        canvas.draw_line({32, 164}, {428, 164}, theme.border);
        canvas.draw_text({{32, 181}, {220, 28}}, "目标进度", theme.foreground);
        if (hints.checked()) {
            ui::draw_text_center(canvas, {{363, 178}, {65, 28}}, std::to_string(amount.value()) + "%",
                                 theme.accent, {"Sans", 15, true});
        }
    });
    auto update = [&] {
        style::animate(bar, amount.value(), std::chrono::milliseconds(220),
                       first.checked() ? style::Easing::Linear : style::Easing::EaseOut);
        window.redraw();
    };
    auto change_motion = [&] {
        style::ThemeOptions settings;
        settings.light.motion = settings.dark.motion = motion.checked();
        style::set_theme(settings);
        update();
    };
    ui::on_change(amount, update);
    ui::on_change(hints, [&] { window.redraw(); });
    ui::on_change(motion, change_motion);
    ui::on_change(first, update);
    ui::on_change(second, update);
    ui::on_click(reset, [&] {
        motion.checked(true);
        hints.checked(true);
        second.checked(true);
        amount.value(68);
        change_motion();
    });
    ui::show(window);
    if (argc == 2 && std::string_view(argv[1]) == "--smoke") {
        amount.value(95);
        update();
        ui::start_timer(420, [&] { ui::quit(bar.value() == 95 ? 0 : 1); });
    }
    const auto result = ui::run();
    ui::shutdown();
    return result;
}
