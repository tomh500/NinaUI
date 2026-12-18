#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::init();
    ui::WindowOptions options{"显示设置", {620, 370}};
    options.resizable = false;
    auto window = ui::create_window(options);
    auto general = ui::create_button(window, "显示");
    auto advanced = ui::create_button(window, "高级");
    auto language = ui::create_button(window, "English");
    auto status = ui::create_label(window, "");
    general.position(16, 20).size(110, 36);
    advanced.position(16, 66).size(110, 36);
    language.position(16, 316).size(110, 36);
    status.position(164, 322).size(410, 32);

    // 左栏和底栏属于主窗口，右侧视口单独裁剪并滚动。
    auto view = ui::create_scroll_view(window, {{144, 12}, {460, 290}}, 540);
    ui::WidgetOptions choices;
    choices.items = {"原始尺寸", "适应屏幕", "填充屏幕"};
    choices.position = {20, 56};
    choices.size = {320, 36};
#ifdef _WIN32
    choices.drop_down_rows = 3;
    ui::set_control_theme(view, ui::ControlTheme{{34, 39, 47}, {242, 245, 250}, {156, 162, 171}});
#endif
    auto scale = ui::create_combo_box(view, choices);
    auto strength = ui::create_slider(view);
    auto sharpen = ui::create_check_box(view, "锐化");
    auto profile = ui::create_text_box(view, "Default");
    scale.value(1);
    strength.position(20, 156).size(320, 40).value(50);
    sharpen.position(20, 310).size(320, 36).checked(true);
    profile.position(20, 418).size(320, 36);

    bool english = false;
    auto refresh = [&] {
        status.text(scale.text() + "   " + std::to_string(strength.value()) + "%");
    };
    view.on_paint([&](ui::Canvas& canvas) {
        canvas.fill_rect({{}, view.size()}, {34, 39, 47});
        auto heading = [&](int y, const std::string& name) {
            canvas.draw_text({view.to_viewport({20, y}), {360, 28}}, name, ui::colors::white);
        };
        heading(18, english ? "Scaling" : "缩放模式");
        heading(120, english ? "Intensity" : "强度");
        heading(264, english ? "Advanced" : "高级设置");
        heading(378, english ? "Profile" : "配置名称");
    });
    general.on_click([&] { view.scroll_to(0); });
    advanced.on_click([&] { view.scroll_to(view.content_height()); });
    scale.on_change(refresh);
    strength.on_change(refresh);
    sharpen.on_change([&] { strength.enabled(sharpen.checked()); });
    language.on_click([&] {
        english = !english;
        language.text(english ? "中文" : "English");
        general.text(english ? "Display" : "显示");
        advanced.text(english ? "Advanced" : "高级");
        sharpen.text(english ? "Sharpen" : "锐化");
        if (english) {
            ui::set_items(scale, {"Original", "Fit", "Fill"});
        } else {
            ui::set_items(scale, {"原始尺寸", "适应屏幕", "填充屏幕"});
        }
        refresh();
        view.redraw();
    });
    refresh();
    ui::show(window);
    const int result = ui::run();
    ui::shutdown();
    return result;
}
