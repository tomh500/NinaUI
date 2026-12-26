#pragma once

#include "window.h"

namespace NinaUI {

/// @brief 原生控件的公共操作。控件由包装对象拥有，父窗口可使其提前失效。
/// @note 属性仅在 UI 线程操作，失效或不支持时抛出 UIError 并中断调用链。
class Widget : public detail::Owner {
public:
    /// @brief 开启或关闭按钮、标签在父窗口中的拖动。其他控件不支持时抛出 UIError。
    Widget& draggable(bool enable) {
        detail::platform::set_draggable(*record(), enable);
        return *this;
    }

    /// @brief 查询是否启用了窗口内拖动。
    bool draggable() const {
        return static_cast<bool>(record()->dragging);
    }

    /// @brief 最近一次 wait_event 是否收到了此控件的点击。
    bool clicked() const {
        return valid() && detail::current_event.token == token_ && detail::current_event.event == detail::Event::Click;
    }

    /// @brief 最近一次 wait_event 是否收到了此控件的用户修改。
    bool changed() const {
        return valid() && detail::current_event.token == token_ && detail::current_event.event == detail::Event::Change;
    }

    /// @brief 读取 UTF-8 文本，列表返回所选项。滑块和进度条不提供文本。
    std::string text() const {
        return detail::platform::get_text(*record());
    }

    /// @brief 设置文本或按精确文本选择列表项。
    Widget& text(const std::string& value) {
        auto node = record();
        Update guard(*node);
        detail::platform::set_text(*node, value);
        return *this;
    }

    /// @brief 在可滚动的窗口中显示此控件所在的区域，不改变焦点或可见性。
    void scroll_into_view() const {
        detail::reveal_control(*record());
    }

    /// @brief 查询布局内容坐标。纵向滚动不改变该位置。
    Point position() const {
        return record()->bounds.position;
    }

    /// @brief 设置控件左上角逻辑坐标。
    Widget& position(Point point) {
        auto node = record();
        auto bounds = node->bounds;
        bounds.position = point;
        detail::platform::set_bounds(*node, bounds);
        node->bounds = bounds;
        return *this;
    }

    /// @brief 按水平和垂直坐标移动控件。
    Widget& position(int x, int y) {
        return position({x, y});
    }

    using Owner::size;
    /// @brief 请求控件尺寸，GTK 主题可能限制最小宽高。
    Widget& size(Size value) {
        detail::resize(*record(), value);
        return *this;
    }

    /// @brief 以逻辑像素设置宽和高。
    Widget& size(int width, int height) {
        return size({width, height});
    }

    using Owner::visible;
    /// @brief 设置控件自身的可见性。
    Widget& visible(bool value) {
        detail::show_node(*record(), value);
        return *this;
    }

    /// @brief 显示控件。
    void show() {
        visible(true);
    }

    /// @brief 隐藏控件。
    void hide() {
        visible(false);
    }

    using Owner::enabled;
    /// @brief 启用或禁用用户交互。
    Widget& enabled(bool value) {
        detail::enable_node(*record(), value);
        return *this;
    }

    /// @brief 读取选择索引、勾选状态或数值。列表未选择时为 -1。
    int value() const {
        return detail::platform::get_value(*record());
    }

    /// @brief 修改数值，拒绝超出范围的输入。程序赋值不产生用户编辑事件。
    Widget& value(int value) {
        auto node = record();
        using detail::Kind;
        int minimum = node->minimum;
        int maximum = node->maximum;
        switch (node->kind) {
        case Kind::CheckBox:
        case Kind::RadioButton:
        case Kind::Switch:
            minimum = 0;
            maximum = 1;
            break;
        case Kind::ListBox:
        case Kind::ComboBox:
        case Kind::VirtualList:
            minimum = -1;
            maximum = static_cast<int>(node->items.size()) - 1;
            break;
        case Kind::ProgressBar:
        case Kind::Slider:
        case Kind::NumberBox:
            break;
        case Kind::DatePicker:
            minimum = INT32_MIN;
            maximum = INT32_MAX;
            break;
        default:
            throw UIError(Error::unsupported, "value");
        }
        if (value < minimum || value > maximum) {
            throw UIError(Error::invalid_argument, "value");
        }
        if (node->kind == Kind::ComboBox && value >= 0 && !detail::combo_item_enabled(*node, value)) {
            throw UIError(Error::invalid_argument, "disabled ComboBox item");
        }
        Update guard(*node);
        detail::platform::set_value(*node, value);
        return *this;
    }

    /// @brief 注册或替换按钮、标签、复选框或单选框的点击回调，传空函数注销。
    Widget& on_click(std::function<void()> callback) {
        auto node = record();
        using detail::Kind;
        if (node->kind != Kind::Button && node->kind != Kind::Label &&
            node->kind != Kind::CheckBox && node->kind != Kind::RadioButton) {
            throw UIError(Error::unsupported, "on_click");
        }
        node->click = detail::keep_callback(std::move(callback));
        return *this;
    }

    /// @brief 监听用户更改输入、选择或滑块值。空函数注销。
    Widget& on_change(std::function<void()> callback) {
        auto node = record();
        using detail::Kind;
        if (node->kind == Kind::Button || node->kind == Kind::Label || node->kind == Kind::ProgressBar) {
            throw UIError(Error::unsupported, "on_change");
        }
        node->change = detail::keep_callback(std::move(callback));
        return *this;
    }

protected:
    // 只有具体控件可以构造或移动基类，避免切片或通过基类替换控件种类。
    Widget(Window& parent, detail::Kind kind, const WidgetOptions& options)
        : Owner(create(parent, kind, options)) {}
    Widget(Widget&&) = default;
    Widget& operator=(Widget&&) = default;
    ~Widget() = default;

    static WidgetOptions with_text(std::string value) {
        WidgetOptions options;
        options.text = std::move(value);
        return options;
    }

private:
    // Win32 的 SetWindowText 和 GTK 的 set_text 都可能同步通知父窗口。
    // 程序赋值不算用户编辑，即使写入失败也要恢复之前的通知状态。
    struct Update {
        detail::Node& node;
        bool previous;
        explicit Update(detail::Node& target) : node(target), previous(std::exchange(node.updating, true)) {}
        ~Update() {
            node.updating = previous;
        }
    };

protected:
    void replace_items(std::vector<std::string> items) {
        auto node = record();
        if (items.size() > INT32_MAX || node->updating) {
            throw UIError(Error::invalid_argument, "set_items");
        }
        if (items == node->items) {
            return;
        }
        Update guard(*node);
        const int selected = detail::platform::get_value(*node);
        auto enabled = node->item_enabled;
        if (node->kind == detail::Kind::ComboBox) {
            enabled.resize(items.size(), true);
        }
        detail::platform::replace_items(*node, items, selected < static_cast<int>(items.size()) ? selected : -1);
        node->items.swap(items);
        if (node->kind == detail::Kind::ComboBox) {
            node->item_enabled.swap(enabled);
            detail::platform::refresh_combo_items(*node);
        }
    }

    void rename_item(int index, std::string text) {
        auto node = record();
        if (index < 0 || index >= static_cast<int>(node->items.size())) {
            throw UIError(Error::invalid_argument, "set_item_text");
        }
        auto items = node->items;
        items[index] = std::move(text);
        replace_items(std::move(items));
    }

private:
    static std::uint64_t create(Window& parent, detail::Kind kind, const WidgetOptions& options) {
        using detail::Kind;
        auto window = detail::Access::node(parent);
        if ((options.multiline && kind != Kind::TextBox) || options.items.size() > INT32_MAX ||
            ((kind == Kind::Slider || kind == Kind::ProgressBar) && options.minimum >= options.maximum)) {
            throw UIError(Error::invalid_argument, "WidgetOptions");
        }
        detail::Node node;
        node.kind = kind;
        node.id = options.id;
        node.parent = window->token;
        node.bounds = {options.position, options.size};
        node.enabled = options.enabled;
        node.visible = options.visible;
        node.multiline = options.multiline;
        if (options.drop_down_rows < 0 || (options.drop_down_rows && kind != Kind::ComboBox)) {
            throw UIError(Error::invalid_argument, "drop_down_rows");
        }
        node.drop_down_rows = options.drop_down_rows;
        node.items = options.items;
        if ((kind == Kind::ComboBox || kind == Kind::ListBox) && node.items.empty() && !options.text.empty()) {
            node.items.push_back(options.text);
        }
        if (kind == Kind::ComboBox) {
            node.item_enabled.assign(node.items.size(), true);
        }
        node.minimum = options.minimum;
        node.maximum = options.maximum;
        node.group = options.group;
        return detail::create_node(std::move(node), options.text);
    }
};

namespace detail {
// C++17 的成员函数无法推导调用方类型。统一复用 Widget 的校验、事件与平台操作，
// 只在链式设置后恢复具体类型。保留同名的只读重载，Widget& 仍能操作任意控件。
template <typename Derived>
class TypedWidget : public Widget {
    // 只允许对应控件创建、移动此基类，保证向下转换始终指向原对象。
    friend Derived;
    TypedWidget(Window& parent, Kind kind, const WidgetOptions& options) : Widget(parent, kind, options) {}
    TypedWidget(TypedWidget&&) = default;
    TypedWidget& operator=(TypedWidget&&) = default;
    ~TypedWidget() = default;

public:
    using Widget::draggable;
    using Widget::text;
    using Widget::position;
    using Widget::size;
    using Widget::visible;
    using Widget::enabled;
    using Widget::value;

protected:
    /// @brief 在 Win32 输入控件原生绘制后叠加装饰，传空函数移除。画布使用 GDI。
    /// @note 支持下拉框、滑块、复选框、文本框。系统仍绘制输入内容、边框和焦点。
    Derived& on_paint(std::function<void(Canvas&, const ControlPaint&)> callback) {
        detail::platform::set_control_paint(*record(), keep_callback(std::move(callback)));
        return static_cast<Derived&>(*this);
    }

public:
    /// @copydoc Widget::draggable(bool)
    Derived& draggable(bool enable) {
        return static_cast<Derived&>(Widget::draggable(enable));
    }

    /// @copydoc Widget::text(const std::string&)
    Derived& text(const std::string& value) {
        return static_cast<Derived&>(Widget::text(value));
    }

    /// @copydoc Widget::position(Point)
    Derived& position(Point point) {
        return static_cast<Derived&>(Widget::position(point));
    }

    /// @copydoc Widget::position(int, int)
    Derived& position(int x, int y) {
        return position({x, y});
    }

    /// @copydoc Widget::size(Size)
    Derived& size(Size value) {
        return static_cast<Derived&>(Widget::size(value));
    }

    /// @copydoc Widget::size(int, int)
    Derived& size(int width, int height) {
        return size({width, height});
    }

    /// @copydoc Widget::visible(bool)
    Derived& visible(bool value) {
        return static_cast<Derived&>(Widget::visible(value));
    }

    /// @copydoc Widget::enabled(bool)
    Derived& enabled(bool value) {
        return static_cast<Derived&>(Widget::enabled(value));
    }

    /// @copydoc Widget::value(int)
    Derived& value(int value) {
        return static_cast<Derived&>(Widget::value(value));
    }

    /// @copydoc Widget::on_click
    Derived& on_click(std::function<void()> callback) {
        return static_cast<Derived&>(Widget::on_click(std::move(callback)));
    }

    /// @copydoc Widget::on_change
    Derived& on_change(std::function<void()> callback) {
        return static_cast<Derived&>(Widget::on_change(std::move(callback)));
    }
};
} // namespace detail

class ButtonCanvas;
struct ButtonGraphic;

/// @brief 原生按钮。
class Button final : public detail::TypedWidget<Button> {
public:
    /// @brief 按配置创建按钮。
    explicit Button(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::Button, options) {}

    /// @brief 以 UTF-8 文本创建按钮。
    Button(Window& parent, std::string text)
        : Button(parent, with_text(std::move(text))) {}

    /// @brief 在原生按钮的客户区内绘图。传空函数恢复系统外观，保留点击与键盘行为。
    /// @note Auto 在 Windows 使用 GDI+，在 Linux 使用 Cairo。回调只在本次绘制期间借用画布和状态。
    Button& on_paint(std::function<void(Canvas&, const ButtonPaint&)> callback,
                     GraphicsBackend backend = GraphicsBackend::Auto) {
        auto node = record();
        if (callback && !supports(backend)) {
            throw UIError(Error::unsupported, "Button::on_paint");
        }
        auto next = detail::keep_callback<Canvas&, const ButtonPaint&>(std::move(callback));
        const auto previous = node->backend;
        node->button_paint.swap(next);
        node->backend = node->button_paint ? backend : GraphicsBackend::Auto;
        try {
            detail::platform::set_button_paint(*node, static_cast<bool>(node->button_paint));
        } catch (...) {
            node->backend = previous;
            node->button_paint.swap(next);
            throw;
        }
        detail::cancel_frame(*node);
        return *this;
    }

    /// @brief 安装单参数绘制回调，空回调恢复原生外观。
    Button& set_drawing(std::function<void(ButtonCanvas&)> paint,
                        GraphicsBackend backend = GraphicsBackend::Auto);
    /// @brief 以当前按钮尺寸为设计范围安装图形。
    Button& set_drawing(Drawing drawing, GraphicsBackend backend = GraphicsBackend::Auto);
    /// @brief 安装自带设计尺寸的图形，保持当前控件尺寸。
    Button& set_drawing(ButtonGraphic graphic, GraphicsBackend backend = GraphicsBackend::Auto);
    /// @brief 恢复原生外观并取消动画，保留点击事件。
    Button& clear_drawing() { return on_paint({}); }

    /// @brief 请求系统重绘此按钮，位置和尺寸随原生控件自动更新。
    void redraw() {
        detail::platform::redraw(*record());
    }
};

/// @brief 按配置创建按钮。
inline Button create_button(Window& parent, const WidgetOptions& options = {}) {
    return Button(parent, options);
}

/// @brief 创建带文字的按钮。
inline Button create_button(Window& parent, std::string text) {
    return Button(parent, std::move(text));
}

/// @brief 原生标签。
class Label final : public detail::TypedWidget<Label> {
public:
    /// @brief 按配置创建标签。
    explicit Label(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::Label, options) {}

    /// @brief 以 UTF-8 文本创建标签。
    Label(Window& parent, std::string text)
        : Label(parent, with_text(std::move(text))) {}
};

/// @brief 按配置创建标签。
inline Label create_label(Window& parent, const WidgetOptions& options = {}) {
    return Label(parent, options);
}

/// @brief 创建带文字的标签。
inline Label create_label(Window& parent, std::string text) {
    return Label(parent, std::move(text));
}

/// @brief 原生文本框，multiline 开启多行模式。
class TextBox final : public detail::TypedWidget<TextBox> {
public:
    using TypedWidget::on_paint;
    /// @brief 按配置创建文本框。
    explicit TextBox(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::TextBox, options) {}

    /// @brief 以 UTF-8 文本创建文本框。
    TextBox(Window& parent, std::string text)
        : TextBox(parent, with_text(std::move(text))) {}
};

/// @brief 按配置创建文本框。
inline TextBox create_text_box(Window& parent, const WidgetOptions& options = {}) {
    return TextBox(parent, options);
}

/// @brief 创建带文字的文本框。
inline TextBox create_text_box(Window& parent, std::string text) {
    return TextBox(parent, std::move(text));
}

/// @brief 原生复选框。
class CheckBox final : public detail::TypedWidget<CheckBox> {
public:
    using TypedWidget::on_paint;
    /// @brief 按配置创建复选框。
    explicit CheckBox(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::CheckBox, options) {}

    /// @brief 以 UTF-8 文本创建复选框。
    CheckBox(Window& parent, std::string text)
        : CheckBox(parent, with_text(std::move(text))) {}

    /// @brief 判断当前是否选中。
    bool checked() const {
        return value() != 0;
    }

    /// @brief 修改选中状态。
    CheckBox& checked(bool selected) {
        value(selected ? 1 : 0);
        return *this;
    }
};

/// @brief 按配置创建复选框。
inline CheckBox create_check_box(Window& parent, const WidgetOptions& options = {}) {
    return CheckBox(parent, options);
}

/// @brief 创建带文字的复选框。
inline CheckBox create_check_box(Window& parent, std::string text) {
    return CheckBox(parent, std::move(text));
}

/// @brief 原生单选框，同父窗口下按 group 分组。
class RadioButton final : public detail::TypedWidget<RadioButton> {
public:
    /// @brief 按配置创建单选框。
    explicit RadioButton(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::RadioButton, options) {}

    /// @brief 以 UTF-8 文本创建单选框。
    RadioButton(Window& parent, std::string text)
        : RadioButton(parent, with_text(std::move(text))) {}

    /// @brief 判断当前是否选中。
    bool checked() const {
        return value() != 0;
    }

    /// @brief 修改选中状态。
    RadioButton& checked(bool selected) {
        value(selected ? 1 : 0);
        return *this;
    }
};

/// @brief 按配置创建单选框。
inline RadioButton create_radio_button(Window& parent, const WidgetOptions& options = {}) {
    return RadioButton(parent, options);
}

/// @brief 创建带文字的单选框。
inline RadioButton create_radio_button(Window& parent, std::string text) {
    return RadioButton(parent, std::move(text));
}

/// @brief 原生下拉选择框。
class ComboBox final : public detail::TypedWidget<ComboBox> {
public:
    using TypedWidget::on_paint;
    /// @brief 按配置创建下拉选择框。
    explicit ComboBox(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::ComboBox, options) {}

    /// @brief 以 UTF-8 文本创建下拉选择框。
    ComboBox(Window& parent, std::string text)
        : ComboBox(parent, with_text(std::move(text))) {}

    /// @brief 读取全部选项的 UTF-8 副本。
    std::vector<std::string> items() const { return record()->items; }

    /// @brief 原地替换选项，保留有效的选中索引，否则清空选择。不触发 on_change。
    ComboBox& items(std::vector<std::string> values) {
        replace_items(std::move(values));
        return *this;
    }

    /// @brief 修改从零开始的指定项，不触发 on_change。越界时抛出 UIError。
    ComboBox& item_text(int index, std::string text) {
        rename_item(index, std::move(text));
        return *this;
    }

    /// @brief 查询单项是否启用，索引不包含平台的空白占位行。越界抛出 UIError。
    bool item_enabled(int index) const {
        auto node = record();
        if (index < 0 || index >= static_cast<int>(node->items.size())) {
            throw UIError(Error::invalid_argument, "item_enabled");
        }
        return detail::combo_item_enabled(*node, index);
    }

    /// @brief 灰显单项并禁止提交，保留其索引。禁用当前项静默清空为 -1。
    /// @note value/text 选择禁用项抛出 invalid_argument，不改变选择、不触发 on_change。
    /// items 替换按索引保留状态，新追加项启用；必须在 UI 线程调用。
    ComboBox& item_enabled(int index, bool enabled) {
        auto node = record();
        if (index < 0 || index >= static_cast<int>(node->items.size()) || node->updating) {
            throw UIError(Error::invalid_argument, "item_enabled");
        }
        const bool previous = std::exchange(node->updating, true);
        try {
            if (!enabled && detail::platform::get_value(*node) == index) {
                detail::platform::set_value(*node, -1);
            }
            node->item_enabled[index] = enabled;
            detail::platform::refresh_combo_items(*node);
        } catch (...) {
            node->updating = previous;
            throw;
        }
        node->updating = previous;
        return *this;
    }
};

/// @brief 查询下拉框单项是否启用。
inline bool get_item_enabled(const ComboBox& box, int index) { return box.item_enabled(index); }

/// @brief 设置下拉框单项启用状态，不发 on_change；禁用当前项清空选择。
inline void set_item_enabled(ComboBox& box, int index, bool enabled) { box.item_enabled(index, enabled); }

/// @brief 读取下拉框全部选项的副本。
inline std::vector<std::string> get_items(const ComboBox& box) { return box.items(); }

/// @brief 替换下拉框选项，保留仍有效的选中索引。
inline void set_items(ComboBox& box, std::vector<std::string> values) {
    box.items(std::move(values));
}

/// @brief 按索引修改下拉框选项文字。
inline void set_item_text(ComboBox& box, int index, std::string text) {
    box.item_text(index, std::move(text));
}

/// @brief 按配置创建下拉选择框。
inline ComboBox create_combo_box(Window& parent, const WidgetOptions& options = {}) {
    return ComboBox(parent, options);
}

/// @brief 创建带文字的下拉选择框。
inline ComboBox create_combo_box(Window& parent, std::string text) {
    return ComboBox(parent, std::move(text));
}

/// @brief 原生整型滑块。
class Slider final : public detail::TypedWidget<Slider> {
public:
    using TypedWidget::on_paint;
    /// @brief 按配置创建整型滑块。
    explicit Slider(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::Slider, options) {}
};

/// @brief 按配置创建整型滑块。
inline Slider create_slider(Window& parent, const WidgetOptions& options = {}) {
    return Slider(parent, options);
}

/// @brief 原生进度条。
class ProgressBar final : public detail::TypedWidget<ProgressBar> {
public:
    /// @brief 按配置创建进度条。
    explicit ProgressBar(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::ProgressBar, options) {}
};

/// @brief 按配置创建进度条。
inline ProgressBar create_progress_bar(Window& parent, const WidgetOptions& options = {}) {
    return ProgressBar(parent, options);
}

/// @brief 原生单选列表框。
class ListBox final : public detail::TypedWidget<ListBox> {
public:
    /// @brief 按配置创建单选列表框。
    explicit ListBox(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::ListBox, options) {}

    /// @brief 以 UTF-8 文本创建单选列表框。
    ListBox(Window& parent, std::string text)
        : ListBox(parent, with_text(std::move(text))) {}

    /// @copydoc ComboBox::items() const
    std::vector<std::string> items() const { return record()->items; }

    /// @copydoc ComboBox::items(std::vector<std::string>)
    ListBox& items(std::vector<std::string> values) {
        replace_items(std::move(values));
        return *this;
    }

    /// @copydoc ComboBox::item_text
    ListBox& item_text(int index, std::string text) {
        rename_item(index, std::move(text));
        return *this;
    }
};

/// @brief 读取列表全部选项的副本。
inline std::vector<std::string> get_items(const ListBox& box) { return box.items(); }

/// @brief 替换列表选项，保留仍有效的选中索引。
inline void set_items(ListBox& box, std::vector<std::string> values) {
    box.items(std::move(values));
}

/// @brief 按索引修改列表选项文字。
inline void set_item_text(ListBox& box, int index, std::string text) {
    box.item_text(index, std::move(text));
}

/// @brief 按配置创建单选列表框。
inline ListBox create_list_box(Window& parent, const WidgetOptions& options = {}) {
    return ListBox(parent, options);
}

/// @brief 创建带文字的单选列表框。
inline ListBox create_list_box(Window& parent, std::string text) {
    return ListBox(parent, std::move(text));
}

/// @brief 控件在当前 UI 线程上仍存活时返回真，父窗口销毁后返回假。
inline bool valid(const Widget& widget) {
    return widget.valid();
}

/// @brief 读取控件在当前会话中的标识。
inline Id get_id(const Widget& widget) {
    return widget.id();
}

/// @brief 查询控件文本。
inline std::string get_text(const Widget& widget) {
    return widget.text();
}

/// @brief 设置控件文本。
inline void set_text(Widget& widget, const std::string& text) {
    widget.text(text);
}

/// @brief 读取相对于父窗口的位置。
inline Point get_position(const Widget& widget) {
    return widget.position();
}

/// @brief 滚动父窗口的布局以显示此控件，不改变焦点。
inline void scroll_into_view(const Widget& widget) {
    widget.scroll_into_view();
}

/// @brief 相对于客户区定位。
inline void set_position(Widget& widget, Point value) {
    widget.position(value);
}

/// @brief 查询控件尺寸。
inline Size get_size(const Widget& widget) {
    return widget.size();
}

/// @brief 调整控件尺寸。
inline void set_size(Widget& widget, Size value) {
    widget.size(value);
}

/// @brief 显示控件。
inline void show(Widget& widget) {
    widget.show();
}

/// @brief 隐藏控件。
inline void hide(Widget& widget) {
    widget.hide();
}

/// @brief 设置控件自身的可见性。
inline void set_visible(Widget& widget, bool value) {
    widget.visible(value);
}

/// @brief 查询控件自身的可见性设置，不计父窗口的显示状态。
inline bool get_visible(const Widget& widget) {
    return widget.visible();
}

/// @brief 设置控件可交互状态。
inline void set_enabled(Widget& widget, bool value) {
    widget.enabled(value);
}

/// @brief 查询控件交互状态。
inline bool get_enabled(const Widget& widget) {
    return widget.enabled();
}

/// @brief 允许或禁止在父窗口中拖动按钮、标签。其他控件抛出 UIError。
inline void set_draggable(Widget& widget, bool value) {
    widget.draggable(value);
}

/// @brief 查询控件是否已开启窗口内拖动。
inline bool get_draggable(const Widget& widget) {
    return widget.draggable();
}

/// @brief 查询控件数值或所选索引。
inline int get_value(const Widget& widget) {
    return widget.value();
}

/// @brief 设置控件数值或所选索引。
inline void set_value(Widget& widget, int value) {
    widget.value(value);
}

/// @brief 查询复选框是否勾选。
inline bool get_checked(const CheckBox& box) {
    return box.checked();
}

/// @brief 勾选或取消勾选复选框。
inline void set_checked(CheckBox& box, bool value) {
    box.checked(value);
}

/// @brief 查询单选框是否选中。
inline bool get_checked(const RadioButton& radio) {
    return radio.checked();
}

/// @brief 设置单选框选中状态，选中时取消同组其他选项。
inline void set_checked(RadioButton& radio, bool value) {
    radio.checked(value);
}

/// @brief 释放控件。
inline void destroy(Widget& widget) {
    widget.destroy();
}

/// @brief 判断本次 wait_event 是否来自此控件的点击。重复查询不会消耗事件。
inline bool clicked(const Widget& widget) {
    return widget.clicked();
}

/// @brief 判断本次 wait_event 是否来自用户对控件的修改。
inline bool changed(const Widget& widget) {
    return widget.changed();
}

/// @brief 注册或移除点击回调。
inline void on_click(Widget& widget, std::function<void()> callback) {
    widget.on_click(std::move(callback));
}

/// @brief 注册或移除用户修改回调。
inline void on_change(Widget& widget, std::function<void()> callback) {
    widget.on_change(std::move(callback));
}

/// @brief 在原生按钮内绘制，传空函数恢复系统外观。画布和状态仅在回调内有效。
inline void on_paint(Button& button, std::function<void(Canvas&, const ButtonPaint&)> callback,
                     GraphicsBackend backend = GraphicsBackend::Auto) {
    button.on_paint(std::move(callback), backend);
}

/// @brief 在 Win32 下拉框、滑块、复选框或文本框上叠加装饰，传空函数移除。
inline void on_paint(Widget& widget, std::function<void(Canvas&, const ControlPaint&)> callback) {
    detail::platform::set_control_paint(*detail::Access::node(widget), detail::keep_callback(std::move(callback)));
}

/// @brief 请求系统重绘此按钮。
inline void redraw(Button& button) {
    button.redraw();
}

/// @brief 取消此控件待调度的动画帧。已进入系统的重绘仍可到达。
inline void cancel_frame(Widget& widget) {
    detail::cancel_frame(*detail::Access::node(widget));
}
} // namespace NinaUI
