#include "backend.h"

#include <gtk/gtk.h>
#include <cmath>
#include <map>
#include "cairo.h"

namespace NinaUI {
std::string local_to_utf8(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    if (text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        text.find('\0') != std::string_view::npos) {
        throw UIError(Error::invalid_argument, "local encoding");
    }
    gsize consumed = 0;
    detail::platform::NativeString result(g_locale_to_utf8(text.data(), static_cast<gssize>(text.size()),
        &consumed, nullptr, nullptr), g_free);
    if (!result || consumed != text.size()) {
        throw UIError(Error::invalid_argument, "local encoding");
    }
    return result.get();
}
} // namespace NinaUI

namespace NinaUI::detail::platform {

void set_control_theme(Node&, std::optional<ControlTheme>) {
    throw UIError(Error::unsupported, "control_theme");
}

namespace {
std::string modern_class(const Node& node) {
    if (node.kind == Kind::Window) { return "nina-input-" + std::to_string(node.token); }
    return "nina-modern-" + std::to_string(static_cast<int>(node.kind));
}

struct InputStyle {
    GdkDisplay* display{};
    std::string css;
    std::weak_ptr<void> provider;
};
} // namespace

void clear_modern_input(Node& node) {
    const auto name = modern_class(node);
    node.theme_brush.reset();
    if (!node.destroying && node.handle) { gtk_widget_remove_css_class(GTK_WIDGET(node.handle), name.c_str()); }
}

void set_modern_inputs(Node& window, const ControlTheme& theme, Color border, Color accent, bool motion) {
    auto* widget = GTK_WIDGET(window.handle);
    auto* display = gtk_widget_get_display(widget);
    const auto name = modern_class(window);
    const auto prefix = "." + name + " ";
    const auto rgb = [](Color c) {
        return "rgb(" + std::to_string(c.red) + "," + std::to_string(c.green) + "," +
               std::to_string(c.blue) + ")";
    };
    const auto base = "color:" + rgb(theme.foreground) + ";background:" + rgb(theme.background) + ";";
    const auto field = base + "border:1px solid " + rgb(border) +
                       ";border-radius:7px;box-shadow:none;outline:none;";
    const auto scope = "." + name;
    const auto track = "background:alpha(" + rgb(theme.foreground) + ",0.16);border:none;border-radius:99px;";
    std::string css;
    if (window.kind == Kind::Switch) {
        css =
        scope + " {" + track + "padding:3px;min-width:38px;min-height:16px;}" +
        scope + ":checked {background:" + rgb(accent) + ";}" +
        scope + " slider {background:white;border:none;border-radius:99px;box-shadow:none;}";
    } else if (window.kind == Kind::ProgressBar || window.kind == Kind::Slider) {
        css =
        scope + " trough {" + track + "min-height:8px;}" +
        scope + " progress, " + scope + " highlight {background:" + rgb(accent) +
            ";border:none;border-radius:99px;min-height:8px;min-width:0;margin:0;padding:0;}" +
        scope + " slider {background:" + rgb(accent) + ";border:2px solid " + rgb(theme.background) +
            ";box-shadow:none;min-height:14px;min-width:14px;}";
    } else if (window.kind == Kind::CheckBox || window.kind == Kind::RadioButton) {
        const auto part = scope + (window.kind == Kind::CheckBox ? " check" : " radio");
        css = scope + " {color:" + rgb(theme.foreground) + ";}" +
              part + " {" + base + "border:1px solid " + rgb(border) + ";box-shadow:none;}" +
              part + ":checked {color:" + rgb(theme.background) + ";border-color:" + rgb(accent) +
                  ";background-color:" + rgb(accent) + ";}";
    } else {
        css =
        prefix + "entry, " + prefix + "dropdown > button {" + field + "padding:0 10px;min-height:0;}" +
        prefix + "entry > text {background:transparent;color:" + rgb(theme.foreground) + ";}" +
        prefix + "entry > text > selection, " + prefix + "textview > text > selection {background:" +
            rgb(accent) + ";color:" + rgb(theme.background) + ";}" +
        prefix + "textview > text {" + base + "}" +
        prefix + "entry:focus-within, " + prefix + "dropdown:focus-within > button {border-color:" +
            rgb(accent) + ";box-shadow:inset 0 0 0 1px " + rgb(accent) + ";}" +
        prefix + "entry:disabled, " + prefix + "dropdown:disabled > button {color:" + rgb(theme.disabled) + ";}";
    }
    // 窗口按容器隔离。显式启用的同类控件共享全局配色，最后一个释放时注销提供者。
    static thread_local std::map<Kind, InputStyle> styles;
    if (window.kind != Kind::Window) {
        if (!motion) { css += scope + ", " + scope + " * {transition:none;animation:none;}"; }
        const auto& style = styles[window.kind];
        if (style.display == display && style.css == css) {
            if (auto owner = style.provider.lock()) {
                window.theme_brush = std::move(owner);
                gtk_widget_add_css_class(widget, name.c_str());
                return;
            }
        }
    }
    auto* provider = gtk_css_provider_new();
    auto owner = std::shared_ptr<void>(provider, [display](void* value) {
        gtk_style_context_remove_provider_for_display(display, GTK_STYLE_PROVIDER(value));
        g_object_unref(value);
    });
#if GTK_CHECK_VERSION(4, 12, 0)
    gtk_css_provider_load_from_string(provider, css.c_str());
#else
    gtk_css_provider_load_from_data(provider, css.c_str(), -1);
#endif
    gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    if (window.kind != Kind::Window) { styles[window.kind] = {display, std::move(css), owner}; }
    window.theme_brush = std::move(owner);
    gtk_widget_add_css_class(widget, name.c_str());
}

FontMetrics message_font(const Node&) {
    throw UIError(Error::unsupported, "message_font");
}

void set_control_paint(Node&, std::function<void(Canvas&, const ControlPaint&)>) {
    throw UIError(Error::unsupported, "control_paint");
}

void check_utf8(const std::string& text) {
    check_ui_text(text);
}

gpointer token_data(const Node& node) {
    static_assert(sizeof(gsize) >= sizeof(node.token));
    return GSIZE_TO_POINTER(node.token);
}

std::uint64_t token_from(gpointer data) {
    return GPOINTER_TO_SIZE(data);
}

void init(Abi_1_2_0_1) {
    if (!gtk_init_check()) {
        throw UIError(Error::backend_unavailable, "gtk_init_check");
    }
}

void run() {
    // 每次取一个主上下文迭代，空闲时阻塞。关闭最后一个窗口后由核心结束循环。
    while (!quitting && (!waiting || notifications.empty())) {
        iterate_context();
    }
}

void redraw(Node& node) {
    if (DrawingScope::active) {
        after_drawing([token = node.token] {
            if (auto target = find(token); target && !target->destroying) {
                redraw(*target);
            }
        });
        return;
    }
    if (node.kind == Kind::Button) {
        auto* child = gtk_button_get_child(GTK_BUTTON(node.handle));
        gtk_widget_queue_draw(child ? child : GTK_WIDGET(node.handle));
    } else {
        gtk_widget_queue_draw(GTK_WIDGET(node.data.get()));
    }
}

void redraw(Node& node, Rect) {
    // GTK 4 按控件排队，沿用绘制回调中的延迟调度。
    redraw(node);
}

void request_display_frame(Node& node) {
    // GTK 在下一次更新阶段调用一次。返回 REMOVE 后不再持续占用显示时钟。
    node.display_frame = gtk_widget_add_tick_callback(GTK_WIDGET(node.handle),
        [](GtkWidget*, GdkFrameClock*, gpointer data) noexcept -> gboolean {
            try {
                auto target = find(token_from(data));
                if (target && !target->destroying && target->display_frame) {
                    target->display_frame = 0;
                    redraw(*target);
                }
            } catch (...) {
                capture_exception();
            }
            return G_SOURCE_REMOVE;
        }, token_data(node), nullptr);
    if (!node.display_frame) {
        throw UIError(Error::creation_failed, "gtk_widget_add_tick_callback");
    }
}

void cancel_display_frame(Node& node) noexcept {
    const auto id = std::exchange(node.display_frame, 0);
    if (node.handle && id) {
        gtk_widget_remove_tick_callback(GTK_WIDGET(node.handle), static_cast<guint>(id));
    }
}

void set_backend(Node& node, GraphicsBackend backend) {
    if (!supports(backend)) {
        throw UIError(Error::unsupported, "backend");
    }
#ifdef NINA_TEST_BACKEND_FAILURE
    // GTK 在首次重绘时才借出 Cairo 上下文。独立测试在绘图区就绪后模拟绑定失败。
    extern void check_backend_commit(const Node&, GraphicsBackend);
    check_backend_commit(node, GraphicsBackend::Cairo);
#endif
    node.backend = GraphicsBackend::Cairo;
    redraw(node);
}

namespace {
GtkScrolledWindow* form_scroll(const Node& window) {
    auto* fixed = GTK_WIDGET(window.container);
    return GTK_SCROLLED_WINDOW(gtk_widget_get_ancestor(fixed, GTK_TYPE_SCROLLED_WINDOW));
}

void set_client_size(Node& window, Size size) {
    window.bounds.size = size;
    if (auto layout = window.layout) {
        layout(size);
    } else if (window.scrollable) {
        update_scroll(window);
    }
}
} // namespace

int scroll_offset(const Node& window) {
    if (!window.scrollable) {
        return 0;
    }
    auto* adjustment = gtk_scrolled_window_get_vadjustment(form_scroll(window));
    return static_cast<int>(std::lround(gtk_adjustment_get_value(adjustment)));
}

void scroll_to(Node& window, int offset) {
    if (window.scrollable) {
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(form_scroll(window)), offset);
    }
}

void update_scroll(Node& window) {
    if (!window.scrollable || window.destroying) {
        return;
    }
    auto* scroll = form_scroll(window);
    auto* sheet = gtk_widget_get_parent(GTK_WIDGET(window.container));
    const auto revision = window.layout_revision;
    // 内层叠加区只以布局高度参与测量。解除布局时旧控件仍保留原位置，不能再把滚动范围撑开。
    gtk_widget_set_size_request(sheet, -1, window.content_height);
    if (window.destroying || window.layout_revision != revision) {
        return;
    }
    const int page = window.bounds.size.height;
    // 极小窗口放不下主题的最短滚动条，仍保留滚轮与程序滚动的能力。
    int minimum = 0;
    gtk_widget_measure(gtk_scrolled_window_get_vscrollbar(scroll), GTK_ORIENTATION_VERTICAL,
                       -1, &minimum, nullptr, nullptr, nullptr);
    gtk_scrolled_window_set_policy(scroll, GTK_POLICY_NEVER,
                                   page < minimum ? GTK_POLICY_EXTERNAL : GTK_POLICY_AUTOMATIC);
    if (window.destroying || window.layout_revision != revision) {
        return;
    }
    auto* adjustment = gtk_scrolled_window_get_vadjustment(scroll);
    auto offset = gtk_adjustment_get_value(adjustment);
    const auto previous_page = gtk_adjustment_get_page_size(adjustment);
    // GtkViewport 处理焦点切换。若只是窗口缩小而焦点没有改变，也保留原本可见的输入框。
    if (page < previous_page) {
        auto* root = gtk_widget_get_root(GTK_WIDGET(window.handle));
        auto* focus = root ? gtk_root_get_focus(root) : nullptr;
        for (const auto& entry : nodes) {
            const auto& child = *entry.second;
            if (!focus || child.parent != window.token || child.destroying) {
                continue;
            }
            auto* widget = GTK_WIDGET(child.container);
            if (focus == widget || gtk_widget_is_ancestor(focus, widget)) {
                const double top = child.bounds.position.y;
                const double bottom = top + child.bounds.size.height;
                if (offset <= top && bottom <= offset + previous_page && bottom > offset + page) {
                    offset = (std::min)(top, bottom - page);
                }
                break;
            }
        }
    }
    // 未显示的窗口尚无 GTK 分配周期。先同步范围，使首次 show 之前的显式滚动同样生效。
    gtk_adjustment_configure(adjustment, offset, 0, (std::max)(page, window.content_height),
                             (std::max)(1.0, page * 0.1), (std::max)(1.0, page * 0.9), page);
}

void set_bounds(Node& node, Rect bounds) {
    if (node.kind == Kind::Window && !node.parent) {
        // 顶层绝对位置由合成器决定。只处理默认客户区大小，不能假设使用 X11。
        if (bounds.position.x != node.bounds.position.x || bounds.position.y != node.bounds.position.y) {
            throw UIError(Error::unsupported, "window position");
        }
        // GTK 在首次 present 时才决定是否使用客户端标题栏。测量窗口和内容的差值，
        // 避免把主题标题栏占用的高度从应用请求的客户区中扣除。
        auto* window = GTK_WINDOW(node.handle);
        int outer_height = 0;
        int inner_height = 0;
        gtk_widget_measure(GTK_WIDGET(window), GTK_ORIENTATION_VERTICAL, bounds.size.width,
                           nullptr, &outer_height, nullptr, nullptr);
        gtk_widget_measure(gtk_window_get_child(window), GTK_ORIENTATION_VERTICAL, bounds.size.width,
                           nullptr, &inner_height, nullptr, nullptr);
        const int decoration = (std::max)(0, outer_height - inner_height);
        const int height = menu_window_height(node, bounds.size);
        if (height > INT32_MAX - decoration) {
            throw UIError(Error::invalid_argument, "window height");
        }
        gtk_window_set_default_size(window, bounds.size.width, height + decoration);
        // 隐藏窗口没有 GTK 分配周期，先按请求值排版。显示后以绘图区实际分配为准，
        // 避免合成器拒绝调整时窗口和控件各自报告不同的尺寸。
        if (!node.destroying && !gtk_widget_get_mapped(GTK_WIDGET(window))) {
            set_client_size(node, bounds.size);
        }
        return;
    }
    auto parent = require(node.parent);
    auto* widget = GTK_WIDGET(node.viewport ? node.handle : node.container);
    // 先移动再改尺寸。notify::width-request 的处理程序可以立即改布局或销毁控件，
    // 返回后不能继续用旧坐标移动。原生变换通知重入时也要放弃剩余操作。
    const auto revision = parent->layout_revision;
    gtk_fixed_move(GTK_FIXED(parent->container), widget, bounds.position.x, bounds.position.y);
    if (!node.destroying && !parent->destroying && parent->layout_revision == revision) {
        gtk_widget_set_size_request(widget, bounds.size.width, bounds.size.height);
        if (node.viewport && !node.destroying && !gtk_widget_get_mapped(widget)) {
            set_client_size(node, bounds.size);
        }
    }
}

GtkWidget* outer(Node& node) {
    return GTK_WIDGET(node.kind == Kind::Window ? node.handle : node.container);
}

void set_visible(Node& node, bool visible) {
    if (visible && !node.parent) {
        const auto requested = node.bounds;
        gtk_window_present(GTK_WINDOW(node.handle));
        if (!node.destroying) {
            set_bounds(node, requested);
        }
    } else {
        gtk_widget_set_visible(outer(node), visible);
    }
}

void set_enabled(Node& node, bool enabled) {
    gtk_widget_set_sensitive(outer(node), enabled);
}

void resized(GtkDrawingArea*, int width, int height, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying && width > 0 && height > 0) {
            set_client_size(*node, {width, height});
        }
    } catch (...) {
        capture_exception();
    }
}

void draw(GtkDrawingArea*, cairo_t* context, int width, int height, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying) {
            node->bounds.size = {width, height};
            graphics::CairoPainter painter(context);
            DrawingScope scope;
            paint(*node, painter);
        }
    } catch (...) {
        capture_exception();
    }
}

gboolean close_requested(GtkWindow*, gpointer data) noexcept {
    dispatch(token_from(data), Event::Close);
    // 统一由核心销毁，阻止 GTK 默认处理再次释放。
    return true;
}

void mouse_pressed(GtkGestureClick* gesture, int, double x, double y, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying && node->mouse) {
            auto callback = node->mouse;
            if (node->viewport) {
                gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            }
            callback({static_cast<int>(x), static_cast<int>(y)});
        }
    } catch (...) {
        capture_exception();
    }
}

gboolean key_pressed(GtkEventControllerKey*, guint key, guint, GdkModifierType, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (node && !node->destroying) {
            dispatch_key(*node, key);
        }
    } catch (...) {
        capture_exception();
    }
    return false;
}

void forgotten(gpointer data, GObject*) noexcept {
    // 弱引用通知到达时 widget 已在终结，不能再请求移除其 tick 回调。
    if (auto node = find(token_from(data))) {
        node->display_frame = 0;
    }
    lost(token_from(data));
}

void remove_widget(GtkWidget* widget, bool child) {
    if (!child) {
        gtk_window_destroy(GTK_WINDOW(widget));
    } else if (auto* parent = gtk_widget_get_parent(widget)) {
        gtk_fixed_remove(GTK_FIXED(parent), widget);
    }
}

void destroy(Node& node) {
    if (!node.handle) {
        return;
    }
    // 容器持有子控件的浮动引用，移除后不能再从原指针取属性。
    // 窗口由 GTK 顶层窗口列表保持引用，gtk_window_destroy 释放该引用。
    auto* widget = outer(node);
    if (DrawingScope::active) {
        // 立即使注册表中的对象失效，GTK 遍历中的容器留到快照结束后修改。
        auto hold = std::shared_ptr<GtkWidget>(GTK_WIDGET(g_object_ref(widget)), g_object_unref);
        after_drawing([hold, child = node.parent != 0] { remove_widget(hold.get(), child); });
        g_object_weak_unref(G_OBJECT(node.handle), forgotten, token_data(node));
    } else {
        g_object_weak_unref(G_OBJECT(node.handle), forgotten, token_data(node));
        remove_widget(widget, node.parent != 0);
    }
    node.handle = nullptr;
    node.container = nullptr;
    node.data.reset();
    node.theme_brush.reset();
}
} // namespace NinaUI::detail::platform


namespace NinaUI::detail::platform {
void create(Node& node, const std::string& text) {
    if (node.control_theme || node.drop_down_rows) {
        throw UIError(Error::unsupported, node.control_theme ? "control_theme" : "drop_down_rows");
    }
    check_utf8(text);
    for (const auto& item : node.items) {
        check_utf8(item);
    }
    auto data = token_data(node);
    if (node.kind != Kind::Window) {
        create_control(node, text);
        g_object_weak_ref(G_OBJECT(node.handle), forgotten, data);
        return;
    }

    // Overlay 先快照固定的绘图区域，再叠加原生控件。只有控件层随表单滚动。
    auto* area = gtk_drawing_area_new();
    node.data = std::shared_ptr<void>(g_object_ref_sink(area), g_object_unref);
    auto* overlay = gtk_overlay_new();
    auto* window = node.viewport ? overlay : gtk_window_new();
    node.handle = window;
    g_object_weak_ref(G_OBJECT(window), forgotten, data);
    if (node.viewport) {
        auto parent = require(node.parent);
        const auto bounds = *node.viewport;
        gtk_widget_set_overflow(overlay, GTK_OVERFLOW_HIDDEN);
        gtk_fixed_put(GTK_FIXED(parent->container), overlay, bounds.position.x, bounds.position.y);
    } else {
        gtk_window_set_title(GTK_WINDOW(window), text.c_str());
        gtk_window_set_resizable(GTK_WINDOW(window), node.resizable);
        // 菜单栏在纵向容器中占用自己的高度。窗口绘图与控件定位共享剩余的客户区。
        auto* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_window_set_child(GTK_WINDOW(window), content);
        gtk_widget_set_vexpand(overlay, true);
        gtk_box_append(GTK_BOX(content), overlay);
        g_signal_connect(window, "close-request", G_CALLBACK(close_requested), data);
    }
    gtk_overlay_set_child(GTK_OVERLAY(overlay), area);
    auto* controls = gtk_fixed_new();
    node.container = controls;
    // GtkOverlay 默认不计入叠加层的尺寸请求。否则缩小时旧控件宽度会限制客户区。
    if (node.scrollable) {
        auto* scroll = gtk_scrolled_window_new();
        auto* viewport = gtk_viewport_new(nullptr, nullptr);
        auto* sheet = gtk_overlay_new();
        gtk_overlay_add_overlay(GTK_OVERLAY(sheet), controls);
        gtk_viewport_set_child(GTK_VIEWPORT(viewport), sheet);
        gtk_viewport_set_scroll_to_focus(GTK_VIEWPORT(viewport), true);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), viewport);
        // 控件由 GtkViewport 自动平移，画布仍使用视口坐标，偏移变化后需重绘文字。
        auto* adjustment = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
        g_signal_connect(adjustment, "value-changed", G_CALLBACK(+[](GtkAdjustment*, gpointer id) noexcept {
            try {
                if (auto target = find(token_from(id)); target && target->paint && !target->destroying) {
                    redraw(*target);
                }
            } catch (...) {
                capture_exception();
            }
        }), data);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), scroll);
        gtk_overlay_set_clip_overlay(GTK_OVERLAY(overlay), scroll, true);
    } else {
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), controls);
    }
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw, data, nullptr);
    g_signal_connect(area, "resize", G_CALLBACK(resized), data);
    auto* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "pressed", G_CALLBACK(mouse_pressed), data);
    // 鼠标回调与背景共用客户区坐标，不能收到叠加了滚动距离的内容坐标。
    gtk_widget_add_controller(node.scrollable ? overlay : controls, GTK_EVENT_CONTROLLER(click));
    auto* keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), data);
    gtk_widget_add_controller(window, keys);
    set_bounds(node, node.bounds);
    set_backend(node, node.backend);
}
} // namespace NinaUI::detail::platform
