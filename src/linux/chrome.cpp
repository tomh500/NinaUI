#include "backend.h"
#include <cmath>

namespace NinaUI::detail::platform {
namespace {
void split_begin(GtkGestureDrag*, double x, double y, gpointer data) noexcept {
    if (auto node = find(token_from(data)); node && node->split) {
        node->split->drag_start = node->split->position;
        const bool horizontal = node->split->options.axis == SplitAxis::Horizontal;
        node->split->drag_offset = static_cast<int>(std::lround(horizontal ? x : y));
        gtk_widget_set_cursor_from_name(GTK_WIDGET(node->handle), horizontal ? "col-resize" : "row-resize");
        gtk_widget_grab_focus(GTK_WIDGET(node->handle));
    }
}
void split_drag(GtkGestureDrag* gesture, double, double, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying && node->split) {
            auto host = find(node->split->host);
            double x = 0, y = 0;
            if (!host || host->destroying || !gtk_gesture_get_point(GTK_GESTURE(gesture), nullptr, &x, &y)) { return; }
            const graphene_point_t local{static_cast<float>(x), static_cast<float>(y)};
            graphene_point_t parent{};
            if (!gtk_widget_compute_point(GTK_WIDGET(node->handle), GTK_WIDGET(host->handle), &local, &parent)) { return; }
            // 分隔栏本身随拖动移动，必须换算到固定宿主坐标，不能累加移动后的局部偏移。
            const auto coordinate = node->split->options.axis == SplitAxis::Horizontal ? parent.x : parent.y;
            const auto position = static_cast<double>(coordinate) - node->split->drag_offset;
            if (std::isfinite(position)) {
                const auto safe = (std::clamp)(position, static_cast<double>(INT32_MIN), static_cast<double>(INT32_MAX));
                move_split(*node, static_cast<int>(std::lround(safe)), true);
            }
        }
    } catch (...) { capture_exception(); }
}
gboolean split_key(GtkEventControllerKey*, guint key, guint, GdkModifierType, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying && node->split &&
            (key == GDK_KEY_Left || key == GDK_KEY_Right || key == GDK_KEY_Up || key == GDK_KEY_Down)) {
            const auto delta = key == GDK_KEY_Left || key == GDK_KEY_Up ? -8 : 8;
            const auto position = (std::clamp)(std::int64_t{node->split->position} + delta,
                                              std::int64_t{INT32_MIN}, std::int64_t{INT32_MAX});
            move_split(*node, static_cast<int>(position), true);
            return true;
        }
    } catch (...) { capture_exception(); }
    return false;
}
void context_pressed(GtkGestureClick* gesture, int, double x, double y, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying && node->context_menu) {
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            auto callback = node->context_menu;
            callback({static_cast<int>(x), static_cast<int>(y)});
        }
    } catch (...) { capture_exception(); }
}
} // namespace

bool create_chrome_control(Node& node, const std::string& text) {
    if (node.kind != Kind::Splitter && node.kind != Kind::Toolbar && node.kind != Kind::StatusBar) { return false; }
    for (const auto& item : node.items) { check_utf8(item); }
    auto parent = require(node.parent);
    auto* widget = node.kind == Kind::Toolbar ? gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4) :
                   node.kind == Kind::StatusBar ? gtk_label_new(text.c_str()) : gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    const std::shared_ptr<GtkWidget> creating(GTK_WIDGET(g_object_ref_sink(widget)), g_object_unref);
    node.handle = node.container = widget;
    if (node.kind == Kind::Toolbar) {
        for (std::size_t i = 0; i < node.items.size(); ++i) {
            check_utf8(node.items[i]);
            auto* button = gtk_button_new_with_label(node.items[i].c_str());
            g_object_set_data(G_OBJECT(button), "nina-command", GUINT_TO_POINTER(static_cast<guint>(i + 1)));
            g_signal_connect(button, "clicked", G_CALLBACK(+[](GtkButton* button, gpointer data) noexcept {
                auto node = find(token_from(data));
                if (node && !node->destroying) {
                    node->selection = static_cast<int>(GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "nina-command"))) - 1;
                    dispatch(node->token, Event::Change);
                }
            }), token_data(node));
            gtk_box_append(GTK_BOX(widget), button);
        }
    } else if (node.kind == Kind::StatusBar) {
        gtk_label_set_xalign(GTK_LABEL(widget), 0);
        node.group = text;
    } else {
        gtk_widget_set_focusable(widget, true);
        auto* drag = gtk_gesture_drag_new();
        g_signal_connect(drag, "drag-begin", G_CALLBACK(split_begin), token_data(node));
        g_signal_connect(drag, "drag-update", G_CALLBACK(split_drag), token_data(node));
        gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(drag));
        auto* keys = gtk_event_controller_key_new();
        g_signal_connect(keys, "key-pressed", G_CALLBACK(split_key), token_data(node));
        gtk_widget_add_controller(widget, keys);
    }
    gtk_fixed_put(GTK_FIXED(parent->container), widget, node.bounds.position.x, node.bounds.position.y);
    gtk_widget_set_size_request(widget, node.bounds.size.width, node.bounds.size.height);
    gtk_widget_set_sensitive(widget, node.enabled);
    gtk_widget_set_visible(widget, node.visible);
    return true;
}

void set_status_text(Node& node, const std::string& text) {
    check_utf8(text);
    gtk_label_set_text(GTK_LABEL(node.handle), text.c_str());
    node.group = text;
}

void attach_context(Node& node) {
    auto* widget = GTK_WIDGET(node.handle);
    if (g_object_get_data(G_OBJECT(widget), "nina-context")) { return; }
    auto* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_SECONDARY);
    g_signal_connect(click, "pressed", G_CALLBACK(context_pressed), token_data(node));
    gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click));
    g_object_set_data(G_OBJECT(widget), "nina-context", GINT_TO_POINTER(1));
}

std::optional<std::size_t> popup_context(Node& node, Point position, const std::vector<ContextAction>& actions) {
    if (actions.empty()) { return {}; }
    for (const auto& action : actions) { check_utf8(action.text); }
    struct Popup { bool done = false; std::optional<std::size_t> selected; } state;
    auto* popover = gtk_popover_new();
    const std::shared_ptr<GtkWidget> hold(GTK_WIDGET(g_object_ref_sink(popover)), g_object_unref);
    struct PopupParent {
        GtkWidget* widget;
        ~PopupParent() { if (gtk_widget_get_parent(widget)) { gtk_widget_unparent(widget); } }
    } cleanup{popover};
    gtk_widget_set_parent(popover, GTK_WIDGET(node.handle));
    auto* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_popover_set_child(GTK_POPOVER(popover), box);
    const GdkRectangle point{position.x, position.y, 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &point);
    for (std::size_t i = 0; i < actions.size(); ++i) {
        auto* button = gtk_button_new_with_label(actions[i].text.c_str());
        gtk_widget_set_sensitive(button, actions[i].enabled);
        g_object_set_data(G_OBJECT(button), "nina-command", GUINT_TO_POINTER(static_cast<guint>(i + 1)));
        g_signal_connect(button, "clicked", G_CALLBACK(+[](GtkButton* button, gpointer data) noexcept {
            auto& popup = *static_cast<Popup*>(data);
            popup.selected = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(button), "nina-command")) - 1;
            popup.done = true;
        }), &state);
        gtk_box_append(GTK_BOX(box), button);
    }
    const auto closed = g_signal_connect(popover, "closed", G_CALLBACK(+[](GtkPopover*, gpointer data) noexcept {
        static_cast<Popup*>(data)->done = true;
    }), &state);
    gtk_popover_popup(GTK_POPOVER(popover));
    while (!state.done && !node.destroying && !quitting && !pending) { iterate_context(); }
    gtk_popover_popdown(GTK_POPOVER(popover));
    g_signal_handler_disconnect(popover, closed);
    if (gtk_widget_get_parent(popover)) { gtk_widget_unparent(popover); }
    return state.selected;
}
} // namespace NinaUI::detail::platform
