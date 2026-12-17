#include <NinaUI>
#include <string>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char* argv[]) {
    ui::Application app;
    ui::Window window("拖动按钮和标签", {520, 320});
    ui::Label hint(window, "按住拖动，单击按钮计数，单击标签复位。");
    hint.position(20, 20).size(480, 36);

    // 拖动改变原生控件的位置。交给自动布局时，下次布局会重新安排它们。
    ui::Button button(window, "已点击 0 次");
    ui::Label reset(window, "复位");
    button.position(60, 100).size(180, 44).draggable(true);
    reset.position(320, 110).size(100, 36).draggable(true);
    window.show();
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        ui::start_timer(100, [&] { app.quit(); });
    }

    unsigned count = 0;
    while (app.wait_event()) {
        if (button.clicked()) {
            ++count;
        } else if (reset.clicked()) {
            button.position(60, 100);
            reset.position(320, 110);
            count = 0;
        }
        button.text("已点击 " + std::to_string(count) + " 次");
    }
}
