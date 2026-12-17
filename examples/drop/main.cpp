#include <NinaUI>
#include <string>

namespace ui = NinaUI;

int main() {
    ui::init();
    auto window = ui::create_window("文件清单", {560, 340});
    auto hint = ui::create_label(window, "从文件管理器拖入文件，只显示路径");
    ui::WidgetOptions options;
    options.multiline = true;
    auto list = ui::create_text_box(window, options);
    auto clear = ui::create_button(window, "清空清单");
    ui::column(window, {hint, ui::stretch(list, 1, 80), clear});
    ui::set_file_drop(window, true);
    ui::show(window);

    while (ui::wait_event()) {
        auto paths = ui::dropped_files(window);
        if (!paths.empty()) {
            std::string text;
            for (const auto& path : paths) {
                if (!text.empty()) {
                    text += '\n';
                }
                text += path;
            }
            ui::set_text(list, text);
            ui::set_text(hint, "本次收到 " + std::to_string(paths.size()) + " 条路径");
        }
        if (ui::clicked(clear)) {
            ui::set_text(list, "");
            ui::set_text(hint, "清单已清空，可以继续拖入文件");
        }
    }
    ui::shutdown();
}
