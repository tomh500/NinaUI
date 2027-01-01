#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <NinaUI.h>
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <algorithm>
#include <climits>

namespace NinaUI::detail::platform {
struct DpiApi {
    HMODULE user = GetModuleHandleW(L"user32.dll");
    decltype(&SetThreadDpiAwarenessContext) set_thread =
        reinterpret_cast<decltype(set_thread)>(GetProcAddress(user, "SetThreadDpiAwarenessContext"));
    decltype(&GetDpiForWindow) get_dpi =
        reinterpret_cast<decltype(get_dpi)>(GetProcAddress(user, "GetDpiForWindow"));
    decltype(&AdjustWindowRectExForDpi) adjust =
        reinterpret_cast<decltype(adjust)>(GetProcAddress(user, "AdjustWindowRectExForDpi"));
    decltype(&SystemParametersInfoForDpi) metrics =
        reinterpret_cast<decltype(metrics)>(GetProcAddress(user, "SystemParametersInfoForDpi"));
    DPI_AWARENESS_CONTEXT previous = nullptr;
};

inline thread_local DpiApi dpi_api;

std::wstring wide(const std::string& text);
std::string utf8(const std::wstring& text);
HWND hwnd(const Node& node);
unsigned window_dpi(HWND window);
int physical(int value, unsigned dpi);
int logical(int value, unsigned dpi);
void apply_font(Node& node, unsigned dpi);
void apply_control_theme(Node& node, bool enabled);
LRESULT control_color(Node& window, HDC dc, HWND child);
LRESULT control_paint_message(Node& node, UINT msg, WPARAM first, LPARAM second);
void validate_control_bounds(const Node& child, Rect bounds, unsigned dpi);
void position_control(Node& node, Rect bounds, unsigned dpi, bool scrolling = false);
void scroll_message(Node& window, UINT message, WPARAM first);
void route_control(std::uint64_t parent, HWND window, UINT msg, WPARAM first);
bool draw_combo_item(std::uint64_t parent, const DRAWITEMSTRUCT& item);
void create_control(Node& node, const std::string& text);
LRESULT view_notification(Node& parent, LPARAM notification);
LRESULT chrome_message(Node& node, UINT message, WPARAM first, LPARAM second, bool& handled);
void receive_files(Node& node, WPARAM data);
bool navigate_tab(MSG& message, bool control, bool alt);
LRESULT button_message(Node& node, UINT msg, WPARAM first, LPARAM second);
void release_auxiliary();
void prepare_frames();
} // namespace NinaUI::detail::platform

namespace NinaUI::detail::graphics {
std::wstring font_family(const FontOptions& font);
void select_backend(Node& node, GraphicsBackend requested);
void release_gdiplus() noexcept;
void draw_input_border(HDC dc, const RECT& bounds, int radius, Color edge, bool focused);
void render(Node& node, HDC dc, unsigned dpi, Point offset = {});
void render_buffered(Node& node, HDC target, const RECT* update = nullptr);
} // namespace NinaUI::detail::graphics
