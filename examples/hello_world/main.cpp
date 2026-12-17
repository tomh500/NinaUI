#include <NinaUI>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    ui::Application app;
    ui::Window window("你好，NinaUI！", {560, 340});
    window.show();
    if (argc > 1 && std::string_view(argv[1]) == "--smoke") {
        ui::start_timer(150, [&] { window.destroy(); });
    }
    return app.run();
}
