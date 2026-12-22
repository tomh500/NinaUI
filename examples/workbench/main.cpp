#include <NinaUI>
#include <string>
#include <vector>

namespace ui = NinaUI;

int main() {
    ui::init();
    try {
        // 所有包装对象先于 shutdown 离开作用域，回调只借用本作用域中的对象。
        {
            ui::WindowOptions window_options;
            window_options.title = "NinaUI 工作台 · 配置与文件索引";
            window_options.size = {1120, 780};
            window_options.resizable = false;
            auto window = ui::create_window(window_options);

            ui::WidgetOptions toolbar_options;
            toolbar_options.position = {16, 12};
            toolbar_options.size = {1088, 38};
            toolbar_options.items = {"配置总览", "编辑工作区", "文件索引", "关闭"};
            auto toolbar = ui::create_toolbar(window, toolbar_options);
            ui::WidgetOptions status_options;
            status_options.position = {16, 742};
            status_options.size = {1088, 26};
            status_options.text = "示例工作区已就绪，配置仅保存在本次会话中。";
            auto status = ui::create_status_bar(window, status_options);

            ui::WidgetOptions tab_options;
            tab_options.position = {16, 62};
            tab_options.size = {1088, 36};
            auto tabs = ui::create_tab_view(window, {"配置总览", "编辑工作区", "文件索引"}, tab_options);
            auto overview = ui::create_panel(window, {{16, 104}, {1088, 624}});
            auto editor = ui::create_panel(window, {{16, 104}, {1088, 624}});
            auto index = ui::create_panel(window, {{16, 104}, {1088, 624}});
            ui::set_page(tabs, 0, ui::get_content(overview));
            ui::set_page(tabs, 1, ui::get_content(editor));
            ui::set_page(tabs, 2, ui::get_content(index));

            ui::SplitterOptions split_options;
            split_options.bounds = {{0, 0}, {1088, 624}};
            split_options.position = 260;
            split_options.minimum_first = 220;
            split_options.minimum_second = 760;
            auto split = ui::create_splitter(ui::get_content(overview), split_options);
            auto tree_title = ui::create_label(ui::get_first(split), "工作区目录");
            ui::set_position(tree_title, {12, 14});
            ui::set_size(tree_title, {196, 30});
            auto tree = ui::create_tree_view(ui::get_first(split), {
                {"示例工作区", -1}, {"配置", 0}, {"工作区设置", 1},
                {"编辑器设置", 1}, {"文件", 0}, {"文档", 4}, {"素材", 4}
            });
            ui::set_position(tree, {12, 56});
            ui::set_size(tree, {196, 550});
            auto table_title = ui::create_label(ui::get_second(split), "当前配置 · 示例路径");
            ui::set_position(table_title, {16, 14});
            ui::set_size(table_title, {720, 30});
            auto table = ui::create_table_view(ui::get_second(split), {
                {"项目", 160}, {"值或示例路径", 390}, {"类别", 140}
            }, {
                {"工作区名称", "Nina Workspace", "配置"},
                {"自动保存", "开启", "配置"},
                {"历史记录上限", "50", "配置"},
                {"工作区设置", "workspace/config/settings.json", "示例路径"},
                {"编辑器设置", "workspace/config/editor.json", "示例路径"},
                {"使用说明", "workspace/docs/guide.txt", "示例路径"},
                {"图标目录", "workspace/assets/icons", "示例路径"}
            });
            ui::set_position(table, {16, 56});
            ui::set_size(table, {728, 480});
            auto table_hint = ui::create_label(ui::get_second(split), "拖动分隔栏调整目录宽度。右键表格可复制选中内容。");
            ui::set_position(table_hint, {16, 552});
            ui::set_size(table_hint, {728, 48});
            auto context = ui::create_context_menu(table);
            ui::add_item(context, "复制选中内容", [&] {
                const auto selected = ui::get_selection(table);
                const auto rows = ui::get_rows(table);
                if (selected >= 0 && selected < static_cast<int>(rows.size())) {
                    ui::set_clipboard(rows[selected][1]);
                    ui::set_text(status, "已复制 " + rows[selected][0]);
                }
            });
            ui::add_item(context, "取消选择", [&] { ui::set_selection(table, -1); });
            ui::on_change(tree, [&] {
                const auto selected = ui::get_selection(tree);
                const auto items = ui::get_items(tree);
                if (selected >= 0 && selected < static_cast<int>(items.size())) {
                    ui::set_text(status, "当前目录 " + items[selected].text);
                }
            });
            ui::on_change(table, [&] {
                const auto selected = ui::get_selection(table);
                const auto rows = ui::get_rows(table);
                if (selected >= 0 && selected < static_cast<int>(rows.size())) {
                    ui::set_text(status, rows[selected][0] + " · " + rows[selected][1]);
                }
            });

            auto settings = ui::create_panel(ui::get_content(editor), {{0, 0}, {550, 624}});
            auto notes = ui::create_panel(ui::get_content(editor), {{566, 0}, {522, 624}});
            auto autosave_label = ui::create_label(ui::get_content(settings), "自动保存配置");
            ui::set_position(autosave_label, {20, 18});
            ui::set_size(autosave_label, {260, 28});
            ui::WidgetOptions switch_options;
            switch_options.text = "自动保存";
            switch_options.position = {330, 16};
            switch_options.size = {140, 32};
            auto autosave = ui::create_switch(ui::get_content(settings), switch_options);
            ui::set_checked(autosave, true);
            ui::set_tooltip(autosave, "控制本示例内存配置中的自动保存标记。");
            auto history_label = ui::create_label(ui::get_content(settings), "历史记录上限");
            ui::set_position(history_label, {20, 70});
            ui::set_size(history_label, {260, 28});
            ui::WidgetOptions number_options;
            number_options.position = {330, 64};
            number_options.size = {140, 36};
            number_options.minimum = 1;
            number_options.maximum = 1000;
            auto history = ui::create_number_box(ui::get_content(settings), number_options);
            ui::set_value(history, 50);
            ui::set_tooltip(history, "允许范围为 1 到 1000，可输入数字或使用步进按钮。");
            auto name_label = ui::create_label(ui::get_content(settings), "工作区名称");
            ui::set_position(name_label, {20, 116});
            ui::set_size(name_label, {450, 28});
            auto name = ui::create_text_box(ui::get_content(settings), "Nina Workspace");
            ui::set_position(name, {20, 152});
            ui::set_size(name, {450, 36});
            auto apply = ui::create_button(ui::get_content(settings), "应用到本次会话");
            ui::set_position(apply, {20, 208});
            ui::set_size(apply, {200, 38});
            auto color_button = ui::create_button(ui::get_content(settings), "选择标签颜色");
            ui::set_position(color_button, {238, 208});
            ui::set_size(color_button, {232, 38});
            auto date_label = ui::create_label(ui::get_content(settings), "计划日期");
            ui::set_position(date_label, {20, 264});
            ui::set_size(date_label, {450, 28});
            ui::WidgetOptions date_options;
            date_options.position = {20, 302};
            date_options.size = {450, 292};
            auto date = ui::create_date_picker(ui::get_content(settings), date_options);
            ui::set_value(date, 20261221);
            auto notes_title = ui::create_label(ui::get_content(notes), "工作区说明");
            ui::set_position(notes_title, {16, 18});
            ui::set_size(notes_title, {490, 30});
            ui::WidgetOptions notes_options;
            notes_options.position = {16, 60};
            notes_options.size = {490, 450};
            notes_options.text = "工作区说明\n\n在左侧编辑配置并应用到本次会话。\n\n"
                                 "目录和文件名用于演示表格与索引。\n"
                                 "可在这里编辑文字，原生控件保留选择和撤销能力。";
            auto rich = ui::create_rich_text(ui::get_content(notes), notes_options);
            ui::TextSpan heading;
            heading.length = std::string("工作区说明").size();
            heading.foreground = {24, 92, 170};
            heading.bold = true;
            ui::apply_style(rich, heading);
            auto notes_hint = ui::create_label(ui::get_content(notes), "标题颜色可通过左侧按钮调整。");
            ui::set_position(notes_hint, {16, 530});
            ui::set_size(notes_hint, {490, 48});
            ui::on_click(apply, [&] {
                try {
                    auto rows = ui::get_rows(table);
                    rows[0][1] = ui::get_text(name);
                    rows[1][1] = ui::get_checked(autosave) ? "开启" : "关闭";
                    rows[2][1] = std::to_string(ui::get_value(history));
                    ui::set_rows(table, std::move(rows));
                    ui::set_text(status, "配置已应用到本次会话，计划日期 " + std::to_string(ui::get_value(date)));
                } catch (const ui::UIError&) {
                    ui::set_text(status, "请输入范围内的完整整数后再应用配置。");
                }
            });
            ui::on_click(color_button, [&] {
                if (auto chosen = ui::choose_color(window, heading.foreground)) {
                    if (ui::valid(rich)) {
                        heading.foreground = *chosen;
                        const auto text = ui::get_text(rich);
                        heading.length = text.find('\n');
                        if (heading.length == std::string::npos) {
                            heading.length = text.size();
                        }
                        if (heading.length > 0) {
                            ui::apply_style(rich, heading);
                            ui::set_text(status, "已更新说明标题颜色。");
                        }
                    }
                }
            });

            auto index_title = ui::create_label(ui::get_content(index), "文件索引 · 示例路径");
            ui::set_position(index_title, {20, 18});
            ui::set_size(index_title, {1000, 30});
            ui::WidgetOptions list_options;
            list_options.position = {20, 64};
            list_options.size = {1048, 488};
            list_options.items = {"workspace/config/settings.json", "workspace/config/editor.json",
                "workspace/docs/guide.txt", "workspace/docs/changelog.txt", "workspace/assets/icons/folder.png",
                "workspace/assets/icons/document.png", "workspace/templates/note.txt", "workspace/cache/index.db"};
            auto files = ui::create_virtual_list(ui::get_content(index), list_options);
            ui::set_tooltip(files, "列表使用原生虚拟化行视图，选择后可在状态栏查看完整路径。");
            auto index_hint = ui::create_label(ui::get_content(index), "选择条目查看路径。此页展示示例数据。");
            ui::set_position(index_hint, {20, 570});
            ui::set_size(index_hint, {1048, 32});
            ui::on_change(files, [&] {
                const auto selected = ui::get_value(files);
                const auto paths = ui::get_items(files);
                if (selected >= 0 && selected < static_cast<int>(paths.size())) {
                    ui::set_text(status, paths[selected]);
                }
            });
            ui::on_item_click(toolbar, [&](int command) {
                if (command >= 0 && command < 3) {
                    ui::set_selection(tabs, command);
                } else if (command == 3) {
                    ui::quit();
                }
            });
            ui::show(window);
            ui::run();
        }
        ui::shutdown();
    } catch (...) {
        ui::shutdown();
        throw;
    }
}
