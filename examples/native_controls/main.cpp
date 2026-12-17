#include <NinaUI>
#include "reading.h"

namespace ui = NinaUI;

int main() {
    ui::Application app;
    ui::WindowOptions options;
    options.title = "阅读记录";
    options.size = {520, 432};
    options.resizable = false;
    ui::Window window(options);

    // reading.h 中的表单负责创建控件，并在滑块变化时同步进度和已打开的预览。
    reading::ReadingForm form(window);
    window.show();
    return app.run();
}
