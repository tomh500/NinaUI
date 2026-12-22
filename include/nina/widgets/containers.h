#pragma once

#include "controls.h"

namespace NinaUI {

/// @brief 拥有独立坐标系和原生裁剪边界的分组容器，子控件可直接以 content() 为父窗口。
class Panel {
public:
    /// @brief 创建可见的非滚动容器。
    Panel(Window& parent, Rect bounds) : content_(parent, bounds) {}
    /// @brief 取得子控件共享的父容器。返回值只借用 Panel 的资源。
    Window& content() noexcept { return content_; }
    /// @brief 以只读方式借用容器，保留所有权。
    const Window& content() const noexcept { return content_; }
    /// @brief 允许与以 Window& 为参数的控件构造器直接组合。
    operator Window&() noexcept { return content_; }
    /// @brief 设置相对于父窗口的外框。
    Panel& bounds(Rect bounds) { content_.viewport(bounds); return *this; }
    /// @brief 显示或隐藏整组控件。
    Panel& visible(bool value) { content_.visible(value); return *this; }
    /// @brief 启用或禁用整组控件。
    Panel& enabled(bool value) { content_.enabled(value); return *this; }
    /// @brief 父窗口销毁后返回假。
    bool valid() const { return content_.valid(); }
private:
    Window content_;
};

/// @brief 创建拥有原生子窗口的分组容器。
inline Panel create_panel(Window& parent, Rect bounds) { return Panel(parent, bounds); }

/// @brief 借用分组容器，直接用作 create_button 等函数的父窗口。
inline Window& get_content(Panel& panel) { return panel.content(); }
/// @brief 只读借用分组容器。
inline const Window& get_content(const Panel& panel) { return panel.content(); }
/// @brief 查询分组相对于父窗口的外框。
inline Rect get_bounds(const Panel& panel) { return *detail::Access::node(panel.content())->viewport; }
/// @brief 修改整个分组的位置和尺寸。
inline void set_bounds(Panel& panel, Rect bounds) { panel.bounds(bounds); }
/// @brief 查询容器是否仍有效。
inline bool valid(const Panel& panel) { return panel.valid(); }
/// @brief 显示分组和其中可见的子控件。
inline void show(Panel& panel) { panel.visible(true); }
/// @brief 隐藏整个分组。
inline void hide(Panel& panel) { panel.visible(false); }
/// @brief 设置分组自身的可见性。
inline void set_visible(Panel& panel, bool value) { panel.visible(value); }
/// @brief 查询分组自身的可见性。
inline bool get_visible(const Panel& panel) { return get_visible(panel.content()); }
/// @brief 启用或禁用整个分组。
inline void set_enabled(Panel& panel, bool value) { panel.enabled(value); }
/// @brief 查询分组自身是否启用。
inline bool get_enabled(const Panel& panel) { return get_enabled(panel.content()); }
/// @brief 销毁容器和全部子控件，包装对象随后失效。
inline void destroy(Panel& panel) { destroy(panel.content()); }

/// @brief 两个分区的排列方向；Horizontal 为左右，Vertical 为上下。
enum class SplitAxis { Horizontal, Vertical };

/// @brief 分隔栏初始外框、方向、分区尺寸和拖动约束，尺寸以逻辑像素表示。
struct SplitterOptions {
    Rect bounds{{0, 0}, {640, 360}};
    SplitAxis axis = SplitAxis::Horizontal;
    int position = 240;
    int minimum_first = 32;
    int minimum_second = 32;
    int thickness = 6;
};

namespace detail {
struct SplitState {
    std::uint64_t host = 0;
    std::uint64_t first = 0;
    std::uint64_t second = 0;
    std::uint64_t divider = 0;
    SplitterOptions options;
    int position = 0;
    int drag_start = 0;
    int drag_offset = 0;
    std::uint64_t revision = 0;
};

inline void arrange_split(const std::shared_ptr<SplitState>& state, Size size) {
    const auto revision = ++state->revision;
    const auto& options = state->options;
    const bool horizontal = options.axis == SplitAxis::Horizontal;
    const int extent = horizontal ? size.width : size.height;
    // 极小窗口保留正尺寸并由宿主裁剪。窗口变大时重新遵守两个最小分区。
    const int available = (std::max)(2, extent - options.thickness);
    const int low = (std::min)(options.minimum_first, available - 1);
    const int high = (std::max)(low, available - options.minimum_second);
    state->position = (std::clamp)(state->position, low, high);
    const int tail = (std::max)(1, extent - state->position - options.thickness);
    const Rect first{{0, 0}, horizontal ? Size{state->position, size.height} : Size{size.width, state->position}};
    const Rect divider{horizontal ? Point{state->position, 0} : Point{0, state->position},
                       horizontal ? Size{options.thickness, size.height} : Size{size.width, options.thickness}};
    const Rect second{horizontal ? Point{state->position + options.thickness, 0}
                                 : Point{0, state->position + options.thickness},
                      horizontal ? Size{tail, size.height} : Size{size.width, tail}};
    const Placement placements[]{{state->first, first}, {state->divider, divider}, {state->second, second}};
    for (const auto& placement : placements) {
        auto child = find(placement.token);
        auto host = find(state->host);
        if (state->revision != revision || !child || child->destroying || !host || host->destroying) {
            return;
        }
        platform::set_bounds(*child, placement.bounds);
        if (state->revision != revision) { return; }
        if (!child->destroying) {
            child->bounds = placement.bounds;
            if (child->viewport) {
                child->viewport = placement.bounds;
            }
        }
    }
}

inline void move_split(Node& divider, int position, bool notify) {
    auto state = divider.split;
    auto host = state ? find(state->host) : nullptr;
    if (!host || host->destroying) {
        return;
    }
    const auto previous = state->position;
    state->position = position;
    arrange_split(state, host->bounds.size);
    if (notify && previous != state->position) {
        dispatch(divider.token, Event::Change);
    }
}

class SplitBar final : public TypedWidget<SplitBar> {
public:
    explicit SplitBar(Window& parent) : TypedWidget(parent, Kind::Splitter, {}) {}
};
} // namespace detail

/// @brief 可拖动的两个原生容器。拥有宿主、两个分区和分隔栏，移动对象不会改变事件目标。
class Splitter {
public:
    /// @brief 创建左右或上下分区。拖动时限制每个分区的最小尺寸。
    Splitter(Window& parent, const SplitterOptions& options = {})
        : host_(parent, checked(options).bounds), first_(host_.content(), {{0, 0}, {1, 1}}),
          second_(host_.content(), {{0, 0}, {1, 1}}), divider_(host_.content()),
          state_(std::make_shared<detail::SplitState>()) {
        state_->options = options;
        state_->position = options.position;
        state_->host = detail::Access::node(host_.content())->token;
        state_->first = detail::Access::node(first_.content())->token;
        state_->second = detail::Access::node(second_.content())->token;
        auto bar = detail::Access::node(divider_);
        state_->divider = bar->token;
        bar->split = state_;
        const std::weak_ptr<detail::SplitState> weak = state_;
        detail::Access::node(host_.content())->layout = [weak](Size size) {
            if (auto state = weak.lock()) {
                detail::arrange_split(state, size);
            }
        };
        detail::arrange_split(state_, host_.content().size());
    }
    /// @brief 取得左侧或上方容器，子控件在此独立坐标系内布局。
    Window& first() noexcept { return first_.content(); }
    /// @brief 只读借用第一个分区。
    const Window& first() const noexcept { return first_.content(); }
    /// @brief 取得右侧或下方容器。
    Window& second() noexcept { return second_.content(); }
    /// @brief 只读借用第二个分区。
    const Window& second() const noexcept { return second_.content(); }
    /// @brief 取得整个分栏的宿主，可参与现有窗口布局。
    Window& content() noexcept { return host_.content(); }
    /// @brief 只读借用整个分栏的宿主。
    const Window& content() const noexcept { return host_.content(); }
    /// @brief 修改分栏的整体外框。
    Splitter& bounds(Rect bounds) { host_.bounds(bounds); return *this; }
    /// @brief 读取第一个分区的实际尺寸。
    int position() const { detail::Access::node(divider_); return state_->position; }
    /// @brief 设置第一个分区尺寸，自动限幅，程序赋值不发 on_change。
    Splitter& position(int value) { detail::move_split(*detail::Access::node(divider_), value, false); return *this; }
    /// @brief 监听用户拖动；空函数注销。回调可以销毁整个分栏。
    Splitter& on_change(std::function<void(int)> callback) {
        auto saved = detail::keep_callback<int>(std::move(callback));
        const std::weak_ptr<detail::SplitState> weak = state_;
        divider_.on_change(saved ? std::function<void()>([weak, saved] {
            if (auto state = weak.lock()) { saved(state->position); }
        }) : std::function<void()>{});
        return *this;
    }
    /// @brief 查询宿主是否仍有效。
    bool valid() const { return host_.valid(); }
private:
    static const SplitterOptions& checked(const SplitterOptions& options) {
        detail::check_size(options.bounds.size);
        if (options.minimum_first < 1 || options.minimum_second < 1 || options.thickness < 1 ||
            options.thickness > 128 || options.position < 0) {
            throw UIError(Error::invalid_argument, "SplitterOptions");
        }
        return options;
    }
    Panel host_;
    Panel first_;
    Panel second_;
    detail::SplitBar divider_;
    std::shared_ptr<detail::SplitState> state_;
};

/// @brief 创建可拖动的双分区容器。
inline Splitter create_splitter(Window& parent, const SplitterOptions& options = {}) {
    return Splitter(parent, options);
}
/// @brief 程序调整分隔位置，不产生用户事件。
inline void set_position(Splitter& splitter, int position) { splitter.position(position); }
/// @brief 读取分隔位置。
inline int get_position(const Splitter& splitter) { return splitter.position(); }

/// @brief 借用左侧或上方分区，可直接创建或布局子控件。
inline Window& get_first(Splitter& splitter) { return splitter.first(); }
/// @brief 只读借用第一个分区。
inline const Window& get_first(const Splitter& splitter) { return splitter.first(); }
/// @brief 借用右侧或下方分区。
inline Window& get_second(Splitter& splitter) { return splitter.second(); }
/// @brief 只读借用第二个分区。
inline const Window& get_second(const Splitter& splitter) { return splitter.second(); }
/// @brief 借用整个分栏的宿主窗口。
inline Window& get_content(Splitter& splitter) { return splitter.content(); }
/// @brief 只读借用整个分栏。
inline const Window& get_content(const Splitter& splitter) { return splitter.content(); }
/// @brief 查询整个分栏在父窗口中的外框。
inline Rect get_bounds(const Splitter& splitter) { return *detail::Access::node(splitter.content())->viewport; }
/// @brief 修改分栏的整体位置和尺寸。
inline void set_bounds(Splitter& splitter, Rect bounds) { splitter.bounds(bounds); }
/// @brief 注册用户调整分隔位置的回调，程序设置位置不产生通知。
inline void on_change(Splitter& splitter, std::function<void(int)> callback) { splitter.on_change(std::move(callback)); }
/// @brief 查询分栏是否有效。
inline bool valid(const Splitter& splitter) { return splitter.valid(); }
/// @brief 显示整个分栏。
inline void show(Splitter& splitter) { show(splitter.content()); }
/// @brief 隐藏整个分栏。
inline void hide(Splitter& splitter) { hide(splitter.content()); }
/// @brief 设置整个分栏的可见性。
inline void set_visible(Splitter& splitter, bool value) { set_visible(splitter.content(), value); }
/// @brief 查询分栏自身的可见性。
inline bool get_visible(const Splitter& splitter) { return get_visible(splitter.content()); }
/// @brief 启用或禁用整个分栏。
inline void set_enabled(Splitter& splitter, bool value) { set_enabled(splitter.content(), value); }
/// @brief 查询分栏自身是否启用。
inline bool get_enabled(const Splitter& splitter) { return get_enabled(splitter.content()); }
/// @brief 销毁整个分栏及其子控件。
inline void destroy(Splitter& splitter) { destroy(splitter.content()); }

} // namespace NinaUI
