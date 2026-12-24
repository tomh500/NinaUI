#include "backend.h"
#include "cairo.h"

#include <algorithm>
#include <cmath>

namespace NinaUI::detail::platform {

namespace {
// GtkButton 负责焦点、键盘、点击与可访问性。只把它的内容替换成绘图区，
// 并让原生主题不再预留边距，避免绘图尺寸和实际点击尺寸不一致。
void prepare_button_style(GtkWidget* widget) {
    auto* display = gtk_widget_get_display(widget);
    constexpr auto key = "ninaui-button-paint-style";
    if (g_object_get_data(G_OBJECT(display), key)) {
        return;
    }
    const char* css =
        "button.ninaui-paint { padding: 0; margin: 0; border: 0; border-radius: 0;"
        " min-width: 0; min-height: 0; background: none; box-shadow: none;"
        " outline: none; transition: none; }";
    auto* provider = gtk_css_provider_new();
#if GTK_CHECK_VERSION(4, 12, 0)
    gtk_css_provider_load_from_string(provider, css);
#else
    // GTK 4.10 仅提供按字节加载的接口，-1 表示使用整个以零结尾的字符串。
    gtk_css_provider_load_from_data(provider, css, -1);
#endif
    gtk_style_context_add_provider_for_display(display, GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_set_data(G_OBJECT(display), key, GINT_TO_POINTER(1));
    g_object_unref(provider);
}

void update_name(Node& node, const std::string& text) {
    // GtkDrawingArea 没有原生文本标签。把业务文本同步给读屏软件。
    gtk_accessible_update_property(GTK_ACCESSIBLE(node.handle), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   text.c_str(), -1);
}

void draw_button(GtkDrawingArea*, cairo_t* context, int width, int height, gpointer data) noexcept {
    try {
        auto node = find(token_from(data));
        if (!node || node->destroying || !node->button_paint || width <= 0 || height <= 0) {
            return;
        }
        auto* button = GTK_WIDGET(node->handle);
        const auto flags = gtk_widget_get_state_flags(button);
        const ButtonPaint state{{{0, 0}, {width, height}}, get_text(*node),
                                (flags & GTK_STATE_FLAG_PRELIGHT) != 0, (flags & GTK_STATE_FLAG_ACTIVE) != 0,
                                (flags & GTK_STATE_FLAG_FOCUSED) != 0, gtk_widget_is_sensitive(button) != 0};
        graphics::CairoPainter painter(context);
        DrawingScope scope;
        paint_button(*node, painter, state);
    } catch (...) {
        capture_exception();
    }
}

void state_changed(GtkWidget*, GtkStateFlags, gpointer data) noexcept {
    try {
        if (auto node = find(token_from(data)); node && !node->destroying && node->button_paint) {
            redraw(*node);
        }
    } catch (...) {
        capture_exception();
    }
}
} // namespace

void set_button_paint(Node& node, bool enabled) {
    if (enabled) {
        node.backend = GraphicsBackend::Cairo;
    }
    if (DrawingScope::active) {
        after_drawing([token = node.token] {
            if (auto target = find(token); target && !target->destroying) {
                set_button_paint(*target, static_cast<bool>(target->button_paint));
            }
        });
        return;
    }
    auto* widget = GTK_WIDGET(node.handle);
    auto* button = GTK_BUTTON(widget);
    if (enabled && !node.drawing) {
        auto text = std::make_shared<std::string>(get_text(node));
        prepare_button_style(widget);
        auto* area = gtk_drawing_area_new();
        gtk_widget_set_can_target(area, false);
        gtk_widget_set_hexpand(area, true);
        gtk_widget_set_vexpand(area, true);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), draw_button, token_data(node), nullptr);
        node.drawing = text;
        gtk_widget_add_css_class(widget, "ninaui-paint");
        gtk_button_set_child(button, area);
        update_name(node, *text);
    } else if (!enabled && node.drawing) {
        auto text = std::static_pointer_cast<std::string>(node.drawing);
        gtk_widget_remove_css_class(widget, "ninaui-paint");
        gtk_button_set_label(button, text->c_str());
        gtk_accessible_reset_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL);
        node.drawing.reset();
    }
    redraw(node);
}

int get_value(Node& node) {
    if (node.kind == Kind::TabView || node.kind == Kind::TableView || node.kind == Kind::TreeView) {
        return view_value(node);
    }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { return extra_value(node); }
    switch (node.kind) {
    case Kind::RadioButton:
    case Kind::CheckBox:
        return gtk_check_button_get_active(GTK_CHECK_BUTTON(node.handle));
    case Kind::ListBox: {
        auto* row = gtk_list_box_get_selected_row(GTK_LIST_BOX(node.handle));
        return row ? gtk_list_box_row_get_index(row) : -1;
    }
    case Kind::ComboBox: {
        const auto index = gtk_drop_down_get_selected(GTK_DROP_DOWN(node.handle));
        return index == GTK_INVALID_LIST_POSITION ? -1 : static_cast<int>(index) - 1;
    }
    case Kind::Slider:
        return static_cast<int>(std::lround(gtk_range_get_value(GTK_RANGE(node.handle))));
    case Kind::ProgressBar: {
        const auto fraction = gtk_progress_bar_get_fraction(GTK_PROGRESS_BAR(node.handle));
        const double span = static_cast<double>(node.maximum) - node.minimum;
        return static_cast<int>(std::lround(node.minimum + fraction * span));
    }
    default:
        throw UIError(Error::unsupported, "get_value");
    }
}

void set_value(Node& node, int value) {
    if (node.kind == Kind::ComboBox && value >= 0 && !combo_item_enabled(node, value)) {
        throw UIError(Error::invalid_argument, "disabled ComboBox item");
    }
    if (node.kind == Kind::TabView || node.kind == Kind::TableView || node.kind == Kind::TreeView) {
        select_view(node, value);
        return;
    }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { set_extra_value(node, value); return; }
    switch (node.kind) {
    case Kind::RadioButton:
    case Kind::CheckBox:
        gtk_check_button_set_active(GTK_CHECK_BUTTON(node.handle), value != 0);
        break;
    case Kind::ListBox: {
        auto* list = GTK_LIST_BOX(node.handle);
        gtk_list_box_select_row(list, value < 0 ? nullptr : gtk_list_box_get_row_at_index(list, value));
        break;
    }
    case Kind::ComboBox:
        gtk_drop_down_set_selected(GTK_DROP_DOWN(node.handle), static_cast<guint>(value + 1));
        node.selection = value;
        break;
    case Kind::Slider:
        gtk_range_set_value(GTK_RANGE(node.handle), value);
        break;
    case Kind::ProgressBar: {
        const double span = static_cast<double>(node.maximum) - node.minimum;
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(node.handle),
                                      (static_cast<double>(value) - node.minimum) / span);
        break;
    }
    default:
        throw UIError(Error::unsupported, "set_value");
    }
}

namespace {
void combo_setup(GtkSignalListItemFactory*, GtkListItem* item, gpointer) noexcept {
    auto* label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_list_item_set_child(item, label);
}

void combo_bind(GtkSignalListItemFactory*, GtkListItem* item, gpointer data) noexcept {
    const auto node = find(token_from(data));
    if (!node || node->destroying) {
        return;
    }
    auto* label = gtk_list_item_get_child(item);
    auto* text = GTK_STRING_OBJECT(gtk_list_item_get_item(item));
    gtk_label_set_text(GTK_LABEL(label), gtk_string_object_get_string(text));
    const auto position = gtk_list_item_get_position(item);
    bool enabled = position == 0;
    if (position != GTK_INVALID_LIST_POSITION && position > 0) {
        enabled = combo_item_enabled(*node, static_cast<int>(position) - 1);
    }
    gtk_widget_set_sensitive(label, enabled);
    gtk_list_item_set_selectable(item, enabled);
    gtk_list_item_set_activatable(item, enabled);
}

void move_combo_selection(Node& node, int first, int step) {
    const int selected = next_combo_item(node, first, step);
    if (selected >= 0 && selected != get_value(node)) {
        node.updating = true;
        set_value(node, selected);
        node.updating = false;
        dispatch(node.token, Event::Change);
    }
}

gboolean combo_key(GtkEventControllerKey*, guint key, guint, GdkModifierType modifiers, gpointer data) noexcept {
    try {
        const auto node = find(token_from(data));
        if (!node || node->destroying || node->updating || !has_disabled_combo_items(*node) ||
            (modifiers & GDK_ALT_MASK) != 0) {
            return false;
        }
        const int selected = get_value(*node);
        if (key == GDK_KEY_Down || key == GDK_KEY_Page_Down) {
            move_combo_selection(*node, selected + 1, 1);
            return true;
        }
        if (key == GDK_KEY_Up || key == GDK_KEY_Page_Up) {
            int first = selected - 1;
            if (selected < 0) {
                first = static_cast<int>(node->items.size()) - 1;
            }
            move_combo_selection(*node, first, -1);
            return true;
        }
        if (key == GDK_KEY_Home) {
            move_combo_selection(*node, 0, 1);
            return true;
        }
        if (key == GDK_KEY_End) {
            move_combo_selection(*node, static_cast<int>(node->items.size()) - 1, -1);
            return true;
        }
    } catch (...) {
        capture_exception();
        return true;
    }
    return false;
}

gboolean combo_scroll(GtkEventControllerScroll*, double, double dy, gpointer data) noexcept {
    try {
        const auto node = find(token_from(data));
        if (!node || node->destroying || node->updating || !has_disabled_combo_items(*node)) {
            return false;
        }
        if (dy > 0) {
            move_combo_selection(*node, get_value(*node) + 1, 1);
        } else if (dy < 0) {
            int first = get_value(*node) - 1;
            if (get_value(*node) < 0) {
                first = static_cast<int>(node->items.size()) - 1;
            }
            move_combo_selection(*node, first, -1);
        }
        return true;
    } catch (...) {
        capture_exception();
        return true;
    }
}
} // namespace

void refresh_combo_items(Node& node) {
    // 工厂使禁用行保持可见和灰显。选择通知仍核验公共状态，覆盖键盘与搜索路径。
    auto* factory = gtk_signal_list_item_factory_new();
    g_signal_connect(factory, "setup", G_CALLBACK(combo_setup), token_data(node));
    g_signal_connect(factory, "bind", G_CALLBACK(combo_bind), token_data(node));
    gtk_drop_down_set_factory(GTK_DROP_DOWN(node.handle), factory);
    gtk_drop_down_set_list_factory(GTK_DROP_DOWN(node.handle), factory);
    g_object_unref(factory);
}

void replace_items(Node& node, const std::vector<std::string>& items, int selected) {
    for (const auto& text : items) {
        check_utf8(text);
    }
    if (node.kind == Kind::ComboBox) {
        auto* model = gtk_drop_down_get_model(GTK_DROP_DOWN(node.handle));
        std::vector<const char*> strings;
        strings.reserve(items.size() + 1);
        for (const auto& text : items) {
            strings.push_back(text.c_str());
        }
        strings.push_back(nullptr);
        // 保留索引 0 的空白占位和原有模型，避免重建下拉框时丢失焦点。
        gtk_string_list_splice(GTK_STRING_LIST(model), 1, static_cast<guint>(node.items.size()), strings.data());
    } else {
        auto* list = GTK_LIST_BOX(node.handle);
        const int count = static_cast<int>(items.size());
        const int old_count = static_cast<int>(node.items.size());
        // 原有行上的焦点属于行本身。仅更新其标签，缩短列表时才移除尾部。
        for (int i = 0; i < count; ++i) {
            if (i < old_count) {
                auto* row = gtk_list_box_get_row_at_index(list, i);
                gtk_label_set_text(GTK_LABEL(gtk_list_box_row_get_child(row)), items[i].c_str());
            } else {
                auto* label = gtk_label_new(items[i].c_str());
                gtk_label_set_xalign(GTK_LABEL(label), 0);
                gtk_list_box_append(list, label);
            }
        }
        for (int i = old_count; i > count; --i) {
            auto* row = GTK_WIDGET(gtk_list_box_get_row_at_index(list, i - 1));
            if (gtk_widget_has_focus(row)) {
                gtk_widget_grab_focus(count ? GTK_WIDGET(gtk_list_box_get_row_at_index(list, count - 1))
                                            : GTK_WIDGET(list));
            }
            gtk_list_box_remove(list, row);
        }
    }
    set_value(node, selected);
}

void set_text(Node& node, const std::string& text) {
    if (node.kind == Kind::StatusBar) { set_status_text(node, text); return; }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { set_extra_text(node, text); return; }
    check_utf8(text);
    switch (node.kind) {
    case Kind::Window:
        gtk_window_set_title(GTK_WINDOW(node.handle), text.c_str());
        break;
    case Kind::Button:
        if (node.drawing) {
            *std::static_pointer_cast<std::string>(node.drawing) = text;
            update_name(node, text);
            redraw(node);
        } else {
            gtk_button_set_label(GTK_BUTTON(node.handle), text.c_str());
        }
        break;
    case Kind::Label:
        gtk_label_set_text(GTK_LABEL(node.handle), text.c_str());
        break;
    case Kind::CheckBox:
    case Kind::RadioButton:
        gtk_check_button_set_label(GTK_CHECK_BUTTON(node.handle), text.c_str());
        break;
    case Kind::TextBox:
        if (node.multiline) {
            auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node.handle));
            gtk_text_buffer_set_text(buffer, text.c_str(), -1);
        } else {
            gtk_editable_set_text(GTK_EDITABLE(node.handle), text.c_str());
        }
        break;
    case Kind::ComboBox:
    case Kind::ListBox: {
        const auto selected = std::find(node.items.begin(), node.items.end(), text);
        if (selected == node.items.end()) {
            throw UIError(Error::invalid_argument, "set_text");
        }
        set_value(node, static_cast<int>(selected - node.items.begin()));
        break;
    }
    default:
        throw UIError(Error::unsupported, "set_text");
    }
}

std::string get_text(Node& node) {
    if (node.kind == Kind::StatusBar) { return node.group; }
    if (node.kind == Kind::Switch || node.kind == Kind::NumberBox || node.kind == Kind::RichText ||
        node.kind == Kind::VirtualList || node.kind == Kind::DatePicker) { return extra_text(node); }
    const char* text = nullptr;
    switch (node.kind) {
    case Kind::Window:
        text = gtk_window_get_title(GTK_WINDOW(node.handle));
        break;
    case Kind::Button:
        if (node.drawing) {
            return *std::static_pointer_cast<std::string>(node.drawing);
        }
        text = gtk_button_get_label(GTK_BUTTON(node.handle));
        break;
    case Kind::Label:
        text = gtk_label_get_text(GTK_LABEL(node.handle));
        break;
    case Kind::CheckBox:
    case Kind::RadioButton:
        text = gtk_check_button_get_label(GTK_CHECK_BUTTON(node.handle));
        break;
    case Kind::TextBox:
        if (node.multiline) {
            auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node.handle));
            GtkTextIter start;
            GtkTextIter end;
            gtk_text_buffer_get_bounds(buffer, &start, &end);
            // 与单行输入框返回的借用指针不同，GtkTextBuffer 交给调用者一份副本。
            NativeString content(gtk_text_buffer_get_text(buffer, &start, &end, true), g_free);
            return content ? content.get() : "";
        }
        text = gtk_editable_get_text(GTK_EDITABLE(node.handle));
        break;
    case Kind::ComboBox:
    case Kind::ListBox: {
        const int index = get_value(node);
        if (index < 0) {
            return {};
        }
        if (static_cast<std::size_t>(index) >= node.items.size()) {
            throw UIError(Error::native_failure, "get_text");
        }
        return node.items[index];
    }
    default:
        throw UIError(Error::unsupported, "get_text");
    }
    return text ? text : "";
}

// 注册表中不保存 C++ 包装对象地址。即使包装对象移动、控件被销毁后
// 外部仍持有一个文本缓冲区，迟到的信号也只能查询原来的序号。
void clicked(GtkWidget*, gpointer data) noexcept {
    dispatch(token_from(data), Event::Click);
}

void label_pressed(GtkGestureClick*, int, double, double, gpointer data) noexcept {
    dispatch(token_from(data), Event::Click);
}

void changed(GObject*, gpointer data) noexcept {
    const auto token = token_from(data);
    const auto node = find(token);
    if (!node || node->destroying || node->updating) {
        return;
    }
    // GTK 会在同组旧单选框取消选中时额外发 toggled，只有新选中的控件收到 Change。
    if (node->kind == Kind::RadioButton && !gtk_check_button_get_active(GTK_CHECK_BUTTON(node->handle))) {
        return;
    }
    dispatch(token, Event::Change);
}

void selection_changed(GtkDropDown* dropdown, GParamSpec*, gpointer data) noexcept {
    try {
        const auto node = find(token_from(data));
        if (!node || node->destroying || node->updating) {
            return;
        }
        const int selected = get_value(*node);
        if (selected >= 0 && !combo_item_enabled(*node, selected)) {
            node->updating = true;
            set_value(*node, node->selection);
            node->updating = false;
            return;
        }
        if (selected == node->selection) {
            return;
        }
        node->selection = selected;
        changed(G_OBJECT(dropdown), data);
    } catch (...) {
        capture_exception();
    }
}

void row_selected(GtkListBox* list, GtkListBoxRow*, gpointer data) noexcept {
    changed(G_OBJECT(list), data);
}

void connect_control(Node& node) {
    auto* widget = GTK_WIDGET(node.handle);
    auto* data = token_data(node);
    switch (node.kind) {
    case Kind::Button:
        g_signal_connect(widget, "clicked", G_CALLBACK(clicked), data);
        g_signal_connect(widget, "state-flags-changed", G_CALLBACK(state_changed), data);
        break;
    case Kind::Label: {
        auto* click = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
        g_signal_connect(click, "pressed", G_CALLBACK(label_pressed), data);
        gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click));
        break;
    }
    case Kind::CheckBox:
    case Kind::RadioButton:
        g_signal_connect(widget, "toggled", G_CALLBACK(changed), data);
        // activate 的默认处理先完成切换，随后 Click 回调才能读到新状态。
        g_signal_connect_after(widget, "activate", G_CALLBACK(clicked), data);
        break;
    case Kind::TextBox:
        if (node.multiline) {
            auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
            g_signal_connect(buffer, "changed", G_CALLBACK(changed), data);
        } else {
            g_signal_connect(widget, "changed", G_CALLBACK(changed), data);
        }
        break;
    case Kind::ComboBox:
        g_signal_connect(widget, "notify::selected", G_CALLBACK(selection_changed), data);
        {
            auto* key = gtk_event_controller_key_new();
            gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
            g_signal_connect(key, "key-pressed", G_CALLBACK(combo_key), data);
            gtk_widget_add_controller(widget, key);
            auto* scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
            gtk_event_controller_set_propagation_phase(scroll, GTK_PHASE_CAPTURE);
            g_signal_connect(scroll, "scroll", G_CALLBACK(combo_scroll), data);
            gtk_widget_add_controller(widget, scroll);
        }
        break;
    case Kind::ListBox:
        g_signal_connect(widget, "row-selected", G_CALLBACK(row_selected), data);
        break;
    case Kind::Slider:
        g_signal_connect(widget, "value-changed", G_CALLBACK(changed), data);
        break;
    default:
        break;
    }
}

GtkWidget* make_control(Node& node, const std::string& text) {
    switch (node.kind) {
    case Kind::Button:
        return gtk_button_new_with_label(text.c_str());
    case Kind::Label: {
        auto* label = gtk_label_new(text.c_str());
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        return label;
    }
    case Kind::TextBox:
        return node.multiline ? gtk_text_view_new() : gtk_entry_new();
    case Kind::CheckBox:
        return gtk_check_button_new_with_label(text.c_str());
    case Kind::RadioButton: {
        // GTK 4 用 GtkCheckButton 的组管理单选语义和键盘导航。
        auto* button = gtk_check_button_new_with_label(text.c_str());
        for (const auto& entry : nodes) {
            const auto& peer = *entry.second;
            if (peer.kind == Kind::RadioButton && peer.token != node.token && peer.handle &&
                peer.parent == node.parent && peer.group == node.group && !peer.destroying) {
                gtk_check_button_set_group(GTK_CHECK_BUTTON(button), GTK_CHECK_BUTTON(peer.handle));
                break;
            }
        }
        return button;
    }
    case Kind::ComboBox: {
        auto* items = gtk_string_list_new(nullptr);
        // GtkDropDown 对非空模型会自动选择首项。用空白行表示“无选择”，
        // 读取和写入时统一换算，业务索引仍从零开始，-1 清除选择。
        gtk_string_list_append(items, "");
        for (const auto& item : node.items) {
            gtk_string_list_append(items, item.c_str());
        }
        // gtk_drop_down_new 接管模型原有的引用。
        auto* dropdown = gtk_drop_down_new(G_LIST_MODEL(items), nullptr);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), 0);
        return dropdown;
    }
    case Kind::ListBox: {
        auto* list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
        for (const auto& item : node.items) {
            auto* row = gtk_label_new(item.c_str());
            gtk_label_set_xalign(GTK_LABEL(row), 0);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        return list;
    }
    case Kind::Slider: {
        auto* scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, node.minimum, node.maximum, 1);
        gtk_range_set_round_digits(GTK_RANGE(scale), 0);
        gtk_range_set_value(GTK_RANGE(scale), node.minimum);
        return scale;
    }
    case Kind::ProgressBar:
        return gtk_progress_bar_new();
    default:
        throw UIError(Error::unsupported, "make_control");
    }
}

void create_control(Node& node, const std::string& text) {
    if (create_view_control(node, text) || create_extra_control(node, text) || create_chrome_control(node, text)) {
        return;
    }
    const auto parent = require(node.parent);
    auto* widget = make_control(node, text);
    auto* outer = widget;
    if (node.kind == Kind::ListBox || (node.kind == Kind::TextBox && node.multiline)) {
        // 列表和多行输入内容会长大，滚动容器负责裁剪，保证绝对位置布局稳定。
        outer = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(outer), widget);
    }
    node.handle = widget;
    node.container = outer;
    if (node.kind == Kind::ComboBox) {
        refresh_combo_items(node);
    }
    gtk_widget_set_size_request(outer, node.bounds.size.width, node.bounds.size.height);
    gtk_widget_set_sensitive(outer, node.enabled);
    gtk_widget_set_visible(outer, node.visible);
    gtk_fixed_put(GTK_FIXED(parent->container), outer, node.bounds.position.x, node.bounds.position.y);
    if (node.kind == Kind::TextBox) {
        set_text(node, text);
    }
    connect_control(node);
}

} // namespace NinaUI::detail::platform
