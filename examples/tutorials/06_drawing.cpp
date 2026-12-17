#include <NinaUI>

namespace ui = NinaUI;

// 系统可能多次请求重绘。每次从背景开始，画布只在本次调用内有效。
void draw_sunrise(ui::Canvas& canvas) {
    // 矩形由左上角和尺寸组成，颜色由红、绿、蓝三个分量组成。
    ui::fill_rect(canvas, {{0, 0}, {480, 300}}, {255, 234, 211});
    ui::fill_circle(canvas, {326, 110}, 50, {249, 149, 83});
    ui::fill_polygon(canvas, {{0, 180}, {148, 52}, {320, 180}}, {104, 141, 157});
    ui::fill_polygon(canvas, {{174, 180}, {410, 90}, {480, 132}, {480, 180}}, {43, 91, 110});
    ui::fill_rect(canvas, {{0, 180}, {480, 120}}, {51, 116, 136});

    ui::set_stroke_width(canvas, 3);
    for (int i = 0; i < 6; ++i) {
        const int y = 194 + i * 14;
        const int radius = 40 - i * 6;
        ui::draw_line(canvas, {326 - radius, y}, {326 + radius, y}, {255, 205, 142});
    }
}

int main() {
    ui::init();
    ui::WindowOptions options;
    options.title = "湖上日出";
    options.size = {480, 300};
    options.resizable = false;
    auto window = ui::create_window(options);
    ui::on_paint(window, draw_sunrise);
    ui::show(window);
    const int result = ui::run();
    ui::shutdown();
    return result;
}
