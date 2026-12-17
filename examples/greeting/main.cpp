#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::init();
    auto window = ui::create_window("我的第一个应用", {360, 180});
    auto name = ui::create_text_box(window, "Nina");
    auto greet = ui::create_button(window, "打个招呼");
    auto result = ui::create_label(window, "请输入名字");
    ui::column(window, {name, greet, result});
    ui::show(window);

    while (ui::wait_event()) {
        if (ui::clicked(greet)) {
            ui::set_text(result, "你好，" + ui::get_text(name) + "！");
        }
    }
    ui::shutdown();
}
