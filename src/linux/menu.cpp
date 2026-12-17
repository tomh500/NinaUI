#include "backend.h"

namespace NinaUI::detail::platform {
namespace {
// GtkBox 持有菜单栏，菜单栏引用根模型。每个父模型持有自己的子模型。
// 动作组由窗口持有。这里只在窗口有效时借用这些指针。
struct GtkMenus {
    GtkWidget* bar;
    GMenu* root;
    GSimpleActionGroup* actions;
    std::vector<GMenu*> menus;
};

GtkMenus& menus_of(Node& window) {
    return *static_cast<GtkMenus*>(window.menu->native.get());
}

std::string menu_label(const std::string& text) {
    check_utf8(text);
    std::string label;
    // GTK 以单个下划线标注助记键。公共 API 的输入是字面文本。
    for (char ch : text) {
        if (ch == '_') {
            label += '_';
        }
        label += ch;
    }
    return label;
}

void activate_command(GSimpleAction* action, GVariant*, gpointer data) noexcept {
    const auto window = find(token_from(data));
    if (window) {
        menu_command(*window, token_from(g_object_get_data(G_OBJECT(action), "ninaui-command")));
    }
}

void create_menu_bar(Node& window) {
    auto menus = std::make_shared<GtkMenus>();
    auto* box = gtk_window_get_child(GTK_WINDOW(window.handle));
    menus->root = g_menu_new();
    menus->bar = gtk_popover_menu_bar_new_from_model(G_MENU_MODEL(menus->root));
    menus->actions = g_simple_action_group_new();
    gtk_widget_insert_action_group(GTK_WIDGET(window.handle), "ninaui", G_ACTION_GROUP(menus->actions));
    gtk_box_prepend(GTK_BOX(box), menus->bar);
    g_object_unref(menus->root);
    g_object_unref(menus->actions);
    window.menu->native = std::move(menus);
}
} // namespace

int menu_window_height(Node& window, Size content) {
    if (!window.menu || !window.menu->native) {
        return content.height;
    }
    // 按 GTK 当前主题的实际请求高度预留菜单栏，让控件和绘图区继续共用同一原点。
    int height = 0;
    gtk_widget_measure(menus_of(window).bar, GTK_ORIENTATION_VERTICAL, content.width,
                       nullptr, &height, nullptr, nullptr);
    if (content.height > INT32_MAX - height) {
        throw UIError(Error::invalid_argument, "menu height");
    }
    return content.height + height;
}

std::size_t append_menu(Node& window, std::optional<std::size_t> parent, const std::string& text) {
    const auto label = menu_label(text);
    if (!window.menu->native) {
        create_menu_bar(window);
    }
    auto& menus = menus_of(window);
    const auto index = menus.menus.size();
    menus.menus.push_back(nullptr);
    auto* model = parent ? menus.menus[*parent] : menus.root;
    auto* child = g_menu_new();
    menus.menus[index] = child;
    g_menu_append_submenu(model, label.c_str(), G_MENU_MODEL(child));
    g_object_unref(child);
    if (!parent) {
        try {
            set_bounds(window, window.bounds);
        } catch (...) {
            g_menu_remove(model, g_menu_model_get_n_items(G_MENU_MODEL(model)) - 1);
            menus.menus.pop_back();
            throw;
        }
    }
    return index;
}

void append_menu_item(Node& window, std::size_t parent, std::size_t command, const std::string& text) {
    auto& menus = menus_of(window);
    const auto label = menu_label(text);
    const auto name = "item-" + std::to_string(command);
    const auto target = "ninaui." + name;
    auto* action = g_simple_action_new(name.c_str(), nullptr);
    g_object_set_data(G_OBJECT(action), "ninaui-command", GSIZE_TO_POINTER(command));
    g_signal_connect(action, "activate", G_CALLBACK(activate_command), token_data(window));
    g_action_map_add_action(G_ACTION_MAP(menus.actions), G_ACTION(action));
    g_object_unref(action);
    g_menu_append(menus.menus[parent], label.c_str(), target.c_str());
}

void enable_menu_item(Node& window, std::size_t command, bool enabled) {
    const auto name = "item-" + std::to_string(command);
    auto* action = g_action_map_lookup_action(G_ACTION_MAP(menus_of(window).actions), name.c_str());
    if (!action) {
        throw UIError(Error::native_failure, "menu action");
    }
    g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled);
}
} // namespace NinaUI::detail::platform
