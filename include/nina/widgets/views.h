#pragma once

#include "controls.h"
#include <algorithm>

namespace NinaUI {
/// @brief 表格列标题及逻辑像素宽度。
struct TableColumn {
    std::string title;
    int width = 120;
};
/// @brief 按行存储的 UTF-8 表格单元格，每行须与列数相同。
using TableRows = std::vector<std::vector<std::string>>;
/// @brief 树节点。parent 为较早节点的索引，-1 表示根节点。
struct TreeItem {
    std::string text;
    int parent = -1;
};

namespace detail {
struct ViewState {
    std::vector<std::string> tabs;
    std::vector<std::weak_ptr<Node>> pages;
    std::vector<TableColumn> columns;
    TableRows rows;
    std::vector<TreeItem> tree;
    int selected = -1;
    std::vector<void*> tree_handles;
};
namespace platform {
bool create_view_control(Node&, const std::string&);
int view_value(Node&);
void set_view_value(Node&, int);
void update_view(Node&);
}

// 所有原生修改可能同步发送选择通知，嵌套更新须恢复此前的抑制状态。
struct ViewUpdate {
    Node& node;
    bool previous;
    explicit ViewUpdate(Node& target) : node(target), previous(std::exchange(target.updating, true)) {}
    ~ViewUpdate() { node.updating = previous; }
};
// 页面仍由调用方拥有，弱引用在包装对象移动后继续使用同一个注册表节点。
inline void sync_tab_pages(Node& node) {
    if (node.kind != Kind::TabView || !node.view || node.destroying) { return; }
    const auto state = node.view;
    const auto selected = state->selected;
    for (std::size_t index = 0; index < state->pages.size(); ++index) {
        if (node.destroying || node.view != state || state->selected != selected) { return; }
        const auto page = state->pages[index].lock();
        if (!page || page->destroying || !page->handle || find(page->token) != page) { continue; }
        const bool visible = static_cast<int>(index) == state->selected;
        platform::set_visible(*page, visible);
        if (state->selected != selected || node.view != state) { return; }
        if (!page->destroying) { page->visible = visible; }
    }
}
inline void hide_removed_tab_pages(Node& node, const std::shared_ptr<ViewState>& previous) {
    if (node.kind != Kind::TabView || !previous || !node.view) { return; }
    for (const auto& weak : previous->pages) {
        auto page = weak.lock();
        if (!page || page->destroying || !page->handle || find(page->token) != page) { continue; }
        const auto& pages = node.view->pages;
        const auto retained = std::any_of(pages.begin(), pages.end(), [&](const auto& current) {
            return current.lock() == page;
        });
        if (!retained) {
            platform::set_visible(*page, false);
            page->visible = false;
        }
    }
}
inline int view_count(const Node& node) {
    if (node.kind == Kind::TabView) {
        return static_cast<int>(node.view->tabs.size());
    }
    if (node.kind == Kind::TableView) {
        return static_cast<int>(node.view->rows.size());
    }
    return static_cast<int>(node.view->tree.size());
}
inline void validate_view(const ViewState& state) {
    if (state.tabs.size() > INT32_MAX || state.columns.size() > INT32_MAX ||
        state.rows.size() > INT32_MAX || state.tree.size() > INT32_MAX) {
        throw UIError(Error::invalid_argument, "view size");
    }
    for (const auto& column : state.columns) {
        if (column.width <= 0) {
            throw UIError(Error::invalid_argument, "column width");
        }
    }
    if (!state.rows.empty() && state.columns.empty()) {
        throw UIError(Error::invalid_argument, "empty table columns");
    }
    for (const auto& row : state.rows) {
        if (row.size() != state.columns.size()) {
            throw UIError(Error::invalid_argument, "row columns");
        }
    }
    for (std::size_t index = 0; index < state.tree.size(); ++index) {
        if (state.tree[index].parent < -1 || state.tree[index].parent >= static_cast<int>(index)) {
            throw UIError(Error::invalid_argument, "tree parent");
        }
    }
}
inline void replace_view(Node& node, ViewState state) {
    validate_view(state);
    if (node.kind == Kind::TabView) { state.pages.resize(state.tabs.size()); }
    ViewUpdate guard(node);
    const auto previous = node.view;
    state.selected = previous ? platform::view_value(node) : -1;
    node.view = std::make_shared<ViewState>(std::move(state));
    if (node.view->selected >= view_count(node)) {
        node.view->selected = -1;
    }
    if (node.kind == Kind::TabView && node.view->selected < 0 && !node.view->tabs.empty()) {
        node.view->selected = 0;
    }
    try {
        platform::update_view(node);
        hide_removed_tab_pages(node, previous);
    } catch (...) {
        node.view = previous;
        try {
            platform::update_view(node);
        } catch (...) {
            // 系统资源不足时仍保留原模型，调用者可以重试设置。
        }
        throw;
    }
}
inline void select_view(Node& node, int selected) {
    if (selected < -1 || selected >= view_count(node) ||
        (node.kind == Kind::TabView && selected == -1 && !node.view->tabs.empty())) {
        throw UIError(Error::invalid_argument, "view selection");
    }
    ViewUpdate guard(node);
    platform::set_view_value(node, selected);
}
} // namespace detail

/// @brief 原生标签标题与业务页面管理。页面是同一父窗口的子视口，由调用方持有并安排位置。
class TabView final : public detail::TypedWidget<TabView> {
public:
    /// @brief 创建标签页，非空时默认选中第一页。
    explicit TabView(Window& parent, std::vector<std::string> titles = {}, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::TabView, options) { tabs(std::move(titles)); }
    /// @brief 读取全部标题的副本。
    std::vector<std::string> tabs() const { return record()->view->tabs; }
    /// @brief 替换标题，保留有效选择，否则选择第一页。程序修改不通知。
    TabView& tabs(std::vector<std::string> titles) {
        auto node = record();
        auto state = *node->view;
        state.tabs = std::move(titles);
        detail::replace_view(*node, std::move(state));
        return *this;
    }
    /// @brief 在末尾添加标题，空集合中添加第一页时自动选择。
    TabView& add_tab(std::string title) {
        auto titles = tabs();
        titles.push_back(std::move(title));
        return tabs(std::move(titles));
    }
    /// @brief 删除标题，保留有效索引，否则选择第一页。
    TabView& remove_tab(int index) {
        auto node = record();
        auto state = *node->view;
        if (index < 0 || index >= static_cast<int>(state.tabs.size())) {
            throw UIError(Error::invalid_argument, "tab index");
        }
        state.tabs.erase(state.tabs.begin() + index);
        state.pages.erase(state.pages.begin() + index);
        detail::replace_view(*node, std::move(state));
        return *this;
    }
    /// @brief 将现有子视口绑定到页面。控件与页面须有相同父窗口，页面不能重复绑定。
    /// @note 不转移所有权，Window 包装对象可移动。选择时自动显示当前页面并隐藏其余页面。
    TabView& attach_page(int index, Window& window) {
        auto node = record();
        auto page = detail::Access::node(window);
        if (index < 0 || index >= static_cast<int>(node->view->tabs.size()) ||
            page->kind != detail::Kind::Window || !page->viewport || page->parent != node->parent) {
            throw UIError(Error::invalid_argument, "tab page");
        }
        for (const auto& entry : detail::nodes) {
            const auto& peer = entry.second;
            if (peer->kind != detail::Kind::TabView || !peer->view || peer->destroying) { continue; }
            for (std::size_t slot = 0; slot < peer->view->pages.size(); ++slot) {
                if (peer->view->pages[slot].lock() == page &&
                    (peer != node || static_cast<int>(slot) != index)) {
                    throw UIError(Error::invalid_argument, "duplicate tab page");
                }
            }
        }
        const auto previous = node->view;
        auto state = std::make_shared<detail::ViewState>(*previous);
        state->pages[index] = page;
        node->view = state;
        try {
            detail::sync_tab_pages(*node);
            detail::hide_removed_tab_pages(*node, previous);
        } catch (...) {
            node->view = previous;
            try {
                detail::sync_tab_pages(*node);
                detail::hide_removed_tab_pages(*node, state);
            } catch (...) {}
            throw;
        }
        return *this;
    }
    /// @brief 解除页面绑定并隐藏该视口，页面仍由调用方拥有。
    TabView& detach_page(int index) {
        auto node = record();
        if (index < 0 || index >= static_cast<int>(node->view->tabs.size())) {
            throw UIError(Error::invalid_argument, "tab index");
        }
        const auto page = node->view->pages[index].lock();
        if (page && !page->destroying && page->handle) {
            detail::platform::set_visible(*page, false);
            page->visible = false;
        }
        node->view->pages[index].reset();
        return *this;
    }
    /// @brief 读取选中页索引，空集合返回 -1。
    int selection() const { return detail::platform::view_value(*record()); }
    /// @brief 选择现有页面，程序修改不通知。
    TabView& selection(int index) { detail::select_view(*record(), index); return *this; }
};

/// @brief 原生单行选择表格，数据由控件模型拥有。
class TableView final : public detail::TypedWidget<TableView> {
public:
    /// @brief 创建表格，数据行的单元格数须与列数一致。
    explicit TableView(Window& parent, std::vector<TableColumn> columns = {}, TableRows rows = {},
                       const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::TableView, options) { data(std::move(columns), std::move(rows)); }
    /// @brief 读取列配置副本。
    std::vector<TableColumn> columns() const { return record()->view->columns; }
    /// @brief 读取全部行的副本。
    TableRows rows() const { return record()->view->rows; }
    /// @brief 读取选中行的副本，无有效选择返回空值。
    std::optional<TableRows::value_type> selected_row() const {
        auto node = record();
        const int index = detail::platform::view_value(*node);
        const auto& rows = node->view->rows;
        if (index < 0 || static_cast<std::size_t>(index) >= rows.size()) {
            return std::nullopt;
        }
        return rows[index];
    }
    /// @brief 同时替换列与数据，避免改变列数时出现不匹配的中间状态。
    TableView& data(std::vector<TableColumn> columns, TableRows rows) {
        auto node = record();
        auto state = *node->view;
        state.columns = std::move(columns);
        state.rows = std::move(rows);
        detail::replace_view(*node, std::move(state));
        return *this;
    }
    /// @brief 替换列标题和宽度，列数须仍匹配现有数据。
    TableView& columns(std::vector<TableColumn> columns) { return data(std::move(columns), rows()); }
    /// @brief 替换数据行，保留有效的选择索引。
    TableView& rows(TableRows rows) { return data(columns(), std::move(rows)); }
    /// @brief 读取选中行索引，无选择返回 -1。
    int selection() const { return detail::platform::view_value(*record()); }
    /// @brief 选择行，-1 取消选择，程序修改不通知。
    TableView& selection(int index) { detail::select_view(*record(), index); return *this; }
};

/// @brief 原生树形单选控件，节点索引与输入顺序一致。
class TreeView final : public detail::TypedWidget<TreeView> {
public:
    /// @brief 创建树。父节点必须在其子节点之前。
    explicit TreeView(Window& parent, std::vector<TreeItem> items = {}, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::TreeView, options) { this->items(std::move(items)); }
    /// @brief 读取节点副本。
    std::vector<TreeItem> items() const { return record()->view->tree; }
    /// @brief 读取选中节点的副本，无有效选择返回空值。
    std::optional<TreeItem> selected_item() const {
        auto node = record();
        const int index = detail::platform::view_value(*node);
        const auto& items = node->view->tree;
        if (index < 0 || static_cast<std::size_t>(index) >= items.size()) {
            return std::nullopt;
        }
        return items[index];
    }
    /// @brief 替换树节点，保留仍有效的选中索引。
    TreeView& items(std::vector<TreeItem> items) {
        auto node = record();
        auto state = *node->view;
        state.tree = std::move(items);
        detail::replace_view(*node, std::move(state));
        return *this;
    }
    /// @brief 读取选中节点索引，无选择返回 -1。
    int selection() const { return detail::platform::view_value(*record()); }
    /// @brief 选择节点并展开其祖先，-1 取消选择。
    TreeView& selection(int index) { detail::select_view(*record(), index); return *this; }
};

/// @brief 创建原生标签栏。
inline TabView create_tab_view(Window& parent, std::vector<std::string> tabs = {}, const WidgetOptions& options = {}) {
    return TabView(parent, std::move(tabs), options);
}
/// @brief 创建原生表格。
inline TableView create_table_view(Window& parent, std::vector<TableColumn> columns = {}, TableRows rows = {},
                                  const WidgetOptions& options = {}) {
    return TableView(parent, std::move(columns), std::move(rows), options);
}
/// @brief 创建原生树形控件。
inline TreeView create_tree_view(Window& parent, std::vector<TreeItem> items = {}, const WidgetOptions& options = {}) {
    return TreeView(parent, std::move(items), options);
}
/// @brief 绑定同一父窗口中的业务页面，页面位置与大小由调用方安排。
inline void set_page(TabView& view, int index, Window& page) { view.attach_page(index, page); }
/// @brief 解除绑定并隐藏业务页面。
inline void detach_page(TabView& view, int index) { view.detach_page(index); }
/// @brief 读取标签标题副本。
inline std::vector<std::string> get_tabs(const TabView& view) { return view.tabs(); }
/// @brief 替换全部标签标题。
inline void set_tabs(TabView& view, std::vector<std::string> tabs) { view.tabs(std::move(tabs)); }
/// @brief 在末尾添加标签标题。
inline void add_tab(TabView& view, std::string title) { view.add_tab(std::move(title)); }
/// @brief 删除指定标签标题。
inline void remove_tab(TabView& view, int index) { view.remove_tab(index); }
/// @brief 读取表格列副本。
inline std::vector<TableColumn> get_columns(const TableView& view) { return view.columns(); }
/// @brief 替换表格列配置。
inline void set_columns(TableView& view, std::vector<TableColumn> columns) { view.columns(std::move(columns)); }
/// @brief 读取表格行副本。
inline TableRows get_rows(const TableView& view) { return view.rows(); }
/// @brief 仅复制当前选中行。
inline std::optional<TableRows::value_type> get_selected_row(const TableView& view) {
    return view.selected_row();
}
/// @brief 替换全部表格行。
inline void set_rows(TableView& view, TableRows rows) { view.rows(std::move(rows)); }
/// @brief 同时替换表格列与数据。
inline void set_data(TableView& view, std::vector<TableColumn> columns, TableRows rows) {
    view.data(std::move(columns), std::move(rows));
}
/// @brief 读取树节点副本。
inline std::vector<TreeItem> get_items(const TreeView& view) { return view.items(); }
/// @brief 仅复制当前选中节点。
inline std::optional<TreeItem> get_selected_item(const TreeView& view) {
    return view.selected_item();
}
/// @brief 替换全部树节点。
inline void set_items(TreeView& view, std::vector<TreeItem> items) { view.items(std::move(items)); }
/// @brief 查询选中页。
inline int get_selection(const TabView& view) { return view.selection(); }
/// @brief 查询选中行。
inline int get_selection(const TableView& view) { return view.selection(); }
/// @brief 查询选中节点。
inline int get_selection(const TreeView& view) { return view.selection(); }
/// @brief 选择标签页。
inline void set_selection(TabView& view, int index) { view.selection(index); }
/// @brief 选择表格行。
inline void set_selection(TableView& view, int index) { view.selection(index); }
/// @brief 选择树节点。
inline void set_selection(TreeView& view, int index) { view.selection(index); }
} // namespace NinaUI
