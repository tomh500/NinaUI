#include <NinaUI>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include "../src/windows/backend.h"
#else
#include "../src/linux/backend.h"
#endif

namespace ui = NinaUI;
using Backend = ui::GraphicsBackend;

namespace {
void check(bool condition, const char* operation) {
    if (!condition) {
        throw std::runtime_error(operation);
    }
}

// 只保留弱引用。检查点不得延长节点、绘图区或绘图会话的寿命。
struct Failure {
    bool armed = false;
    Backend backend = Backend::Auto;
    std::weak_ptr<ui::detail::Node> node;
    void* handle = nullptr;

    void inject(const ui::detail::Node& target, Backend requested) {
        if (!armed) {
            return;
        }
        armed = false;
        backend = requested;
        node = ui::detail::find(target.token);
        handle = target.handle;
        check(handle && !node.expired(), "expected a registered native window");
        throw ui::UIError(ui::Error::backend_unavailable, "injected backend initialization failure");
    }
};

Failure failure;
} // namespace

#ifdef _WIN32
namespace NinaUI::detail::graphics {
std::weak_ptr<void> observe_plus_session();
#else
namespace NinaUI::detail::platform {
#endif
void check_backend_commit(const Node& node, GraphicsBackend backend) {
    failure.inject(node, backend);
}
} // namespace

namespace {
template <class Operation>
void expect_unavailable(Operation operation) {
    try {
        operation();
    } catch (const ui::UIError& error) {
        if (error.code() == ui::make_error_code(ui::Error::backend_unavailable)) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected backend_unavailable");
}

void exercise(Backend requested) {
    ui::WindowOptions options;
    options.title = "绘图恢复";
    options.id = {930};
    options.backend = requested;
#ifndef _WIN32
    const auto initial_count = g_list_model_get_n_items(gtk_window_get_toplevels());
#endif
    const auto verify_cleanup = [&] {
        check(!failure.armed && failure.backend == requested, "requested backend was substituted");
        check(failure.node.expired() && !ui::exists(options.id), "retained window or id");
        check(!ui::detail::pending, "cleanup hid another failure");
#ifdef _WIN32
        check(!IsWindow(static_cast<HWND>(failure.handle)), "retained HWND");
#else
        check(g_list_model_get_n_items(gtk_window_get_toplevels()) == initial_count, "retained GtkWindow");
#endif
    };

    std::error_code ec;
    failure.armed = true;
    auto invalid = ui::create_window(options, ec);
    check(!invalid.valid() && ec == ui::make_error_code(ui::Error::backend_unavailable), "error code");
    verify_cleanup();
    failure.armed = true;
    expect_unavailable([&] { ui::Window window(options); });
    verify_cleanup();

    auto window = ui::create_window(options, ec);
    check(!ec && window.valid() && ui::exists(options.id), "recreate with same id");
    check(window.backend() == requested && window.title() == options.title, "recreated window");
    {
        // 切换失败应保留原会话和窗口。Linux 只有一个引擎，同样验证重复绑定的事务性。
        auto node = ui::detail::Access::node(window);
        const auto previous = node->backend;
        const auto handle = node->handle;
        const auto data = node->data.get();
        const auto drawing = node->drawing.get();
#ifdef _WIN32
        const auto next = requested == Backend::GDI ? Backend::GDIPlus : Backend::GDI;
#else
        const auto next = Backend::Cairo;
#endif
        failure.armed = true;
        expect_unavailable([&] { ui::set_backend(window, next); });
        check(!failure.armed && failure.backend == next && failure.node.lock() == node, "switch target");
        check(node->handle == handle && node->drawing.get() == drawing && node->data.get() == data,
              "lost original native resources");
        check(window.backend() == previous && window.title() == options.title, "old backend unavailable");
        ui::redraw(window);
        window.backend(next);
        check(window.backend() == next, "switch retry");
    }
    window.destroy();
    check(failure.node.expired() && !ui::exists(options.id), "window survived explicit destruction");
}
} // namespace

int main() {
    try {
#ifdef _WIN32
        using ui::detail::graphics::observe_plus_session;
        std::weak_ptr<void> first;
        {
            ui::Application session;
            ui::Window window("GDI+");
            ui::Button button(window, "复用");
            check(observe_plus_session().expired(), "pure GDI started GDI+");
            failure.armed = true;
            expect_unavailable([&] { window.backend(Backend::GDIPlus); });
            check(observe_plus_session().expired(), "failed setup retained GDI+");
            ui::set_drawing(button, ui::ButtonFace{});
            first = observe_plus_session();
            ui::clear_drawing(button);
            check(!first.expired(), "clearing a button stopped the active session");
            window.backend(Backend::GDIPlus);
            check(first.lock() == observe_plus_session().lock(), "different GDI+ sessions on one UI thread");
        }
        check(first.expired() && observe_plus_session().expired(), "shutdown retained GDI+");
#endif
        ui::Application app;
        for (auto backend : {Backend::GDI, Backend::GDIPlus, Backend::Direct2D, Backend::Cairo}) {
            if (ui::supports(backend)) {
                exercise(backend);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
