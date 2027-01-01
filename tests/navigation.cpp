#include <NinaUI>
#include <nina/native.h>
#include "../src/windows/backend.h"
#include <windows.h>
#include <commctrl.h>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace ui = NinaUI;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Object>
HWND handle(const Object& object) {
    return static_cast<HWND>(ui::native::handle(object));
}

// Win32 的 Tab 导航会跳过隐藏窗口。让测试窗口在虚拟桌面外可见，
// 只移动测试线程的键盘焦点，不把用户正在输入的字符送进测试编辑框。
void show_for_test(const ui::Window& window) {
    const HWND root = handle(window);
    const auto style = GetWindowLongPtrW(root, GWL_EXSTYLE);
    SetWindowLongPtrW(root, GWL_EXSTYLE, style | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    RECT rect{};
    check(GetWindowRect(root, &rect), "GetWindowRect");
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN) - (rect.right - rect.left) - 100;
    check(SetWindowPos(root, HWND_BOTTOM, left, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW),
          "show test window");
}

// IsDialogMessageW 自行读取 Shift，测试只设置当前线程的按键状态。
// Ctrl 和 Alt 在消息分派入口显式传入，避免受后台线程同步桌面状态的影响。
struct KeyboardState {
    BYTE saved[256]{};

    explicit KeyboardState(bool shift) {
        check(GetKeyboardState(saved), "GetKeyboardState");
        BYTE keys[256]{};
        keys[VK_SHIFT] = shift ? 0x80 : 0;
        check(SetKeyboardState(keys), "SetKeyboardState");
    }

    ~KeyboardState() {
        SetKeyboardState(saved);
    }
};

void press(ui::Application& app, WPARAM key, bool shift = false) {
    Sleep(400);
    const HWND target = GetFocus();
    check(target != nullptr, "missing focus");
    check(GetForegroundWindow() != GetAncestor(target, GA_ROOT), "test window took foreground");
    {
        KeyboardState state(shift);
        MSG message{target, WM_KEYDOWN, key, 1};
        if (!ui::detail::platform::navigate_tab(message, false, false)) {
            // 只有空格需要经过文字翻译以验证编辑。控制字符不应送入原生单行编辑框。
            if (key == VK_SPACE) {
                TranslateMessage(&message);
            }
            DispatchMessageW(&message);
        }
    }
    check(PostMessageW(target, WM_KEYUP, key, static_cast<LPARAM>(0xc0000001u)), "post key up");
    // 仍经实际消息循环处理 WM_CHAR 和松键，等队列消息处理完毕再核对焦点与点击数。
    const auto timer = ui::start_timer(10, [&] { app.quit(); });
    app.run();
    ui::stop_timer(timer);
}

// 模拟通过原生扩展自行接管 Tab 的编辑控件，避免导航抢走它的输入。
LRESULT CALLBACK request_tab(HWND window, UINT msg, WPARAM first, LPARAM second,
                             UINT_PTR, DWORD_PTR data) {
    if (msg == WM_GETDLGCODE) {
        return DLGC_WANTTAB;
    }
    if (msg == WM_KEYDOWN && first == VK_TAB) {
        ++*reinterpret_cast<int*>(data);
        return 0;
    }
    if (msg == WM_CHAR && first == L'\t') {
        // 对话框导航可为声明 DLGC_WANTTAB 的控件生成字符消息。
        // 测试子类已经接管 Tab，交给单行 EDIT 会触发系统提示音。
        return 0;
    }
    return DefSubclassProc(window, msg, first, second);
}

void navigation() {
    ui::Application app;
    ui::Window other("Other", {240, 100});
    ui::Button elsewhere(other, "Elsewhere");
    show_for_test(other);
    ui::Window window("Navigation", {300, 380});
    ui::Label label(window, "Label");
    ui::TextBox input(window, "Nina");
    ui::Button hidden(window, "Hidden");
    hidden.hide();
    ui::Button disabled(window, "Disabled");
    disabled.enabled(false);
    ui::ProgressBar progress(window);
    ui::Button button(window, "Click");
    ui::CheckBox option(window, "Check");
    ui::column(window, {label, input, hidden, disabled, progress, button, option});
    int clicks = 0;
    button.on_click([&] { ++clicks; });
    show_for_test(window);
    SetFocus(handle(window));
    MSG modified{handle(window), WM_KEYDOWN, VK_TAB, 1};
    check(!ui::detail::platform::navigate_tab(modified, true, false), "Ctrl+Tab intercepted");
    check(!ui::detail::platform::navigate_tab(modified, false, true), "Alt+Tab intercepted");
    check(GetFocus() == handle(window), "modified Tab moved focus");
    press(app, VK_TAB);
    check(GetFocus() == handle(input), "first Tab");
    press(app, VK_TAB);
    check(GetFocus() == handle(button), "skip disabled, hidden and non-interactive widgets");
    check(input.text() == "Nina", "Tab changed text");
    press(app, VK_SPACE);
    check(clicks == 1, "Space should activate the native button once");
    press(app, VK_TAB);
    check(GetFocus() == handle(option), "forward Tab");
    press(app, VK_TAB);
    check(GetFocus() == handle(input), "wrap forward");
    press(app, VK_TAB, true);
    check(GetFocus() == handle(option), "wrap backward");
    press(app, VK_TAB, true);
    check(GetFocus() == handle(button), "backward Tab");
    press(app, VK_TAB, true);
    check(GetFocus() == handle(input), "backward skip");
    press(app, VK_SPACE);
    check(input.text().find(' ') != std::string::npos, "Space must still edit text");
    check(clicks == 1, "input should not activate button");
    int tabs = 0;
    check(SetWindowSubclass(handle(input), request_tab, 1, reinterpret_cast<DWORD_PTR>(&tabs)),
          "install Tab handler");
    press(app, VK_TAB);
    check(RemoveWindowSubclass(handle(input), request_tab, 1), "remove Tab handler");
    check(GetFocus() == handle(input) && tabs == 1, "control owns Tab");

    std::vector<unsigned> keys;
    window.on_key_down([&](unsigned key) { keys.push_back(key); });
    SetFocus(handle(window));
    press(app, VK_RETURN);
    press(app, VK_ESCAPE);
    check(keys == std::vector<unsigned>{VK_RETURN, VK_ESCAPE}, "window keys swallowed");
    SetFocus(handle(other));
    press(app, VK_TAB);
    check(GetFocus() == handle(elsewhere), "second window");
    SetFocus(handle(other));
    elsewhere.enabled(false);
    unsigned received = 0;
    other.on_key_down([&](unsigned key) { received = key; });
    press(app, VK_TAB);
    check(GetFocus() == handle(other) && received == VK_TAB, "no available Tab stop");
}
} // namespace

int main() {
    try {
        navigation();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
