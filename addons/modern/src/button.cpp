#include <NinaModern>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <unordered_set>

namespace NinaUI::modern {
inline namespace abi_1_2_0_1 {
namespace {
using Clock = std::chrono::steady_clock;
struct Transition;
struct ProgressTween {
    std::uint64_t timer = 0;
    int last = 0;
    double from = 0;
    int target = 0;
    Clock::time_point start{};
    std::chrono::milliseconds duration{};
    Easing easing = Easing::EaseOut;

    double sample(Clock::time_point now) const;
};
struct Binding {
    std::weak_ptr<NinaUI::detail::Node> node;
    bool window;
    std::optional<ButtonStyle> style;
    Style role = Style::Accent;
    GraphicsBackend backend = GraphicsBackend::Auto;
    std::weak_ptr<Transition> active;
    std::weak_ptr<ProgressTween> progress{};
    bool styled_value = false;
};
// 注册弱记录而非包装对象地址，支持对象移动、父窗口提前销毁和 ID 重用。
thread_local std::map<std::uint64_t, Binding> bindings;
thread_local ThemeOptions settings;
thread_local bool resolved_dark = false;
thread_local bool resolved = false;
thread_local std::uint64_t refresh_revision = 0;

void validate_font(const FontOptions& font) {
    NinaUI::detail::check_ui_text(font.family);
    if (font.family.empty() || !std::isfinite(font.size) || font.size <= 0 ||
        font.size >= static_cast<float>(INT32_MAX) ||
        (font.align != TextAlign::Start && font.align != TextAlign::Center)) {
        throw UIError(Error::invalid_argument, "modern::FontOptions");
    }
}

void validate(const Theme& value) {
    validate_font(value.font);
    if (value.radius < 0 || value.shadow_offset < 0 || value.shadow_offset > 8 ||
        (value.frame_clock != FrameClock::Timer && value.frame_clock != FrameClock::Display)) {
        throw UIError(Error::invalid_argument, "modern::Theme");
    }
    if (value.surface.alpha != 255 || value.foreground.alpha != 255) {
        throw UIError(Error::invalid_argument, "modern::Theme opaque input colors");
    }
}

void prune_bindings() {
    for (auto it = bindings.begin(); it != bindings.end();) {
        auto node = it->second.node.lock();
        if (!node || node->destroying) {
            it = bindings.erase(it);
        } else {
            ++it;
        }
    }
}

Binding& bind(const NinaUI::detail::Owner& owner, bool window) {
    auto node = NinaUI::detail::Access::node(owner);
    const auto found = bindings.find(node->token);
    if (found != bindings.end()) { return found->second; }
    // 重复应用样式不扫描全表。只创建和销毁按钮的程序也会定期回收过期记录。
    static thread_local unsigned added = 0;
    if (++added >= 64) {
        prune_bindings();
        added = 0;
    }
    return bindings.emplace(node->token, Binding{node, window, {}, Style::Accent,
                                                 GraphicsBackend::Auto, {}}).first->second;
}

void validate(const StyleProperties& value) {
    if (value.font) { validate_font(*value.font); }
    const auto opaque = [](const std::optional<Color>& color) { return !color || color->alpha == 255; };
    if (!opaque(value.background) || !opaque(value.foreground) || !opaque(value.border) ||
        (value.radius && *value.radius < 0)) {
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
    const auto found = bindings.find(node->token);
    return found == bindings.end() ? ButtonStyle{} : found->second.style.value_or(ButtonStyle{});
}

StyleProperties resolve_style(std::uint64_t token, const ButtonPaint& state) {
    std::vector<const ButtonStyle*> layers;
    auto node = NinaUI::detail::find(token);
    while (node && !node->destroying) {
        const auto found = bindings.find(node->token);
        if (found != bindings.end() && found->second.style) {
            layers.push_back(&*found->second.style);
        }
        // 父节点总是先注册。只在合并期间借用样式，不跨越原生调用。
        if (!node->parent || node->parent >= node->token) { break; }
        node = NinaUI::detail::find(node->parent);
    }
    if (layers.empty()) { return {}; }
    ButtonStyle inherited;
    while (!layers.empty()) {
        const auto* layer = layers.back();
        layers.pop_back();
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

void validate_motion(std::chrono::milliseconds duration, Easing easing) {
    if (duration.count() < 0 || (easing != Easing::Linear && easing != Easing::EaseOut &&
                                 easing != Easing::Smooth)) {
        throw UIError(Error::invalid_argument, "modern::animate");
    }
}

double fraction(Clock::duration elapsed, std::chrono::milliseconds duration, Easing easing) {
    if (duration.count() == 0) { return 1; }
    const double t = std::clamp(std::chrono::duration<double, std::milli>(elapsed).count() /
                                static_cast<double>(duration.count()), 0.0, 1.0);
    if (easing == Easing::Linear) { return t; }
    if (easing == Easing::Smooth) { return t * t * (3 - 2 * t); }
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

double ProgressTween::sample(Clock::time_point now) const {
    const auto t = fraction(now - start, duration, easing);
    return (1 - t) * from + t * target;
}
} // namespace

Motion::Motion(float initial) { reset(initial); }

void Motion::reset(float value) {
    if (!std::isfinite(value)) { throw UIError(Error::invalid_argument, "modern::Motion"); }
    from_ = target_ = value;
    duration_ = std::chrono::milliseconds{0};
}

float Motion::update(Canvas& canvas, float target, std::chrono::milliseconds duration, Easing easing) {
    validate_motion(duration, easing);
    if (!std::isfinite(target)) { throw UIError(Error::invalid_argument, "modern::Motion"); }
    const auto palette = theme();
    if (!palette.motion || duration.count() == 0) {
        reset(target);
        return target;
    }
    const auto now = canvas.frame_time();
    const double t = fraction(now - since_, duration_, easing_);
    const auto value = static_cast<float>((1 - t) * from_ + t * target_);
    if (target_ != target || duration_ != duration || easing_ != easing) {
        from_ = value;
        target_ = target;
        since_ = now;
        duration_ = duration;
        easing_ = easing;
    }
    if (value != target_) { canvas.request_frame(palette.frame_clock); }
    return value;
}

void stop_animation(ProgressBar& progress) {
    const auto node = NinaUI::detail::Access::node(progress);
    auto found = bindings.find(node->token);
    if (found == bindings.end()) { return; }
    auto current = found->second.progress.lock();
    found->second.progress.reset();
    if (current && current->timer) {
        NinaUI::detail::platform::stop_timer(std::exchange(current->timer, 0));
    }
}

void animate(ProgressBar& progress, int target, std::chrono::milliseconds duration, Easing easing) {
    namespace platform = NinaUI::detail::platform;
    const auto node = NinaUI::detail::Access::node(progress);
    validate_motion(duration, easing);
    if (target < node->minimum || target > node->maximum) {
        throw UIError(Error::invalid_argument, "progress target");
    }
    const auto initial = progress.value();
    if (node->destroying || !node->handle) { return; }
    if (target == initial || !theme().motion || duration.count() == 0) {
        stop_animation(progress);
        progress.value(target);
        return;
    }
    auto& binding = bind(progress, false);
    auto track = binding.progress.lock();
    const auto now = Clock::now();
    if (track && track->timer && track->last == initial && track->target == target &&
        track->duration == duration && track->easing == easing) { return; }
    if (!track || !track->timer) { track = std::make_shared<ProgressTween>(); }
    // 拖动时输入可能比 16ms 更密。复用计时器和小数进度，不能每次都推迟下一帧。
    track->from = track->timer && track->last == initial ? track->sample(now) : initial;
    track->last = initial;
    track->target = target;
    track->start = now;
    track->duration = duration;
    track->easing = easing;
    if (track->timer) { return; }
    binding.progress = track;
    track->timer = platform::start_timer(16, [track, weak = std::weak_ptr<NinaUI::detail::Node>(node)] {
        const auto current = weak.lock();
        const auto stop = [&] {
            if (track->timer) { platform::stop_timer(std::exchange(track->timer, 0)); }
        };
        if (!current || current->destroying || !current->handle) { stop(); return; }
        try {
            if (platform::get_value(*current) != track->last || current->destroying || !track->timer) {
                stop();
                return;
            }
            const auto next = theme().motion ? static_cast<int>(std::lround(track->sample(Clock::now())))
                                             : track->target;
            if (next == track->target) { stop(); }
            if (next != track->last) {
                track->last = next;
                platform::set_value(*current, next);
            }
        } catch (...) {
            stop();
            throw;
        }
    });
}

Button& paint_button(Button& button, Style style, const Theme& fixed_theme, bool global, GraphicsBackend backend) {
    if (style != Style::Standard && style != Style::Accent) {
        throw UIError(Error::invalid_argument, "modern::Style");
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
    value.surface = {24, 28, 37};
    value.foreground = {237, 241, 249};
    value.accent = {145, 177, 255};
    value.on_accent = {14, 31, 70};
    value.border = {69, 80, 100};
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
    const auto revision = ++refresh_revision;
    // 原生更新可同步重入应用回调，先复制目标，避免跨系统调用保留容器迭代器。
    prune_bindings();
    std::vector<Binding> targets;
    targets.reserve(bindings.size());
    for (const auto& entry : bindings) {
        const auto& source = entry.second;
        targets.push_back({source.node, source.window, {}, source.role, source.backend, source.active, {},
                           source.styled_value});
    }
#if !defined(NINA_API_ONLY)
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
        // WM_SETFONT 等消息可嵌套刷新所有窗口，外层不得再用旧配色覆盖后续窗口。
        if (revision != refresh_revision) {
            return;
        }
        auto node = NinaUI::detail::find(token);
        if (node && !node->destroying && node->handle) {
            NinaUI::detail::platform::set_modern_inputs(*node, input, current.border, current.accent, current.motion);
        }
    }
#endif
    for (const auto& binding : targets) {
        if (revision != refresh_revision) {
            return;
        }
        auto node = binding.node.lock();
        if (!node || node->destroying || !node->handle) { continue; }
        if (binding.styled_value) {
#if defined(_WIN32) && !defined(NINA_API_ONLY)
            NinaUI::detail::platform::redraw(*node);
#elif !defined(NINA_API_ONLY)
            NinaUI::detail::platform::set_modern_inputs(*node, input, current.border, current.accent, current.motion);
#endif
        } else if (binding.window || !binding.active.expired()) {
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

namespace {
#if defined(_WIN32) && !defined(NINA_API_ONLY)
void paint_value(Canvas& canvas, const ButtonPaint& state, NinaUI::detail::Node& node, Motion& position) {
    const auto palette = theme();
    const auto size = state.bounds.size;
    const int value = NinaUI::detail::platform::get_value(node);
    if (node.destroying || !node.handle) { return; }
    const auto rail = mix(palette.surface, palette.foreground, 0.16f);
    const auto accent = state.enabled ? palette.accent : mix(palette.surface, palette.foreground, 0.28f);
    canvas.fill_rect(state.bounds, palette.surface);
    if (node.kind == NinaUI::detail::Kind::Slider) {
        const auto center = NinaUI::detail::platform::slider_thumb(node);
        if (node.destroying || !node.handle || size.width <= 20 || size.height < 8) { return; }
        const int y = std::clamp(center.y, 4, size.height - 4);
        const int x = std::clamp(center.x, 5, size.width - 5);
        canvas.fill_rounded_rect({{5, y - 2}, {size.width - 10, 4}}, 2, rail);
        if (x > 5) { canvas.fill_rounded_rect({{5, y - 2}, {x - 5, 4}}, 2, accent); }
        const int radius = (std::min)(state.hovered ? 8 : 7, (std::min)(y, size.height - y));
        canvas.fill_circle({x, y}, radius, accent);
        canvas.fill_circle({x, y}, radius - 3, palette.surface);
        if (state.focused && state.enabled) { canvas.draw_circle({x, y}, radius + 2, accent); }
        return;
    }
    if (node.kind == NinaUI::detail::Kind::ProgressBar) {
        const int height = (std::min)(size.height, 8);
        Rect track{{0, (size.height - height) / 2}, {size.width, height}};
        canvas.fill_rounded_rect(track, height, rail);
        const auto span = static_cast<double>(node.maximum) - node.minimum;
        if (span > 0) {
            const double ratio = std::clamp((static_cast<double>(value) - node.minimum) / span, 0.0, 1.0);
            track.size.width = static_cast<int>(std::lround(size.width * ratio));
            if (track.size.width > 0) { canvas.fill_rounded_rect(track, height, accent); }
        }
        return;
    }
    if (node.kind == NinaUI::detail::Kind::CheckBox || node.kind == NinaUI::detail::Kind::RadioButton) {
        if (size.width < 22 || size.height < 22) { return; }
        const auto t = position.update(canvas, value ? 1.0f : 0.0f, std::chrono::milliseconds(120));
        const int y = size.height / 2;
        const bool radio = node.kind == NinaUI::detail::Kind::RadioButton;
        const int radius = radio ? 9 : 5;
        const Rect box{{3, y - 9}, {18, 18}};
        canvas.fill_rounded_rect(box, radius, mix(palette.surface, accent, t));
        canvas.draw_rounded_rect(box, radius, state.hovered || value ? accent : palette.border);
        if (radio && t > 0.1f) {
            canvas.fill_circle({12, y}, (std::max)(1, static_cast<int>(std::lround(4 * t))), palette.on_accent);
        } else if (!radio && t > 0.1f) {
            const auto mark = mix(accent, palette.on_accent, t);
            canvas.stroke_width(2).draw_line({7, y}, {11, y + 4}, mark);
            canvas.draw_line({11, y + 4}, {17, y - 4}, mark);
        }
        if (state.enabled && state.focused) {
            canvas.stroke_width(1).draw_rounded_rect({{1, y - 11}, {22, 22}}, radius + 2, accent);
        }
        if (!state.text.empty() && size.width > 29) {
            auto font = palette.font;
            font.align = TextAlign::Start;
            const int top = (std::max)(0, (size.height - static_cast<int>(font.size)) / 2 - 2);
            canvas.font(font).draw_text({{29, top}, {size.width - 29, size.height - top}}, state.text,
                                         state.enabled ? palette.foreground : palette.border);
        }
        return;
    }
    const int height = (std::min)({22, size.height - 4, (size.width - 4) / 2});
    if (height < 8) { return; }
    const int width = 2 * height;
    const int x = state.text.empty() ? (size.width - width) / 2 : 2;
    const int y = (size.height - height) / 2;
    const auto t = position.update(canvas, value ? 1.0f : 0.0f, std::chrono::milliseconds(150));
    const auto track = mix(rail, accent, t);
    canvas.fill_rounded_rect({{x, y}, {width, height}}, height, track);
    canvas.fill_circle({x + height / 2 + static_cast<int>(std::lround(t * height)), y + height / 2},
                       height / 2 - 3, colors::white);
    if (state.focused && state.enabled) {
        canvas.draw_rounded_rect({{x - 2, y - 2}, {width + 4, height + 4}}, height, palette.accent);
    }
    const int left = x + width + 8;
    if (!state.text.empty() && left < size.width) {
        canvas.draw_text_center({{left, 0}, {size.width - left, size.height}}, state.text,
                                state.enabled ? palette.foreground : palette.border, palette.font);
    }
}
#endif

void apply_value(const NinaUI::detail::Owner& control) {
    auto node = NinaUI::detail::Access::node(control);
    bind(control, false).styled_value = true;
#if defined(_WIN32) && !defined(NINA_API_ONLY)
    if (node->button_paint) {
        NinaUI::detail::platform::redraw(*node);
        return;
    }
    const auto initial = node->kind != NinaUI::detail::Kind::Slider &&
                         node->kind != NinaUI::detail::Kind::ProgressBar &&
                         NinaUI::detail::platform::get_value(*node) ? 1.0f : 0.0f;
    if (node->destroying || !node->handle) { return; }
    auto position = std::make_shared<Motion>(initial);
    node->button_paint = [target = node.get(), position](Canvas& canvas, const ButtonPaint& state) {
        paint_value(canvas, state, *target, *position);
    };
    const auto backend = node->backend;
    node->backend = GraphicsBackend::GDIPlus;
    try {
        NinaUI::detail::platform::set_button_paint(*node, true);
    } catch (...) {
        node->button_paint = {};
        node->backend = backend;
        throw;
    }
#elif !defined(NINA_API_ONLY)
    const auto current = theme();
    ControlTheme input{current.surface, current.foreground, mix(current.surface, current.foreground, .54f),
                       current.font};
    NinaUI::detail::platform::set_modern_inputs(*node, input, current.border, current.accent, current.motion);
#endif
}

void clear_value(const NinaUI::detail::Owner& control) {
    auto node = NinaUI::detail::Access::node(control);
    auto found = bindings.find(node->token);
    if (found == bindings.end() || !found->second.styled_value) { return; }
    found->second.styled_value = false;
#if defined(_WIN32) && !defined(NINA_API_ONLY)
    node->button_paint = {};
    node->backend = GraphicsBackend::Auto;
    NinaUI::detail::platform::set_button_paint(*node, false);
    NinaUI::detail::cancel_frame(*node);
#elif !defined(NINA_API_ONLY)
    NinaUI::detail::platform::clear_modern_input(*node);
#endif
}
} // namespace

Switch& apply(Switch& control) {
    apply_value(control);
    return control;
}

ProgressBar& apply(ProgressBar& progress) {
    apply_value(progress);
    return progress;
}

Slider& apply(Slider& slider) { apply_value(slider); return slider; }
CheckBox& apply(CheckBox& box) { apply_value(box); return box; }
RadioButton& apply(RadioButton& button) { apply_value(button); return button; }
void clear_style(Switch& control) { clear_value(control); }
void clear_style(ProgressBar& progress) { stop_animation(progress); clear_value(progress); }
void clear_style(Slider& slider) { clear_value(slider); }
void clear_style(CheckBox& box) { clear_value(box); }
void clear_style(RadioButton& button) { clear_value(button); }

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
