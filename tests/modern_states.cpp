#include <NinaModern>
#include "surface.h"
#include <iostream>
#include <stdexcept>

namespace ui = NinaUI;
using Style = ui::modern::Style;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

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
