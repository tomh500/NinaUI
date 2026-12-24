#pragma once

#include "error.h"
#include "key.h"
#include "types.h"
#include <atomic>
#include <deque>
#include <optional>
#include <exception>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>

namespace NinaUI {
class Canvas;
namespace detail {

enum class Kind { Window, Button, Label, TextBox, CheckBox, RadioButton, ComboBox, Slider, ProgressBar, ListBox,
                  TabView, TableView, TreeView, Switch, NumberBox, RichText, VirtualList, DatePicker,
                  Splitter, Toolbar, StatusBar };
enum class Event { Click, Change, Close, Menu, FileDrop };
struct MenuState;
struct ViewState;
struct ExtraState;
struct SplitState;

struct Placement {
    std::uint64_t token;
    Rect bounds;
};

struct Notification {
    std::uint64_t token;
    Event event;
    std::uint64_t command = 0;
    std::shared_ptr<const std::vector<std::string>> files{};
};

// 首次 wait_event 后到切换 run 或退出为止保持收集，覆盖模态对话框中的嵌套事件。
inline thread_local bool waiting = false;
inline thread_local std::deque<Notification> notifications;
inline thread_local Notification current_event{0, Event::Close};

// 只在注册时创建函数对象。重入时持有同一个实例，保证 mutable 捕获不会在每次分派时重置。
template <typename... Args>
inline std::function<void(Args...)> keep_callback(std::function<void(Args...)> callback) {
    if (!callback) {
        return {};
    }
    auto saved = std::make_shared<std::function<void(Args...)>>(std::move(callback));
    return [saved](Args... args) { (*saved)(args...); };
}

// 用户 ID 可以重复利用，token 在进程中单调分配。系统回调只持有 token，
// 防止销毁后滞留的消息误发给同 ID 的新控件。
struct Node {
    std::uint64_t token = 0;
    std::uint64_t parent = 0;
    Id id{};
    Kind kind = Kind::Window;
    void* handle = nullptr;
    void* container = nullptr;
    std::shared_ptr<void> data;
    std::shared_ptr<void> drawing;
    std::shared_ptr<void> dragging;
    void* file_drop_target = nullptr;
    bool file_drop_enabled = false;
    std::function<void(const std::vector<std::string>&)> file_drop;
    std::shared_ptr<MenuState> menu;
    std::shared_ptr<ViewState> view;
    std::shared_ptr<ExtraState> extra;
    std::shared_ptr<SplitState> split;
    int selection = -1;
    std::function<void(Point)> context_menu;
    std::uint64_t frame_timer = 0;
    std::uint64_t display_frame = 0;
    std::uint64_t frame_revision = 0;
    bool hovered = false;
    Rect bounds{};
    // 单独保留调用方指定的高度，防止将上次伸缩布局的结果当成下一次测量的输入。
    int preferred_height = 0;
    bool resizable = true;
    bool scrollable = false;
    // 子视口的外框参与父布局，bounds.size 始终记录扣除原生滚动条后的客户区。
    std::optional<Rect> viewport;
    int minimum_content_height = 0;
    int layout_height = 0;
    int content_height = 0;
    bool multiline = false;
    int drop_down_rows = 0;
    std::optional<ControlTheme> control_theme;
    std::shared_ptr<void> theme_brush;
    std::function<void(Canvas&, const ControlPaint&)> control_paint;
    bool visible = false;
    bool enabled = true;
    bool updating = false;
    bool destroying = false;
    bool closing = false;
    int minimum = 0;
    int maximum = 100;
    GraphicsBackend backend = GraphicsBackend::Auto;
    std::vector<std::string> items{};
    // 按业务索引保存下拉项状态，平台弹层和公共入口共用，不删除灰色条目。
    std::vector<bool> item_enabled{};
    int combo_open_selection = -1;
    // 原生关闭通知可能早于提交；恢复用缓存不能充当“业务已通知”的去重标记。
    int combo_notified_selection = -1;
    std::string group{};
    std::function<void()> click;
    std::function<void()> change;
    std::function<void()> close;
    std::function<void(Canvas&)> paint;
    std::function<void(Canvas&, const ButtonPaint&)> button_paint;
    std::function<void(Point)> mouse;
    std::function<void(Key)> logical_key;
    std::function<void(unsigned)> key;
    std::function<void(Size)> layout;
    std::uint64_t layout_revision = 0;
    // 只在正在更新原生矩形时启用。同步重入只保留最后一个完整方案。
    std::optional<std::vector<Placement>> layout_queue;
};

inline bool combo_item_enabled(const Node& node, int index) {
    if (index < 0 || index >= static_cast<int>(node.items.size())) {
        return false;
    }
    if (index >= static_cast<int>(node.item_enabled.size())) {
        return true;
    }
    return node.item_enabled[index];
}

inline int next_combo_item(const Node& node, int first, int step) {
    for (int index = first; index >= 0 && index < static_cast<int>(node.items.size()); index += step) {
        if (combo_item_enabled(node, index)) {
            return index;
        }
    }
    return -1;
}

inline bool has_disabled_combo_items(const Node& node) {
    for (bool enabled : node.item_enabled) {
        if (!enabled) {
            return true;
        }
    }
    return false;
}

// 跨线程只共享初始化门闩和序号。错误线程不会读写 UI 线程的容器。
// 注册表持有记录，局部 shared_ptr 仅用于在回调重入期间延长记录本身的生命。
inline std::atomic<bool> active{false};
inline std::atomic<std::uint64_t> next_token{1};
inline thread_local bool initialized = false;
inline thread_local bool shutting_down = false;
inline thread_local bool running = false;
inline thread_local bool quitting = false;
inline thread_local int exit_code = 0;
inline thread_local std::exception_ptr pending;
inline thread_local std::unordered_map<std::uint64_t, std::shared_ptr<Node>> nodes;

inline void require_thread() {
    if (!initialized) {
        throw UIError(active.load() ? Error::wrong_thread : Error::not_initialized, "Application");
    }
}

// 两套监听器可独立注销。先发送可移植键名，只有窗口仍在时才转发原生键值。
inline void dispatch_key(Node& node, unsigned native) {
    if (auto callback = node.logical_key) {
        callback(platform::translate_key(native));
    }
    if (!node.destroying) {
        if (auto callback = node.key) {
            callback(native);
        }
    }
}

inline std::shared_ptr<Node> find(std::uint64_t token) {
    auto item = nodes.find(token);
    return item == nodes.end() ? nullptr : item->second;
}

inline std::shared_ptr<Node> require(std::uint64_t token) {
    require_thread();
    auto node = find(token);
    if (!node || node->destroying) {
        throw UIError(token ? Error::destroyed : Error::invalid_object, "Widget");
    }
    return node;
}

inline bool has_id(Id id) {
    for (const auto& entry : nodes) {
        if (entry.second->id.value == id.value) {
            return true;
        }
    }
    return false;
}

// 保留首次用户异常，在安全的 C++ 调用栈上由 run 重新抛出。
inline void capture_exception() noexcept {
    if (!pending) {
        pending = std::current_exception();
    }
    quitting = true;
}

inline void lost(std::uint64_t token) noexcept;
inline void dispatch(std::uint64_t token, Event event) noexcept;

} // namespace detail
} // namespace NinaUI

#include "../graphics/canvas.h"
