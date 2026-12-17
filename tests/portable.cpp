#include <NinaUI>

namespace ui = NinaUI;
static_assert(!ui::supports(ui::GraphicsBackend::Auto));
static_assert(!ui::supports(ui::GraphicsBackend::GDIPlus));
static_assert(!ui::supports(ui::GraphicsBackend::Cairo));
static_assert(!ui::supports_gradient(ui::GraphicsBackend::Direct2D));

// 纯接口构建也要能够编译与桌面相同的绘图代码。
void draw(ui::Canvas& canvas) {
    ui::Path path;
    path.move_to({0, 0}).cubic_to({4, 16}, {12, 16}, {16, 0}).close();
    ui::save(canvas);
    ui::clip_rect(canvas, {{0, 0}, {16, 16}});
    ui::fill_path(canvas, path, ui::LinearGradient{{0, 0}, {16, 0}, ui::colors::red, ui::colors::blue});
    ui::restore(canvas);
}

int main() {
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::error_code ec;
        ui::init(ec);
        if (ec != ui::make_error_code(ui::Error::backend_unavailable)) {
            return 3;
        }
        auto window = ui::create_window("No UI", ec);
        if (window.valid() || ec != ui::make_error_code(ui::Error::not_initialized)) {
            return 4;
        }
        try {
            ui::init();
            return 1;
        } catch (const ui::UIError& error) {
            if (error.code() != ui::make_error_code(ui::Error::backend_unavailable)) {
                return 2;
            }
        }
    }
}
