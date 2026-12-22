#pragma once

#include "containers.h"

namespace NinaUI {
namespace detail {
struct ContextAction {
    std::string text;
    bool enabled = true;
    std::function<void()> click;
};
namespace platform {
bool create_chrome_control(Node&, const std::string&);
void set_status_text(Node&, const std::string&);
std::optional<std::size_t> popup_context(Node&, Point, const std::vector<ContextAction>&);
} // namespace platform
} // namespace detail

/// @brief 原生工具栏。items 是从左到右的命令文字，使用 on_item_click 接收零基索引。
class Toolbar final : public detail::TypedWidget<Toolbar> {
public:
    /// @brief 按配置创建工具栏，最多 65534 个命令。
    Toolbar(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::Toolbar, checked(options)) {}
    /// @brief 读取从左到右的命令文字副本。
    std::vector<std::string> items() const { return record()->items; }
    /// @brief 监听工具栏命令；程序布局不触发此回调。
    Toolbar& on_item_click(std::function<void(int)> callback) {
        auto saved = detail::keep_callback<int>(std::move(callback));
        auto node = record();
        const auto token = node->token;
        node->change = saved ? std::function<void()>([token, saved] {
            if (auto target = detail::find(token); target && !target->destroying) {
                saved(target->selection);
            }
        }) : std::function<void()>{};
        return *this;
    }
private:
    static const WidgetOptions& checked(const WidgetOptions& options) {
        if (options.items.size() > 65534) { throw UIError(Error::invalid_argument, "Toolbar items"); }
        return options;
    }
};

/// @brief 原生单区域状态栏，可用现有布局把它固定在窗口底部。
class StatusBar final : public detail::TypedWidget<StatusBar> {
public:
    /// @brief 按配置创建状态栏。
    StatusBar(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::StatusBar, options) {}
    /// @brief 创建带初始文字的状态栏。
    StatusBar(Window& parent, std::string text) : StatusBar(parent, with_text(std::move(text))) {}
};

/// @brief 创建原生工具栏。
inline Toolbar create_toolbar(Window& parent, const WidgetOptions& options = {}) { return Toolbar(parent, options); }
/// @brief 创建原生状态栏。
inline StatusBar create_status_bar(Window& parent, const WidgetOptions& options = {}) { return StatusBar(parent, options); }
/// @brief 读取工具栏的命令文字。
inline std::vector<std::string> get_items(const Toolbar& toolbar) { return toolbar.items(); }
/// @brief 注册工具栏命令回调，索引从零开始。
inline void on_item_click(Toolbar& toolbar, std::function<void(int)> callback) { toolbar.on_item_click(std::move(callback)); }

/// @brief 原生右键菜单。命令由此对象持有，复制共享命令，父控件销毁后失效。
class ContextMenu {
public:
    /// @brief 为窗口绑定右键菜单，坐标使用窗口客户区。
    explicit ContextMenu(Window& target) : ContextMenu(detail::Access::node(target)) {}
    /// @brief 为控件绑定右键菜单。菜单保留原生控件的其他输入行为。
    explicit ContextMenu(Widget& target) : ContextMenu(detail::Access::node(target)) {}
    /// @brief 追加命令并返回其零基索引，空回调可在稍后替换。
    std::size_t add_item(std::string text, std::function<void()> callback = {}) {
        detail::require(token_);
        if (text.empty() || actions_->size() >= 65534) {
            throw UIError(Error::invalid_argument, "ContextMenu item");
        }
        actions_->push_back({std::move(text), true, detail::keep_callback(std::move(callback))});
        return actions_->size() - 1;
    }
    /// @brief 修改命令是否可用。
    ContextMenu& enabled(std::size_t index, bool value) {
        detail::require(token_);
        if (index >= actions_->size()) { throw UIError(Error::invalid_argument, "ContextMenu index"); }
        (*actions_)[index].enabled = value;
        return *this;
    }
    /// @brief 查询某条命令自身是否启用。
    bool enabled(std::size_t index) const {
        detail::require(token_);
        if (index >= actions_->size()) { throw UIError(Error::invalid_argument, "ContextMenu index"); }
        return (*actions_)[index].enabled;
    }
    /// @brief 在目标局部坐标显示菜单。取消时不调用任何业务回调。
    void popup(Point position) const { show(token_, actions_, position); }
    /// @brief 解除自动右键监听；菜单对象仍可显式 popup。
    void detach() { detail::require(token_)->context_menu = {}; }
    /// @brief 查询目标是否仍有效。
    bool valid() const {
        detail::require_thread();
        auto node = detail::find(token_);
        return node && !node->destroying;
    }
private:
    explicit ContextMenu(std::shared_ptr<detail::Node> node)
        : token_(node->token), actions_(std::make_shared<std::vector<detail::ContextAction>>()) {
        const auto token = token_;
        auto actions = actions_;
        node->context_menu = [token, actions](Point position) { show(token, actions, position); };
        attach_context(*node);
    }
    static void show(std::uint64_t token, const std::shared_ptr<std::vector<detail::ContextAction>>& actions,
                     Point position) {
        auto node = detail::require(token);
        // 原生模态等待期间用户代码可能修改同一菜单。此次弹出持有完整快照。
        const auto snapshot = *actions;
        const auto selected = detail::platform::popup_context(*node, position, snapshot);
        if (selected && *selected < snapshot.size() && !node->destroying) {
            if (auto callback = snapshot[*selected].click) { callback(); }
        }
    }
    static void attach_context(detail::Node& node);
    std::uint64_t token_;
    std::shared_ptr<std::vector<detail::ContextAction>> actions_;
};

namespace detail::platform {
void attach_context(Node&);
} // namespace detail::platform
inline void ContextMenu::attach_context(detail::Node& node) { detail::platform::attach_context(node); }

/// @brief 创建并绑定目标控件的右键菜单。
inline ContextMenu create_context_menu(Widget& widget) { return ContextMenu(widget); }
/// @brief 创建并绑定窗口客户区的右键菜单。
inline ContextMenu create_context_menu(Window& window) { return ContextMenu(window); }
/// @brief 向右键菜单追加命令，返回从零开始的索引。
inline std::size_t add_item(ContextMenu& menu, std::string text, std::function<void()> callback = {}) {
    return menu.add_item(std::move(text), std::move(callback));
}
/// @brief 在目标控件的局部坐标弹出右键菜单。
inline void popup(const ContextMenu& menu, Point position) { menu.popup(position); }
/// @brief 修改右键菜单中的命令是否启用。
inline void set_enabled(ContextMenu& menu, std::size_t index, bool value) { menu.enabled(index, value); }
/// @brief 查询右键菜单命令是否启用。
inline bool get_enabled(const ContextMenu& menu, std::size_t index) { return menu.enabled(index); }
/// @brief 判断右键菜单的目标是否仍有效。
inline bool valid(const ContextMenu& menu) { return menu.valid(); }
/// @brief 解除自动右键监听，仍可手动 popup。
inline void detach(ContextMenu& menu) { menu.detach(); }
} // namespace NinaUI
