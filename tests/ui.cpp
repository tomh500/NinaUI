#include <NinaUI>
#include <nina/native.h>
#include <exception>
#include <iostream>
#include <memory>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#ifdef _WIN32
#ifdef _WINDOWS_
#error NinaUI must not introduce windows.h
#endif
#include <windows.h>
#include <commctrl.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;
static_assert(!std::is_copy_constructible_v<ui::Window>);
static_assert(!std::is_copy_assignable_v<ui::Button>);
static_assert(!std::is_move_constructible_v<ui::Application>);
static_assert(std::is_nothrow_move_constructible_v<ui::Window>);
static_assert(std::is_nothrow_move_assignable_v<ui::Button>);
static_assert(std::is_aggregate_v<ui::ButtonOptions>);
static_assert(!std::is_move_assignable_v<ui::Widget>);
static_assert(std::is_same_v<decltype(std::declval<ui::Widget&>().text("base")), ui::Widget&>);
static_assert(std::is_same_v<decltype(std::declval<ui::Button&>().position(1, 2).size(80, 40)
                                      .draggable(true).on_click({}).on_paint({})), ui::Button&>);
static_assert(std::is_same_v<decltype(std::declval<ui::CheckBox&>().text("box").visible(true)
                                      .enabled(true).value(1).on_change({}).checked(true)), ui::CheckBox&>);
static_assert(std::is_same_v<decltype(std::declval<ui::RadioButton&>().position({1, 2}).size({90, 30})
                                      .checked(true)), ui::RadioButton&>);
bool from_other_file(const ui::Window& window);
#ifdef _WIN32
namespace NinaUI::detail::platform {
void move_combo_selection(Node& node, int first, int step);
}
#endif

namespace {
void check(bool ok, const char* operation) {
    if (!ok) {
        throw std::runtime_error(operation);
    }
}

template <typename Operation>
void expect(ui::Error code, Operation operation) {
    try {
        operation();
    } catch (const ui::UIError& error) {
        if (error.code() == ui::make_error_code(code)) {
            return;
        }
        throw;
    }
    throw std::runtime_error("missing UIError");
}

void click(const ui::Button& button) {
#ifdef _WIN32
    SendMessageW(static_cast<HWND>(ui::native::handle(button)), BM_CLICK, 0, 0);
#else
    g_signal_emit_by_name(ui::native::handle(button), "clicked");
#endif
}

void request_close(const ui::Window& window) {
#ifdef _WIN32
    SendMessageW(static_cast<HWND>(ui::native::handle(window)), WM_CLOSE, 0, 0);
#else
    gtk_window_close(GTK_WINDOW(ui::native::handle(window)));
#endif
}

void lifecycle() {
    expect(ui::Error::not_initialized, [] { ui::Window invalid("before init"); });
    ui::Application app;
    expect(ui::Error::already_initialized, [] { ui::init(); });
    ui::WindowOptions config;
    config.title = "日文 日本語 · 你好 🌿";
    config.id = {71};
    config.size = {0, 80};
    std::error_code ec;
    auto empty = ui::create_window(config, ec);
    check(!empty.valid() && ec == ui::make_error_code(ui::Error::invalid_argument), "invalid window");
    expect(ui::Error::invalid_argument, [&] { ui::Window invalid(config); });
    config.size = {400, 320};
    auto window = ui::create_window(config, ec);
    check(!ec && from_other_file(window) && window.title() == config.title, "shared window");
    ui::Window moved(std::move(window));
    check(!window.valid() && moved.valid(), "move window");
    expect(ui::Error::invalid_object, [&] { window.show(); });
    expect(ui::Error::duplicate_id, [&] { ui::Window duplicate(config); });
    bool thread_checked = false;
    std::thread worker([&] {
        try {
            moved.title();
        } catch (const ui::UIError& error) {
            thread_checked = !moved.valid() && error.code() == ui::make_error_code(ui::Error::wrong_thread);
        }
    });
    worker.join();
    check(thread_checked, "wrong thread");
    ui::WidgetOptions options;
    options.id = {71};
    expect(ui::Error::duplicate_id, [&] { ui::Button duplicate(moved, options); });
    options.id = {83};
    auto button = ui::create_button(moved, options);
    expect(ui::Error::duplicate_id, [&] { ui::Label duplicate(moved, options); });
    ui::Button destination(moved, "old");
    auto old = destination.id();
    destination = std::move(button);
    check(!button.valid() && !ui::exists(old) && ui::exists({83}), "move assignment");
    destination.text(config.title).size(210, 40).position(9, 10).enabled(false).visible(false);
    check(ui::get_text(destination) == config.title && !ui::get_enabled(destination) &&
          !destination.visible() && ui::get_position(destination).x == 9, "properties");
    expect(ui::Error::invalid_argument, [&] { destination.size(-5, 5).text("skipped"); });
    check(destination.text() == config.title, "chain short circuit");
    ui::set_text(destination, "ok");
    destination.enabled(true).visible(true);
    expect(ui::Error::invalid_argument, [&] { destination.text(std::string("x\0y", 3)); });
    moved.destroy();
    check(!ui::exists({71}) && !ui::exists({83}) && !destination.valid(), "parent lifetime");
    ui::Window reused(config);
    ui::Label replacement(reused, options);
    expect(ui::Error::destroyed, [&] { destination.text("stale"); });
    destination.destroy();
    check(replacement.valid(), "reused ID");
}

template <typename List>
void list_creation_rollback(ui::Window& window) {
    ui::WidgetOptions options;
    options.id = {9101};
    options.items = {"一", "二"};
    options.text = "三";
    expect(ui::Error::invalid_argument, [&] { List invalid(window, options); });
    check(!ui::exists(options.id), "invalid list retained ID");
    options.text = "二";
    List replacement(window, options);
    check(replacement.value() == 1 && replacement.text() == options.text, "list ID reuse");
    const auto handle = ui::native::handle(replacement);
    int changes = 0;
    replacement.on_change([&] { ++changes; });
    ui::set_items(replacement, {"One", "Two", "Three"});
    check(replacement.value() == 1 && replacement.text() == "Two", "selection after translation");
    ui::set_item_text(replacement, 1, "一");
    check(replacement.text() == "一" && ui::get_items(replacement).at(2) == "Three", "rename");
    const auto before = replacement.items();
    expect(ui::Error::invalid_argument, [&] { replacement.item_text(-1, "bad"); });
    expect(ui::Error::invalid_argument, [&] { replacement.item_text(3, "bad"); });
    expect(ui::Error::invalid_argument, [&] { replacement.items({"OK", std::string("a\0b", 3)}); });
    check(replacement.items() == before && replacement.value() == 1, "invalid translation rollback");
    replacement.items({"One"});
    check(replacement.value() == -1 && replacement.text().empty(), "removed selection");
    replacement.items({}).items({"A", "B"});
    check(replacement.value() == -1 && !changes && ui::native::handle(replacement) == handle,
          "item update replaced control or emitted change");
    replacement.text("B");
    check(replacement.value() == 1, "updated text lookup");
}

void combo_items() {
    ui::Application app;
    ui::Window window("Combo items", {400, 300});
    ui::WidgetOptions options;
    options.items = {"A", "B", "C", "D"};
    auto combo = ui::create_combo_box(window, options);
    int changes = 0;
    combo.on_change([&] { ++changes; });
    check(NINA_HAS_COMBO_ITEM_ENABLED == 1 && ui::get_item_enabled(combo, 1), "combo feature");
    combo.value(1).item_enabled(1, false);
    check(combo.value() == -1 && changes == 0 && combo.items().size() == 4, "disable current");
    combo.value(0);
    expect(ui::Error::invalid_argument, [&] { combo.value(1); });
    expect(ui::Error::invalid_argument, [&] { ui::set_text(combo, "B"); });
    expect(ui::Error::invalid_argument, [&] { ui::set_value(combo, 1); });
    expect(ui::Error::invalid_argument, [&] { combo.item_enabled(-1, false); });
    expect(ui::Error::invalid_argument, [&] { ui::get_item_enabled(combo, 4); });
    check(combo.value() == 0 && changes == 0, "disabled assignment rollback");
    combo.items({"A", "B2", "C", "D", "E"});
    check(!combo.item_enabled(1) && combo.item_enabled(4) && combo.value() == 0, "replace state");
    combo.item_text(1, "B");
    check(!combo.item_enabled(1), "rename state");
#ifdef _WIN32
    const auto native = static_cast<HWND>(ui::native::handle(combo));
    const auto parent = static_cast<HWND>(ui::native::handle(window));
    const auto notify = [&] {
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(native), CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(native));
    };
    check(SendMessageW(native, CB_SETCURSEL, 1, 0) == CB_ERR && combo.value() == 0, "native disabled index");
    SendMessageW(native, CB_SELECTSTRING, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(L"B"));
    notify();
    check(combo.value() == 0 && changes == 0, "native search disabled commit");
    auto node = ui::detail::Access::node(combo);
    ui::detail::platform::move_combo_selection(*node, 1, 1);
    check(combo.value() == 2 && changes == 1, "direction skips disabled");
    ui::detail::platform::move_combo_selection(*node, 1, -1);
    check(combo.value() == 0 && changes == 2, "reverse skips disabled");
    const auto command = [&](int code) {
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(native), code),
                     reinterpret_cast<LPARAM>(native));
    };
    {
        auto committed = ui::create_combo_box(window, options);
        const auto handle = static_cast<HWND>(ui::native::handle(committed));
        int commits = 0;
        committed.on_change([&] { ++commits; });
        const std::vector<std::vector<int>> orders{
            {CBN_CLOSEUP, CBN_SELCHANGE},
            {CBN_CLOSEUP, CBN_SELENDOK},
            {CBN_SELENDOK, CBN_CLOSEUP, CBN_SELCHANGE},
            {CBN_SELCHANGE, CBN_CLOSEUP, CBN_SELENDOK}
        };
        for (const auto& order : orders) {
            committed.value(0);
            const int before = commits;
            SendMessageW(handle, CB_SETCURSEL, 2, 0);
            for (int code : order) {
                SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(handle), code),
                             reinterpret_cast<LPARAM>(handle));
            }
            check(committed.value() == 2 && commits == before + 1, "close and commit notify exactly once");
        }
        committed.value(0).on_change([&] {
            ++commits;
            committed.visible(false);
            SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(handle), CBN_SELENDCANCEL),
                         reinterpret_cast<LPARAM>(handle));
        });
        const int before_hide = commits;
        SendMessageW(handle, CB_SETCURSEL, 2, 0);
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(handle), CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(handle));
        check(committed.value() == 2 && commits == before_hide + 1, "layout hide cancellation preserves commit");
        committed.value(0).on_change([&] { committed.destroy(); });
        SendMessageW(handle, CB_SETCURSEL, 2, 0);
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(handle), CBN_CLOSEUP),
                     reinterpret_cast<LPARAM>(handle));
        SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(handle), CBN_SELENDOK),
                     reinterpret_cast<LPARAM>(handle));
        check(!committed.valid(), "late commit callback destruction");
    }
    command(CBN_DROPDOWN);
    SendMessageW(native, CB_SETCURSEL, 2, 0);
    notify();
    command(CBN_SELENDCANCEL);
    command(CBN_CLOSEUP);
    check(combo.value() == 2 && node->selection == 2 && changes == 3, "cancel synchronizes native value");
    command(CBN_DROPDOWN);
    SendMessageW(native, CB_SETCURSEL, 2, 0);
    command(CBN_CLOSEUP);
    command(CBN_SELENDCANCEL);
    check(combo.value() == 2 && node->selection == 2 && changes == 3, "cancel after close synchronizes native");
    SendMessageW(native, CB_SETCURSEL, 0, 0);
    notify();
    check(combo.value() == 0 && changes == 4, "reselect after cancel");
    combo.value(0);
    command(CBN_DROPDOWN);
    combo.item_enabled(0, false);
    SendMessageW(native, CB_SETCURSEL, 2, 0);
    notify();
    command(CBN_SELENDCANCEL);
    command(CBN_CLOSEUP);
    check(combo.value() == 2 && node->selection == 2 && changes == 5, "cancel does not restore disabled open value");
    combo.value(-1);
    combo.on_change([&] {
        ++changes;
        combo.item_enabled(combo.value(), false);
    });
    SendMessageW(native, CB_SETCURSEL, 2, 0);
    notify();
    check(combo.value() == -1 && !combo.item_enabled(2) && changes == 6, "reentrant disable current");
    combo.on_change({});
    for (int index = 0; index < static_cast<int>(combo.items().size()); ++index) {
        combo.item_enabled(index, false);
    }
    ui::detail::platform::move_combo_selection(*node, 0, 1);
    check(combo.value() == -1, "all disabled");
    combo.item_enabled(3, true).value(3);
    combo.on_change([&] { combo.destroy(); });
    combo.item_enabled(4, true);
    ui::detail::platform::move_combo_selection(*node, 4, 1);
    check(!combo.valid(), "destroy in selection callback");
#else
    auto* native = GTK_DROP_DOWN(ui::native::handle(combo));
    gtk_drop_down_set_selected(native, 2);
    check(combo.value() == 0 && changes == 0, "GTK disabled selection barrier");
    gtk_drop_down_set_selected(native, 3);
    check(combo.value() == 2 && changes == 1, "GTK enabled selection");
#endif
    auto replacement = ui::create_combo_box(window, options);
    replacement.item_enabled(1, false).value(2).items({"A", "B"});
    check(replacement.value() == -1 && !replacement.item_enabled(1), "removed selection and flags");
    replacement.items({}).items({"N", "M"});
    check(replacement.item_enabled(0) && replacement.item_enabled(1) && replacement.value() == -1, "empty reset");
    replacement.value(-1);
    window.destroy();
    expect(ui::Error::destroyed, [&] { replacement.item_enabled(0, false); });
}

void native_text(ui::Window& window) {
    const auto label = ui::to_utf8(L"中文 · 日本語 🙂");
    auto button = ui::create_button(window, label);
    auto editor = ui::create_text_box(window, label);
    ui::set_title(window, label);
    check(ui::get_text(button) == label && ui::get_text(editor) == label && ui::get_title(window) == label,
          "native UTF-8 round trip");
#ifdef _WIN32
    const auto wide = ui::to_wide(label);
    const auto handle = static_cast<HWND>(ui::native::handle(editor));
    std::wstring actual(GetWindowTextLengthW(handle) + 1, L'\0');
    const auto count = GetWindowTextW(handle, actual.data(), static_cast<int>(actual.size()));
    actual.resize(count);
    check(IsWindowUnicode(handle) && actual == wide, "Win32 UTF-16 contents");
    check(SetWindowTextW(handle, L"外部修改 🌱") != FALSE, "SetWindowTextW");
#else
    auto* handle = GTK_EDITABLE(ui::native::handle(editor));
    check(label == gtk_editable_get_text(handle), "GTK UTF-8 contents");
    gtk_editable_set_text(handle, "外部修改 🌱");
#endif
    check(ui::get_text(editor) == ui::to_utf8(L"外部修改 🌱"), "native edit round trip");
    expect(ui::Error::invalid_argument, [&] { ui::set_text(button, std::string("a\0b", 3)); });
    check(ui::get_text(button) == label, "embedded zero truncated text");
}

void controls() {
    ui::Application app;
    ui::Window window("Controls", {400, 300});
    native_text(window);
    list_creation_rollback<ui::ComboBox>(window);
    list_creation_rollback<ui::ListBox>(window);
    ui::WidgetOptions popup;
    popup.items = {"A", "B", "C"};
    popup.drop_down_rows = 2;
    expect(ui::Error::invalid_argument, [&] { ui::ListBox invalid(window, popup); });
#ifdef _WIN32
    ui::ComboBox scaled(window, popup);
    const auto native = static_cast<HWND>(ui::native::handle(scaled));
    const auto metrics = ui::get_message_font(window);
    check(metrics.height > 0 && metrics.ascent > 0 && !metrics.font.family.empty(), "message font");
    ui::set_control_theme(window, ui::ControlTheme{{22, 25, 32}, {240, 244, 250}});
    scaled.value(1).on_paint([](ui::Canvas&, const ui::ControlPaint&) {});
    RECT rect{};
    check(GetWindowRect(native, &rect) &&
          rect.bottom - rect.top == MulDiv(popup.size.height, GetDpiForWindow(native), 96), "combo height");
    scaled.on_paint({});
    ui::set_control_theme(window, std::nullopt);
    check(ui::native::handle(scaled) == native && scaled.value() == 1, "theme replaced control");
#else
    expect(ui::Error::unsupported, [&] { ui::ComboBox invalid(window, popup); });
    expect(ui::Error::unsupported, [&] { ui::set_control_theme(window, ui::ControlTheme{}); });
#endif
    ui::TextBox entry(window, "中文");
    int changes = 0;
    entry.on_change([&] { ++changes; });
    entry.text("Nina");
    check(!changes, "programmatic event");
#ifdef _WIN32
    SetWindowTextW(static_cast<HWND>(ui::native::handle(entry)), L"新内容");
#else
    gtk_editable_set_text(GTK_EDITABLE(ui::native::handle(entry)), "新内容");
#endif
    check(changes > 0 && entry.text() == "新内容", "user edit notification");
    ui::WidgetOptions options;
    options.multiline = true;
    ui::TextBox notes(window, options);
    notes.text("一\n二");
    check(notes.text() == "一\n二", "multiline");
    ui::CheckBox check_box(window, "选择");
    check(check_box.checked(true).checked(), "checkbox");
    ui::RadioButton a(window, "A");
    ui::RadioButton b(window, "B");
    a.checked(true);
    b.checked(true);
    check(!a.checked() && b.checked(), "radio group");
    options = {};
    options.items = {"中文", "日本語"};
    ui::ComboBox combo(window, options);
    ui::ListBox list(window, options);
    ui::ComboBox single(window, "A");
    check(single.text() == "A" && single.value() == 0, "single item");
    options.text = "日本語";
    ui::ListBox preset(window, options);
    check(preset.value() == 1, "initial list text");
    check(combo.value() == -1 && list.value() == -1, "initial selection");
    combo.value(1);
    list.text("中文");
    check(combo.text() == "日本語" && list.value() == 0, "selection");
    combo.value(-1);
    check(combo.value() == -1 && combo.text().empty(), "clear selection");
    expect(ui::Error::invalid_argument, [&] { list.value(2); });
    ui::Slider slider(window);
    ui::ProgressBar bar(window);
    slider.value(60);
    bar.value(slider.value());
    check(bar.value() == 60, "numeric controls");
    expect(ui::Error::invalid_argument, [&] { slider.value(101); });
    ui::Button button(window, "Click");
    int count = 0;
    button.on_click([&, state = 0]() mutable { count = ++state; });
    click(button);
    click(button);
    check(count == 2, "mutable closure state");
    button.on_click({});
    click(button);
    check(count == 2, "disconnect");
    button.on_click([&] { button.destroy(); });
    click(button);
    check(!button.valid(), "self-destruction");
    ui::Button close(window, "Close");
    close.on_click([&] { window.destroy(); });
    click(close);
    check(!close.valid() && !window.valid(), "close parent");
}

// 全程保留隐藏窗口。只向本次会话注入控件通知，不向桌面发送鼠标或按键。
void styles() {
    ui::init();
    std::error_code ec;
    auto invalid = ui::create_window("Invalid", {0, 80}, ec);
    check(!ui::valid(invalid) && ec == ui::make_error_code(ui::Error::invalid_argument), "size error");
    auto window = ui::create_window("Styles", {430, 240}, ec);
    check(!ec && ui::valid(window) && ui::exists(ui::get_id(window)), "window factory");
    ui::set_visible(window, false);
    ui::set_enabled(window, false);
    check(!ui::get_visible(window) && !window.enabled(), "hidden window");
    window.enabled(true);
    check(ui::get_enabled(window) && ui::get_backend(window) == window.backend(), "window state");

    auto file = ui::add_menu(window, "文件");
    auto save = ui::add_item(ui::add_menu(file, "另存为"), "文本");
    auto bar = ui::get_menu_bar(window);
    auto edit = ui::add_menu(bar, "编辑");
    check(ui::valid(bar) && ui::valid(edit), "borrowed menu bar");
    auto alias = save;
    ui::set_enabled(save, false);
    check(!alias.enabled(), "menu write");
    alias.enabled(true);
    check(ui::get_enabled(save), "menu read");
    int actions = 0;
    ui::on_click(save, [&] { ++actions; });

    ui::Button button(window, "保存");
    // 同一按钮可从通用属性直接接上专有绘制接口，随后再通过基类和自由函数操作。
    auto& painted = button.position(8, 12).size(100, 36).on_paint([](ui::Canvas&, const ui::ButtonPaint&) {});
    ui::Widget& common = painted;
    check(&painted == &button && common.position().x == 8 && ui::get_size(common).width == 100, "button chain");
    common.text("另存为");
    check(button.on_paint({}).text() == "另存为", "shared base and button");
    ui::set_visible(button, false);
    check(!button.visible() && ui::exists(ui::get_id(button)), "button identity");
    button.visible(true);
    ui::set_draggable(button, true);
    check(ui::get_visible(button) && button.draggable(), "button state");
    button.draggable(false);
    check(!ui::get_draggable(button), "drag disabled");
    auto input = ui::create_text_box(window, "原文");
    ui::set_text(input, "更新");
    check(input.text() == "更新" && ui::get_text(input) == "更新", "shared text");
    auto box = ui::create_check_box(window);
    auto& original = box.text("选中").checked(true);
    check(&original == &box && ui::get_checked(box) && box.text() == "选中", "checkbox chain");
    expect(ui::Error::invalid_argument, [&] { box.size(0, 10).checked(false); });
    check(box.checked(), "typed chain continued after failure");
    box.checked(false);
    ui::set_checked(box, true);
    check(box.checked() && ui::get_checked(box), "check box");
    auto first = ui::create_radio_button(window, "一");
    ui::RadioButton second(window, "二");
    first.position({10, 20}).size({90, 30}).checked(true);
    ui::set_checked(second, true);
    check(!ui::get_checked(first) && second.checked(), "radio group");

    const auto timer = ui::start_timer(20, [&, sent = false]() mutable {
        if (sent) {
            throw std::runtime_error("missing style notification");
        }
        sent = true;
        ui::detail::dispatch(ui::detail::Access::node(button)->token, ui::detail::Event::Click);
        ui::detail::dispatch(ui::detail::Access::node(input)->token, ui::detail::Event::Change);
        ui::detail::menu_command(*ui::detail::Access::node(window), 1);
    });
    check(ui::wait_event() && ui::clicked(button) && button.clicked() && !ui::clicked(save), "button event");
    check(ui::wait_event() && ui::changed(input) && input.changed() && !ui::clicked(button), "input event");
    check(ui::wait_event() && ui::clicked(save) && alias.clicked() && actions == 1, "menu event");
    ui::stop_timer(timer);
    ui::destroy(window);
    check(!ui::valid(button) && !ui::valid(bar) && !ui::valid(file) &&
          !ui::valid(save) && !ui::clicked(save), "invalid children");
    expect(ui::Error::destroyed, [&] { ui::set_enabled(save, false); });
    ui::shutdown();
}

void wait_loop() {
    ui::init();
    expect(ui::Error::already_initialized, [] { ui::init(); });
    ui::Window window("Greeting", {420, 220});
    ui::TextBox name(window, "Nina");
    ui::Label result(window);
    // 同一聚合在 C++20 下额外验证指定成员语法，C++17 按字段赋值，成本和语义相同。
    // 最低标准提高后可只保留指定初始化分支。
#if NINA_HAS_DESIGNATED_INITIALIZERS
    ui::Button greet(window, {.text = "问候", .position = {4, 8}, .size = {100, 36}});
#else
    ui::ButtonOptions options;
    options.text = "问候";
    options.position = {4, 8};
    options.size = {100, 36};
    ui::Button greet(window, options);
#endif
    ui::column(window, {name, greet, result});
    check(greet.position().y > name.position().y && result.size().width == 388, "column");
    window.show();
    ui::start_timer(5000, [] { throw std::runtime_error("wait_event timeout"); });
    auto timer = ui::start_timer(30, [&, tick = 0]() mutable {
        if (++tick == 2) {
            click(greet);
        }
    });
    check(ui::wait_event() && greet.clicked() && !name.changed(), "wait_event");
    result.text("你好，" + name.text());
    check(result.text() == "你好，Nina", "greeting");
    ui::stop_timer(timer);
    click(greet);
    check(ui::wait_event() && greet.clicked(), "between waits");
    // 旧按钮销毁后复用其 ID。队列只能跳过旧通知，后续两条仍应按顺序送达。
    ui::Button discarded(window, "discard");
    ui::ButtonOptions reused;
    reused.id = discarded.id();
    click(discarded);
    discarded.destroy();
    ui::Button replacement(window, reused);
    click(greet);
    click(replacement);
    check(ui::wait_event() && greet.clicked() && !replacement.clicked(), "skip stale event");
    check(ui::wait_event() && replacement.clicked() && !greet.clicked(), "preserve queued event");
    int calls = 0;
    window.on_close([&] {
        if (++calls == 1) {
            request_close(window);
        }
    });
    ui::start_timer(40, [&] { request_close(window); });
    check(!ui::wait_event() && !window.valid() && calls == 1, "close reentrancy");
    ui::shutdown();
}

void shutdown_reentry() {
    // 没有主窗口。计时器持有最后一个引用，释放回调时会重入创建接口。
    struct Probe {
        std::exception_ptr& failure;
        explicit Probe(std::exception_ptr& error) : failure(error) {}

        ~Probe() {
            try {
                expect(ui::Error::already_running, [] { ui::shutdown(); });
                expect(ui::Error::not_initialized, [] { ui::Window late("late"); });
                expect(ui::Error::not_initialized, [] { ui::start_timer(100, [] {}); });
            } catch (...) {
                failure = std::current_exception();
            }
        }
    };
    std::exception_ptr failure;
    ui::init();
    auto probe = std::make_shared<Probe>(failure);
    std::weak_ptr<Probe> lifetime = probe;
    ui::start_timer(100, [probe] { (void)probe; });
    probe.reset();
    check(!lifetime.expired(), "timer lost callback before shutdown");
    ui::shutdown();
    check(lifetime.expired(), "shutdown retained timer callback");
    if (failure) {
        std::rethrow_exception(failure);
    }
}

void release_reentry() {
    struct Guard {
        bool& rejected;
        explicit Guard(bool& result) : rejected(result) {}
        ~Guard() {
            try {
                ui::shutdown();
            } catch (const ui::UIError& error) {
                rejected = error.code() == ui::make_error_code(ui::Error::already_running);
            }
        }
    };
    ui::init();
    bool rejected = false;
    ui::Window window("Release");
    ui::Button child(window, "Child");
    child.on_click([guard = std::make_shared<Guard>(rejected)] { (void)guard; });
    window.destroy();
    check(rejected && !child.valid(), "shutdown while releasing callbacks");
    ui::shutdown();
}

void exceptions() {
    ui::Application app;
    ui::Window window("Throw");
    ui::Button button(window, "Click");
    button.on_click([] { throw std::logic_error("user"); });
    click(button);
    try {
        app.run();
        throw std::runtime_error("callback exception lost");
    } catch (const std::logic_error& error) {
        check(std::string(error.what()) == "user", "callback exception changed");
    }
    std::uint64_t timer = 0;
    timer = ui::start_timer(10, [&] {
        ui::stop_timer(timer);
        expect(ui::Error::already_running, [&] { app.run(); });
        app.quit(7);
    });
    check(app.run() == 7, "timer exit code");
    window.opacity(0.9);
    static_cast<void>(ui::dark_theme());
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--combo-items-only") {
            combo_items();
            std::cout << "ComboBox item enable API OK\n";
            return 0;
        }
        styles();
        if (argc == 2 && std::string_view(argv[1]) == "--styles-only") {
            return 0;
        }
        lifecycle();
        controls();
        wait_loop();
        shutdown_reentry();
        release_reentry();
        exceptions();
        auto ec = ui::make_error_code(ui::Error::native_failure);
        ui::init(ec);
        check(!ec, "init did not clear ec");
        ui::init(ec);
        check(ec == ui::make_error_code(ui::Error::already_initialized), "duplicate init ec");
        ui::Window ready("Session survived duplicate init");
        ui::shutdown();
        check(!ready.valid(), "init(ec) session retained a window");
        std::cout << "NinaUI integration OK\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
