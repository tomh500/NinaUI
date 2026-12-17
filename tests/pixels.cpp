#include "surface.h"
#include <iostream>

#ifdef _WIN32
#include "win_reference.h"
#else
#include "cairo_reference.h"
#endif

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

namespace {
using nina_test::check;
using namespace ui::colors;

void draw_scene(ui::Canvas& canvas, Backend backend) {
    ui::fill_rect(canvas, {{0, 0}, {192, 144}}, white);
    ui::draw_image(canvas, {{8, 8}, {4, 4}}, "tests/透明.png");
    ui::fill_rounded_rect(canvas, {{32, 8}, {60, 40}}, 10, green);
    const bool opaque = backend == Backend::GDI;
    const ui::Rect first{{104, 8}, {36, 36}};
    if (opaque) {
        try {
            canvas.fill_rect(first, {255, 0, 0, 128});
            throw std::runtime_error("GDI accepted vector alpha");
        } catch (const ui::UIError& error) {
            check(error.code() == ui::make_error_code(ui::Error::unsupported), "GDI alpha error");
        }
    }
    ui::fill_rect(canvas, first, opaque ? red : ui::Color{255, 0, 0, 128});
    ui::fill_rect(canvas, {{120, 24}, {36, 36}}, opaque ? blue : ui::Color{0, 0, 255, 128});
    ui::set_font(canvas, {"Sans", 20});
    ui::draw_text(canvas, {{8, 64}, {150, 36}}, "你好");
    ui::translate(canvas, 12, 108);
    ui::scale(canvas, 2, 2);
    ui::fill_rect(canvas, {{4, 2}, {14, 10}}, blue);
}

void compare(Backend backend) {
    std::cout << "backend " << static_cast<int>(backend) << std::endl;
    const auto expected = nina_test::reference(backend);
    ui::detail::Node node;
    node.paint = [backend](ui::Canvas& canvas) { draw_scene(canvas, backend); };
    const auto actual = nina_test::render(backend, [&](ui::detail::Painter& painter) {
        ui::detail::paint(node, painter);
    });
    check(expected.size() == actual.size(), "surface size");
    int text_pixels = 0;
    int different = 0;
    for (int y = 0; y < 144; ++y) {
        for (int x = 0; x < 192; ++x) {
            const auto index = y * 192 + x;
            const auto pixel = actual[index] & 0xffffffu;
            const auto native = expected[index] & 0xffffffu;
            if (y >= 64 && y < 100 && pixel != 0xffffffu) {
                ++text_pixels;
            }
            // 目标均为不透明 RGB。允许各原生合成路径对预乘色分量的舍入差异。
            for (int shift : {0, 8, 16}) {
                const int a = (pixel >> shift) & 255;
                const int b = (native >> shift) & 255;
                if (std::abs(a - b) > 2) {
                    if (++different <= 6) {
                        std::cerr << "(" << x << ", " << y << ") " << std::hex << pixel
                                  << " expected " << native << std::dec << '\n';
                    }
                    break;
                }
            }
        }
    }
    if (different) {
        std::cerr << different << " different pixels\n";
    }
    check(different == 0, "native reference");
    check(text_pixels > 50, "empty text");
    auto rgb = [&](int x, int y) { return actual[y * 192 + x] & 0xffffffu; };
    check(rgb(32, 8) == 0xffffffu && rgb(50, 20) == 0x008000u, "rounded corner");
    check(rgb(19, 112) == 0xffffffu && rgb(20, 112) == 255 && rgb(47, 131) == 255 &&
          rgb(48, 132) == 0xffffffu, "transformed bounds");
    check(rgb(8, 8) == 0xffffffu && rgb(8, 8) > rgb(9, 8) && rgb(9, 8) > rgb(10, 8) &&
          rgb(10, 8) > rgb(11, 8) && rgb(11, 8) == 0x1400beu, "PNG opacity ramp");

    node.paint = [](ui::Canvas& canvas) {
        canvas.fill_rect({{0, 0}, {192, 144}}, white);
        canvas.draw_image({{8, 8}, {32, 32}}, "tests/透明.png");
    };
    const auto scaled = nina_test::render(backend, [&](ui::detail::Painter& painter) {
        ui::detail::paint(node, painter);
    });
    check((scaled[8 * 192 + 39] & 0xffffffu) == 0x1400beu, "faded PNG edge");
    check((scaled[8 * 192 + 40] & 0xffffffu) == 0xffffffu, "PNG overflow");
}
} // namespace

int main() {
    try {
        for (auto backend : {Backend::GDI, Backend::GDIPlus, Backend::Direct2D, Backend::Cairo}) {
            if (ui::supports(backend)) {
                compare(backend);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
