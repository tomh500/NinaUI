#include <NinaModern>
#include <nina/native.h>
#include "surface.h"
#include <iostream>
#include <stdexcept>
#ifndef _WIN32
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;
using Style = ui::modern::Style;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void themed_inputs() {
    ui::Window window("Inputs");
    ui::Window other("Native");
    ui::TextBox entry(window, "中文");
    ui::TextBox untouched(other, "原生");
    auto original = ui::native::handle(entry);
    ui::modern::apply(window);
    ui::ComboBox choice(window);
    choice.items({"一", "二"}).value(1);
    for (auto mode : {ui::modern::ThemeMode::Dark, ui::modern::ThemeMode::Light}) {
        ui::modern::ThemeOptions options;
        options.mode = mode;
        ui::modern::set_theme(options);
        check(ui::native::handle(entry) == original && entry.text() == "中文" && choice.value() == 1,
              "input identity or content changed with theme");
        check(!ui::detail::Access::node(other)->theme_brush, "theme escaped its window");
#ifdef _WIN32
        auto native = static_cast<HWND>(original);
        auto margins = SendMessageW(native, EM_GETMARGINS, 0, 0);
        check(LOWORD(margins) == MulDiv(9, GetDpiForWindow(native), 96) && LOWORD(margins) == HIWORD(margins),
              "input margins changed after WM_SETFONT");
#else
        const auto name = "nina-input-" + std::to_string(ui::detail::Access::node(window)->token);
        check(gtk_widget_has_css_class(GTK_WIDGET(ui::native::handle(window)), name.c_str()) &&
              !gtk_widget_has_css_class(GTK_WIDGET(ui::native::handle(other)), name.c_str()),
              "GTK input style scope");
#endif
    }
    ui::modern::set_theme({});
}

void motion_controls(ui::Application& app) {
    using namespace std::chrono_literals;
    namespace modern = ui::modern;
    ui::Window window("Motion");
    auto toggle = ui::create_switch(window);
    auto progress = ui::create_progress_bar(window);
    int changes = 0;
    toggle.on_change([&] { ++changes; });
    toggle.checked(true);
    progress.value(15);
    const auto before = ui::native::handle(toggle);
    const auto bar = ui::native::handle(progress);
    auto slider = ui::create_slider(window);
    auto box = ui::create_check_box(window, "提示");
    auto one = ui::create_radio_button(window, "一");
    auto two = ui::create_radio_button(window, "二");
    slider.value(64);
    box.checked(true);
    one.checked(true);
    const auto track = ui::native::handle(slider);
    for (int i = 0; i < 3; ++i) {
        modern::apply(slider);
        modern::apply(box);
        modern::apply(one);
        modern::apply(two);
#ifndef _WIN32
        const auto first = ui::detail::Access::node(one);
        const auto second = ui::detail::Access::node(two);
        check(first->theme_brush && first->theme_brush == second->theme_brush, "duplicate GTK style provider");
        modern::clear_style(one);
        check(!first->theme_brush && second->theme_brush, "clearing one radio affected its sibling");
#endif
        two.checked(true);
        check(!one.checked() && two.checked() && slider.value() == 64 && box.checked(), "styled state");
        modern::clear_style(slider);
        modern::clear_style(box);
        modern::clear_style(one);
        modern::clear_style(two);
        check(!one.checked() && two.checked() && ui::native::handle(slider) == track &&
              slider.value() == 64 && box.checked(), "native values or handles lost");
        one.checked(true);
    }
    modern::apply(toggle);
    modern::apply(progress);
    check(toggle.checked() && progress.value() == 15 && ui::native::handle(toggle) == before &&
          ui::native::handle(progress) == bar, "styling replaced the value or handle");
    auto wait = [&](unsigned ms) {
        const auto timer = ui::start_timer(ms, [&] { app.quit(); });
        app.run();
        ui::stop_timer(timer);
    };
    modern::animate(progress, 95, 500ms, modern::Easing::Linear);
    wait(80);
    const auto middle = progress.value();
    check(middle > 15 && middle < 95, "progress did not advance");
    modern::animate(progress, 3, 45ms, modern::Easing::Smooth);
    check(progress.value() == middle, "progress jumped on reversal");
    wait(110);
    check(progress.value() == 3, "progress did not finish");
    modern::animate(progress, 80);
    modern::stop_animation(progress);
    wait(40);
    check(progress.value() == 3, "stopped progress advanced");
    modern::animate(progress, 60);
    progress.value(20);
    wait(60);
    check(progress.value() == 20, "progress overwrote external update");
    modern::animate(progress, 51, 0ms);
    check(progress.value() == 51, "instant update");
    int requests = 0;
    modern::animate(progress, 90, 90ms);
    const auto repeat = ui::start_timer(4, [&] {
        modern::animate(progress, 90 + (++requests % 3), 90ms);
    });
    wait(150);
    ui::stop_timer(repeat);
    check(requests > 1 && progress.value() > 51, "rapid targets starved progress frames");
    modern::stop_animation(progress);
    for (const auto invalid : {-1, 101}) {
        try {
            modern::animate(progress, invalid);
            throw std::runtime_error("accepted out of range progress");
        } catch (const ui::UIError& error) {
            check(error.code() == ui::make_error_code(ui::Error::invalid_argument), "progress input error");
        }
    }
    modern::Motion offset;
    ui::Button button(window, "动画");
    float next = 1;
    float rendered = 0;
    button.on_paint([&](ui::Canvas& canvas, const ui::ButtonPaint&) {
        rendered = modern::animate(offset, canvas, next, 500ms);
    });
    const auto node = ui::detail::Access::node(button);
    const auto frame = [&] {
        nina_test::render(node->backend, [&](ui::detail::Painter& painter) {
            ui::detail::paint_button(*node, painter, {{{0, 0}, {120, 40}}, "动画"});
        }, 120, 40);
    };
    frame();
    check(rendered == 0 && node->frame_timer, "motion did not request its first frame");
    wait(60);
    frame();
    check(rendered > 0 && rendered < 1, "no intermediate motion sample");
    const auto previous = rendered;
    next = 0;
    frame();
    check(rendered >= previous && rendered < 1, "motion jumped on reversal");
    modern::ThemeOptions off;
    off.light.motion = off.dark.motion = false;
    modern::set_theme(off);
    modern::animate(progress, 89);
    toggle.checked(false);
    frame();
    check(progress.value() == 89 && !toggle.checked() && !changes && rendered == 0 &&
          !node->frame_timer && !node->display_frame, "disabled motion did not settle");
    modern::set_theme({});
    modern::animate(progress, 10);
    window.destroy();
    wait(50);
    check(!progress.valid() && !toggle.valid(), "motion survived parent destruction");
}

void invalid_settings(ui::Window& window) {
    namespace modern = ui::modern;
    const auto invalid = [](auto operation) {
        try {
            operation();
        } catch (const ui::UIError& error) {
            if (error.code() == ui::make_error_code(ui::Error::invalid_argument)) { return; }
            throw;
        }
        throw std::runtime_error("invalid Modern option accepted");
    };
    ui::Button button(window, "设置");
    const auto node = ui::detail::Access::node(button);
    const auto initial = modern::theme();
    modern::ThemeOptions options;
    options.mode = modern::ThemeMode::Light;
    options.light.radius = initial.radius + 1;
    options.dark.font.align = static_cast<ui::TextAlign>(-1);
    invalid([&] { modern::set_theme(options); });
    options.dark = modern::dark_theme();
    options.light.frame_clock = static_cast<ui::FrameClock>(-1);
    invalid([&] { modern::set_theme(options); });
    check(modern::theme().radius == initial.radius, "invalid theme changed the active theme");

    modern::Theme fixed;
    fixed.font.size = static_cast<float>(INT32_MAX);
    invalid([&] { modern::apply(button, Style::Standard, fixed); });
    invalid([&] { modern::apply(button, static_cast<Style>(-1)); });
    modern::ButtonStyle rule;
    rule.disabled.font = fixed.font;
    invalid([&] { modern::set_style(button, rule); });
    check(!node->button_paint && !modern::get_style(button).disabled.font, "invalid settings replaced native paint");
}

void inherited_styles(ui::Window& window) {
    namespace modern = ui::modern;
    auto panel = ui::create_panel(window, {{0, 0}, {200, 80}});
    auto& parent = ui::get_content(panel);
    auto button = ui::create_button(parent, "按钮", modern::primary);
    auto node = ui::detail::Access::node(button);
    ui::ButtonPaint state;
    state.bounds = {{0, 0}, {160, 44}};
    state.enabled = true;
    const auto background = [&] {
        const auto pixels = nina_test::render(node->backend, [&](ui::detail::Painter& painter) {
            ui::detail::paint_button(*node, painter, state);
        }, 160, 44);
        return pixels.at(22 * 160 + 12) & 0xffffffu;
    };

    modern::ButtonStyle root;
    root.normal.background = ui::Color{16, 32, 48};
    root.normal.motion = false;
    root.hovered.background = ui::Color{32, 48, 64};
    modern::set_style(window, root);
    check(background() == 0x102030u, "ancestor button style");
    modern::ButtonStyle group;
    group.normal.background = ui::Color{48, 64, 80};
    group.pressed.background = ui::Color{64, 80, 96};
    modern::set_style(parent, group);
    check(background() == 0x304050u, "nearer container style");
    modern::ButtonStyle local;
    local.normal.background = ui::Color{80, 96, 112};
    local.disabled.background = ui::Color{96, 112, 128};
    modern::set_style(button, local);
    local.normal.background.reset();
    check(background() == 0x506070u && modern::get_style(button).normal.background.has_value(),
          "local style is an independent copy");
    state.hovered = true;
    check(background() == 0x203040u, "hover overrides local normal");
    state.pressed = true;
    check(background() == 0x405060u, "pressed overrides inherited hover");
    state.enabled = false;
    check(background() == 0x607080u, "disabled style takes priority");
    state.enabled = true;
    state.hovered = state.pressed = false;
    modern::clear_style(button);
    check(background() == 0x304050u && !modern::get_style(button).normal.background,
          "clearing local style restores inheritance");
    modern::clear_style(parent);
    check(background() == 0x102030u, "clearing container style restores ancestor");
    modern::clear_style(window);
}

#ifdef _WIN32
struct NestedTheme {
    bool called = false;
    std::exception_ptr error;
};

LRESULT CALLBACK replace_theme(HWND handle, UINT message, WPARAM first, LPARAM second,
                               UINT_PTR id, DWORD_PTR data) noexcept {
    const auto result = DefSubclassProc(handle, message, first, second);
    if (message == WM_SETFONT && RemoveWindowSubclass(handle, replace_theme, id)) {
        auto& probe = *reinterpret_cast<NestedTheme*>(data);
        probe.called = true;
        try {
            ui::modern::ThemeOptions next;
            next.mode = ui::modern::ThemeMode::Light;
            next.light.surface = {42, 52, 62};
            ui::modern::set_theme(next);
        } catch (...) {
            probe.error = std::current_exception();
        }
    }
    return result;
}

void nested_theme_refresh() {
    NestedTheme probe;
    auto first = ui::create_window("First", {200, 100});
    auto second = ui::create_window("Second", {200, 100});
    auto input = ui::create_text_box(first, "字体变更");
    ui::modern::apply(first);
    ui::modern::apply(second);
    const auto handle = static_cast<HWND>(ui::native::handle(input));
    check(SetWindowSubclass(handle, replace_theme, 7, reinterpret_cast<DWORD_PTR>(&probe)) != FALSE,
          "register nested theme callback");
    ui::modern::ThemeOptions outer;
    outer.mode = ui::modern::ThemeMode::Light;
    ui::modern::set_theme(outer);
    if (probe.error) {
        std::rethrow_exception(probe.error);
    }
    check(probe.called, "missing WM_SETFONT during refresh");
    const auto last = ui::detail::Access::node(second);
    check(last->control_theme && last->control_theme->background.red == 42 &&
          ui::modern::theme().surface.red == 42, "superseded refresh overwrote a later window");
    ui::modern::set_theme({});
}
#endif

// 固定配色让按钮底色、焦点框和文字能独立核对，不依赖桌面主题。
void exercise(ui::Application& app, ui::Window& window, Style style, bool motion) {
    ui::modern::Theme theme;
    theme.surface = {240, 240, 240};
    theme.accent = {40, 140, 40};
    theme.foreground = {40, 40, 40};
    theme.on_accent = {240, 240, 240};
    theme.motion = motion;
    constexpr int kWidth = 160;
    constexpr int kHeight = 44;
    ui::Button button(window, "保存 Nina");
    button.size(kWidth, kHeight);
    ui::modern::apply(button, style, theme);
    auto node = ui::detail::Access::node(button);
    const auto handle = node->handle;
    ui::ButtonPaint state;
    state.bounds = {{0, 0}, button.size()};
    state.text = button.text();

    // 注入状态快照，不抢占真实焦点。使用 apply 注册的回调和对应平台的原生画笔。
    auto draw = [&] {
        state.enabled = button.enabled();
        const auto pixels = nina_test::render(node->backend, [&](ui::detail::Painter& painter) {
            ui::detail::paint_button(*node, painter, state);
        }, kWidth, kHeight);
        const auto rgb = [&](int x, int y) { return pixels.at(y * kWidth + x) & 0xffffffu; };
        const auto background = rgb(12, kHeight / 2);
        // 上边缘中央只有焦点框，避开圆角和内边框的抗锯齿区域。
        const bool ring = (rgb(kWidth / 2, 1) & 255) < 128;
        check(ring == (state.focused && state.enabled), "focus outline");
        int ink = 0;
        for (int y = 8; y < kHeight - 8; ++y) {
            for (int x = 24; x < kWidth - 24; ++x) {
                ink += rgb(x, y) != background;
            }
        }
        check(ink > 30, "missing label");
        return background;
    };

    const bool accent = style == Style::Accent;
    const auto normal = accent ? 0x288c28u : 0xf0f0f0u;
    const auto hover = accent ? 0x3c963cu : 0xe2e9e2u;
    const auto pressed = accent ? 0x287828u : 0xc8c8c8u;
    auto previous = normal;
    auto verify = [&](unsigned expected, const char* description) {
        auto actual = draw();
        if (motion && state.enabled && previous != expected) {
            check(actual == previous && node->frame_timer != 0, "transition did not start");
            // 隐藏的窗口不会自行重绘。等库的单帧计时器真实触发后，再提交下一帧。
            // 不要求系统在特定毫秒到达某个中间色，避免繁忙桌面跳帧导致误报。
            const auto timer = ui::start_timer(24, [&] {
                if (!node->frame_timer) {
                    const auto next = draw();
                    for (int shift : {0, 8, 16}) {
                        const auto from = (actual >> shift) & 255;
                        const auto value = (next >> shift) & 255;
                        const auto to = (expected >> shift) & 255;
                        check((from <= value && value <= to) || (from >= value && value >= to),
                              "color channel moved away from target");
                    }
                    actual = next;
                    if (!node->frame_timer) {
                        app.quit();
                    }
                }
            });
            app.run();
            ui::stop_timer(timer);
        }
        check(actual == expected, description);
        check(!node->frame_timer, "unexpected animation timer");
        check(draw() == expected && !node->frame_timer, "stable state restarted animation");
        previous = expected;
    };

    verify(normal, "normal");
    state.focused = true;
    verify(normal, "focus");
    state.hovered = true;
    verify(hover, "hover");
    state.pressed = true;
    verify(pressed, "press over hover");
    button.enabled(false);
    verify(0xe0e0e0u, "disabled overrides press and focus");
    state.hovered = false;
    state.pressed = false;
    button.enabled(true);
    verify(normal, "enabled again");
    state.focused = false;
    verify(normal, "lost focus");
    if (motion) {
        // 在过渡过程中恢复原生按钮，已经排队的下一帧也必须取消。
        state.hovered = true;
        check(draw() == normal && node->frame_timer, "missing pending frame");
    }
    button.on_paint({});
    check(node->handle == handle && !node->button_paint && !node->frame_timer, "restore native button");
    if (motion) {
        theme.frame_clock = ui::FrameClock::Display;
        ui::modern::apply(button, style, theme);
        state.hovered = false;
        draw();
        state.hovered = true;
        draw();
        const auto request = node->display_frame;
        check(request && !node->frame_timer, "display request not scheduled");
        ui::detail::schedule_frame(*node, ui::FrameClock::Display);
        check(request == node->display_frame, "display request not coalesced");
        ui::cancel_frame(button);
        check(!node->display_frame && !node->frame_timer, "display request not cancelled");
    }
}
} // namespace

int main() {
    try {
        ui::Application app;
        ui::Window window("Modern", {320, 160});
        invalid_settings(window);
        themed_inputs();
        motion_controls(app);
        inherited_styles(window);
#ifdef _WIN32
        nested_theme_refresh();
#endif
        for (auto style : {Style::Standard, Style::Accent}) {
            for (bool motion : {false, true}) {
                exercise(app, window, style, motion);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
