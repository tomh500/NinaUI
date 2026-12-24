#include "backend.h"
#include <nina/widgets/extras.h>
#include <cerrno>
#include <cstdlib>
#include <cmath>

namespace NinaUI::detail {
struct ExtraState {
    // 这些指针由 GtkListView 的模型链拥有，Node 不额外增加引用，避免环状持有。
    GtkStringList* strings = nullptr;
    GtkSingleSelection* selection = nullptr;
    std::string label;
    // 标签由缓冲区的标签表持有，仅记录 NinaUI 自己创建的标签。
    std::vector<std::pair<TextSpan, GtkTextTag*>> rich_tags;
};
}
namespace NinaUI::detail::platform {
namespace {
struct QuietUpdate {
    Node& node;
    bool previous;
    explicit QuietUpdate(Node& value) : node(value), previous(value.updating) { node.updating = true; }
    ~QuietUpdate() { node.updating = previous; }
};
void changed(GObject*, gpointer data) noexcept {
    const auto token = token_from(data);
    if (auto node = find(token); node && !node->destroying && !node->updating) {
        dispatch(token, Event::Change);
    }
}
void property_changed(GObject* object, GParamSpec*, gpointer data) noexcept {
    changed(object, data);
}
void setup_row(GtkSignalListItemFactory*, GtkListItem* item, gpointer) noexcept {
    auto* label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_list_item_set_child(item, label);
}
void bind_row(GtkSignalListItemFactory*, GtkListItem* item, gpointer) noexcept {
    auto* value = GTK_STRING_OBJECT(gtk_list_item_get_item(item));
    gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(item)), gtk_string_object_get_string(value));
}
void validate_items(const std::vector<std::string>& items) {
    if (items.size() > INT32_MAX) {
        throw UIError(Error::invalid_argument, "VirtualList item count");
    }
    for (const auto& item : items) {
        check_utf8(item);
    }
}
} // namespace

bool create_extra_control(Node& node, const std::string& text) {
    if (node.kind != Kind::Switch && node.kind != Kind::NumberBox && node.kind != Kind::RichText &&
        node.kind != Kind::VirtualList && node.kind != Kind::DatePicker) {
        return false;
    }
    check_utf8(text);
    int initial_number = node.minimum;
    if (node.kind == Kind::NumberBox) {
        if (node.minimum >= node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox range");
        }
        if (!text.empty()) {
            char* end = nullptr;
            errno = 0;
            const auto parsed = std::strtoll(text.c_str(), &end, 10);
            if (*end || errno == ERANGE || parsed < node.minimum || parsed > node.maximum) {
                throw UIError(Error::invalid_argument, "NumberBox initial text");
            }
            initial_number = static_cast<int>(parsed);
        }
    }
    auto parent = require(node.parent);
    auto saved = std::make_shared<ExtraState>();
    node.extra = saved;
    GtkWidget* widget = nullptr;
    GtkWidget* outer = nullptr;
    switch (node.kind) {
    case Kind::Switch:
        widget = gtk_switch_new();
        saved->label = text;
        gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL, text.c_str(), -1);
        g_signal_connect(widget, "notify::active", G_CALLBACK(property_changed), token_data(node));
        break;
    case Kind::NumberBox:
        if (node.minimum >= node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox range");
        }
        widget = gtk_spin_button_new_with_range(node.minimum, node.maximum, 1);
        gtk_spin_button_set_digits(GTK_SPIN_BUTTON(widget), 0);
        gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(widget), true);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(widget), initial_number);
        g_signal_connect(widget, "value-changed", G_CALLBACK(changed), token_data(node));
        break;
    case Kind::RichText: {
        widget = gtk_text_view_new();
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(widget), GTK_WRAP_WORD_CHAR);
        auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
        gtk_text_buffer_set_text(buffer, text.c_str(), -1);
        g_signal_connect(buffer, "changed", G_CALLBACK(changed), token_data(node));
        break;
    }
    case Kind::VirtualList: {
        validate_items(node.items);
        std::vector<const char*> values;
        values.reserve(node.items.size() + 1);
        for (const auto& item : node.items) {
            values.push_back(item.c_str());
        }
        values.push_back(nullptr);
        saved->strings = gtk_string_list_new(values.data());
        saved->selection = gtk_single_selection_new(G_LIST_MODEL(saved->strings));
        gtk_single_selection_set_autoselect(saved->selection, false);
        gtk_single_selection_set_can_unselect(saved->selection, true);
        gtk_single_selection_set_selected(saved->selection, GTK_INVALID_LIST_POSITION);
        auto* factory = gtk_signal_list_item_factory_new();
        g_signal_connect(factory, "setup", G_CALLBACK(setup_row), nullptr);
        g_signal_connect(factory, "bind", G_CALLBACK(bind_row), nullptr);
        widget = gtk_list_view_new(GTK_SELECTION_MODEL(saved->selection), GTK_LIST_ITEM_FACTORY(factory));
        g_signal_connect(saved->selection, "notify::selected", G_CALLBACK(property_changed), token_data(node));
        break;
    }
    case Kind::DatePicker:
        widget = gtk_calendar_new();
        g_signal_connect(widget, "day-selected", G_CALLBACK(changed), token_data(node));
        break;
    default:
        return false;
    }
    outer = widget;
    if (node.kind == Kind::RichText || node.kind == Kind::VirtualList) {
        outer = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(outer), widget);
    }
    node.handle = widget;
    node.container = outer;
    gtk_widget_set_size_request(outer, node.bounds.size.width, node.bounds.size.height);
    gtk_widget_set_sensitive(outer, node.enabled);
    gtk_widget_set_visible(outer, node.visible);
    gtk_fixed_put(GTK_FIXED(parent->container), outer, node.bounds.position.x, node.bounds.position.y);
    return true;
}

int extra_value(Node& node) {
    switch (node.kind) {
    case Kind::Switch:
        return gtk_switch_get_active(GTK_SWITCH(node.handle));
    case Kind::NumberBox:
        return gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(node.handle));
    case Kind::VirtualList: {
        const auto index = gtk_single_selection_get_selected(node.extra->selection);
        return index == GTK_INVALID_LIST_POSITION ? -1 : static_cast<int>(index);
    }
    case Kind::DatePicker: {
        auto* date = gtk_calendar_get_date(GTK_CALENDAR(node.handle));
        const auto value = g_date_time_get_year(date) * 10000 + g_date_time_get_month(date) * 100 +
            g_date_time_get_day_of_month(date);
        g_date_time_unref(date);
        return value;
    }
    default:
        throw UIError(Error::unsupported, "extra_value");
    }
}

void set_extra_value(Node& node, int value) {
    QuietUpdate quiet(node);
    switch (node.kind) {
    case Kind::Switch:
        if (value != 0 && value != 1) {
            throw UIError(Error::invalid_argument, "Switch value");
        }
        gtk_switch_set_active(GTK_SWITCH(node.handle), value != 0);
        break;
    case Kind::NumberBox:
        if (value < node.minimum || value > node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox value");
        }
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(node.handle), value);
        break;
    case Kind::VirtualList:
        if (value < -1 || value >= static_cast<int>(node.items.size())) {
            throw UIError(Error::invalid_argument, "VirtualList selection");
        }
        gtk_single_selection_set_selected(node.extra->selection,
            value < 0 ? GTK_INVALID_LIST_POSITION : static_cast<guint>(value));
        break;
    case Kind::DatePicker: {
        const int year = value / 10000;
        const int month = value / 100 % 100;
        const int day = value % 100;
        if (year < 1601 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31 ||
            !g_date_valid_dmy(static_cast<GDateDay>(day), static_cast<GDateMonth>(month),
                              static_cast<GDateYear>(year))) {
            throw UIError(Error::invalid_argument, "DatePicker date");
        }
        auto* date = g_date_time_new_local(year, month, day, 12, 0, 0);
        if (!date) {
            throw UIError(Error::invalid_argument, "DatePicker local date");
        }
        gtk_calendar_select_day(GTK_CALENDAR(node.handle), date);
        g_date_time_unref(date);
        break;
    }
    default:
        throw UIError(Error::unsupported, "set_extra_value");
    }
}

std::string extra_text(Node& node) {
    if (node.kind == Kind::RichText) {
        auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node.handle));
        GtkTextIter begin{}, end{};
        gtk_text_buffer_get_bounds(buffer, &begin, &end);
        NativeString text(gtk_text_buffer_get_text(buffer, &begin, &end, true), g_free);
        return text.get();
    }
    if (node.kind == Kind::Switch) {
        return node.extra->label;
    }
    if (node.kind == Kind::NumberBox) {
        return gtk_editable_get_text(GTK_EDITABLE(node.handle));
    }
    if (node.kind == Kind::VirtualList) {
        const int index = extra_value(node);
        return index < 0 ? std::string{} : node.items[index];
    }
    return std::to_string(extra_value(node));
}

void set_extra_text(Node& node, const std::string& text) {
    check_utf8(text);
    QuietUpdate quiet(node);
    if (node.kind == Kind::RichText) {
        auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node.handle));
        gtk_text_buffer_set_text(buffer, text.c_str(), -1);
        auto* table = gtk_text_buffer_get_tag_table(buffer);
        for (const auto& entry : node.extra->rich_tags) {
            gtk_text_tag_table_remove(table, entry.second);
        }
        node.extra->rich_tags.clear();
    } else if (node.kind == Kind::Switch) {
        node.extra->label = text;
        gtk_accessible_update_property(GTK_ACCESSIBLE(node.handle), GTK_ACCESSIBLE_PROPERTY_LABEL, text.c_str(), -1);
    } else if (node.kind == Kind::NumberBox) {
        char* end = nullptr;
        errno = 0;
        const auto number = std::strtoll(text.c_str(), &end, 10);
        if (text.empty() || *end || errno == ERANGE || number < node.minimum || number > node.maximum) {
            throw UIError(Error::invalid_argument, "NumberBox text");
        }
        set_extra_value(node, static_cast<int>(number));
    } else {
        throw UIError(Error::unsupported, "set_extra_text");
    }
}

void update_extra(Node& node) {
    if (node.kind != Kind::VirtualList) {
        throw UIError(Error::unsupported, "update_extra");
    }
    validate_items(node.items);
    std::vector<const char*> values;
    values.reserve(node.items.size() + 1);
    for (const auto& item : node.items) {
        values.push_back(item.c_str());
    }
    values.push_back(nullptr);
    QuietUpdate quiet(node);
    gtk_single_selection_set_selected(node.extra->selection, GTK_INVALID_LIST_POSITION);
    gtk_string_list_splice(node.extra->strings, 0, g_list_model_get_n_items(G_LIST_MODEL(node.extra->strings)),
                           values.data());
}

void set_tooltip(Node& node, const std::string& text) {
    check_utf8(text);
    gtk_widget_set_tooltip_text(GTK_WIDGET(node.handle), text.empty() ? nullptr : text.c_str());
}

void style_rich_text(Node& node, const TextSpan& span) {
    if (node.kind != Kind::RichText || span.foreground.alpha != 255) {
        throw UIError(Error::invalid_argument, "RichText style");
    }
    const auto text = extra_text(node);
    if (span.begin > text.size() || span.length > text.size() - span.begin) {
        throw UIError(Error::invalid_argument, "RichText range");
    }
    check_utf8(text.substr(0, span.begin));
    check_utf8(text.substr(span.begin, span.length));
    auto* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(node.handle));
    GtkTextIter begin{}, end{};
    gtk_text_buffer_get_iter_at_offset(buffer, &begin, static_cast<int>(g_utf8_strlen(text.data(), span.begin)));
    gtk_text_buffer_get_iter_at_offset(buffer, &end,
        static_cast<int>(g_utf8_strlen(text.data(), span.begin + span.length)));
    if (span.length == 0) {
        return;
    }
    // 每个范围只保留最后一次库样式，避免 A/B/A 受标签创建顺序影响。
    // 其它来源的标签不参与清理。
    GtkTextTag* tag = nullptr;
    for (const auto& entry : node.extra->rich_tags) {
        const auto& style = entry.first;
        if (style.foreground.red == span.foreground.red &&
            style.foreground.green == span.foreground.green &&
            style.foreground.blue == span.foreground.blue &&
            style.bold == span.bold && style.italic == span.italic &&
            style.underline == span.underline) {
            tag = entry.second;
        }
        gtk_text_buffer_remove_tag(buffer, entry.second, &begin, &end);
    }
    if (!tag) {
        node.extra->rich_tags.reserve(node.extra->rich_tags.size() + 1);
        GdkRGBA color{span.foreground.red / 255.0f, span.foreground.green / 255.0f,
                  span.foreground.blue / 255.0f, 1};
        tag = gtk_text_buffer_create_tag(buffer, nullptr, "foreground-rgba", &color,
            "weight", span.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL,
            "style", span.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL,
            "underline", span.underline ? PANGO_UNDERLINE_SINGLE : PANGO_UNDERLINE_NONE, nullptr);
        node.extra->rich_tags.emplace_back(span, tag);
    }
    gtk_text_buffer_apply_tag(buffer, tag, &begin, &end);
}

void extra_command(Node&, unsigned) {}
std::intptr_t extra_notify(Node&, void*) { return 0; }
std::optional<Color> choose_color(Node& parent, Color initial) {
    // 与文件选择器采用相同的异步等待方式，取消后仍等待完成回调，
    // 保证 GTK 不会访问已离开作用域的状态。循环只保存父节点序号。
    struct Request {
        GAsyncResult* result = nullptr;
        GCancellable* cancellation = g_cancellable_new();
        ~Request() {
            if (result) {
                g_object_unref(result);
            }
            g_object_unref(cancellation);
        }
        static void ready(GObject*, GAsyncResult* result, gpointer data) noexcept {
            static_cast<Request*>(data)->result = G_ASYNC_RESULT(g_object_ref(result));
        }
    } request;
    const auto token = parent.token;
    auto* owner = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(parent.handle)));
    std::unique_ptr<GtkColorDialog, decltype(&g_object_unref)> dialog(gtk_color_dialog_new(), g_object_unref);
    gtk_color_dialog_set_modal(dialog.get(), true);
    gtk_color_dialog_set_with_alpha(dialog.get(), false);
    GdkRGBA first{initial.red / 255.0f, initial.green / 255.0f, initial.blue / 255.0f, 1};
    gtk_color_dialog_choose_rgba(dialog.get(), owner, &first, request.cancellation, Request::ready, &request);
    while (!request.result) {
        if (quitting || !find(token)) {
            g_cancellable_cancel(request.cancellation);
        }
        if (!request.result) {
            iterate_context();
        }
    }
    GError* failure = nullptr;
    std::unique_ptr<GdkRGBA, decltype(&gdk_rgba_free)> color(
        gtk_color_dialog_choose_rgba_finish(dialog.get(), request.result, &failure), gdk_rgba_free);
    std::unique_ptr<GError, decltype(&g_error_free)> error(failure, g_error_free);
    if (!color) {
        if (g_error_matches(failure, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) ||
            g_error_matches(failure, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_CANCELLED) ||
            g_error_matches(failure, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            return std::nullopt;
        }
        throw UIError(Error::native_failure, "gtk_color_dialog_choose_rgba_finish");
    }
    const auto channel = [](float value) {
        return static_cast<std::uint8_t>(std::lround(value * 255));
    };
    return Color{channel(color->red), channel(color->green), channel(color->blue), initial.alpha};
}
} // namespace NinaUI::detail::platform
