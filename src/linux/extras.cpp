#include "backend.h"

namespace NinaUI::detail::platform {

namespace {
thread_local std::vector<std::function<void()>> after_frame;

void drain_after_drawing() noexcept {
    // 绘制回调自身也能进入模态等待。只要外层快照尚未结束，便不能动控件树。
    if (DrawingScope::active || after_frame.empty()) {
        return;
    }
    // GTK 移除控件时可能触发新的回调。先取走整批任务，避免嵌套迭代重复执行。
    auto tasks = std::exchange(after_frame, {});
    for (auto& task : tasks) {
        try {
            task();
        } catch (...) {
            capture_exception();
        }
    }
}
} // namespace

void after_drawing(std::function<void()> operation) {
    after_frame.push_back(std::move(operation));
}

void iterate_context() noexcept {
    g_main_context_iteration(nullptr, true);
    // 首帧可能发生在消息框或剪贴板等待期间。销毁父窗口后未必还有下一次事件，
    // 因此主循环和模态等待都要在本次迭代返回时完成清理，不能只投递 idle 任务。
    drain_after_drawing();
}

struct TimerState {
    guint source;
    std::function<void()> callback;
};

// GLib 的 source ID 可在销毁后复用。对外只交付全局序号，上一代 Application
// 留下的计时器对象不会误删本代刚创建的源。
inline thread_local std::unordered_map<std::uint64_t, TimerState> timers;

gboolean timer_tick(gpointer data) noexcept {
    try {
        const auto token = token_from(data);
        auto item = timers.find(token);
        if (item == timers.end()) {
            return G_SOURCE_REMOVE;
        }
        auto callback = item->second.callback;
        callback();
        return timers.count(token) ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
    } catch (...) {
        capture_exception();
        return G_SOURCE_CONTINUE;
    }
}

std::uint64_t start_timer(unsigned milliseconds, std::function<void()> callback) {
    if (!milliseconds || !callback) {
        throw UIError(Error::invalid_argument, "start_timer");
    }
    const auto token = next_token++;
    auto& timer = timers.emplace(token, TimerState{0, std::move(callback)}).first->second;
    timer.source = g_timeout_add(milliseconds, timer_tick, GSIZE_TO_POINTER(token));
    if (!timer.source) {
        timers.erase(token);
        throw UIError(Error::creation_failed, "g_timeout_add");
    }
    return token;
}

void stop_timer(std::uint64_t token) {
    auto item = timers.find(token);
    if (item != timers.end()) {
        g_source_remove(item->second.source);
        // 回调的捕获对象可在析构时再次注销计时器，先将节点从容器分离。
        auto retired = timers.extract(item);
    }
}

void shutdown() {
    // 宿主也可能自行迭代 GLib 上下文，最后再释放该路径留下的原生引用。
    drain_after_drawing();
    // GTK 4 没有与 gtk_init 对称的全局退出函数，只移除本库创建的事件源。
    while (!timers.empty()) {
        stop_timer(timers.begin()->first);
    }
}

template <typename T>
using OwnedObject = std::unique_ptr<T, decltype(&g_object_unref)>;

// GTK 4 对文件、消息框和剪贴板采用异步 API。为了使公共调用在两平台上都能
// 同步返回，等待期间继续处理主上下文；其他回调可能销毁父窗口，不能再解引用它。
class AsyncResult final {
public:
    static void ready(GObject*, GAsyncResult* result, gpointer data) noexcept {
        auto* state = static_cast<AsyncResult*>(data);
        state->result_.reset(G_ASYNC_RESULT(g_object_ref(result)));
    }

    GCancellable* cancel_token() const {
        return cancel_.get();
    }

    GAsyncResult* wait(std::uint64_t parent = 0) {
        while (!result_) {
            if (quitting || (parent && !find(parent))) {
                g_cancellable_cancel(cancel_.get());
            }
            // 必须等到 ready 回调已完成才能结束栈上 AsyncResult 的生命周期。
            if (!result_) {
                iterate_context();
            }
        }
        return result_.get();
    }

private:
    OwnedObject<GCancellable> cancel_{g_cancellable_new(), g_object_unref};
    OwnedObject<GAsyncResult> result_{nullptr, g_object_unref};
};

void set_clipboard(const std::string& text) {
    check_utf8(text);
    gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), text.c_str());
}

std::string get_clipboard() {
    AsyncResult request;
    auto* clipboard = gdk_display_get_clipboard(gdk_display_get_default());
    gdk_clipboard_read_text_async(clipboard, request.cancel_token(), AsyncResult::ready, &request);
    NativeString content(gdk_clipboard_read_text_finish(clipboard, request.wait(), nullptr), g_free);
    if (!content) {
        throw UIError(Error::native_failure, "gdk_clipboard_read_text_finish");
    }
    return content.get();
}

bool dismissed(GError* error) {
    return g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) ||
           g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_CANCELLED) ||
           g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
}

void message(Node& parent, const std::string& title, const std::string& text) {
    check_utf8(title);
    check_utf8(text);
    const auto token = parent.token;
    AsyncResult request;
    OwnedObject<GtkAlertDialog> dialog(gtk_alert_dialog_new("%s", title.c_str()), g_object_unref);
    gtk_alert_dialog_set_detail(dialog.get(), text.c_str());
    auto* owner = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(parent.handle)));
    gtk_alert_dialog_choose(dialog.get(), owner, request.cancel_token(),
                            AsyncResult::ready, &request);
    GError* failure = nullptr;
    gtk_alert_dialog_choose_finish(dialog.get(), request.wait(token), &failure);
    std::unique_ptr<GError, decltype(&g_error_free)> error(failure, g_error_free);
    if (error && !dismissed(error.get())) {
        throw UIError(Error::native_failure, "gtk_alert_dialog_choose_finish");
    }
}

std::string open_file(Node& parent) {
    const auto token = parent.token;
    AsyncResult request;
    OwnedObject<GtkFileDialog> dialog(gtk_file_dialog_new(), g_object_unref);
    auto* owner = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(parent.handle)));
    gtk_file_dialog_open(dialog.get(), owner, request.cancel_token(),
                         AsyncResult::ready, &request);
    GError* failure = nullptr;
    OwnedObject<GFile> file(gtk_file_dialog_open_finish(dialog.get(), request.wait(token), &failure),
                            g_object_unref);
    std::unique_ptr<GError, decltype(&g_error_free)> error(failure, g_error_free);
    if (!file) {
        if (dismissed(error.get())) {
            return {};
        }
        throw UIError(Error::native_failure, "gtk_file_dialog_open_finish");
    }
    // 用户可以在系统文件选择器中选择远端 URI。公共 API 只接收 UTF-8 本地路径。
    NativeString path(g_file_get_path(file.get()), g_free);
    if (!path) {
        throw UIError(Error::unsupported, "g_file_get_path");
    }
    NativeString encoded(g_filename_to_utf8(path.get(), -1, nullptr, nullptr, nullptr), g_free);
    if (!encoded) {
        throw UIError(Error::unsupported, "filename encoding");
    }
    return encoded.get();
}

void set_opacity(Node& node, double opacity) {
    if (!(opacity >= 0.0 && opacity <= 1.0)) {
        throw UIError(Error::invalid_argument, "opacity");
    }
    gtk_widget_set_opacity(GTK_WIDGET(node.handle), opacity);
}

bool dark_theme() {
    auto* settings = gtk_settings_get_default();
    // GTK 4.20 后可直接查询系统配色，旧版 GTK 4.10–4.18 只能读取应用偏好。
    // 通过运行时属性检测兼容旧版头文件和系统，避免误把主题名称解析成颜色。
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(settings), "gtk-interface-color-scheme")) {
        gint scheme = 0;
        g_object_get(settings, "gtk-interface-color-scheme", &scheme, nullptr);
        constexpr gint kDarkScheme = 2;
        if (scheme != 0) {
            return scheme == kDarkScheme;
        }
    }
    gboolean dark = false;
    g_object_get(settings, "gtk-application-prefer-dark-theme", &dark, nullptr);
    return dark;
}

void prepare_timers() {
    // 先于函数式会话构造线程局部容器，保证会话析构时仍可访问二者。
    (void)after_frame.size();
    (void)timers.size();
}

} // namespace NinaUI::detail::platform
