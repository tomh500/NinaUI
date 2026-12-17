#include "../examples/native_controls/reading.h"
#include <nina/native.h>

#include <iostream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#else
#include <gtk/gtk.h>
#endif

namespace ui = NinaUI;

namespace {
void check(bool condition, const char* operation) {
    if (!condition) {
        throw std::runtime_error(operation);
    }
}

// 只在隐藏窗口中驱动本进程的原生滑块和按钮，无需移动用户的鼠标。
void slide(const ui::Slider& slider, int value) {
#ifdef _WIN32
    const auto track = static_cast<HWND>(ui::native::handle(slider));
    const auto parent = GetParent(track);
    // TBM_SETPOS 调整真实位置，却不会产生拖动通知。补发父窗口收到的滚动消息。
    SendMessageW(track, TBM_SETPOS, FALSE, value);
    SendMessageW(parent, WM_HSCROLL, MAKEWPARAM(TB_THUMBTRACK, value), reinterpret_cast<LPARAM>(track));
    SendMessageW(parent, WM_HSCROLL, TB_ENDTRACK, reinterpret_cast<LPARAM>(track));
#else
    // GTK 原生范围控件在数值变化后自动发出 value-changed。
    gtk_range_set_value(GTK_RANGE(ui::native::handle(slider)), value);
#endif
}

void click(const ui::Button& button) {
#ifdef _WIN32
    SendMessageW(static_cast<HWND>(ui::native::handle(button)), BM_CLICK, 0, 0);
#else
    g_signal_emit_by_name(ui::native::handle(button), "clicked");
#endif
}

void verify(const reading::ReadingForm& form, int value) {
    check(form.progress.value() == value, "slider value");
    check(ui::get_value(form.meter) == value, "progress bar");
    check(ui::get_text(form.percent) == "阅读进度  " + std::to_string(value) + "%", "percentage");
}

bool accepts_input(const ui::Slider& slider) {
#ifdef _WIN32
    return IsWindowEnabled(static_cast<HWND>(ui::native::handle(slider))) != FALSE;
#else
    return gtk_widget_is_sensitive(GTK_WIDGET(ui::native::handle(slider)));
#endif
}

void exercise() {
    ui::Application app;
    ui::Window window("阅读记录", {520, 432});
    reading::ReadingForm form(window);
    verify(form, 35);
    form.progress.enabled(false);
    check(!accepts_input(form.progress), "disable native slider");
    form.progress.value(40);
    check(form.meter.value() == 35 && form.percent.text() == "阅读进度  35%", "programmatic event");
    form.progress.enabled(true);
    check(accepts_input(form.progress), "enable native slider");

    slide(form.progress, 60);
    verify(form, 60);
    check(form.summary.text() == "调整阅读进度，然后点击预览。", "premature preview");
    click(form.preview);
    check(form.summary.text() == "《小王子》  文学 · 中文版 · 纸质书 · 60%", "60% preview");

    // 已打开的预览在下一次拖动中应与进度条同步，不用再次单击。
    form.language.value(2);
    form.digital.checked(true);
    form.favorite.checked(true);
    slide(form.progress, 100);
    verify(form, 100);
    check(form.summary.text() == "《小王子》  文学 · 双语版 · 电子书 · 100% · 已收藏", "100% preview");
    slide(form.progress, 0);
    verify(form, 0);
    check(form.summary.text() == "《小王子》  文学 · 双语版 · 电子书 · 0% · 已收藏", "0% preview");

    form.book.text("");
    slide(form.progress, 60);
    verify(form, 60);
    check(form.summary.text() == "请填写书名并选择类别。", "missing book");
    form.book.text("夏目漱石 🌿");
    form.genre.value(1);
    click(form.preview);
    check(form.summary.text() == "《夏目漱石 🌿》  历史 · 双语版 · 电子书 · 60% · 已收藏", "UTF-8 preview");

    window.destroy();
    check(!form.progress.valid() && !form.meter.valid() && !form.percent.valid() &&
          !form.preview.valid() && !form.summary.valid(), "destroyed form");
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
