#include <nina/widgets/layout.h>
#include <algorithm>
#include <unordered_set>
#if defined(_WIN32) && !defined(NINA_API_ONLY)
#include "windows/backend.h"
#endif

namespace NinaUI::detail {

void scroll_window(Node& window, int offset) {
    if (window.scrollable) {
        const int limit = (std::max)(0, window.content_height - window.bounds.size.height);
        platform::scroll_to(window, std::clamp(offset, 0, limit));
    }
}

void reveal_control(const Node& child) {
    auto parent = require(child.parent);
    if (!parent->scrollable) {
        return;
    }
    const auto offset = platform::scroll_offset(*parent);
    const auto height = parent->bounds.size.height;
    const auto top = child.bounds.position.y;
    // 对高于客户区的控件优先显示其起始位置，避免反复调用时上下跳动。
    if (top < offset || child.bounds.size.height >= height) {
        scroll_window(*parent, top);
    } else if (top > offset + height - child.bounds.size.height) {
        scroll_window(*parent, top - (height - child.bounds.size.height));
    }
}

// 布局只计算逻辑矩形。控件、命中区和绘制表面仍由同一个平台对象提供。
struct LayoutEngine {
    using Kind = LayoutItem::Kind;
    using Length = std::int64_t;

    struct Measure {
        const LayoutItem& item;
        int height = 0;
        int minimum_width = 1;
        std::vector<Measure> children{};
    };

    std::vector<Placement> pending;
    int content_height = 0;

    static int checked(Length value) {
        if (value < 0 || value > INT32_MAX) {
            throw UIError(Error::invalid_argument, "layout bounds");
        }
        return static_cast<int>(value);
    }

    // 安装前检查整棵树。布局生效后已经销毁的控件则在测量时略过。
    static void validate(const LayoutItem& item, std::uint64_t window,
                         std::unordered_set<std::uint64_t>& seen) {
        if (item.kind_ == Kind::Control) {
            if (require(item.token_)->parent != window || !seen.insert(item.token_).second) {
                throw UIError(Error::invalid_argument, "layout child");
            }
            return;
        }
        for (const auto& child : item.children_) {
            if (item.kind_ == Kind::Grid && child.weight_ >= 0) {
                throw UIError(Error::invalid_argument, "grid child");
            }
            validate(child, window, seen);
        }
    }

    static int basis(const Measure& child, bool horizontal) {
        // 子组内的固定项、外边距与间隔是不能压缩的。保留占用，防止覆盖相邻组。
        const int minimum = horizontal ? child.minimum_width :
                            child.item.kind_ == Kind::Control ? 1 : child.height;
        if (child.item.weight_ >= 0) {
            return (std::max)(minimum, child.item.extent_);
        }
        return horizontal ? minimum : child.height;
    }

    static int weight(const Measure& child, bool horizontal) {
        return child.item.weight_ < 0 ? static_cast<int>(horizontal) : child.item.weight_;
    }

    static Measure measure(const LayoutItem& item) {
        Measure result{item};
        if (item.kind_ == Kind::Control) {
            if (auto node = find(item.token_); node && !node->destroying) {
                result.height = node->preferred_height;
            }
            return result;
        }
        result.children.reserve(item.children_.size());
        for (const auto& child : item.children_) {
            auto part = measure(child);
            if (part.height) {
                result.children.push_back(std::move(part));
            }
        }
        if (result.children.empty()) {
            return result;
        }

        // 横排是单行，纵排每行一项。网格的最后一行可以不足指定列数。
        const auto columns = item.kind_ == Kind::Row ? result.children.size() :
                             static_cast<std::size_t>(item.columns_);
        Length height = 2LL * item.options_.margin;
        Length width = 0;
        int line_height = 0;
        for (std::size_t i = 0; i < result.children.size(); ++i) {
            const auto& child = result.children[i];
            if (item.kind_ == Kind::Row) {
                width = checked(width + basis(child, true) + (i ? item.options_.gap : 0));
            } else {
                width = (std::max)(width, Length{child.minimum_width});
            }
            if (i && i % columns == 0) {
                height = checked(height + line_height + item.options_.gap);
                line_height = 0;
            }
            const int extent = item.kind_ == Kind::Column ? basis(child, false) : child.height;
            line_height = (std::max)(line_height, extent);
        }
        if (item.kind_ == Kind::Grid) {
            width = width * item.columns_ + (item.columns_ - 1LL) * item.options_.gap;
        }
        result.minimum_width = checked(width + 2LL * item.options_.margin);
        result.height = checked(height + line_height);
        return result;
    }

    void arrange(const Measure& group, Length left, Length top, int width, int height) {
        if (!group.height) {
            return;
        }
        const auto& item = group.item;
        if (item.kind_ == Kind::Control) {
            checked(left + width);
            checked(top + height);
            pending.push_back({item.token_, {{checked(left), checked(top)}, {width, height}}});
            return;
        }

        const auto options = item.options_;
        left += options.margin;
        top += options.margin;
        width = checked((std::max)(width, group.minimum_width) - Length{2} * options.margin);
        height = checked((std::max)(Length{1}, height - Length{2} * options.margin));
        const Length count = checked(static_cast<Length>(group.children.size()));
        if (item.kind_ == Kind::Grid) {
            const Length columns = item.columns_;
            const Length space = (std::max)(columns, width - (columns - 1) * options.gap);
            checked(space + (columns - 1) * options.gap);
            int line_height = 0;
            Length index = 0;
            for (const auto& child : group.children) {
                const auto col = index++ % columns;
                const auto begin = space * col / columns;
                const auto end = space * (col + 1) / columns;
                arrange(child, left + begin + col * options.gap, top, checked(end - begin), child.height);
                line_height = (std::max)(line_height, child.height);
                if (col + 1 == columns) {
                    top += Length{line_height} + options.gap;
                    line_height = 0;
                }
            }
            return;
        }

        const bool horizontal = item.kind_ == Kind::Row;
        Length occupied = (count - 1) * options.gap;
        Length total_weight = 0;
        for (const auto& child : group.children) {
            occupied = checked(occupied + basis(child, horizontal));
            total_weight += weight(child, horizontal);
        }
        Length extra = (std::max)(Length{0}, (horizontal ? width : height) - occupied);
        for (const auto& child : group.children) {
            const int share = weight(child, horizontal);
            // 每次以剩余尺寸计算，取整后的尾数由最后一个伸缩项吸收，避免末端空隙。
            const Length bonus = share ? extra * share / total_weight : 0;
            const int extent = checked(basis(child, horizontal) + bonus);
            total_weight -= share;
            extra -= bonus;
            if (horizontal) {
                arrange(child, left, top, extent, child.height);
                left += Length{extent} + options.gap;
            } else {
                arrange(child, left, top, width, extent);
                top += Length{extent} + options.gap;
            }
        }
    }

    void apply(Node& parent) {
        // 高度与最新一批控件矩形一起提交。原生滚动条显示或隐藏也可能同步触发排版。
        parent.layout_height = content_height;
        parent.content_height = (std::max)(parent.minimum_content_height, content_height);
        // SetWindowPos 返回之前，内层移动会被正在执行的外层系统调用覆盖。
        // 将同一窗口的更新串行化，原生调用完成后再应用最后一次请求。
        if (parent.layout_queue) {
            *parent.layout_queue = std::move(pending);
            return;
        }
        struct Guard {
            Node& parent;
            ~Guard() { parent.layout_queue.reset(); }
        } guard{parent};
        auto& queue = parent.layout_queue.emplace();
        do {
            ++parent.layout_revision;
            apply_batch(parent, queue);
            if (parent.scrollable && !parent.destroying && parent.layout && queue.empty()) {
                platform::update_scroll(parent);
            }
            pending.clear();
            pending.swap(queue);
        } while (!pending.empty() && !parent.destroying && parent.layout);
    }

    void apply_batch(Node& parent, const std::vector<Placement>& queue) {
        for (const auto& placement : pending) {
            auto node = find(placement.token);
            if (parent.destroying || !parent.layout || !queue.empty()) {
                return;
            }
            if (!node || node->destroying) {
                continue;
            }
            auto& bounds = node->viewport ? *node->viewport : node->bounds;
            const auto before = bounds;
            const auto& after = placement.bounds;
            if (before.position.x == after.position.x && before.position.y == after.position.y &&
                before.size.width == after.size.width && before.size.height == after.size.height) {
                continue;
            }
            // 原生尺寸通知里可能再次排版并恢复原尺寸。此时必须能观察到本轮的新值。
            bounds = after;
            try {
                platform::set_bounds(*node, after);
            } catch (...) {
                if (!node->destroying) {
                    bounds = before;
                }
                throw;
            }
        }
    }
};

void install_layout(Window& window, LayoutItem group) {
    auto parent = Access::node(window);
    std::unordered_set<std::uint64_t> seen;
    LayoutEngine::validate(group, parent->token, seen);
    if (seen.empty()) {
        clear_layout(window);
        return;
    }

    // 每次原生尺寸通知只复制共享指针。捕获 token 而非父窗口，避免循环所有权。
    auto plan = std::make_shared<const LayoutItem>(std::move(group));
    auto compute = [plan](const Node& window_node, Size size) {
        LayoutEngine engine;
        const auto measured = LayoutEngine::measure(*plan);
        engine.content_height = measured.height;
        engine.arrange(measured, 0, 0, size.width, size.height);
#if defined(_WIN32) && !defined(NINA_API_ONLY)
        // Windows 会静默截断过大的物理矩形。替换旧布局前先检查整批结果。
        const auto dpi = platform::window_dpi(platform::hwnd(window_node));
        for (const auto& placement : engine.pending) {
            platform::validate_control_bounds(*require(placement.token), placement.bounds, dpi);
        }
#else
        (void)window_node;
#endif
        return engine;
    };
    auto initial = compute(*parent, parent->bounds.size);
    parent->layout = [compute, token = parent->token](Size size) {
        if (auto target = find(token); target && !target->destroying) {
            compute(*target, size).apply(*target);
        }
    };
    initial.apply(*parent);
}
} // namespace NinaUI::detail

namespace NinaUI {
void clear_layout(Window& window) {
    auto parent = detail::Access::node(window);
    if (parent->layout_queue) {
        parent->layout_queue->clear();
    } else {
        ++parent->layout_revision;
    }
    parent->layout = {};
    parent->layout_height = 0;
    parent->content_height = parent->minimum_content_height;
    if (parent->scrollable) {
        detail::platform::update_scroll(*parent);
    }
}
} // namespace NinaUI
