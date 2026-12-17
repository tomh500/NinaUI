#include <NinaUI>

namespace ui = NinaUI;

int main() {
    ui::Application app;
    // 兼容层检测编译器是否支持 C++20 指定初始化。成员须按声明顺序填写。
#if NINA_HAS_DESIGNATED_INITIALIZERS
    ui::WindowOptions options{
        .title = "随手记",
        .size = {400, 260},
        .resizable = false
    };
#else
    // C++17 中先保留各成员的默认值，再为需要修改的成员赋值。
    ui::WindowOptions options;
    options.title = "随手记";
    options.size = {400, 260};
    options.resizable = false;
#endif
    ui::Window window(options);
    ui::WidgetOptions editor;
    editor.position = {20, 20};
    editor.size = {360, 164};
    editor.multiline = true;
    editor.text = "今天学到了什么？\n";
    ui::TextBox note(window, editor);

    ui::Button copy(window, "复制到剪贴板");
    copy.position(20, 200).size(160, 40);
    copy.on_click([&note] { ui::set_clipboard(note.text()); });
    window.show();
    return app.run();
}
