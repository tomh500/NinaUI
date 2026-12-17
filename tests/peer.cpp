#include <nina/core/context.h>

bool same_context(const std::error_category* category, const void* registry) {
    return category == &NinaUI::error_category() && registry == &NinaUI::detail::nodes;
}
