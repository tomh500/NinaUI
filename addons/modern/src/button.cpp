#include <NinaModern>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace NinaUI::modern {
inline namespace abi_1_2_0_1 {
namespace {
using Clock = std::chrono::steady_clock;
struct Transition;
struct Binding {
    std::weak_ptr<NinaUI::detail::Node> node;
    bool window;
    std::optional<ButtonStyle> style;
    Style role = Style::Accent;
    GraphicsBackend backend = GraphicsBackend::Auto;
    std::weak_ptr<Transition> active;
};
// 注册弱记录而非包装对象地址，支持对象移动、父窗口提前销毁和 ID 重用。
thread_local std::vector<Binding> bindings;
thread_local ThemeOptions settings;
thread_local bool resolved_dark = false;
thread_local bool resolved = false;

void validate(const Theme& value) {
    NinaUI::detail::check_ui_text(value.font.family);
    if (value.radius < 0 || value.shadow_offset < 0 || value.shadow_offset > 8 ||
        !std::isfinite(value.font.size) || value.font.size <= 0 || value.font.family.empty()) {
        throw UIError(Error::invalid_argument, "modern::Theme");
    }
    if (value.surface.alpha != 255 || value.foreground.alpha != 255) {
        throw UIError(Error::invalid_argument, "modern::Theme opaque input colors");
    }
}

Binding& bind(const NinaUI::detail::Owner& owner, bool window) {
    auto node = NinaUI::detail::Access::node(owner);
    for (auto& binding : bindings) {
        if (binding.node.lock() == node) {
            return binding;
        }
    }
    bindings.push_back({node, window, {}, Style::Accent, GraphicsBackend::Auto, {}});
    return bindings.back();
}

void validate(const StyleProperties& value) {
    if (value.font) {
        NinaUI::detail::check_ui_text(value.font->family);
    }
    const auto opaque = [](const std::optional<Color>& color) { return !color || color->alpha == 255; };
    if (!opaque(value.background) || !opaque(value.foreground) || !opaque(value.border) ||
        (value.radius && *value.radius < 0) ||
        (value.font && (!std::isfinite(value.font->size) || value.font->size <= 0 ||
                        value.font->size >= static_cast<float>(INT32_MAX) ||
                        value.font->family.empty() || (value.font->align != TextAlign::Start &&
                        value.font->align != TextAlign::Center)))) {
        throw UIError(Error::invalid_argument, "modern::StyleProperties");
    }
}

void validate(const ButtonStyle& value) {
    validate(value.normal);
    validate(value.hovered);
    validate(value.focused);
    validate(value.pressed);
    validate(value.disabled);
}

void merge(StyleProperties& target, const StyleProperties& source) {
    if (source.background) { target.background = source.background; }
    if (source.foreground) { target.foreground = source.foreground; }
    if (source.border) { target.border = source.border; }
    if (source.font) { target.font = source.font; }
    if (source.radius) { target.radius = source.radius; }
    if (source.motion) { target.motion = source.motion; }
}

ButtonStyle local_style(const NinaUI::detail::Owner& owner) {
    const auto node = NinaUI::detail::Access::node(owner);
    for (const auto& binding : bindings) {
        if (binding.node.lock() == node) {
            return binding.style.value_or(ButtonStyle{});
        }
    }
    return {};
}

StyleProperties resolve_style(std::uint64_t token, const ButtonPaint& state) {
    std::vector<ButtonStyle> layers;
    std::unordered_set<std::uint64_t> visited;
    auto node = NinaUI::detail::find(token);
    while (node && !node->destroying && visited.insert(node->token).second) {
        for (const auto& binding : bindings) {
            if (binding.node.lock() == node && binding.style) {
                layers.push_back(*binding.style);
                break;
            }
        }
        node = NinaUI::detail::find(node->parent);
    }
    ButtonStyle inherited;
    for (auto layer = layers.rbegin(); layer != layers.rend(); ++layer) {
        merge(inherited.normal, layer->normal);
        merge(inherited.hovered, layer->hovered);
        merge(inherited.focused, layer->focused);
        merge(inherited.pressed, layer->pressed);
        merge(inherited.disabled, layer->disabled);
    }
    auto result = inherited.normal;
    if (state.hovered) { merge(result, inherited.hovered); }
    if (state.focused) { merge(result, inherited.focused); }
    if (state.pressed) { merge(result, inherited.pressed); }
    if (!state.enabled) { merge(result, inherited.disabled); }
    return result;
}
bool system_dark() {
    return settings.mode == ThemeMode::Dark ||
        (settings.mode == ThemeMode::System && NinaUI::dark_theme());
}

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

Button& paint_button(Button& button, Style style, const Theme& fixed_theme, bool global, GraphicsBackend backend) {
    if (fixed_theme.radius < 0) {
        throw UIError(Error::invalid_argument, "modern::Theme::radius");
    }
    const auto token = NinaUI::detail::Access::node(button)->token;
    auto transition = std::make_shared<Transition>();
    button.on_paint([style, fixed_theme, global, token, transition](Canvas& canvas,
                                                                    const ButtonPaint& state) mutable {
        const auto theme = global ? modern::theme() : fixed_theme;
        const auto properties = global ? resolve_style(token, state) : StyleProperties{};
        const bool accent = style == Style::Accent;
        const auto bounds = state.bounds;
        const auto size = bounds.size;
        const auto radius = (std::min)(properties.radius.value_or(theme.radius),
                                       (std::min)(size.width, size.height) / 2);
        const Color face = accent ? theme.accent : theme.surface;
        Color target = face;
        if (!state.enabled) {
            target = mix(theme.surface, theme.foreground, 0.08f);
        } else if (state.pressed) {
            target = mix(face, theme.foreground, 0.20f);
        } else if (state.hovered) {
            target = accent ? mix(face, theme.on_accent, 0.10f) : mix(face, theme.accent, 0.07f);
        }
        target = properties.background.value_or(target);
        auto background = transition->update(canvas, target, properties.motion.value_or(theme.motion) && state.enabled,
                                            theme.frame_clock);
        canvas.fill_rect(bounds, theme.surface);
        if (size.width < 12 || size.height < 12) {
            canvas.fill_rect(bounds, background);
            return;
        }
        if (state.focused && state.enabled) {
            canvas.stroke_width(2).draw_rounded_rect(inset(bounds, 1), radius,
                                                      properties.foreground.value_or(theme.foreground));
        }
        auto area = inset(bounds, 3);
        if (state.enabled && !state.pressed && theme.shadow_offset) {
            auto shadow_area = area;
            shadow_area.position.y += theme.shadow_offset;
            auto shadow = mix(theme.surface, theme.shadow, theme.shadow.alpha / 255.0f);
            shadow.alpha = 255;
            canvas.fill_rounded_rect(shadow_area, radius, shadow);
        }
        canvas.fill_rounded_rect(area, radius, background);
        const auto edge = accent ? mix(background, theme.foreground, 0.10f) : theme.border;
        canvas.stroke_width(1).draw_rounded_rect(area, radius, properties.border.value_or(edge));
        auto ink = accent ? theme.on_accent : theme.foreground;
        if (!state.enabled) {
            ink = mix(theme.surface, theme.foreground, 0.54f);
        }
        area.position.y += state.enabled && state.pressed ? 1 : 0;
        ink = properties.foreground.value_or(ink);
        auto font = properties.font.value_or(theme.font);
        canvas.font(font).draw_text(area, state.text, ink);
    }, backend);
    // 旧回调的捕获对象析构时可能重入并改变 bindings，安装完成后重新查找。
    if (transition.use_count() == 1) {
        return button;
    }
    auto& binding = bind(button, false);
    binding.role = style;
    binding.backend = backend;
    binding.active = transition;
    return button;
}
Theme dark_theme() {
    Theme value;
    value.surface = {32, 34, 39};
    value.foreground = {236, 238, 244};
    value.accent = {96, 171, 255};
    value.on_accent = {12, 28, 46};
    value.border = {85, 90, 102};
    value.shadow = {0, 0, 0, 70};
    return value;
}

Theme theme() {
    NinaUI::detail::require_thread();
    if (!resolved) {
        resolved_dark = system_dark();
        resolved = true;
    }
    return resolved_dark ? settings.dark : settings.light;
}

void refresh() {
    const auto current = theme();
    // 原生更新可同步重入应用回调，先复制目标，避免跨系统调用保留容器迭代器。
    bindings.erase(std::remove_if(bindings.begin(), bindings.end(), [](const Binding& binding) {
        auto node = binding.node.lock();
        return !node || node->destroying;
    }), bindings.end());
    const auto targets = bindings;
#if defined(_WIN32)
    // 先收集根窗口与所有容器后代，再进入原生调用。去重同时处理显式注册
    // 子容器与根窗口的情况，遍历只沿 parent 边，避免重复刷新和循环。
    std::vector<std::uint64_t> windows;
    std::unordered_set<std::uint64_t> selected;
    for (const auto& binding : targets) {
        auto node = binding.node.lock();
        if (binding.window && node && !node->destroying && selected.insert(node->token).second) {
            windows.push_back(node->token);
        }
    }
    for (std::size_t index = 0; index < windows.size(); ++index) {
        const auto parent = windows[index];
        for (const auto& entry : NinaUI::detail::nodes) {
            const auto& child = entry.second;
            if (!child->destroying && child->kind == NinaUI::detail::Kind::Window &&
                child->parent == parent && selected.insert(child->token).second) {
                windows.push_back(child->token);
            }
        }
    }
    ControlTheme input;
    input.background = current.surface;
    input.foreground = current.foreground;
    input.disabled = mix(current.surface, current.foreground, 0.54f);
    input.font = current.font;
    for (const auto token : windows) {
        auto node = NinaUI::detail::find(token);
        if (node && !node->destroying && node->handle) {
            NinaUI::detail::platform::set_control_theme(*node, input);
        }
    }
#endif
    for (const auto& binding : targets) {
        auto node = binding.node.lock();
        if ((binding.window || !binding.active.expired()) && node && !node->destroying && node->handle) {
            NinaUI::detail::platform::redraw(*node);
        }
    }
}
void set_theme(const ThemeOptions& options) {
    NinaUI::detail::require_thread();
    validate(options.light);
    validate(options.dark);
    if (options.mode != ThemeMode::Light && options.mode != ThemeMode::Dark &&
        options.mode != ThemeMode::System) {
        throw UIError(Error::invalid_argument, "modern::ThemeMode");
    }
    settings = options;
    resolved_dark = system_dark();
    resolved = true;
    refresh();
}

bool refresh_system_theme() {
    NinaUI::detail::require_thread();
    const bool next = system_dark();
    if (resolved && next == resolved_dark) {
        return false;
    }
    resolved_dark = next;
    resolved = true;
    refresh();
    return true;
}

Window& apply(Window& window) {
    bind(window, true);
    refresh();
    return window;
}

Button& apply(Button& button, Style style, GraphicsBackend backend) {
    return paint_button(button, style, theme(), true, backend);
}

Button& apply(Button& button, Style style, const Theme& value, GraphicsBackend backend) {
    NinaUI::detail::require_thread();
    validate(value);
    return paint_button(button, style, value, false, backend);
}
void set_style(Button& button, const ButtonStyle& style) {
    NinaUI::detail::require_thread();
    validate(style);
    auto& binding = bind(button, false);
    auto checked = style;
    const auto role = binding.role;
    const auto backend = binding.backend;
    apply(button, role, backend);
    bind(button, false).style = std::move(checked);
}

ButtonStyle get_style(const Button& button) {
    return local_style(button);
}

void clear_style(Button& button) {
    auto& binding = bind(button, false);
    binding.style.reset();
    refresh();
}

void set_style(Window& window, const ButtonStyle& style) {
    NinaUI::detail::require_thread();
    validate(style);
    auto checked = style;
    bind(window, true).style = std::move(checked);
    refresh();
}

ButtonStyle get_style(const Window& window) {
    return local_style(window);
}

void clear_style(Window& window) {
    bind(window, true).style.reset();
    refresh();
}
} // namespace abi_1_2_0_1
} // namespace NinaUI::modern
