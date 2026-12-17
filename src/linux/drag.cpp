#include "backend.h"

#include <algorithm>
#include <cmath>

namespace NinaUI::detail::platform {
namespace {

struct DragState {
    GtkGesture* gesture = nullptr; // 控件持有控制器，随控件一起释放。
    Point origin{};
    int initial_scroll = 0;
    double start_x = 0;
    double start_y = 0;
    bool from_pointer = false;
    bool tracking = false;
    bool moved = false;
};

std::shared_ptr<Node> drag_target(GtkGesture* gesture, gpointer data) {
    auto node = find(token_from(data));
    if (!node || node->destroying || !node->dragging ||
        std::static_pointer_cast<DragState>(node->dragging)->gesture != gesture) {
        return {};
    }
    return node;
}

void cancel_drag(Node& node, DragState& state) {
    if (std::exchange(state.tracking, false) && node.kind == Kind::Button) {
        gtk_widget_unset_state_flags(GTK_WIDGET(node.handle), GTK_STATE_FLAG_ACTIVE);
    }
}

void drag_begin(GtkGesture* gesture, double x, double y, gpointer data) noexcept {
    try {
        auto node = drag_target(gesture, data);
        if (!node || !gtk_widget_is_sensitive(GTK_WIDGET(node->handle))) {
            return;
        }
        auto state = std::static_pointer_cast<DragState>(node->dragging);
        // 在捕获阶段接管本次主键序列，防止标签在按下时立即触发，或按钮在拖动后再触发一次。
        gtk_gesture_set_state(gesture, GTK_EVENT_SEQUENCE_CLAIMED);
        state->origin = node->bounds.position;
        state->initial_scroll = scroll_offset(*require(node->parent));
        state->tracking = true;
        state->moved = false;
        auto* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
        state->from_pointer = event && gdk_event_get_position(event, &x, &y);
        state->start_x = x;
        state->start_y = y;
        if (node->kind == Kind::Button) {
            auto* widget = GTK_WIDGET(node->handle);
            gtk_widget_set_state_flags(widget, GTK_STATE_FLAG_ACTIVE, false);
            if (gtk_widget_get_focus_on_click(widget)) {
                gtk_widget_grab_focus(widget);
            }
        }
    } catch (...) {
        capture_exception();
    }
}

void update_drag(GtkGesture* gesture, double dx, double dy, gpointer data, bool ended) noexcept {
    try {
        auto node = drag_target(gesture, data);
        if (!node) {
            return;
        }
        auto state = std::static_pointer_cast<DragState>(node->dragging);
        auto* widget = GTK_WIDGET(node->handle);
        if (!state->tracking || !gtk_widget_is_sensitive(widget) || !gtk_widget_get_visible(widget)) {
            cancel_drag(*node, *state);
            return;
        }
        auto* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
        if (ended && state->from_pointer && !event) {
            // 手势被其他控件、窗口失焦或系统取消时，不会有真正的释放事件。
            cancel_drag(*node, *state);
            return;
        }
        bool surface_delta = !event;
        if (event) {
            const auto type = gdk_event_get_event_type(event);
            if (ended && type != GDK_BUTTON_RELEASE && type != GDK_TOUCH_END) {
                cancel_drag(*node, *state);
                return;
            }
            // 手势偏移基于控件自身，而控件会跟着指针移动。使用同一 GdkSurface
            // 的两次逻辑坐标之差，无需 Wayland 不提供的全局屏幕坐标。
            double x = 0;
            double y = 0;
            if (state->from_pointer && gdk_event_get_position(event, &x, &y)) {
                dx = x - state->start_x;
                dy = y - state->start_y;
                surface_delta = true;
            }
        }
        const auto shift_x = static_cast<int>(std::lround(dx));
        const auto shift_y = static_cast<int>(std::lround(dy));
        if (state->moved || gtk_drag_check_threshold(widget, 0, 0, shift_x, shift_y)) {
            state->moved = true;
            const auto parent = require(node->parent);
            auto bounds = node->bounds;
            // GTK 主题对原生控件有最小尺寸限制，实际分配可能大于请求值。
            graphene_rect_t area{};
            if (!gtk_widget_compute_bounds(widget, GTK_WIDGET(parent->container), &area)) {
                throw UIError(Error::native_failure, "drag bounds");
            }
            const int width = (std::max)(bounds.size.width, static_cast<int>(std::ceil(area.size.width)));
            const int height = (std::max)(bounds.size.height, static_cast<int>(std::ceil(area.size.height)));
            const int right = (std::max)(0, parent->bounds.size.width - width);
            const int bottom = (std::max)(0, parent->bounds.size.height - height);
            // GdkSurface 坐标不随表单移动。只对表面位移补偿滚动，避免重复换算控件局部位移。
            const int offset = scroll_offset(*parent);
            const int origin_scroll = surface_delta ? state->initial_scroll : offset;
            bounds.position.x = static_cast<int>(std::clamp<std::int64_t>(
                static_cast<std::int64_t>(state->origin.x) + shift_x, 0, right));
            bounds.position.y = offset + static_cast<int>(std::clamp<std::int64_t>(
                static_cast<std::int64_t>(state->origin.y) - origin_scroll + shift_y, 0, bottom));
            if (bounds.position.x != node->bounds.position.x || bounds.position.y != node->bounds.position.y) {
                set_bounds(*node, bounds);
                node->bounds = bounds;
            }
        }
        if (ended) {
            cancel_drag(*node, *state);
            if (!state->moved) {
                double x = 0;
                double y = 0;
                if (gtk_gesture_get_point(gesture, gtk_gesture_get_last_updated_sequence(gesture), &x, &y) &&
                    !gtk_widget_contains(widget, x, y)) {
                    return;
                }
                if (node->kind == Kind::Button) {
                    g_signal_emit_by_name(widget, "clicked");
                } else {
                    dispatch(node->token, Event::Click);
                }
            }
        }
    } catch (...) {
        capture_exception();
    }
}

void drag_update(GtkGesture* gesture, double dx, double dy, gpointer data) noexcept {
    update_drag(gesture, dx, dy, data, false);
}

void drag_end(GtkGesture* gesture, double dx, double dy, gpointer data) noexcept {
    update_drag(gesture, dx, dy, data, true);
}

void drag_cancel(GtkGesture* gesture, GdkEventSequence*, gpointer data) noexcept {
    if (auto node = drag_target(gesture, data)) {
        cancel_drag(*node, *std::static_pointer_cast<DragState>(node->dragging));
    }
}
} // namespace

void set_draggable(Node& node, bool enable) {
    if (node.kind != Kind::Button && node.kind != Kind::Label) {
        throw UIError(Error::unsupported, "draggable");
    }
    if (enable == static_cast<bool>(node.dragging)) {
        return;
    }
    auto* widget = GTK_WIDGET(node.handle);
    if (enable) {
        auto state = std::make_shared<DragState>();
        auto* gesture = gtk_gesture_drag_new();
        state->gesture = gesture;
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture), GDK_BUTTON_PRIMARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(gesture), GTK_PHASE_CAPTURE);
        g_signal_connect(gesture, "drag-begin", G_CALLBACK(drag_begin), token_data(node));
        g_signal_connect(gesture, "drag-update", G_CALLBACK(drag_update), token_data(node));
        g_signal_connect(gesture, "drag-end", G_CALLBACK(drag_end), token_data(node));
        g_signal_connect(gesture, "cancel", G_CALLBACK(drag_cancel), token_data(node));
        gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(gesture));
        node.dragging = std::move(state);
    } else {
        auto state = std::static_pointer_cast<DragState>(node.dragging);
        cancel_drag(node, *state);
        node.dragging.reset();
        gtk_widget_remove_controller(widget, GTK_EVENT_CONTROLLER(state->gesture));
    }
}
} // namespace NinaUI::detail::platform
