#include <NinaUI>
#include <nina/native.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;
using ui::Key;

namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// 只向本测试的窗口发送消息或信号，不改变焦点或系统键盘状态。
void press(const ui::Window& window, unsigned native) {
    // 将各次投递隔开，只向测试窗口投递单个按键。
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
#ifdef _WIN32
    SendMessageW(static_cast<HWND>(ui::native::handle(window)), WM_KEYDOWN, native, 1);
#else
    auto* widget = GTK_WIDGET(ui::native::handle(window));
    auto* controllers = gtk_widget_observe_controllers(widget);
    const auto signal = g_signal_lookup("key-pressed", GTK_TYPE_EVENT_CONTROLLER_KEY);
    // GtkWindow 可能安装自己的按键处理器。用连接信号时传入的序号锁定本库的控制器。
    const auto token = GSIZE_TO_POINTER(ui::detail::Access::node(window)->token);
    constexpr auto match = static_cast<GSignalMatchType>(G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA);
    for (guint index = 0; index < g_list_model_get_n_items(controllers); ++index) {
        auto* item = g_list_model_get_item(controllers, index);
        if (GTK_IS_EVENT_CONTROLLER_KEY(item) &&
            g_signal_handler_find(item, match, signal, 0, nullptr, nullptr, token)) {
            // 回调可销毁窗口。仅保留此控制器的引用直到信号分派完成。
            g_object_unref(controllers);
            gboolean handled = false;
            g_signal_emit_by_name(item, "key-pressed", native, 0u, 0u, &handled);
            g_object_unref(item);
            return;
        }
        g_object_unref(item);
    }
    g_object_unref(controllers);
    throw std::runtime_error("missing key controller");
#endif
}

struct Example {
    unsigned native;
    Key key;
};

constexpr Example kKeys[] = {
#ifdef _WIN32
    {VK_RETURN, Key::Enter}, {VK_ESCAPE, Key::Escape}, {VK_TAB, Key::Tab}, {VK_SPACE, Key::Space},
    {VK_BACK, Key::Backspace}, {VK_DELETE, Key::Delete}, {VK_INSERT, Key::Insert},
    {VK_HOME, Key::Home}, {VK_END, Key::End}, {VK_PRIOR, Key::PageUp}, {VK_NEXT, Key::PageDown},
    {VK_LEFT, Key::Left}, {VK_UP, Key::Up}, {VK_RIGHT, Key::Right}, {VK_DOWN, Key::Down},
    {VK_F1, Key::F1}, {VK_F6, Key::F6}, {VK_F12, Key::F12}, {VK_F13, Key::Unknown},
    {VK_NUMPAD0, Key::Digit0}, {VK_NUMPAD1, Key::Digit1}, {VK_NUMPAD9, Key::Digit9},
#else
    {GDK_KEY_Return, Key::Enter}, {GDK_KEY_Escape, Key::Escape}, {GDK_KEY_Tab, Key::Tab},
    {GDK_KEY_space, Key::Space}, {GDK_KEY_BackSpace, Key::Backspace}, {GDK_KEY_Delete, Key::Delete},
    {GDK_KEY_Insert, Key::Insert}, {GDK_KEY_Home, Key::Home}, {GDK_KEY_End, Key::End},
    {GDK_KEY_Page_Up, Key::PageUp}, {GDK_KEY_Page_Down, Key::PageDown}, {GDK_KEY_Left, Key::Left},
    {GDK_KEY_Up, Key::Up}, {GDK_KEY_Right, Key::Right}, {GDK_KEY_Down, Key::Down},
    {GDK_KEY_F1, Key::F1}, {GDK_KEY_F6, Key::F6}, {GDK_KEY_F12, Key::F12}, {GDK_KEY_F13, Key::Unknown},
    {GDK_KEY_KP_0, Key::Digit0}, {GDK_KEY_KP_1, Key::Digit1}, {GDK_KEY_KP_9, Key::Digit9},
    {GDK_KEY_KP_Enter, Key::Enter}, {GDK_KEY_ISO_Left_Tab, Key::Tab}, {GDK_KEY_KP_Left, Key::Left},
    {GDK_KEY_a, Key::A}, {GDK_KEY_s, Key::S}, {GDK_KEY_z, Key::Z},
#endif
    {'A', Key::A}, {'S', Key::S}, {'Z', Key::Z}, {'0', Key::Digit0}, {'5', Key::Digit5}, {'9', Key::Digit9}
};

void exercise() {
    ui::Application app;
    ui::Window window("Keyboard");
    std::vector<Key> keys;
    std::vector<unsigned> raw;
    bool ordered = true;
    window.on_key([&](Key key) { keys.push_back(key); });
    window.on_key_down([&](unsigned native) {
        raw.push_back(native);
        ordered = ordered && raw.size() == keys.size();
    });
    for (auto example : kKeys) {
        const auto count = keys.size();
        press(window, example.native);
        check(keys.size() == count + 1 && keys.back() == example.key, "logical key");
        check(raw.size() == count + 1 && raw.back() == example.native, "native key");
        check(ordered, "logical key must arrive first");
    }
    window.on_key_down({});
    press(window, 'Z');
    check(keys.size() == raw.size() + 1 && keys.back() == Key::Z, "disconnect native");
    window.on_key({});
    window.on_key_down([&](unsigned native) { raw.push_back(native); });
    press(window, 'A');
    check(keys.size() == raw.size() && raw.back() == 'A', "disconnect logical");

    struct Failure {};
    const auto before = raw.size();
    window.on_key([](Key) { throw Failure{}; });
    press(window, 'A');
    app.quit();
    try {
        app.run();
        throw std::runtime_error("lost key exception");
    } catch (const Failure&) {
    }
    check(raw.size() == before, "native handler called after exception");
    window.on_key([&](Key) { window.destroy(); });
    press(window, 'A');
    check(!window.valid() && raw.size() == before, "native handler called after destruction");
    app.run();
}
} // namespace

int main() {
    try {
        exercise();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
