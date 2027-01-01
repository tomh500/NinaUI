#include <nina/core/context.h>
#include <nina/core/encoding.h>
#include <type_traits>
#include <iostream>

namespace ui = NinaUI;
bool same_context(const std::error_category*, const void*);

static_assert(std::is_aggregate_v<ui::WidgetOptions>);
static_assert(!std::is_convertible_v<ui::Size, ui::Point>);
static_assert(!std::is_copy_constructible_v<ui::Canvas>);

bool encoding() {
    const auto utf8 = ui::to_utf8(u8"汉字 · 日本語 🙂 𠀀");
    const auto wide = ui::to_wide(utf8);
    if (wide != L"汉字 · 日本語 🙂 𠀀" || wide != ui::to_wide(u8"汉字 · 日本語 🙂 𠀀") ||
        ui::to_utf8(wide) != utf8 || ui::to_utf8(ui::to_utf16(utf8)) != utf8) {
        return false;
    }
    const std::string zeros("a\0b", 3);
    if (ui::to_utf8(ui::to_wide(zeros)) != zeros || !ui::to_wide(std::string_view{}).empty()) {
        return false;
    }
    for (const auto* invalid : {"\x80", "\xc0\x80", "\xed\xa0\x80", "\xf0\x9f", "\xf4\x90\x80\x80"}) {
        try {
            (void)ui::to_wide(invalid);
            return false;
        } catch (const ui::UIError& error) {
            if (error.code() != ui::make_error_code(ui::Error::invalid_argument)) { return false; }
        }
    }
    for (const auto invalid : {0xd800, 0xdfff, 0x110000}) {
        if (sizeof(wchar_t) == 2 && invalid > 0xffff) { continue; }
        try {
            (void)ui::to_utf8(std::wstring(1, static_cast<wchar_t>(invalid)));
            return false;
        } catch (const ui::UIError& error) {
            if (error.code() != ui::make_error_code(ui::Error::invalid_argument)) { return false; }
        }
    }
    return true;
}

int main() {
    if (!encoding()) { return 5; }
    if (!same_context(&ui::error_category(), &ui::detail::nodes)) {
        return 1;
    }
    ui::WidgetOptions options;
    if (!options.enabled || !options.visible || options.id.value || options.size.width <= 0) {
        return 2;
    }
    try {
        ui::detail::require_thread();
        return 3;
    } catch (const ui::UIError& error) {
        if (error.code() != ui::make_error_code(ui::Error::not_initialized)) {
            return 4;
        }
    }
    std::cout << "NinaUI C++ " << NINA_CXX_VERSION << '\n';
}
