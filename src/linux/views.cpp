#include "backend.h"
#include <nina/widgets/views.h>

namespace NinaUI::detail::platform {
namespace {
void view_changed(gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (!node || node->destroying || node->updating || !node->view) { return; }
        const auto selected = view_value(*node);
        if (selected != node->view->selected) {
            node->view->selected = selected;
            sync_tab_pages(*node);
            dispatch(node->token, Event::Change);
        }
    } catch (...) { capture_exception(); }
}
void notebook_changed(GtkNotebook*, GtkWidget*, guint, gpointer data) noexcept { view_changed(data); }
void tree_selection_changed(GtkTreeSelection*, gpointer data) noexcept { view_changed(data); }
struct SelectionSearch {
    int selected;
    GtkTreePath* path = nullptr;
};
gboolean find_selection(GtkTreeModel* model, GtkTreePath* path, GtkTreeIter* iter, gpointer data) {
    auto& search = *static_cast<SelectionSearch*>(data);
    int index = -1;
    gtk_tree_model_get(model, iter, 0, &index, -1);
    if (index != search.selected) { return FALSE; }
    search.path = gtk_tree_path_copy(path);
    return TRUE;
}
} // namespace

int view_value(Node& node) {
    if (node.kind == Kind::TabView) {
        return gtk_notebook_get_current_page(GTK_NOTEBOOK(node.handle));
    }
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter;
    auto* selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(node.handle));
    if (!gtk_tree_selection_get_selected(selection, &model, &iter)) { return -1; }
    int index = -1;
    gtk_tree_model_get(model, &iter, 0, &index, -1);
    return index;
}

void set_view_value(Node& node, int selected) {
    ViewUpdate guard(node);
    if (node.kind == Kind::TabView) {
        if (selected >= 0) { gtk_notebook_set_current_page(GTK_NOTEBOOK(node.handle), selected); }
    } else {
        auto* tree = GTK_TREE_VIEW(node.handle);
        auto* selection = gtk_tree_view_get_selection(tree);
        gtk_tree_selection_unselect_all(selection);
        if (selected >= 0) {
            SelectionSearch search{selected};
            gtk_tree_model_foreach(gtk_tree_view_get_model(tree), find_selection, &search);
            if (!search.path) { throw UIError(Error::native_failure, "view selection"); }
            gtk_tree_view_expand_to_path(tree, search.path);
            gtk_tree_selection_select_path(selection, search.path);
            gtk_tree_view_scroll_to_cell(tree, search.path, nullptr, FALSE, 0, 0);
            gtk_tree_path_free(search.path);
        }
    }
    node.view->selected = selected;
    sync_tab_pages(node);
}

void update_view(Node& node) {
    ViewUpdate guard(node);
    auto& state = *node.view;
    // 在更改原生模型前检查所有文本，避免无效 UTF-8 留下部分更新。
    for (const auto& title : state.tabs) { check_utf8(title); }
    for (const auto& column : state.columns) { check_utf8(column.title); }
    for (const auto& row : state.rows) {
        for (const auto& cell : row) { check_utf8(cell); }
    }
    for (const auto& item : state.tree) { check_utf8(item.text); }
    if (node.kind == Kind::TabView) {
        auto* notebook = GTK_NOTEBOOK(node.handle);
        while (gtk_notebook_get_n_pages(notebook)) { gtk_notebook_remove_page(notebook, 0); }
        for (const auto& title : state.tabs) {
            // 空页保留原生 Notebook 的键盘与辅助功能，业务页面由上层容器管理。
            auto* page = gtk_fixed_new();
            gtk_notebook_append_page(notebook, page, gtk_label_new(title.c_str()));
        }
    } else {
        auto* tree = GTK_TREE_VIEW(node.handle);
        const bool table = node.kind == Kind::TableView;
        const auto column_count = table ? state.columns.size() : 1;
        std::vector<GType> types(column_count + 1, G_TYPE_STRING);
        types[0] = G_TYPE_INT;
        GtkTreeModel* model = nullptr;
        if (table) {
            auto* store = gtk_list_store_newv(static_cast<int>(types.size()), types.data());
            for (std::size_t row = 0; row < state.rows.size(); ++row) {
                GtkTreeIter iter;
                gtk_list_store_append(store, &iter);
                gtk_list_store_set(store, &iter, 0, static_cast<int>(row), -1);
                for (std::size_t col = 0; col < column_count; ++col) {
                    gtk_list_store_set(store, &iter, static_cast<int>(col + 1), state.rows[row][col].c_str(), -1);
                }
            }
            model = GTK_TREE_MODEL(store);
        } else {
            std::vector<GtkTreeIter> iters(state.tree.size());
            auto* store = gtk_tree_store_newv(static_cast<int>(types.size()), types.data());
            for (std::size_t index = 0; index < state.tree.size(); ++index) {
                const auto parent = state.tree[index].parent;
                gtk_tree_store_append(store, &iters[index], parent < 0 ? nullptr : &iters[parent]);
                gtk_tree_store_set(store, &iters[index], 0, static_cast<int>(index),
                                   1, state.tree[index].text.c_str(), -1);
            }
            model = GTK_TREE_MODEL(store);
        }
        // TreeView 持有模型引用，调用者在绑定后释放创建引用。
        gtk_tree_view_set_model(tree, model);
        g_object_unref(model);
        while (auto* column = gtk_tree_view_get_column(tree, 0)) {
            gtk_tree_view_remove_column(tree, column);
        }
        for (std::size_t col = 0; col < column_count; ++col) {
            auto* renderer = gtk_cell_renderer_text_new();
            auto* column = gtk_tree_view_column_new_with_attributes(
                table ? state.columns[col].title.c_str() : "", renderer, "text", static_cast<int>(col + 1), nullptr);
            if (table) {
                gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
                gtk_tree_view_column_set_fixed_width(column, state.columns[col].width);
                gtk_tree_view_column_set_resizable(column, TRUE);
            }
            gtk_tree_view_append_column(tree, column);
        }
        gtk_tree_view_set_headers_visible(tree, table);
    }
    set_view_value(node, state.selected);
}

bool create_view_control(Node& node, const std::string&) {
    if (node.kind != Kind::TabView && node.kind != Kind::TableView && node.kind != Kind::TreeView) { return false; }
    const auto parent = require(node.parent);
    if (!node.view) { node.view = std::make_shared<ViewState>(); }
    const bool tab = node.kind == Kind::TabView;
    auto* widget = tab ? gtk_notebook_new() : gtk_tree_view_new();
    auto* outer = widget;
    if (!tab) {
        outer = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(outer), widget);
        gtk_tree_selection_set_mode(gtk_tree_view_get_selection(GTK_TREE_VIEW(widget)), GTK_SELECTION_SINGLE);
    } else {
        gtk_notebook_set_scrollable(GTK_NOTEBOOK(widget), TRUE);
    }
    node.handle = widget;
    node.container = outer;
    gtk_widget_set_size_request(outer, node.bounds.size.width, node.bounds.size.height);
    gtk_widget_set_sensitive(outer, node.enabled);
    gtk_widget_set_visible(outer, node.visible);
    gtk_fixed_put(GTK_FIXED(parent->container), outer, node.bounds.position.x, node.bounds.position.y);
    if (tab) {
        g_signal_connect_after(widget, "switch-page", G_CALLBACK(notebook_changed), token_data(node));
    } else {
        g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(widget)), "changed",
                         G_CALLBACK(tree_selection_changed), token_data(node));
    }
    try {
        update_view(node);
    } catch (...) {
        // 外层 create 尚未安装 weak_ref，此处负责撤销父容器持有的原生对象。
        gtk_fixed_remove(GTK_FIXED(parent->container), outer);
        node.handle = nullptr;
        node.container = nullptr;
        throw;
    }
    return true;
}
} // namespace NinaUI::detail::platform
