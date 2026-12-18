#pragma once

#include "controls.h"
#include <initializer_list>

namespace NinaUI {
/// @brief 外边距和相邻控件的间隔，单位为逻辑像素。嵌套组默认不再加外边距。
struct LayoutOptions {
    int margin = 16;
    int gap = 10;
};

/// @brief 保留最初单列布局的配置名称。
using ColumnOptions = LayoutOptions;

namespace detail {
struct LayoutEngine;
}

/// @brief 布局中的控件或分组。只保存稳定序号，不拥有控件，也不借用包装对象。
class LayoutItem {
public:
    /// @brief 允许直接在布局列表里放入具名控件。
    LayoutItem(Widget& widget) : token_(detail::Access::node(widget)->token) {}

    /// @brief 允许把局部滚动视口加入其父窗口的布局。
    LayoutItem(Window& view) : token_(detail::Access::node(view)->token) {}

    /// @brief 兼容列表中使用 std::ref 包装的不同种类控件。
    template <typename T>
    LayoutItem(std::reference_wrapper<T> widget) : LayoutItem(widget.get()) {}

private:
    friend struct detail::LayoutEngine;
    friend LayoutItem fixed(LayoutItem, int);
    friend LayoutItem stretch(LayoutItem, int, int);
    friend LayoutItem row(std::vector<LayoutItem>, LayoutOptions);
    friend LayoutItem column(std::vector<LayoutItem>, LayoutOptions);
    friend LayoutItem grid(int, std::vector<LayoutItem>, LayoutOptions);

    enum class Kind { Control, Row, Column, Grid };
    LayoutItem(Kind kind, std::vector<LayoutItem> items, LayoutOptions options, int columns = 1)
        : kind_(kind), children_(std::move(items)), options_(options), columns_(columns) {
        if (options.margin < 0 || options.gap < 0 || columns <= 0) {
            throw UIError(Error::invalid_argument, "layout");
        }
    }

    Kind kind_ = Kind::Control;
    std::uint64_t token_ = 0;
    std::vector<LayoutItem> children_;
    LayoutOptions options_{0, 0};
    int columns_ = 1;
    int weight_ = -1; // -1 表示遵循父组默认规则，零表示固定尺寸。
    int extent_ = 1;
};

/// @brief 在横排中固定宽度，或在纵排中固定高度。尺寸必须为正。
inline LayoutItem fixed(LayoutItem item, int extent) {
    if (extent <= 0) {
        throw UIError(Error::invalid_argument, "fixed");
    }
    item.weight_ = 0;
    item.extent_ = extent;
    return item;
}

/// @brief 按权重分配横排的剩余宽度或纵排的剩余高度，先保留指定的最小尺寸。
inline LayoutItem stretch(LayoutItem item, int weight = 1, int minimum = 1) {
    if (weight <= 0 || minimum <= 0) {
        throw UIError(Error::invalid_argument, "stretch");
    }
    item.weight_ = weight;
    item.extent_ = minimum;
    return item;
}

/// @brief 构造可放入其他布局的横排组，默认均分宽度。
inline LayoutItem row(std::vector<LayoutItem> items, LayoutOptions options = {0, 10}) {
    return {LayoutItem::Kind::Row, std::move(items), options};
}

/// @brief 构造可放入其他布局的纵排组，默认保留各项高度。
inline LayoutItem column(std::vector<LayoutItem> items, LayoutOptions options = {0, 10}) {
    return {LayoutItem::Kind::Column, std::move(items), options};
}

/// @brief 构造等宽网格，按从左到右、从上到下的顺序排列。每行高度由该行最高项决定。
inline LayoutItem grid(int columns, std::vector<LayoutItem> items, LayoutOptions options = {0, 10}) {
    return {LayoutItem::Kind::Grid, std::move(items), options, columns};
}

/// @brief 解除当前自动布局，保留最后一次分配的位置和大小。
void clear_layout(Window& window);

namespace detail {
void install_layout(Window& window, LayoutItem group);
}

/// @brief 将控件横向排列并随客户区宽度伸缩。空列表解除布局。
inline void row(Window& window, std::vector<LayoutItem> items, LayoutOptions options = {}) {
    detail::install_layout(window, row(std::move(items), options));
}

/// @brief 将控件纵向排列并随客户区宽度伸缩。空列表解除布局。
inline void column(Window& window, std::vector<LayoutItem> items, ColumnOptions options = {}) {
    detail::install_layout(window, column(std::move(items), options));
}

/// @brief 接受既有代码中显式保存的控件引用列表。
template <typename T>
inline void column(Window& window, std::initializer_list<std::reference_wrapper<T>> items,
                   ColumnOptions options = {}) {
    std::vector<LayoutItem> group;
    group.reserve(items.size());
    for (auto item : items) {
        group.emplace_back(item.get());
    }
    column(window, std::move(group), options);
}

/// @brief 按指定列数在窗口中排列等宽网格。直接子项不可使用 fixed 或 stretch。
inline void grid(Window& window, int columns, std::vector<LayoutItem> items, LayoutOptions options = {}) {
    detail::install_layout(window, grid(columns, std::move(items), options));
}
} // namespace NinaUI
