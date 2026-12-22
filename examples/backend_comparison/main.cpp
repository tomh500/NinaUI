#include <NinaUI>
#include <iostream>
#include <string_view>
#include <vector>

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

namespace {
struct Engine {
    Backend backend;
    const char* name;
};

constexpr Engine engines[] = {
    {Backend::GDI, "GDI"},
    {Backend::GDIPlus, "GDI+"},
    {Backend::Direct2D, "Direct2D"},
    {Backend::Cairo, "Cairo"},
};

void draw_sample(ui::Canvas& canvas, Backend backend) {
    constexpr ui::Color ink{23, 46, 70};
    constexpr ui::Color blue{35, 95, 203};
    constexpr ui::Color mint{28, 184, 155};
    const bool opaque = backend == Backend::GDI;
    canvas.fill_rect({{0, 0}, {600, 472}}, {246, 249, 252});
    canvas.font({"Sans", 26, true});
    for (auto engine : engines) {
        if (backend == engine.backend) {
            canvas.draw_text({{30, 24}, {400, 46}}, engine.name, ink);
        }
    }
    canvas.stroke_width(2);
    canvas.draw_line({30, 78}, {570, 78}, {206, 220, 229});
    canvas.fill_circle({112, 173}, 61, blue);
    // 经典 GDI 不支持矢量半透明色，在标题下方明确展示这一差异。
    canvas.fill_circle({172, 173}, 61, opaque ? mint : ui::Color{28, 184, 155, 165});
    canvas.font({"Sans", 15});
    canvas.draw_text({{52, 248}, {200, 30}}, opaque ? "不透明填充" : "半透明叠加", ink);
    canvas.draw_text({{353, 248}, {200, 30}}, "平移与缩放", ink);
    // 组合图形只创建一次，四个后端和之后的重绘共享同一份绘图函数。
    static const ui::Drawing diamonds([
        blue, mint, diamond = std::vector<ui::Point>{{0, -65}, {98, 0}, {0, 65}, {-98, 0}}
    ](ui::Canvas& local) {
        for (int i = 0; i < 5; ++i) {
            ui::draw_polygon(local, diamond, i % 2 ? mint : blue);
            ui::scale(local, 0.78f, 0.78f);
        }
    });
    ui::with_state(canvas, [&](ui::Canvas& local) {
        ui::translate(local, 410, 173);
        ui::draw(local, diamonds);
    });

    // 将曲线限制在图表内。恢复画布后，底下的图例仍能正常绘制。
    ui::Path area;
    area.move_to({0, 356}).cubic_to({125, 224}, {116, 414}, {260, 302});
    area.cubic_to({338, 244}, {422, 420}, {610, 270});
    area.line_to({610, 368}).line_to({0, 368}).close();
    ui::with_state(canvas, [&](ui::Canvas& local) {
        ui::clip_rect(local, {{30, 280}, {540, 76}});
        if (ui::supports_gradient(backend)) {
            ui::fill_path(local, area, ui::LinearGradient{{30, 0}, {570, 0}, blue, mint});
        } else {
            ui::fill_path(local, area, blue);
        }
        ui::draw_path(local, area, ink);
    });
    ui::draw_text(canvas, {{30, 362}, {540, 28}}, opaque ? "曲线路径 · 纯色" : "曲线路径 · 线性渐变", ink);
}
} // namespace

int main(int argc, char** argv) {
    try {
        ui::Application app;
        ui::Window window(ui::WindowOptions{"NinaUI · 绘图后端对比", {600, 472}, false});
        window.on_paint([&](ui::Canvas& canvas) { draw_sample(canvas, window.backend()); });
        // 保存每个按钮的所有权。未编入当前平台的后端保留为禁用项。
        std::vector<ui::Button> buttons;
        int x = 30;
        for (auto engine : engines) {
            auto& button = buttons.emplace_back(window, engine.name);
            button.position(x, 400).size(126, 40).enabled(ui::supports(engine.backend));
            button.on_click([&, engine] {
                try {
                    window.backend(engine.backend);
                } catch (const ui::UIError& error) {
                    ui::message(window, "切换绘图后端失败", error.what());
                }
            });
            x += 138;
        }
        window.show();
        if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
            ui::start_timer(250, [&] { window.destroy(); });
        }
        return app.run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
