#include <NinaUI>
#include <iostream>
#include <string_view>

namespace ui = NinaUI;

int main(int argc, char** argv) {
    const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
    std::error_code error;
    ui::init(error);
    if (error) {
        // 同一份代码可用于没有桌面会话的主机，或暂时还没有原生后端的平台。
        if (error == ui::make_error_code(ui::Error::backend_unavailable)) {
            std::cout << "backend_unavailable — 当前环境无可用界面，保留命令行输出。\n";
            return 0;
        }
        std::cerr << error.message() << '\n';
        return 1;
    }

    ui::Window window("NinaUI", {360, 128});
    ui::Label status(window, "原生界面已就绪");
    ui::Button close(window, "关闭");
    ui::column(window, {status, close});
    window.show();
    if (smoke) {
        ui::start_timer(150, [] { ui::quit(); });
    }
    while (ui::wait_event() && !close.clicked()) {
    }
    ui::shutdown();
    std::cout << "native_ui\n";
}
