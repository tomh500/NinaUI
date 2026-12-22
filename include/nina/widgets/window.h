#pragma once

#include "../core/application.h"

namespace NinaUI {

namespace detail {
void scroll_window(Node& window, int offset);
void reveal_control(const Node& child);
} // namespace detail

/// @brief 独占原生窗口。仅可移动，必须在 UI 线程操作，失效后访问属性抛出 UIError。
class Window final : public detail::Owner {
public:
    /// @brief 用指定标题和逻辑客户区大小创建隐藏窗口。
    explicit Window(std::string title, Size size = {800, 600})
        : Window(WindowOptions{std::move(title), size}) {}

    /// @brief 使用聚合配置创建窗口，失败时抛出 UIError。
    explicit Window(const WindowOptions& options) : Owner(create(options)) {}

    /// @brief 在父窗口内容区创建可见的局部滚动视口，子控件仍以该视口为父窗口。
    Window(Window& parent, Rect viewport, int content_height)
        : Owner(create_view(parent, viewport, content_height)) {}

    /// @brief 创建无滚动条的子容器，坐标和子控件均相对于本容器。
    Window(Window& parent, Rect viewport)
        : Owner(create_view(parent, viewport, 0, false)) {}

    /// @brief 设置局部滚动视口在父窗口中的外框。顶层窗口不支持。
    Window& viewport(Rect bounds) {
        auto node = record();
        if (!node->viewport) {
            throw UIError(Error::unsupported, "viewport");
        }
        detail::check_size(bounds.size);
        detail::platform::set_bounds(*node, bounds);
        node->viewport = bounds;
        node->preferred_height = bounds.size.height;
        return *this;
    }

    /// @brief 读取布局高度和显式内容高度的较大值，单位为逻辑像素。
    int content_height() const {
        return record()->content_height;
    }

    /// @brief 设置滚动内容最小高度。零恢复自动测量，负数无效。
    Window& content_height(int height) {
        auto node = record();
        if (!node->scrollable || height < 0) {
            throw UIError(Error::invalid_argument, "content_height");
        }
        node->minimum_content_height = height;
        node->content_height = (std::max)(height, node->layout_height);
        detail::platform::update_scroll(*node);
        return *this;
    }

    /// @brief 将视口局部坐标转换到内容坐标，适用于鼠标命中判断。
    Point to_content(Point point) const {
        return translate_y(point, scroll_offset());
    }

    /// @brief 将内容坐标转换为视口局部坐标，适用于画布绘制。
    Point to_viewport(Point point) const {
        return translate_y(point, -scroll_offset());
    }

    /// @brief 更换本窗口的原生控件主题，传 std::nullopt 恢复系统外观。当前仅 Win32 支持。
    Window& control_theme(std::optional<ControlTheme> theme) {
        detail::platform::set_control_theme(*record(), std::move(theme));
        return *this;
    }

    /// @brief 按所在显示器的 DPI 读取系统消息字体与基线。当前仅 Win32 支持。
    FontMetrics message_font() const {
        return detail::platform::message_font(*record());
    }

    /// @brief 读取窗口标题的 UTF-8 副本。
    std::string title() const {
        return detail::platform::get_text(*top_level());
    }

    /// @brief 更新窗口标题，可继续设置属性。
    Window& title(const std::string& value) {
        detail::platform::set_text(*top_level(), value);
        return *this;
    }

    using Owner::size;
    /// @brief 请求新的客户区尺寸，实际分配受系统约束。
    Window& size(Size value) {
        detail::resize(*record(), value);
        return *this;
    }

    /// @brief 按宽度和高度调整客户区。
    Window& size(int width, int height) {
        return size({width, height});
    }

    /// @brief 读取布局顶部已滚过的逻辑像素数。未开启滚动时为零。
    int scroll_offset() const {
        auto node = record();
        return node->scrollable ? detail::platform::scroll_offset(*node) : 0;
    }

    /// @brief 将纵向偏移限制到可滚动范围。普通窗口保持原位。
    Window& scroll_to(int offset) {
        detail::scroll_window(*record(), offset);
        return *this;
    }

    using Owner::visible;
    /// @brief 显示或隐藏窗口。
    Window& visible(bool value) {
        detail::show_node(*record(), value);
        return *this;
    }

    /// @brief 显示窗口。
    void show() {
        visible(true);
    }

    /// @brief 隐藏窗口，保留其子控件和事件。
    void hide() {
        visible(false);
    }

    /// @brief 开启或暂停文件投放。默认关闭，暂停后保留已登记的回调。
    Window& file_drop(bool enabled) {
        auto node = record();
        if (node->file_drop_enabled != enabled) {
            detail::platform::set_file_drop(*node, enabled);
            node->file_drop_enabled = enabled;
        }
        return *this;
    }

    /// @brief 查询此窗口是否接收文件路径。
    bool file_drop() const {
        return record()->file_drop_enabled;
    }

    /// @brief 返回本次 wait_event 收到的 UTF-8 路径副本。其他窗口或事件返回空列表。
    std::vector<std::string> dropped_files() const {
        const auto& event = detail::current_event;
        if (valid() && event.token == token_ && event.event == detail::Event::FileDrop && event.files) {
            return *event.files;
        }
        return {};
    }

    /// @brief 监听一批 UTF-8 文件路径并开启投放。传空函数解除回调并关闭投放。
    /// @note 列表引用仅在回调中有效。不会自动读取、执行或移动文件。
    Window& on_drop_files(std::function<void(const std::vector<std::string>&)> callback) {
        auto node = record();
        auto next = detail::keep_callback(std::move(callback));
        file_drop(static_cast<bool>(next));
        node->file_drop.swap(next);
        return *this;
    }

    using Owner::enabled;
    /// @brief 设置窗口交互状态。
    Window& enabled(bool value) {
        detail::enable_node(*record(), value);
        return *this;
    }

    /// @brief 设置整体透明度，范围为零至一。
    Window& opacity(double value) {
        detail::platform::set_opacity(*record(), value);
        return *this;
    }

    /// @brief 查询实际选用的绘图后端。
    GraphicsBackend backend() const {
        return record()->backend;
    }

    /// @brief 选择绘图后端。无法初始化时抛出 UIError。
    Window& backend(GraphicsBackend value) {
        detail::platform::set_backend(*record(), value);
        return *this;
    }

    /// @brief 向系统提交客户区重绘请求。
    void redraw() {
        detail::platform::redraw(*record());
    }

    /// @brief 按客户区逻辑像素请求重绘，宽高非正时忽略。
    /// @note 系统可合并或扩大区域。GTK 4 和 Direct2D 仍绘制整帧，回调应能绘制完整客户区。
    void redraw(Rect area) {
        auto node = record();
        if (area.size.width > 0 && area.size.height > 0) {
            detail::platform::redraw(*node, area);
        }
    }

    /// @brief 设置重绘回调。画布只在本次调用期间有效，传空函数注销。
    Window& on_paint(std::function<void(Canvas&)> callback) {
        auto node = record();
        node->paint = detail::keep_callback(std::move(callback));
        detail::cancel_frame(*node);
        redraw();
        return *this;
    }

    /// @brief 设置用户关闭请求通知。回调返回后销毁窗口。
    Window& on_close(std::function<void()> callback) {
        record()->close = detail::keep_callback(std::move(callback));
        return *this;
    }

    /// @brief 监听客户区鼠标主键按下，传递逻辑坐标。
    Window& on_mouse_down(std::function<void(Point)> callback) {
        record()->mouse = detail::keep_callback(std::move(callback));
        return *this;
    }

    /// @brief 监听到达窗口的按键。按键用跨平台 Key 表示，未映射的键为 Key::Unknown。
    /// @note 输入文字应读取 TextBox 的 UTF-8 文本。控件可能先处理导航键和编辑键。
    Window& on_key(std::function<void(Key)> callback) {
        record()->logical_key = detail::keep_callback(std::move(callback));
        return *this;
    }

    /// @brief 在 on_key 之后接收原生键值。跨平台代码优先使用 on_key。
    Window& on_key_down(std::function<void(unsigned)> callback) {
        record()->key = detail::keep_callback(std::move(callback));
        return *this;
    }

private:
    std::shared_ptr<detail::Node> top_level() const {
        auto node = record();
        if (node->parent) {
            throw UIError(Error::unsupported, "window title");
        }
        return node;
    }

    static Point translate_y(Point point, int delta) {
        const auto y = std::int64_t{point.y} + delta;
        if (y < INT32_MIN || y > INT32_MAX) {
            throw UIError(Error::invalid_argument, "scroll coordinate");
        }
        return {point.x, static_cast<int>(y)};
    }

    static std::uint64_t create_view(Window& parent, Rect viewport, int height, bool scrollable = true) {
        auto owner = parent.record();
        if (height < 0) {
            throw UIError(Error::invalid_argument, "content_height");
        }
        detail::Node node;
        node.parent = owner->token;
        node.viewport = viewport;
        node.bounds = viewport;
        node.visible = true;
        node.scrollable = scrollable;
        node.minimum_content_height = height;
        node.content_height = height;
        node.backend = owner->backend;
        node.control_theme = owner->control_theme;
        return detail::create_node(std::move(node), {});
    }

    struct Invalid {};
    explicit Window(Invalid) : Owner(0) {}
    friend Window create_window(const WindowOptions&, std::error_code&);

    static std::uint64_t create(const WindowOptions& options) {
        detail::Node node;
        node.id = options.id;
        node.bounds.size = options.size;
        node.resizable = options.resizable;
        node.scrollable = options.scrollable;
        node.control_theme = options.control_theme;
        node.backend = options.backend;
        return detail::create_node(std::move(node), options.title);
    }
};

/// @brief 创建可容纳画布与原生控件的局部纵向滚动区，默认由布局计算内容高度。
inline Window create_scroll_view(Window& parent, Rect viewport, int content_height = 0) {
    return Window(parent, viewport, content_height);
}

/// @brief 修改局部滚动区在父窗口内容坐标中的位置和大小。
inline void set_viewport(Window& view, Rect bounds) {
    view.viewport(bounds);
}

/// @brief 设置滚动内容最小高度，零恢复自动测量。
inline void set_content_height(Window& window, int height) {
    window.content_height(height);
}

/// @brief 读取实际内容高度。
inline int get_content_height(const Window& window) {
    return window.content_height();
}

/// @brief 将视口内的点转换到内容坐标。
inline Point to_content(const Window& window, Point point) {
    return window.to_content(point);
}

/// @brief 将内容中的点转换到视口坐标。
inline Point to_viewport(const Window& window, Point point) {
    return window.to_viewport(point);
}

/// @brief 更新窗口的原生控件主题，传 std::nullopt 恢复系统外观。
inline void set_control_theme(Window& window, std::optional<ControlTheme> theme) {
    window.control_theme(std::move(theme));
}

/// @brief 读取窗口所在显示器的系统消息字体和度量。
inline FontMetrics get_message_font(const Window& window) {
    return window.message_font();
}

/// @brief 用标题和可选尺寸创建窗口。
inline Window create_window(std::string title, Size size = {800, 600}) {
    return Window(std::move(title), size);
}

/// @brief 从配置创建窗口，失败抛出 UIError。
inline Window create_window(const WindowOptions& options) {
    return Window(options);
}

/// @brief 创建窗口，原生或参数错误返回无效对象并设置 ec。分配失败仍可抛出。
inline Window create_window(const WindowOptions& options, std::error_code& ec) {
    try {
        Window window(options);
        ec.clear();
        return window;
    } catch (const UIError& error) {
        ec = error.code();
        return Window(Window::Invalid{});
    }
}

/// @brief 以错误码方式创建默认大小的窗口。
inline Window create_window(std::string title, std::error_code& ec) {
    return create_window(WindowOptions{std::move(title)}, ec);
}

/// @brief 以错误码方式创建指定客户区大小的窗口，失败时返回无效窗口。
inline Window create_window(std::string title, Size size, std::error_code& ec) {
    return create_window(WindowOptions{std::move(title), size}, ec);
}

/// @brief 判断此窗口在当前 UI 线程上是否仍有效。
inline bool valid(const Window& window) {
    return window.valid();
}

/// @brief 读取窗口在当前会话中的标识。
inline Id get_id(const Window& window) {
    return window.id();
}

/// @brief 返回窗口标题。
inline std::string get_title(const Window& window) {
    return window.title();
}

/// @brief 更新窗口标题。
inline void set_title(Window& window, const std::string& title) {
    window.title(title);
}

/// @brief 将窗口显示在桌面上。
inline void show(Window& window) {
    window.show();
}

/// @brief 隐藏顶层窗口。
inline void hide(Window& window) {
    window.hide();
}

/// @brief 设置窗口可见性，隐藏时保留子控件。
inline void set_visible(Window& window, bool value) {
    window.visible(value);
}

/// @brief 查询窗口的可见性设置。
inline bool get_visible(const Window& window) {
    return window.visible();
}

/// @brief 启用或禁用窗口交互。
inline void set_enabled(Window& window, bool value) {
    window.enabled(value);
}

/// @brief 查询窗口是否允许交互。
inline bool get_enabled(const Window& window) {
    return window.enabled();
}

/// @brief 设置窗口整体透明度，范围为零至一。
inline void set_opacity(Window& window, double value) {
    window.opacity(value);
}

/// @brief 设置窗口客户区大小。
inline void set_size(Window& window, Size size) {
    window.size(size);
}

/// @brief 读取窗口客户区大小。
inline Size get_size(const Window& window) {
    return window.size();
}

/// @brief 查询窗口实际选择的绘图后端。
inline GraphicsBackend get_backend(const Window& window) {
    return window.backend();
}

/// @brief 读取窗口布局的纵向滚动偏移，单位为逻辑像素。
inline int scroll_offset(const Window& window) {
    return window.scroll_offset();
}

/// @brief 滚动到给定纵向偏移，越界时停在相应边缘。
inline void scroll_to(Window& window, int offset) {
    window.scroll_to(offset);
}

/// @brief 切换窗口绘图后端，初始化失败时抛出 UIError。
inline void set_backend(Window& window, GraphicsBackend backend) {
    window.backend(backend);
}

/// @brief 请求系统重绘窗口客户区。
inline void redraw(Window& window) {
    window.redraw();
}

/// @brief 取消此窗口待调度的动画帧。已进入系统的重绘仍可到达。
inline void cancel_frame(Window& window) {
    detail::cancel_frame(*detail::Access::node(window));
}

/// @brief 请求重绘客户区逻辑矩形，平台可扩大重绘范围。
inline void redraw(Window& window, Rect area) {
    window.redraw(area);
}

/// @brief 注册窗口绘制回调，传空函数注销。画布只在回调内有效。
inline void on_paint(Window& window, std::function<void(Canvas&)> callback) {
    window.on_paint(std::move(callback));
}

/// @brief 监听用户关闭请求，回调正常返回后销毁窗口。
inline void on_close(Window& window, std::function<void()> callback) {
    window.on_close(std::move(callback));
}

/// @brief 监听客户区鼠标主键按下，回调接收逻辑坐标。
inline void on_mouse_down(Window& window, std::function<void(Point)> callback) {
    window.on_mouse_down(std::move(callback));
}

/// @brief 用跨平台键名监听到达窗口的按键，控件可先处理输入。
inline void on_key(Window& window, std::function<void(Key)> callback) {
    window.on_key(std::move(callback));
}

/// @brief 接收平台原生键值，跨平台应用优先使用 on_key。
inline void on_key_down(Window& window, std::function<void(unsigned)> callback) {
    window.on_key_down(std::move(callback));
}

/// @brief 销毁窗口及其全部子控件。
inline void destroy(Window& window) {
    window.destroy();
}

/// @brief 开启或暂停接收文件路径，暂停时保留回调。
inline void set_file_drop(Window& window, bool enabled) {
    window.file_drop(enabled);
}

/// @brief 查询窗口的文件投放开关。
inline bool get_file_drop(const Window& window) {
    return window.file_drop();
}

/// @brief 返回本次 wait_event 中投放到该窗口的一批路径。其他事件返回空列表。
inline std::vector<std::string> dropped_files(const Window& window) {
    return window.dropped_files();
}

/// @brief 注册文件投放回调并打开接收，传空函数解除回调并关闭接收。
inline void on_drop_files(Window& window, std::function<void(const std::vector<std::string>&)> callback) {
    window.on_drop_files(std::move(callback));
}

/// @brief 显示原生消息框，等待关闭。等待期间可能处理其他 UI 事件。
inline void message(Window& parent, const std::string& title, const std::string& text) {
    detail::platform::message(*detail::Access::node(parent), title, text);
}

/// @brief 选择本地文件，返回 UTF-8 路径，取消时返回空字符串。
inline std::string open_file(Window& parent) {
    return detail::platform::open_file(*detail::Access::node(parent));
}
} // namespace NinaUI
