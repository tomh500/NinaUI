#include <NinaUI>
#include <nina/native.h>
#include <windows.h>
#include <shlwapi.h>
#include <iostream>

int main() {
    NinaUI::Application app;
    NinaUI::Window window("Common Controls");
    NinaUI::ProgressBar progress(window);
    // 同一进程可装入多个 comctl32 版本。查询真正注册此进度条窗口类的模块。
    const auto handle = static_cast<HWND>(NinaUI::native::handle(progress));
    const auto module = reinterpret_cast<HMODULE>(GetClassLongPtrW(handle, GCLP_HMODULE));
    if (!module) {
        return 1;
    }
    const auto version = reinterpret_cast<DLLGETVERSIONPROC>(GetProcAddress(module, "DllGetVersion"));
    DLLVERSIONINFO info{};
    info.cbSize = sizeof(info);
    if (!version || FAILED(version(&info))) {
        return 2;
    }
    std::cout << "Common Controls " << info.dwMajorVersion << '.' << info.dwMinorVersion << '\n';
    return info.dwMajorVersion >= 6 ? 0 : 3;
}
