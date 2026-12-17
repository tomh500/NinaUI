#include <NinaUI>
#include <string>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char* argv[]) {
    ui::Application app;
    ui::WindowOptions options;
    options.title = "点击计数器";
    options.size = {320, 168};
    ui::Window window(options);

    ui::WidgetOptions label;
    label.text = "已点击 0 次";
    ui::Label result(window, label);

    // 创建时读取配置，之后修改配置不会影响已创建的按钮。
    ui::ButtonOptions button;
    button.text = "加一";
    ui::Button add(window, button);
    button.text = "重置";
    ui::Button reset(window, button);

    ui::ColumnOptions layout;
    layout.margin = 24;
    layout.gap = 12;
    ui::column(window, {result, add, reset}, layout);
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
