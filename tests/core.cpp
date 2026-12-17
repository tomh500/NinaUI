#include <nina/core/context.h>
#include <type_traits>
#include <iostream>

namespace ui = NinaUI;
bool same_context(const std::error_category*, const void*);

static_assert(std::is_aggregate_v<ui::WidgetOptions>);
static_assert(!std::is_convertible_v<ui::Size, ui::Point>);
static_assert(!std::is_copy_constructible_v<ui::Canvas>);

int main() {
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
