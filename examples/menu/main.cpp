#include <NinaUI>
#include <string>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::Application app;
    ui::Window window("便笺", {460, 300});
    ui::MenuBar bar(window);
    auto file = bar.add_menu("文件");
    auto drafts = file.add_menu("插入模板");
    auto todo = drafts.add_item("待办事项");
    auto close = file.add_item("关闭");
    auto clear = bar.add_menu("编辑").add_item("清空");

    ui::WidgetOptions options;
    options.multiline = true;
    options.size.height = 218;
    ui::TextBox note(window, options);
    ui::Label hint(window, "从「文件」插入模板，或在下方输入便笺。");
    ui::column(window, {hint, note});
    clear.enabled(false);
    window.show();

    if (argc > 1 && std::string(argv[1]) == "--smoke") {
        ui::start_timer(160, [&] { app.quit(); });
    }
    while (app.wait_event()) {
        if (close.clicked()) {
            break;
        }
        if (todo.clicked()) {
            note.text(note.text() + "□ 待办事项\n");
        }
        if (clear.clicked()) {
            note.text("");
        }
        clear.enabled(!note.text().empty());
    }
}
