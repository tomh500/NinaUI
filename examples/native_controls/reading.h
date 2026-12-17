#pragma once

#include <NinaUI>

#include <string>
#include <utility>
#include <vector>

namespace reading {
namespace ui = NinaUI;

/// @brief 把阅读记录的控件和它们之间的联动放在一起。父窗口由调用者持有。
struct ReadingForm {
    ui::Label title;
    ui::TextBox book;
    ui::ListBox genre;
    ui::ComboBox language;
    ui::RadioButton paper;
    ui::RadioButton digital;
    ui::CheckBox favorite;
    ui::Label percent;
    ui::Slider progress;
    ui::ProgressBar meter;
    ui::Button preview;
    ui::Label summary;

    /// @brief 创建原生控件。书籍类别、语言和初始进度在此选择。
    explicit ReadingForm(ui::Window& window)
        : title(window, "书名"), book(window, "小王子"),
          genre(window, choices({"文学", "历史", "科学", "艺术"})),
          language(window, choices({"中文版", "英文版", "双语版"})),
          paper(window, "纸质书"), digital(window, "电子书"), favorite(window, "加入收藏"),
          percent(window), progress(window), meter(window), preview(window, "预览记录"),
          summary(window, "调整阅读进度，然后点击预览。") {
        title.position(24, 26).size(64, 32);
        book.position(100, 20).size(396, 36);
        genre.position(24, 80).size(208, 128).value(0);
        language.position(256, 80).size(240, 36).value(0);

        // 同一窗口中使用相同 group 的单选框互斥。这里都使用默认组。
        paper.position(256, 132).size(112, 32).checked(true);
        digital.position(384, 132).size(112, 32);
        favorite.position(256, 176).size(240, 32);

        percent.position(24, 236).size(140, 32);
        progress.position(172, 228).size(324, 44).value(35);
        meter.position(24, 282).size(472, 20);
        preview.position(24, 326).size(472, 38);
        summary.position(24, 380).size(472, 32);

        // 程序赋值不会触发用户修改事件，先同步一次，再监听用户拖动。
        refresh_progress();
        progress.on_change([this] { refresh_progress(); });
        preview.on_click([this] { show_preview(); });
    }

    // 回调使用当前表单的地址。保持表单原位，控件和回调随表单一起释放。
    ReadingForm(const ReadingForm&) = delete;
    ReadingForm& operator=(const ReadingForm&) = delete;

private:
    static ui::WidgetOptions choices(std::vector<std::string> items) {
        ui::WidgetOptions options;
        options.items = std::move(items);
        return options;
    }

    void refresh_progress() {
        const int value = progress.value();
        percent.text("阅读进度  " + std::to_string(value) + "%");
        meter.value(value);
        if (preview_open) {
            show_preview();
        }
    }

    void show_preview() {
        preview_open = true;
        if (book.text().empty() || genre.value() < 0) {
            summary.text("请填写书名并选择类别。");
            return;
        }
        summary.text("《" + book.text() + "》  " + genre.text() + " · " + language.text() +
                     (paper.checked() ? " · 纸质书" : " · 电子书") +
                     " · " + std::to_string(progress.value()) + "%" +
                     (favorite.checked() ? " · 已收藏" : ""));
    }

    bool preview_open = false;
};
} // namespace reading
