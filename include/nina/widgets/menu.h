#pragma once

#include "window.h"

namespace NinaUI {
namespace detail {
// 菜单命令属于窗口，追加时按窗口内的顺序分配，从 1 起编号。包装对象只保存
// 窗口序号和命令号，窗口移动、菜单增长和用户 ID 复用都不会留下悬空指针。
struct MenuState {
    struct Command {
        std::size_t parent;
        bool enabled = true;
        std::function<void()> click;
    };
    std::vector<Command> commands;
    std::shared_ptr<void> native;
};

namespace platform {
std::size_t append_menu(Node& window, std::optional<std::size_t> parent, const std::string& text);
void append_menu_item(Node& window, std::size_t parent, std::size_t command, const std::string& text);
void enable_menu_item(Node& window, std::size_t command, bool enabled);
} // namespace platform

inline bool menu_valid(std::uint64_t token) {
    auto node = find(token);
    return node && !node->destroying && node->menu;
}

inline void check_menu_text(const std::string& text) {
    if (text.empty()) {
        throw UIError(Error::invalid_argument, "menu text");
    }
}

inline void menu_command(Node& window, std::uint64_t command) noexcept {
    try {
        if (window.destroying || !window.menu || !command || command > window.menu->commands.size()) {
            return;
        }
        const auto& item = window.menu->commands[command - 1];
        if (!item.enabled) {
            return;
        }
        if (waiting) {
            notifications.push_back({window.token, Event::Menu, command});
        }
        // 回调允许追加新命令、解除绑定或关闭窗口。进入用户代码后不再访问 item。
        if (auto callback = item.click) {
            callback();
        }
    } catch (...) {
        capture_exception();
    }
}
} // namespace detail

/// @brief 窗口拥有的菜单项。副本引用同一命令，父窗口销毁时所有副本失效。
class MenuItem {
public:
    /// @brief 当前 UI 线程上的父窗口是否仍有效。
    bool valid() const {
        return detail::menu_valid(token_);
    }

    /// @brief 最近一次成功的 wait_event 是否选择了该命令。
    bool clicked() const {
        const auto& event = detail::current_event;
        return valid() && event.token == token_ && event.event == detail::Event::Menu &&
               event.command == command_;
    }

    /// @brief 查询此命令自身的可用状态。
    bool enabled() const {
        return detail::require(token_)->menu->commands[command_ - 1].enabled;
    }

    /// @brief 启用或禁用原生菜单项，保留当前事件绑定。
    MenuItem& enabled(bool value) {
        auto window = detail::require(token_);
        detail::platform::enable_menu_item(*window, command_, value);
        window->menu->commands[command_ - 1].enabled = value;
        return *this;
    }

    /// @brief 监听原生菜单命令。传空函数解除绑定。
    MenuItem& on_click(std::function<void()> callback) {
        auto window = detail::require(token_);
        auto saved = detail::keep_callback(std::move(callback));
        saved.swap(window->menu->commands[command_ - 1].click);
        return *this;
    }

private:
    friend class Menu;
    MenuItem(std::uint64_t token, std::size_t command) : token_(token), command_(command) {}
    std::uint64_t token_;
    std::size_t command_;
};

/// @brief 借用原生下拉菜单。临时对象离开作用域不会删除窗口中的菜单。
class Menu {
public:
    /// @brief 当前 UI 线程上的父窗口是否仍有效。
    bool valid() const {
        return detail::menu_valid(token_);
    }

    /// @brief 追加一个 UTF-8 菜单项。文本不能为空。
    MenuItem add_item(const std::string& text) {
        auto window = detail::require(token_);
        detail::check_menu_text(text);
        auto& commands = window->menu->commands;
        commands.push_back({index_, true, {}});
        const auto command = commands.size();
        try {
            detail::platform::append_menu_item(*window, index_, command, text);
        } catch (...) {
            commands.pop_back();
            throw;
        }
        return MenuItem(token_, command);
    }

    /// @brief 追加一个可继续添加菜单项的子菜单。
    Menu add_menu(const std::string& text) {
        auto window = detail::require(token_);
        detail::check_menu_text(text);
        return Menu(token_, detail::platform::append_menu(*window, index_, text));
    }

private:
    friend class MenuBar;
    Menu(std::uint64_t token, std::size_t index) : token_(token), index_(index) {}
    std::uint64_t token_;
    std::size_t index_;
};

/// @brief 借用窗口唯一的菜单栏。添加第一个菜单时创建原生菜单栏。
class MenuBar {
public:
    /// @brief 取得窗口菜单栏，重复调用共享其中的命令。
    explicit MenuBar(Window& window) {
        auto node = detail::Access::node(window);
        if (node->parent) {
            throw UIError(Error::unsupported, "scroll view menu");
        }
        token_ = node->token;
        if (!node->menu) {
            node->menu = std::make_shared<detail::MenuState>();
        }
    }

    /// @brief 当前 UI 线程上的父窗口是否仍有效。
    bool valid() const {
        return detail::menu_valid(token_);
    }

    /// @brief 在窗口顶部追加一个 UTF-8 下拉菜单。
    Menu add_menu(const std::string& text) {
        auto window = detail::require(token_);
        detail::check_menu_text(text);
        return Menu(token_, detail::platform::append_menu(*window, std::nullopt, text));
    }

private:
    std::uint64_t token_;
};

/// @brief 借用窗口唯一的菜单栏。重复获取共享同一组菜单命令。
inline MenuBar get_menu_bar(Window& window) {
    return MenuBar(window);
}

/// @brief 在窗口的菜单栏中追加下拉菜单。首次调用时自动创建菜单栏。
inline Menu add_menu(Window& window, const std::string& text) {
    return get_menu_bar(window).add_menu(text);
}

/// @brief 向已有菜单栏追加下拉菜单。
inline Menu add_menu(MenuBar bar, const std::string& text) {
    return bar.add_menu(text);
}

/// @brief 追加子菜单。菜单是窗口所拥有资源的引用，可以按值传递。
inline Menu add_menu(Menu parent, const std::string& text) {
    return parent.add_menu(text);
}

/// @brief 向菜单追加可点击的命令，返回该命令的引用对象。
inline MenuItem add_item(Menu menu, const std::string& text) {
    return menu.add_item(text);
}

/// @brief 判断菜单栏所属窗口在当前 UI 线程上是否仍有效。
inline bool valid(const MenuBar& bar) {
    return bar.valid();
}

/// @brief 判断菜单所属窗口在当前 UI 线程上是否仍有效。
inline bool valid(const Menu& menu) {
    return menu.valid();
}

/// @brief 判断菜单项所属窗口在当前 UI 线程上是否仍有效。
inline bool valid(const MenuItem& item) {
    return item.valid();
}

/// @brief 查询菜单项自身的可用状态。
inline bool get_enabled(const MenuItem& item) {
    return item.enabled();
}

/// @brief 启用或禁用此菜单项，所有引用共享该状态。
inline void set_enabled(MenuItem item, bool value) {
    item.enabled(value);
}

/// @brief 判断本次 wait_event 是否来自此菜单命令。
inline bool clicked(const MenuItem& item) {
    return item.clicked();
}

/// @brief 监听菜单命令，传空函数解除绑定。
inline void on_click(MenuItem item, std::function<void()> callback) {
    item.on_click(std::move(callback));
}
} // namespace NinaUI
