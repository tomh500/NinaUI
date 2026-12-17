#include <NinaUI>
#include <nina/native.h>
#include <iostream>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <cstring>
#else
#include "gtk_drop.h"
#endif

namespace ui = NinaUI;

namespace {
using Paths = std::vector<std::string>;

void check(bool value, const char* reason) {
    if (!value) {
        throw std::runtime_error(reason);
    }
}

#ifdef _WIN32
const Paths sample{R"(C:\资料\我的 文件.txt)", R"(C:\日本語\绿色 🌱.png)"};
const Paths another{"C:\\" + std::string(180, 'a') + "\\" + std::string(180, 'b') + ".txt"};

void deliver_raw(ui::Window& window, const std::wstring& names) {
    const auto handle = static_cast<HWND>(ui::native::handle(window));
    check(((GetWindowLongPtrW(handle, GWL_EXSTYLE) & WS_EX_ACCEPTFILES) != 0) == window.file_drop(),
          "unexpected WS_EX_ACCEPTFILES");
    // 用合成的系统文件清单走窗口原生入口。不打开磁盘文件，不接触用户剪贴板。
    const auto bytes = names.size() * sizeof(wchar_t);
    auto memory = GlobalAlloc(GHND, sizeof(DROPFILES) + bytes);
    check(memory != nullptr, "drop allocation");
    auto* data = static_cast<DROPFILES*>(GlobalLock(memory));
    if (!data) {
        GlobalFree(memory);
        throw std::runtime_error("drop lock");
    }
    data->pFiles = sizeof(DROPFILES);
    data->fWide = TRUE;
    std::memcpy(data + 1, names.data(), bytes);
    GlobalUnlock(memory);
    SendMessageW(handle, WM_DROPFILES, reinterpret_cast<WPARAM>(memory), 0);
}

void deliver_drop(ui::Window& window, const Paths& paths) {
    std::wstring names;
    for (const auto& path : paths) {
        const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
        check(count > 0, "invalid test path");
        const auto start = names.size();
        names.resize(start + count);
        check(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, names.data() + start,
                                  count) == count, "test path conversion");
    }
    names.push_back(0);
    if (paths.empty()) {
        names.push_back(0);
    }
    deliver_raw(window, names);
}
#else
const Paths sample{"/tmp/资料/我的 文件.txt", "/tmp/日本語/绿色 🌱.png"};
const Paths another{"/tmp/" + std::string(180, 'a') + "/" + std::string(180, 'b') + ".txt"};
#endif

void callbacks(ui::Application& app) {
    ui::Window window("投放");
    check(!ui::get_file_drop(window), "file drops enabled by default");
    int count = 0;
    auto receive = [&](const Paths& paths) {
        check(paths == sample, "partial batch or path conversion");
        ++count;
    };
    ui::on_drop_files(window, receive);
    check(window.file_drop(), "register callback");
    ui::set_file_drop(window, true);
    deliver_drop(window, {});
    window.enabled(false);
    deliver_drop(window, sample);
    window.enabled(true);
    check(count == 0, "disabled delivery");
#ifdef _WIN32
    // 第二条路径包含无法单独转为 UTF-8 的高代理项，第一条也不应部分投递。
    constexpr wchar_t malformed[] = L"C:\\ok.txt\0C:\\bad\xd800.txt\0";
    deliver_raw(window, std::wstring(malformed, sizeof(malformed) / sizeof(wchar_t)));
    check(!ui::detail::pending && count == 0, "malformed UTF-16 batch");
#else
    check(!deliver_gtk_drop(window, {sample.front(), "https://example.invalid/remote"}), "remote file");
    check(!deliver_gtk_drop(window, {sample.front(), "/tmp/\xff"}), "invalid filename");
    auto stale = file_target(window);
#endif
    window.file_drop(false);
    deliver_drop(window, sample);
    ui::set_file_drop(window, true);
#ifndef _WIN32
    check(!emit_gtk_drop(stale.get(), sample), "stale GTK target");
#endif
    deliver_drop(window, sample);
    check(count == 1, "missing or duplicated drop");
    window.on_drop_files([&](const Paths& paths) {
        window.on_drop_files({});
        check(paths == sample, "batch outlived subscription");
        ++count;
    });
    deliver_drop(window, sample);
    deliver_drop(window, sample);
    check(count == 2 && !window.file_drop(), "unregister inside callback");

    struct DropError {};
    window.on_drop_files([](const Paths&) { throw DropError{}; });
    deliver_drop(window, sample);
    try {
        app.run();
        throw std::runtime_error("lost exception");
    } catch (const DropError&) {
    }
    window.on_drop_files([&](const Paths& paths) {
        window.destroy();
        check(paths == sample, "drop payload destroyed with window");
        ++count;
    });
    deliver_drop(window, sample);
    check(count == 3 && !window.valid(), "window destruction during drop");
}

void queued(ui::Application& app) {
    auto first = ui::create_window("窗口一");
    ui::set_file_drop(first, true);
    auto window = std::move(first);
    auto other = ui::create_window("窗口二");
    int calls = 0;
    other.on_drop_files([&](const Paths&) { ++calls; });
    auto timer = ui::start_timer(10, [&, sent = false]() mutable {
        if (sent) {
            throw std::runtime_error("drop event timeout");
        }
        sent = true;
        deliver_drop(window, sample);
        deliver_drop(other, another);
        deliver_drop(window, another);
    });
    check(app.wait_event() && ui::dropped_files(window) == sample, "first batch");
    check(first.dropped_files().empty() && other.dropped_files().empty(), "wrong window");
    auto saved = window.dropped_files();
    check(app.wait_event() && other.dropped_files() == another && window.dropped_files().empty(),
          "separate windows or long path");
    check(calls == 1 && app.wait_event() && window.dropped_files() == another, "last batch");
    ui::stop_timer(timer);
    check(saved == sample, "previous result changed");
    window.destroy();
    check(window.dropped_files().empty(), "stale batch after close");
    auto id = other.id();
    deliver_drop(other, sample);
    other.destroy();
    ui::WindowOptions options;
    options.id = id;
    ui::Window replacement(options);
    replacement.file_drop(true);
    auto next = ui::start_timer(10, [&] { deliver_drop(replacement, another); });
    check(app.wait_event() && replacement.dropped_files() == another, "reused ID received stale paths");
    ui::stop_timer(next);
}
} // namespace

int main() {
    try {
        ui::Application app;
        callbacks(app);
        queued(app);
        check(!ui::detail::pending && ui::detail::nodes.empty(), "leaked drop state");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
