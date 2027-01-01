#pragma once

#include "platform.h"

namespace NinaUI::detail {

// 一次只保留一个待绘请求。计时器仅捕获序号，移动包装对象不会改变绘图目标。
inline void cancel_frame(Node& node) {
    ++node.frame_revision;
    if (node.display_frame) {
        platform::cancel_display_frame(node);
    }
    if (node.frame_timer) {
        platform::stop_timer(std::exchange(node.frame_timer, 0));
    }
}

inline void schedule_frame(Node& node, FrameClock clock) {
    if (shutting_down || (clock == FrameClock::Display ? node.display_frame : node.frame_timer)) {
        return;
    }
    cancel_frame(node);
    if (clock == FrameClock::Display) {
        platform::request_display_frame(node);
        return;
    }
    node.frame_timer = platform::start_timer(16, [token = node.token] {
        auto target = find(token);
        if (target) {
            cancel_frame(*target);
            if (!target->destroying && (target->paint || target->button_paint || target->control_paint)) {
                platform::redraw(*target);
            }
        }
    });
}

// 回调里可能替换画笔、取消动画或销毁目标。旧回调的请求不能覆盖新状态。
inline void finish_frame(Node& node, std::uint64_t revision, bool requested, FrameClock clock) {
    if (node.destroying || revision != node.frame_revision) {
        return;
    }
    if (requested) {
        schedule_frame(node, clock);
    } else {
        cancel_frame(node);
    }
}

inline void paint(Node& node, Painter& painter) {
    // 绘制中允许注销或替换回调，调用栈必须持有当前副本。
    auto callback = node.paint;
    if (callback && !node.destroying) {
        Canvas canvas(painter);
        const auto revision = node.frame_revision;
        try {
            callback(canvas);
            canvas.finish();
        } catch (...) {
            // 只撤销失败帧自己的请求，保留重入后新回调的动画。
            finish_frame(node, revision, false, canvas.clock_);
            throw;
        }
        finish_frame(node, revision, canvas.next_frame_, canvas.clock_);
    }
}

inline void paint_button(Node& node, Painter& painter, ButtonPaint state) {
    auto callback = node.button_paint;
    if (callback && !node.destroying) {
        Canvas canvas(painter);
        const auto revision = node.frame_revision;
        state.backend = node.backend;
        try {
            callback(canvas, state);
            canvas.finish();
        } catch (...) {
            finish_frame(node, revision, false, canvas.clock_);
            throw;
        }
        finish_frame(node, revision, canvas.next_frame_, canvas.clock_);
    }
}

// 销毁可能递归触发消息或用户捕获对象的析构。每轮重新查询子对象，
// 避免任何迭代器跨越系统调用或回调。
inline std::uint64_t first_child(std::uint64_t parent) {
    for (const auto& entry : nodes) {
        if (entry.second->parent == parent && !entry.second->destroying) {
            return entry.first;
        }
    }
    return 0;
}

// 只在子控件确实退出注册表后重新排版。父窗口析构过程中不再触碰其他原生控件。
inline void refresh_parent(const Node& child) {
    if (child.parent && !shutting_down) {
        auto parent = find(child.parent);
        if (parent && !parent->destroying) {
            if (auto layout = parent->layout) {
                layout(parent->bounds.size);
            }
        }
    }
}

inline void lost(std::uint64_t token) noexcept {
    auto node = find(token);
    if (!node || node->destroying) {
        return;
    }
    node->destroying = true;
    cancel_frame(*node);
    while (auto child = first_child(token)) {
        lost(child);
    }
    nodes.erase(token);
    try {
        refresh_parent(*node);
    } catch (...) {
        capture_exception();
    }
    if (!node->parent && running && !first_child(0)) {
        quitting = true;
    }
}

inline void dispose(std::uint64_t token) {
    auto node = find(token);
    if (!node || node->destroying) {
        return;
    }
    node->destroying = true;
    try {
        cancel_frame(*node);
        while (auto child = first_child(token)) {
            dispose(child);
        }
        platform::destroy(*node);
    } catch (...) {
        node->destroying = false;
        throw;
    }
    nodes.erase(token);
    refresh_parent(*node);
    if (!node->parent && running && !first_child(0)) {
        quitting = true;
    }
}

inline void release(std::uint64_t token) noexcept {
    try {
        dispose(token);
    } catch (...) {
        // 析构不可抛出。保留失败以便 run() 在 C++ 边界报告。
        capture_exception();
    }
}

inline void dispatch(std::uint64_t token, Event event) noexcept {
    try {
        auto node = find(token);
        if (!node || node->destroying || node->updating) {
            return;
        }
        // 按值保存当前回调。用户可在回调中解绑事件、移动包装对象或销毁整个窗口。
        if (event == Event::Close) {
            if (node->closing) {
                return;
            }
            node->closing = true;
        }
        if (waiting && event != Event::Close) {
            notifications.push_back({token, event});
        }
        auto callback = event == Event::Click ? node->click :
                        event == Event::Change ? node->change : node->close;
        if (callback) {
            callback();
        }
        if (event == Event::Close) {
            dispose(token);
        }
    } catch (...) {
        if (auto node = find(token); node && event == Event::Close) {
            node->closing = false;
        }
        capture_exception();
    }
}

// 每次投放只有一份不可变的路径列表。回调内可以移动窗口、撤销监听或关闭窗口。
inline bool dispatch_files(std::uint64_t token, std::vector<std::string> paths) noexcept {
    try {
        auto node = find(token);
        if (!node || node->destroying || !node->enabled || !node->file_drop_enabled || paths.empty()) {
            return false;
        }
        auto callback = node->file_drop;
        if (!waiting && !callback) {
            return false;
        }
        auto files = std::make_shared<const std::vector<std::string>>(std::move(paths));
        if (waiting) {
            notifications.push_back({token, Event::FileDrop, 0, files});
        }
        if (callback) {
            callback(*files);
        }
        return true;
    } catch (...) {
        capture_exception();
        return false;
    }
}

inline void check_size(Size size) {
    if (size.width <= 0 || size.height <= 0) {
        throw UIError(Error::invalid_argument, "size");
    }
}

inline std::uint64_t create_node(Node initial, const std::string& text) {
    require_thread();
    if (shutting_down) {
        throw UIError(Error::not_initialized, "shutdown");
    }
    check_size(initial.bounds.size);
    if (initial.id.value && has_id(initial.id)) {
        throw UIError(Error::duplicate_id, "id");
    }
#ifndef NINA_API_ONLY
    // 无提供方时 init 已统一报告 backend_unavailable，不能把 Auto 也当作
    // 用户主动选择的不支持后端，否则优化器会把整个创建路径判为不可达。
    if (!supports(initial.backend)) {
        throw UIError(Error::unsupported, "backend");
    }
#endif
    const auto token = next_token++;
    initial.token = token;
    initial.preferred_height = initial.bounds.size.height;
    if (!initial.id.value) {
        initial.id.value = token;
        while (has_id(initial.id)) {
            initial.id.value = next_token++;
        }
    }

    // 在构造原生对象前登记，使同步送达的 WM_NCCREATE 也能找到稳定的记录。
    auto node = std::make_shared<Node>(std::move(initial));
    nodes.emplace(token, node);
    node->updating = true;
    try {
        platform::create(*node, text);
        if (!text.empty() && (node->kind == Kind::ComboBox || node->kind == Kind::ListBox)) {
            platform::set_text(*node, text);
        }
        node->updating = false;
    } catch (...) {
        if (node->handle && !node->destroying) {
            release(token);
        }
        nodes.erase(token);
        throw;
    }
    return token;
}

// 包装对象保存唯一销毁权。移动赋值先销毁目标原有的资源。
class Owner {
    friend struct Access;
protected:
    explicit Owner(std::uint64_t token) : token_(token) {}
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;

    Owner(Owner&& other) noexcept : token_(std::exchange(other.token_, 0)) {}

    Owner& operator=(Owner&& other) noexcept {
        if (this != &other) {
            release(token_);
            token_ = std::exchange(other.token_, 0);
        }
        return *this;
    }

    ~Owner() {
        release(token_);
    }

    std::shared_ptr<Node> record() const {
        return require(token_);
    }

    std::uint64_t token_ = 0;

public:
    /// @brief 仅在所属 UI 线程且资源仍存活时返回真。
    bool valid() const {
        auto node = find(token_);
        return node && !node->destroying;
    }

    /// @brief 读取当前资源的应用内唯一标识。
    Id id() const {
        return record()->id;
    }

    /// @brief 立即销毁原生资源。可重复调用，窗口会同时销毁子控件。
    void destroy() {
        require_thread();
        dispose(token_);
    }

    /// @brief 读取逻辑尺寸，窗口返回客户区大小。
    Size size() const {
        return record()->bounds.size;
    }

    /// @brief 查询自身的可见性设置，不包含父窗口状态。
    bool visible() const {
        return record()->visible;
    }

    /// @brief 查询是否允许交互。
    bool enabled() const {
        return record()->enabled;
    }
};

struct Access {
    static std::shared_ptr<Node> node(const Owner& owner) {
        return owner.record();
    }
};

inline bool same_bounds(Rect a, Rect b) noexcept {
    return a.position.x == b.position.x && a.position.y == b.position.y &&
           a.size.width == b.size.width && a.size.height == b.size.height;
}

inline void set_child_bounds(Node& node, Rect requested, bool resize) {
    auto& current = node.viewport ? *node.viewport : node.bounds;
    const auto before = std::exchange(current, requested);
    const int previous_height = node.preferred_height;
    if (resize) { node.preferred_height = requested.size.height; }
    try {
        platform::set_bounds(node, requested);
    } catch (...) {
        if (!node.destroying && same_bounds(current, requested)) {
            current = before;
            if (resize) { node.preferred_height = previous_height; }
        }
        throw;
    }
    // WM_WINDOWPOSCHANGING 内的嵌套移动可能先完成，外层系统调用返回后须按最新矩形校正。
    while (!node.destroying && node.handle && !same_bounds(current, requested)) {
        requested = current;
        platform::set_bounds(node, requested);
    }
}

inline void resize(Node& node, Size size) {
    check_size(size);
    auto bounds = node.viewport.value_or(node.bounds);
    bounds.size = size;
    platform::set_bounds(node, bounds);
    // 顶层窗口由适配器记录实际尺寸。控件保留应用请求的逻辑位置和大小。
    if (node.parent && !node.destroying) {
        if (node.viewport) {
            node.viewport = bounds;
        } else {
            node.bounds = bounds;
        }
        node.preferred_height = size.height;
        refresh_parent(node);
    }
}

inline void show_node(Node& node, bool visible) {
    node.visible = visible;
    platform::set_visible(node, visible);
}

inline void enable_node(Node& node, bool enabled) {
    platform::set_enabled(node, enabled);
    node.enabled = enabled;
}
} // namespace NinaUI::detail

namespace NinaUI {
/// @brief 进程唯一的 UI 会话。构造、运行及所有资源析构都必须在同一 UI 主线程。
class Application final {
public:
    /// @brief 初始化原生平台。重复初始化抛出 UIError。
    Application() {
        if (detail::active.exchange(true)) {
            throw UIError(Error::already_initialized, "Application");
        }
        try {
            detail::platform::init(detail::platform::Abi_1_2_0_1{});
            detail::initialized = true;
            detail::quitting = false;
            detail::exit_code = 0;
            detail::pending = nullptr;
            detail::notifications.clear();
            detail::current_event = {};
        } catch (...) {
            detail::active = false;
            throw;
        }
    }

    /// @brief 先释放全部窗口及计时器，再结束平台会话。
    ~Application() {
        if (!detail::initialized) {
            std::terminate();
        }
        detail::shutting_down = true;
        while (!detail::nodes.empty()) {
            auto token = detail::nodes.begin()->first;
            detail::release(token);
            detail::lost(token);
        }
        detail::platform::shutdown();
        detail::notifications.clear();
        detail::current_event = {};
        detail::pending = nullptr;
        detail::initialized = false;
        detail::shutting_down = false;
        detail::waiting = false;
        detail::active = false;
    }

    /// @brief 会话不能跨线程转移或复制。
    Application(const Application&) = delete;
    /// @brief 不允许替换正在使用的会话。
    Application& operator=(const Application&) = delete;

    /// @brief 判断当前线程是否为活动会话的 UI 线程。
    bool valid() const noexcept {
        return detail::initialized;
    }

    /// @brief 处理原生消息直至退出或最后一个窗口销毁，重新抛出回调保存的异常。
    int run() {
        return process(false);
    }

    /// @brief 等待点击、修改、菜单命令或文件投放，退出时返回假。
    bool wait_event() {
        process(true);
        return detail::current_event.token != 0;
    }

    /// @brief 请求当前消息循环结束，保留尚存的窗口。
    void quit(int code = 0) {
        detail::require_thread();
        detail::exit_code = code;
        detail::quitting = true;
    }

private:
    int process(bool wait) {
        detail::require_thread();
        if (detail::running) {
            throw UIError(Error::already_running, "run");
        }
        detail::running = true;
        detail::waiting = wait;
        detail::current_event = {};
        if (!wait) {
            detail::notifications.clear();
        }
        struct LoopGuard {
            ~LoopGuard() {
                detail::running = false;
                if (!detail::current_event.token) {
                    detail::waiting = false;
                }
                detail::quitting = false;
                detail::exit_code = 0;
            }
        } guard;
        while (!detail::quitting && !detail::pending && detail::first_child(0)) {
            if (wait && !detail::notifications.empty()) {
                auto event = std::move(detail::notifications.front());
                detail::notifications.pop_front();
                if (detail::find(event.token)) {
                    detail::current_event = std::move(event);
                    break;
                }
                continue;
            }
            detail::platform::run();
        }
        if (!detail::current_event.token) {
            detail::notifications.clear();
        }
        if (detail::pending) {
            std::rethrow_exception(std::exchange(detail::pending, nullptr));
        }
        return detail::exit_code;
    }

};

/// @brief 在 UI 线程查询指定 ID 是否存在。零永远不代表有效资源。
inline bool exists(Id id) {
    detail::require_thread();
    return detail::has_id(id);
}

/// @brief 开始重复计时，间隔单位为毫秒。回调在 UI 线程执行。
inline std::uint64_t start_timer(unsigned milliseconds, std::function<void()> callback) {
    detail::require_thread();
    if (detail::shutting_down) {
        throw UIError(Error::not_initialized, "start_timer");
    }
    return detail::platform::start_timer(milliseconds, detail::keep_callback(std::move(callback)));
}

/// @brief 停止计时，允许在计时器自身回调中调用。
inline void stop_timer(std::uint64_t timer) {
    detail::require_thread();
    detail::platform::stop_timer(timer);
}

/// @brief 将 UTF-8 文本写入系统剪贴板。
inline void set_clipboard(const std::string& text) {
    detail::require_thread();
    detail::platform::set_clipboard(text);
}

/// @brief 读取剪贴板中的文本，读取失败抛出 UIError。
inline std::string get_clipboard() {
    detail::require_thread();
    return detail::platform::get_clipboard();
}

/// @brief 读取当前系统或 GTK 设置的深色主题偏好。
inline bool dark_theme() {
    detail::require_thread();
    return detail::platform::dark_theme();
}
} // namespace NinaUI
