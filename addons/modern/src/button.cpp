#include <NinaModern>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace NinaUI::modern {
namespace {
using Clock = std::chrono::steady_clock;

Color mix(Color from, Color to, float weight) {
    const auto blend = [weight](int a, int b) {
        return static_cast<std::uint8_t>(std::lround(a + (b - a) * weight));
    };
    return {blend(from.red, to.red), blend(from.green, to.green),
            blend(from.blue, to.blue), blend(from.alpha, to.alpha)};
}

// 每个按钮独立保留过渡进度，无须应用协调定时器与命中位置。反向移动时从当前颜色继续。
struct Transition {
    Color start{};
    Color target{};
    Clock::time_point since{};
    bool ready = false;

    Color sample(float progress) const {
        const float remaining = 1 - progress;
        return mix(start, target, 1 - remaining * remaining * remaining);
    }

    Color update(Canvas& canvas, Color color, bool motion, FrameClock clock) {
        const auto now = canvas.frame_time();
        if (!ready || !motion) {
            ready = true;
            start = target = color;
            since = now;
            return color;
        }
        float progress = (std::min)(1.0f, std::chrono::duration<float>(now - since).count() / 0.12f);
        if (color.red != target.red || color.green != target.green || color.blue != target.blue ||
            color.alpha != target.alpha) {
            start = sample(progress);
            target = color;
            since = now;
            progress = 0;
        }
        if (progress < 1 && (start.red != target.red || start.green != target.green ||
                             start.blue != target.blue || start.alpha != target.alpha)) {
            canvas.request_frame(clock);
        }
        return sample(progress);
    }
};

Rect inset(Rect rect, int amount) {
    return {{amount, amount}, {rect.size.width - 2 * amount, rect.size.height - 2 * amount}};
}
} // namespace

Button& apply(Button& button, Style style, const Theme& theme, GraphicsBackend backend) {
    if (theme.radius < 0) {
        throw UIError(Error::invalid_argument, "modern::Theme::radius");
    }
    return button.on_paint([style, theme, transition = Transition{}](Canvas& canvas,
                                                                    const ButtonPaint& state) mutable {
        const bool accent = style == Style::Accent;
        const auto bounds = state.bounds;
        const auto size = bounds.size;
        const Color face = accent ? theme.accent : theme.surface;
        Color target = face;
        if (!state.enabled) {
            target = mix(theme.surface, theme.foreground, 0.08f);
        } else if (state.pressed) {
            target = mix(face, theme.foreground, 0.20f);
        } else if (state.hovered) {
            target = accent ? mix(face, theme.on_accent, 0.10f) : mix(face, theme.accent, 0.07f);
        }
        auto background = transition.update(canvas, target, theme.motion && state.enabled, theme.frame_clock);
        canvas.fill_rect(bounds, theme.surface);
        if (size.width < 12 || size.height < 12) {
            canvas.fill_rect(bounds, background);
            return;
        }
        if (state.focused && state.enabled) {
            canvas.stroke_width(2).draw_rounded_rect(inset(bounds, 1), theme.radius, theme.foreground);
        }
        auto area = inset(bounds, 3);
        canvas.fill_rounded_rect(area, theme.radius, background);
        const auto edge = mix(background, theme.foreground, accent ? 0.10f : 0.20f);
        canvas.stroke_width(1).draw_rounded_rect(area, theme.radius, edge);
        auto ink = accent ? theme.on_accent : theme.foreground;
        if (!state.enabled) {
            ink = mix(theme.surface, theme.foreground, 0.54f);
        }
        area.position.y += state.enabled && state.pressed ? 1 : 0;
        canvas.font({"Sans", 14, false, TextAlign::Center}).draw_text(area, state.text, ink);
    }, backend);
}
} // namespace NinaUI::modern
