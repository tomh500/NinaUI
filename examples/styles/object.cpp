#include <NinaUI>
#include <string>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char* argv[]) {
    ui::Application app;
    ui::Window window("点击计数器", {320, 168});
    ui::Label result(window, "已点击 0 次");
    ui::Button add(window, "加一");
    ui::Button reset(window, "重置");
    ui::column(window, {result, add, reset}, {24, 12});
    window.show();

    // 自动测试只验证启动和退出，正常运行时等待用户点击。
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        app.quit();
    }

    unsigned count = 0;
    while (app.wait_event()) {
        if (add.clicked()) {
            ++count;
        } else if (reset.clicked()) {
            count = 0;
        }
        result.text("已点击 " + std::to_string(count) + " 次");
    }
}
