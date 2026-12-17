#include <NinaUI>
#include <nina/native.h>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;

namespace {
void check(bool value, const char* reason) {
    if (!value) {
        throw std::runtime_error(reason);
    }
}

template <typename Function>
void expect_error(ui::Error expected, Function fn) {
    try {
        fn();
    } catch (const ui::UIError& error) {
        check(error.code() == ui::make_error_code(expected), "unexpected menu error");
        return;
    }
    throw std::runtime_error("missing menu error");
}

// 从真实菜单模型读取首个子菜单中的命令，在测试窗口内激活，不发送全局桌面输入。
void select_first(ui::Window& window, bool enabled = true) {
#ifdef _WIN32
    const auto root = static_cast<HWND>(ui::native::handle(window));
    const auto menu = GetSubMenu(GetSubMenu(GetMenu(root), 0), 0);
    check(menu != nullptr, "missing native submenu");
    const auto command = GetMenuItemID(menu, 0);
    check(command && command != UINT_MAX, "native menu command");
    const auto state = GetMenuState(menu, command, MF_BYCOMMAND);
    check(state != UINT_MAX && !(state & (MF_DISABLED | MF_GRAYED)) == enabled, "native enabled");
    SendMessageW(root, WM_COMMAND, MAKEWPARAM(command, 0), 0);
#else
    const auto root = GTK_WINDOW(ui::native::handle(window));
    auto* bar = gtk_widget_get_first_child(gtk_window_get_child(root));
    check(GTK_IS_POPOVER_MENU_BAR(bar), "missing GtkPopoverMenuBar");
    auto* model = gtk_popover_menu_bar_get_menu_model(GTK_POPOVER_MENU_BAR(bar));
    auto* file = g_menu_model_get_item_link(model, 0, G_MENU_LINK_SUBMENU);
    check(file != nullptr, "missing menu");
    auto* submenu = g_menu_model_get_item_link(file, 0, G_MENU_LINK_SUBMENU);
    g_object_unref(file);
    check(submenu != nullptr, "missing submenu");
    gchar* target = nullptr;
    check(g_menu_model_get_item_attribute(submenu, 0, G_MENU_ATTRIBUTE_ACTION, "s", &target),
          "missing action");
    g_object_unref(submenu);
    // 欠缺动作是失败，禁用动作是否被调用由外层事件计数验证。
    const bool found = gtk_widget_activate_action(GTK_WIDGET(root), target, nullptr);
    g_free(target);
    check(found || !enabled, "action not found");
#endif
}

void exercise_menu() {
    ui::Application app;
#ifdef _WIN32
    // 缩小可用宽度强制原生菜单折行。追加、加宽和再次缩窄都应保持内容高度。
    ui::Window narrow("Wrapped menu", {244, 400});
    ui::MenuBar wrapped(narrow);
    for (int item = 0; item < 6; ++item) {
        wrapped.add_menu("Menu long name " + std::to_string(item));
        check(narrow.size().height == 400, "wrapped menu shrank client area");
    }
    narrow.size(900, 320);
    check(narrow.size().height == 320, "wide menu client height");
    narrow.size(244, 400);
    check(narrow.size().height == 400, "narrow menu client height");
    narrow.destroy();
#endif
    ui::Window first("初始", {420, 240});
    ui::MenuBar bar(first);
    expect_error(ui::Error::invalid_argument, [&] { bar.add_menu(""); });
    auto file = bar.add_menu("文件 & File");
    auto recent = file.add_menu("最近");
    expect_error(ui::Error::invalid_argument, [&] { recent.add_item(std::string("a\0b", 3)); });
    auto open = recent.add_item("你好_世界");
    auto alias = open;
    auto close = file.add_item("关闭");
    ui::MenuBar(first).add_menu("帮助").add_item("关于");
    ui::TextBox editor(first, "Nina");
    ui::column(first, {editor});
    ui::Window window(std::move(first));
    ui::Window other("其他");
    auto second = ui::MenuBar(other).add_menu("File").add_menu("Recent").add_item("二");
    int count = 0;
    alias.on_click([&, times = 0]() mutable {
        count = ++times;
        file.add_item("追加");
    });
    open.enabled(false);
    check(!alias.enabled(), "menu item copy");
    select_first(window, false);
    check(!count, "disabled menu activated");
    alias.enabled(true);
    select_first(window);
    select_first(window);
    check(count == 2, "lost menu callback state");
    open.on_click({});
    window.show();
    ui::start_timer(5000, [] { throw std::runtime_error("menu timeout"); });
    const auto timer = ui::start_timer(150, [&] { select_first(window); });
    check(app.wait_event() && open.clicked() && alias.clicked() && !close.clicked() &&
          !second.clicked() && !editor.changed() && count == 2, "menu selection");
    ui::stop_timer(timer);
    check(editor.position().y == 16 && editor.size().width == window.size().width - 32, "menu layout");
    check(window.size().height >= 238, "menu displaced content");
    select_first(other);
    check(app.wait_event() && second.clicked() && !open.clicked(), "command crossed windows");
    open.on_click([] { throw std::logic_error("menu callback"); });
    select_first(window);
    try {
        app.run();
        throw std::runtime_error("menu exception not propagated");
    } catch (const std::logic_error& error) {
        check(std::string(error.what()) == "menu callback", "menu exception changed");
    }
    open.on_click([&] { window.destroy(); });
    select_first(window);
    check(!bar.valid() && !file.valid() && !alias.valid() && !open.clicked() && second.valid(),
          "menu lifetime");
    expect_error(ui::Error::destroyed, [&] { alias.enabled(true); });
    expect_error(ui::Error::destroyed, [&] { file.add_item("stale"); });
}
} // namespace

int main() {
    try {
        exercise_menu();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
