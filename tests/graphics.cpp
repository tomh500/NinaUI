#include <NinaUI>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

namespace {
static_assert(ui::detail::corner_diameter({60, 50}, 0) == 0);
static_assert(ui::detail::corner_diameter({60, 50}, 7) == 14);
static_assert(ui::detail::corner_diameter({60, 50}, 25) == 50);
static_assert(ui::detail::corner_diameter({25, 49}, 13) == 25);
static_assert(ui::detail::corner_diameter({60, 1}, INT32_MAX) == 1);
static_assert(ui::detail::corner_diameter({INT32_MAX, INT32_MAX}, INT32_MAX) == INT32_MAX);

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

void draw_frame(ui::Canvas& canvas, Backend backend) {
    using namespace ui::colors;
    static_assert(noexcept(ui::request_frame(canvas)));
    const ui::Rect box{{12, 44}, {60, 50}};
    const std::vector<ui::Point> triangle{{100, 44}, {80, 94}, {120, 94}};
    const float infinity = std::numeric_limits<float>::infinity();
    // 两种入口都应在到达原生后端前拒绝相同的非法参数。
    expect_error(ui::Error::invalid_argument, [&] { ui::set_stroke_width(canvas, 0); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.stroke_width(0); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.font({"Sans", -1}); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.scale(1, -1); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.translate(infinity, 0); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.draw_polygon({{1, 1}, {2, 2}}, red); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.fill_circle({0, 0}, 0, blue); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.draw_rect({{INT32_MAX, 0}, {2, 2}}, red); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.draw_rounded_rect(box, -1, red); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.fill_rounded_rect(box, INT32_MIN, red); });
    expect_error(ui::Error::invalid_argument, [&] { canvas.fill_rounded_rect({{}, {0, 1}}, 5, blue); });
    expect_error(ui::Error::invalid_argument, [&] {
        canvas.draw_rounded_rect({{0, INT32_MAX}, {2, 2}}, 0, blue);
    });
    expect_error(ui::Error::native_failure, [&] { canvas.draw_image(box, "tests/missing-image.png"); });

    // 同一帧内交替使用成员和自由函数，复用字体、线宽和变换。
    ui::fill_rect(canvas, {{0, 0}, {320, 200}}, white);
    ui::set_font(canvas, {"Sans", 16, true});
    canvas.stroke_width(2);
    ui::draw_text(canvas, {{12, 8}, {280, 28}}, "NinaUI 绘图测试");
    ui::draw_line(canvas, {10, 36}, {290, 36}, black);
    canvas.fill_rect(box, blue);
    ui::draw_rect(canvas, box, black);
    ui::fill_polygon(canvas, triangle, green);
    ui::draw_polygon(canvas, triangle, black);
    ui::fill_circle(canvas, {160, 70}, 24, red);
    ui::draw_circle(canvas, {160, 70}, 24, black);
    auto translucent = [&] { ui::fill_ellipse(canvas, box, {255, 128, 0, 120}); };
    const ui::Rect pill{{184, 124}, {105, 33}};
    auto overlay = [&] { canvas.fill_rounded_rect(pill, INT32_MAX, {80, 140, 240, 180}); };
    if (backend == Backend::GDI) {
        expect_error(ui::Error::unsupported, translucent);
        expect_error(ui::Error::unsupported, overlay);
        canvas.fill_rounded_rect(pill, INT32_MAX, blue);
    } else {
        translucent();
        overlay();
        canvas.fill_rect(box, transparent);
    }
    ui::draw_rounded_rect(canvas, pill, INT32_MAX, black);
    canvas.fill_rounded_rect({{184, 166}, {50, 24}}, 0, green);
    canvas.draw_rounded_rect({{184, 166}, {50, 24}}, 0, black);
    ui::draw_ellipse(canvas, box, black);
    // PNG 夹具有四列不同的透明度。GDI 也能绘制带透明通道的图片。
    canvas.draw_image({{200, 44}, {64, 64}}, "tests/透明.png");
    ui::translate(canvas, 0, 80);
    ui::scale(canvas, 1.25f, 0.85f);
    ui::set_stroke_width(canvas, 1);
    canvas.draw_rect(box, green);
    ui::fill_rounded_rect(canvas, box, 6, blue);
    canvas.draw_rounded_rect(box, 6, black);
    ui::draw_image(canvas, {{80, 44}, {48, 48}}, "tests/透明.png");
}

void test_backend(ui::Application& app, Backend backend) {
    ui::WindowOptions options;
    options.backend = backend;
    options.id = {500};
    options.size = {320, 200};
    std::error_code error;
    auto window = ui::create_window(options, error);
    if (!ui::supports(backend)) {
        check(!window.valid() && !ui::exists(options.id), "failed creation retained ID");
        check(error == ui::make_error_code(ui::Error::unsupported), "unsupported backend error");
        return;
    }
    if (error) {
        throw std::system_error(error, "create_window");
    }
    check(window.backend() == backend, "unexpected backend substitution");
    const auto unavailable = backend == Backend::Cairo ? Backend::GDI : Backend::Cairo;
    expect_error(ui::Error::unsupported, [&] { window.backend(unavailable); });
    check(window.backend() == backend, "failed switch changed backend");

    // 先让绘制异常越过原生回调，在 run 的 C++ 边界接收，再复用同一窗口。
    struct PaintFailure {};
    window.on_paint([](ui::Canvas&) { throw PaintFailure{}; });
    window.show();
    try {
        app.run();
        throw std::runtime_error("paint exception lost");
    } catch (const PaintFailure&) {
    }

    int frames = 0;
    auto lease = std::make_shared<int>(0);
    std::weak_ptr<int> lifetime = lease;
    window.on_paint([&, lease](ui::Canvas& canvas) {
        check(window.backend() == backend, "unexpected backend during paint");
        draw_frame(canvas, backend);
        ++frames;
        ++*lease;
        app.quit();
    });
    lease.reset();
    for (int frame = 0; frame < 4; ++frame) {
        if (frame == 2) {
            window.size(340, 220);
            window.backend(Backend::Auto);
            check(window.backend() != Backend::Auto, "unresolved Auto");
            window.backend(backend);
        }
        const int previous = frames;
        window.redraw();
        check(app.run() == 0 && frames > previous, "redraw did not produce a frame");
    }
    check(!lifetime.expired(), "paint callback released too early");
    window.destroy();
    check(lifetime.expired() && !ui::exists(options.id), "paint callback or window retained");
    expect_error(ui::Error::destroyed, [&] { window.redraw(); });
}
} // namespace

int main() {
    try {
        ui::Application app;
        const auto watchdog = ui::start_timer(10000, [] { throw std::runtime_error("paint timeout"); });
        for (auto backend : {Backend::GDI, Backend::GDIPlus, Backend::Direct2D, Backend::Cairo}) {
            std::cout << "GraphicsBackend " << static_cast<int>(backend) << std::endl;
            test_backend(app, backend);
        }
        ui::stop_timer(watchdog);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
