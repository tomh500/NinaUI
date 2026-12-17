#include <NinaUI>
#include <string>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char* argv[]) {
    ui::init();
    auto window = ui::create_window("点击计数器", {320, 168});
    auto result = ui::create_label(window, "已点击 0 次");
    auto add = ui::create_button(window, "加一");
    auto reset = ui::create_button(window, "重置");
    ui::column(window, {result, add, reset}, {24, 12});
    ui::show(window);

    // 自动测试只验证启动和退出，正常运行时等待用户点击。
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        ui::quit();
    }

    unsigned count = 0;
    while (ui::wait_event()) {
        if (ui::clicked(add)) {
            ++count;
        } else if (ui::clicked(reset)) {
            count = 0;
        }
        ui::set_text(result, "已点击 " + std::to_string(count) + " 次");
    }
    ui::shutdown();
}
