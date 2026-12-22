#pragma once

#include "controls.h"
#include <limits>

namespace NinaUI {
/// @brief 富文本样式范围，begin 和 length 使用 UTF-8 字节，必须位于字符边界。
struct TextSpan {
    std::size_t begin = 0;
    std::size_t length = 0;
    Color foreground = colors::black;
    bool bold = false;
    bool italic = false;
    bool underline = false;
};
namespace detail::platform {
bool create_extra_control(Node& node, const std::string& text);
int extra_value(Node& node);
void set_extra_value(Node& node, int value);
std::string extra_text(Node& node);
void set_extra_text(Node& node, const std::string& text);
void update_extra(Node& node);
void set_tooltip(Node& node, const std::string& text);
void style_rich_text(Node& node, const TextSpan& span);
std::optional<Color> choose_color(Node& node, Color initial);
void extra_command(Node& node, unsigned code);
std::intptr_t extra_notify(Node& node, void* notification);
}

/// @brief 设置原生悬停提示，空文本清除提示。需在 UI 线程调用。
inline void set_tooltip(Widget& widget, const std::string& text) {
    detail::platform::set_tooltip(*detail::Access::node(widget), text);
}

/// @brief 打开系统 RGB 颜色选择器。取消返回空值，alpha 保留初始值。
inline std::optional<Color> choose_color(Window& parent, Color initial = colors::black) {
    return detail::platform::choose_color(*detail::Access::node(parent), initial);
}

/// @brief 原生二态开关，Windows 使用原生切换按钮，GTK 使用 GtkSwitch。
class Switch final : public detail::TypedWidget<Switch> {
public:
    /// @brief 使用配置在父窗口中创建原生控件。
    explicit Switch(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::Switch, options) {}
    /// @brief 查询当前开关状态。
    bool checked() const { return detail::platform::extra_value(*record()) != 0; }
    /// @brief 程序设置状态，不发送用户修改通知。
    Switch& checked(bool value) {
        detail::platform::set_extra_value(*record(), value ? 1 : 0);
        return *this;
    }
};

/// @brief 带原生步进按钮的整数输入，范围由 WidgetOptions 的 minimum、maximum 指定。
class NumberBox final : public detail::TypedWidget<NumberBox> {
public:
    /// @brief 使用配置在父窗口中创建原生控件。
    explicit NumberBox(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::NumberBox, options) {}
    /// @brief 读取已提交的整数值，Windows 尚未完成的输入会报告 invalid_argument。
    int value() const { return detail::platform::extra_value(*record()); }
    /// @brief 设置范围内的整数，不发送用户修改通知。
    NumberBox& value(int value) {
        auto node = record();
        if (value < node->minimum || value > node->maximum) {
            throw UIError(Error::invalid_argument, "NumberBox::value");
        }
        detail::platform::set_extra_value(*node, value);
        return *this;
    }
};

/// @brief 原生多行富文本输入，保留平台的编辑、选择和撤销能力。
class RichText final : public detail::TypedWidget<RichText> {
public:
    /// @brief 使用配置在父窗口中创建原生控件。
    explicit RichText(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::RichText, options) {}
    /// @brief 为 UTF-8 字节范围设置字符样式，不改变用户当前选择。
    RichText& style(const TextSpan& span) {
        detail::platform::style_rich_text(*record(), span);
        return *this;
    }
};

/// @brief 原生虚拟化单列列表，仅创建可见行的绘制或视图对象，数据字符串保存在内存。
class VirtualList final : public detail::TypedWidget<VirtualList> {
public:
    /// @brief 使用配置在父窗口中创建原生控件。
    explicit VirtualList(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::VirtualList, options) {}
    /// @brief 读取选中索引，无选择为 -1。
    int value() const { return detail::platform::extra_value(*record()); }
    /// @brief 设置选中索引，-1 清除选择。
    VirtualList& value(int value) {
        auto node = record();
        if (value < -1 || value >= static_cast<int>(node->items.size())) {
            throw UIError(Error::invalid_argument, "VirtualList::value");
        }
        detail::platform::set_extra_value(*node, value);
        return *this;
    }
    /// @brief 返回全部数据的副本。
    std::vector<std::string> items() const { return record()->items; }
    /// @brief 替换全部数据并清除选择，不发送用户修改通知。
    VirtualList& items(std::vector<std::string> values) {
        if (values.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
            throw UIError(Error::invalid_argument, "VirtualList::items");
        }
        auto node = record();
        auto previous = std::move(node->items);
        node->items = std::move(values);
        try {
            detail::platform::update_extra(*node);
        } catch (...) {
            node->items = std::move(previous);
            throw;
        }
        return *this;
    }
};

/// @brief 原生日期选择，Windows 使用下拉日历，GTK 使用内嵌日历。
class DatePicker final : public detail::TypedWidget<DatePicker> {
public:
    /// @brief 使用配置在父窗口中创建原生控件。
    explicit DatePicker(Window& parent, const WidgetOptions& options = {})
        : TypedWidget(parent, detail::Kind::DatePicker, options) {}
    /// @brief 读取 YYYYMMDD 编码的公历日期。
    int value() const { return detail::platform::extra_value(*record()); }
    /// @brief 设置 YYYYMMDD 编码日期，无效日期报告 invalid_argument。
    DatePicker& value(int value) {
        detail::platform::set_extra_value(*record(), value);
        return *this;
    }
};
/// @brief 使用配置创建原生开关。
inline Switch create_switch(Window& parent, const WidgetOptions& options = {}) {
    return Switch(parent, options);
}
/// @brief 使用配置创建整数输入框。
inline NumberBox create_number_box(Window& parent, const WidgetOptions& options = {}) {
    return NumberBox(parent, options);
}
/// @brief 使用配置创建富文本输入框。
inline RichText create_rich_text(Window& parent, const WidgetOptions& options = {}) {
    return RichText(parent, options);
}
/// @brief 使用配置创建虚拟化列表。
inline VirtualList create_virtual_list(Window& parent, const WidgetOptions& options = {}) {
    return VirtualList(parent, options);
}
/// @brief 使用配置创建日期选择器。
inline DatePicker create_date_picker(Window& parent, const WidgetOptions& options = {}) {
    return DatePicker(parent, options);
}
/// @brief 设置开关状态，不发送用户修改通知。
inline void set_checked(Switch& control, bool checked) { control.checked(checked); }
/// @brief 读取开关状态。
inline bool get_checked(const Switch& control) { return control.checked(); }
/// @brief 读取开关整数状态，关闭为零，开启为一。
inline int get_value(const Switch& control) { return control.checked() ? 1 : 0; }
/// @brief 设置开关整数状态，仅接受零或一。
inline void set_value(Switch& control, int value) {
    if (value != 0 && value != 1) {
        throw UIError(Error::invalid_argument, "Switch value");
    }
    control.checked(value != 0);
}
/// @brief 读取整数输入框中已提交的值。
inline int get_value(const NumberBox& control) { return control.value(); }
/// @brief 设置整数输入框中范围内的值。
inline void set_value(NumberBox& control, int value) { control.value(value); }
/// @brief 读取虚拟化列表的选中索引，未选择为 -1。
inline int get_value(const VirtualList& control) { return control.value(); }
/// @brief 设置虚拟化列表的选中索引，-1 清除选择。
inline void set_value(VirtualList& control, int value) { control.value(value); }
/// @brief 读取 YYYYMMDD 编码日期。
inline int get_value(const DatePicker& control) { return control.value(); }
/// @brief 设置 YYYYMMDD 编码日期。
inline void set_value(DatePicker& control, int value) { control.value(value); }
/// @brief 返回虚拟化列表全部数据的副本。
inline std::vector<std::string> get_items(const VirtualList& control) { return control.items(); }
/// @brief 替换虚拟化列表全部数据并清除选择。
inline void set_items(VirtualList& control, std::vector<std::string> items) { control.items(std::move(items)); }
/// @brief 为富文本的 UTF-8 字节范围设置样式。
inline void apply_style(RichText& control, const TextSpan& span) { control.style(span); }
} // namespace NinaUI
