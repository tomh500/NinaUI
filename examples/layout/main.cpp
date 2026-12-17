#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::init();
    ui::WindowOptions form{"随手记", {520, 340}};
    form.scrollable = true;
    auto window = ui::create_window(form);
    auto title = ui::create_text_box(window, "今天的计划");
    auto rename = ui::create_button(window, "更新标题");
    ui::WidgetOptions options;
    options.multiline = true;
    options.text = "在这里写下想法。拖动窗口边缘，观察编辑区的大小。";
    auto editor = ui::create_text_box(window, options);
    auto copy = ui::create_button(window, "复制正文");
    auto clear = ui::create_button(window, "清空正文");
    auto status = ui::create_label(window, "内容仅保留在当前窗口中");

    ui::column(window, {
        ui::row({title, ui::fixed(rename, 112)}),
        ui::stretch(editor, 1, 80),
        ui::grid(2, {copy, clear}),
        status
    });
    ui::show(window);
    while (ui::wait_event()) {
        if (ui::clicked(rename)) {
            ui::set_title(window, ui::get_text(title));
        }
        if (ui::clicked(copy)) {
            ui::set_clipboard(ui::get_text(editor));
            ui::set_text(status, "正文已复制到剪贴板");
        }
        if (ui::clicked(clear)) {
            ui::set_text(editor, "");
            ui::set_text(status, "正文已清空");
        }
    }
    ui::shutdown();
}
