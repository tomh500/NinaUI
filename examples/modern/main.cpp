#include <NinaModern>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::Application app;
    ui::WindowOptions options;
    options.title = "NinaUI   ·   我的工作区";
    options.size = {500, 286};
    options.resizable = false;
    ui::Window window(options);
    auto file = ui::MenuBar(window).add_menu("文件");
    auto reset = file.add_item("还原");
    auto close = file.add_item("关闭");

    ui::TextBox name(window, "Nina");
    name.position(36, 108).size(428, 36);
    ui::Button cancel(window, "还原");
    ui::Button save(window, "保存更改");
    cancel.position(220, 214).size(108, 42);
    save.position(338, 214).size(130, 42).draggable(true);
    ui::modern::apply(cancel, ui::modern::Style::Standard);
    ui::modern::apply(save);

    std::string saved = name.text();
    window.on_paint([&](ui::Canvas& canvas) {
        canvas.fill_rect({{0, 0}, options.size}, ui::colors::white);
        canvas.font({"Sans", 23, true}).draw_text({{34, 27}, {420, 42}}, "工作区名称", {25, 32, 44});
        canvas.font({"Sans", 14}).draw_text({{35, 72}, {424, 30}},
                                             "输入新名称。也可以按住保存按钮，拖到窗口中的其他位置。", {78, 88, 102});
        canvas.fill_circle({42, 174}, 5, {15, 132, 94});
        canvas.draw_text({{56, 162}, {400, 25}}, "已保存   " + saved, {51, 82, 75});
    });
    window.show();
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        ui::start_timer(350, [&] { app.quit(); });
    }
    while (app.wait_event()) {
        if (close.clicked()) {
            break;
        }
        if (save.clicked()) {
            saved = name.text();
            window.redraw();
        }
        if (cancel.clicked() || reset.clicked()) {
            name.text(saved);
            save.position(338, 214);
        }
        save.enabled(!name.text().empty());
    }
}
