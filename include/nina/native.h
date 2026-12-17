#pragma once

#include "../NinaUI.h"

namespace NinaUI::native {
/// @brief 借用窗口原生指针。仅在 UI 线程且窗口有效时使用，不取得所有权。
inline void* handle(const Window& window) {
    return detail::Access::node(window)->handle;
}

/// @brief 借用原生控件指针。销毁或失效后禁止继续使用。
inline void* handle(const Widget& widget) {
    return detail::Access::node(widget)->handle;
}
} // namespace NinaUI::native
