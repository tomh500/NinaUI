#include <NinaUI>

namespace ui = NinaUI;

int main() {
    // 先创建应用，再创建窗口。离开 main 时，局部对象按相反顺序释放。
    ui::Application app;
    ui::Window window("我的第一个窗口", {480, 300});
    window.show();

    // 事件循环等待系统消息。关闭最后一个窗口后，run() 返回退出码。
    return app.run();
}
