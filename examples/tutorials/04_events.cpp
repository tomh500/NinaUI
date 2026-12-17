#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::Application app;
    ui::Window window("制作姓名牌", {360, 164});
    ui::Label preview(window, "请输入姓名");
    ui::TextBox name(window);
    ui::Button clear(window, "清空");
    ui::column(window, {name, preview, clear}, {20, 12});

    // [&name, &preview] 让回调引用这两个局部对象。它们在 run() 期间都有效。
    auto refresh = [&name, &preview] {
        const auto text = name.text();
        preview.text(text.empty() ? "请输入姓名" : "欢迎你，" + text);
    };
    name.on_change(refresh);
    clear.on_click([&name, refresh] {
        name.text("");
        // 程序设置文本不会触发用户编辑事件，所以这里主动更新预览。
        refresh();
    });

    window.show();
    return app.run();
}
