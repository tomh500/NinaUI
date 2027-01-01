#include <NinaUI>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::init();
    auto window = ui::create_window("我的第一个绘图按钮", {360, 168});
    ui::set_backend(window, ui::drawing_backend());

    ui::ButtonFace face{{67, 108, 233}};
    face.gradient_end = ui::Color{41, 73, 195};
    auto button = ui::create_button(window, "保存更改", face);
    ui::set_position(button, {102, 88});
    ui::set_size(button, {156, 48});
    ui::on_click(button, [&] { ui::set_text(button, "已保存"); });

    ui::on_paint(window, [](ui::Canvas& canvas) {
        ui::fill_rect(canvas, {{0, 0}, {360, 168}}, ui::colors::white);
        ui::draw_text_center(canvas, {{20, 28}, {320, 40}}, "工作区设置", {29, 39, 63},
                             {"Sans", 21, true});
    });
    ui::show(window);
    if (argc == 2 && std::string_view(argv[1]) == "--smoke") {
        ui::start_timer(300, [] { ui::quit(); });
    }
    const auto result = ui::run();
    ui::shutdown();
    return result;
}
