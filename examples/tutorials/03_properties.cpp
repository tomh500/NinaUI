#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::Application app;
    ui::Window window("编辑便签", {380, 140});
    ui::TextBox note(window, "周六去图书馆");
    ui::Button lock(window, "锁定便签");

    // 设置属性会返回控件引用，可以继续设置下一个属性。
    note.position(24, 22).size(332, 36);
    lock.position(24, 78).size(138, 38);
    window.show();

    while (app.wait_event()) {
        if (lock.clicked()) {
            // 无参数时读取属性，有参数时修改属性。
            note.enabled(!note.enabled());
            lock.text(note.enabled() ? "锁定便签" : "继续编辑");
        }
    }
}
