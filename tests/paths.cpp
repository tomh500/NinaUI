#include "surface.h"
#include <iostream>

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;
using Painter = ui::detail::Painter;
using namespace ui::colors;

namespace {
constexpr int kWidth = 192;
constexpr int kHeight = 144;

void check(bool condition, const char* operation) {
    if (!condition) {
        throw std::runtime_error(operation);
    }
}

template <class Function>
void expect_error(ui::Error expected, Function operation) {
    try {
        operation();
    } catch (const ui::UIError& error) {
        if (error.code() != ui::make_error_code(expected)) {
            throw;
        }
        return;
    }
    throw std::runtime_error("expected UIError");
}

ui::Path arch() {
    ui::Path path;
    expect_error(ui::Error::invalid_argument, [&] { ui::line_to(path, {5, 5}); });
    ui::move_to(path, {9, 9});
    ui::move_to(path, {0, 60});
    check(path.empty(), "only a starting point");
    expect_error(ui::Error::invalid_argument, [&] { ui::close(path); });
    ui::cubic_to(path, {0, 0}, {120, 0}, {120, 60});
    ui::line_to(path, {120, 80});
    ui::line_to(path, {0, 80});
    ui::close(path);
    expect_error(ui::Error::invalid_argument, [&] { path.cubic_to({}, {}, {}); });
    // 与外圈同方向的开放内圈。奇偶填充后中央应保留一个孔。
    path.move_to({50, 36}).line_to({70, 36}).line_to({70, 56}).line_to({50, 56});
    return path;
}

void scene(ui::Canvas& canvas, Backend backend) {
    const ui::LinearGradient gradient{{20, 0}, {100, 0}, red, blue};
    auto original = arch();
    const auto path = original;
    ui::clear(original);
    check(original.empty() && !path.empty(), "copy path");
    ui::fill_rect(canvas, {{0, 0}, {kWidth, kHeight}}, white);
    for (int x : {8388608, INT32_MAX - 100, INT32_MIN}) {
        ui::save(canvas);
        ui::clip_rect(canvas, {{x, 0}, {50, 100}});
        ui::fill_rect(canvas, {{0, 0}, {kWidth, kHeight}}, black);
        ui::restore(canvas);
    }
    ui::set_stroke_width(canvas, 6);
    ui::set_font(canvas, {"Sans", 22, true});
    expect_error(ui::Error::invalid_argument, [&] { ui::restore(canvas); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.clip_rect({{INT32_MAX, 0}, {1, 1}}); });
    expect_error(ui::Error::invalid_argument, [&] { ui::clip_rect(canvas, {{0, 0}, {0, 1}}); });
    expect_error(ui::Error::invalid_argument, [&] {
        canvas.fill_path(path, ui::LinearGradient{{0, 0}, {0, 0}, red, blue});
    });
    ui::save(canvas);
    ui::translate(canvas, 10, 4);
    ui::clip_rect(canvas, {{20, 0}, {106, 72}});
    canvas.save();
    canvas.clip_rect({{0, 0}, {100, 68}});
    canvas.stroke_width(1).font({"Sans", 4});
    if (backend == Backend::GDI) {
        check(!ui::supports_gradient(backend), "GDI gradient support");
        expect_error(ui::Error::unsupported, [&] { canvas.fill_path(path, gradient); });
        canvas.fill_path(path, red);
    } else {
        check(ui::supports_gradient(backend), "gradient support");
        ui::fill_path(canvas, path, gradient);
    }
    canvas.save();
    canvas.clip_rect({{120, 0}, {8, 8}});
    canvas.fill_rect({{0, 0}, {140, 80}}, black);
    canvas.scale(1.5f, 2.0f);
    canvas.restore();
    canvas.restore();
    canvas.fill_rect({{103, 10}, {7, 7}}, green);
    ui::restore(canvas);
    ui::draw_text(canvas, {{4, 86}, {128, 44}}, "曲线 Nina", black);
    ui::Path stroke;
    stroke.move_to({142, 20}).line_to({180, 20}).line_to({180, 60});
    ui::draw_path(canvas, stroke, black);
    if (backend != Backend::GDI) {
        ui::fill_rect(canvas, {{130, 80}, {60, 30}}, ui::LinearGradient{{140, 80}, {160, 80}, red, blue});
    }
    // 故意留下没有显式保存的裁剪和未配对的 save。EndDraw 仍需成功。
    canvas.clip_rect({{0, 0}, {12, 12}});
    canvas.save();
    canvas.clip_rect({{0, 0}, {8, 8}});
}

void verify(Backend backend) {
    std::cout << "backend " << static_cast<int>(backend) << std::endl;
    const auto rounded = nina_test::render(backend, [&](Painter& painter) {
        ui::detail::Node node;
        node.paint = [&](ui::Canvas& canvas) {
            const ui::Rect area{{4, 4}, {84, 40}};
            canvas.fill_rect({{}, {92, 48}}, ui::colors::white);
            expect_error(ui::Error::invalid_argument, [&] {
                canvas.fill_gradient({{0, INT32_MAX}, {20, 20}}, red, blue);
            });
            expect_error(ui::Error::invalid_argument, [&] { canvas.fill_gradient(area, red, blue, -1); });
            if (backend == Backend::GDI) {
                expect_error(ui::Error::unsupported, [&] { ui::fill_gradient(canvas, area, red, blue, 14); });
                return;
            }
            ui::fill_gradient(canvas, area, red, blue, 14);
            ui::draw_text_center(canvas, area, "A", ui::colors::white);
        };
        ui::detail::paint(node, painter);
    }, 92, 48);
    if (backend != Backend::GDI) {
        const auto pixel = [&](int x, int y) { return rounded.at(y * 92 + x) & 0xffffffu; };
        check(pixel(4, 4) == 0xffffff && (pixel(25, 10) >> 16) > (pixel(25, 37) >> 16) &&
              (pixel(25, 10) & 255) < (pixel(25, 37) & 255), "rounded gradient ramp");
    }
    const auto pixels = nina_test::render(backend, [&](Painter& painter) {
        ui::detail::Node node;
        node.paint = [](ui::Canvas& canvas) {
            canvas.save();
            canvas.translate(40, 20);
            canvas.clip_rect({{0, 0}, {3, 3}});
            canvas.save();
            throw ui::UIError(ui::Error::creation_failed, "paint callback");
        };
        expect_error(ui::Error::creation_failed, [&] { ui::detail::paint(node, painter); });
        node.paint = [backend](ui::Canvas& canvas) { scene(canvas, backend); };
        ui::detail::paint(node, painter);
    });
    auto rgb = [&](int x, int y) { return pixels.at(y * kWidth + x) & 0xffffffu; };
    auto blank = [&](int x, int y) { return rgb(x, y) == 0xffffffu; };
    auto reddish = [&](int x, int y) { return (rgb(x, y) >> 16) > 170 && (rgb(x, y) & 255) < 85; };
    auto bluish = [&](int x, int y) { return (rgb(x, y) & 255) > 170 && (rgb(x, y) >> 16) < 85; };
    for (int y = 0; y < 80; ++y) {
        for (int x = 0; x < 135; ++x) {
            if (x < 30 || x >= 110 || y >= 72) {
                if (x < 112 || x > 121 || y < 13 || y > 21) {
                    if (!blank(x, y)) {
                        std::cerr << "unexpected pixel (" << x << ", " << y << ") = "
                                  << std::hex << rgb(x, y) << std::dec << '\n';
                        throw std::runtime_error("outside nested clips");
                    }
                }
            }
        }
    }
    check(blank(70, 12) && !blank(70, 26), "cubic boundary");
    check(blank(70, 50) && reddish(38, 50), "even-odd hole and left edge");
    check(rgb(116, 17) == 0x008000u, "outer clip after restore");
    check(rgb(155, 22) == 0 && blank(160, 39), "restored width and open stroke");
    if (backend != Backend::GDI) {
        check(bluish(102, 50), "gradient right edge");
        check(reddish(142, 95) && bluish(162, 95) && reddish(182, 95), "mirror gradient");
    }
    int ink = 0;
    for (int y = 86; y < 130; ++y) {
        for (int x = 4; x < 132; ++x) {
            ink += !blank(x, y);
        }
    }
    check(ink > 110, "text after restoring font and clip");
}
} // namespace

int main() {
    try {
        for (auto backend : {Backend::GDI, Backend::GDIPlus, Backend::Direct2D, Backend::Cairo}) {
            if (ui::supports(backend)) {
                verify(backend);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
