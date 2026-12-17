#include <NinaUI>
#ifdef USE_MODERN
#include <NinaModern>
#endif
namespace ui = NinaUI;

int main() {
    if (ui::make_error_code(ui::Error::success).message() != "\xe6\x88\x90\xe5\x8a\x9f") {
        return 4;
    }
    std::error_code ec;
    ui::init(ec);
    if (!ui::supports(ui::GraphicsBackend::Auto)) {
        return ec == ui::make_error_code(ui::Error::backend_unavailable) ? 0 : 2;
    }
    if (ec) {
        return 3;
    }
#ifdef TEST_UTF8
    const std::string title = "你好，NinaUI · 日本語 🌱";
    if (title != "\xe4\xbd\xa0\xe5\xa5\xbd\xef\xbc\x8cNinaUI \xc2\xb7 "
                 "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e \xf0\x9f\x8c\xb1") {
        return 5;
    }
#else
    const std::string title = "NinaUI";
#endif
    auto window = ui::create_window(title);
    auto button = ui::create_button(window, title);
    auto label = ui::create_label(window, title);
    ui::row(window, {label, ui::fixed(button, 132)});
    ui::set_file_drop(window, true);
#ifdef USE_MODERN
    ui::modern::apply(button);
#endif
    const bool ok = ui::get_title(window) == title && ui::get_text(button) == title &&
                    ui::get_text(label) == title && button.size().width == 132 &&
                    window.file_drop() && ui::dropped_files(window).empty();
    ui::shutdown();
    return ok && !ui::valid(window) && !ui::valid(button) && !ui::valid(label) ? 0 : 1;
}
