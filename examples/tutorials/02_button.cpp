#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::Application app;
    ui::Window window("第一个按钮", {320, 96});
    ui::Button button(window, "点我打招呼");
    ui::column(window, {button}, {24, 10});
    window.show();

    // wait_event() 等待下一次交互，clicked() 判断这次点击来自哪个控件。
    while (app.wait_event()) {
        if (button.clicked()) {
            button.text("你好，NinaUI！");
        }
    }
}
