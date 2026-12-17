#include <NinaUI>
#include "rating.h"

namespace ui = NinaUI;

int main() {
    ui::Application app;

    // 回调借用评分对象。先创建它，确保窗口关闭后才释放。
    tutorial::Rating rating;
    ui::WindowOptions options;
    options.title = "点击评分，再点清零";
    options.size = {360, 160};
    options.resizable = false;
    auto window = ui::create_window(options);
    rating.attach(window);
    ui::show(window);
    return app.run();
}
