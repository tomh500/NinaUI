#include "backend.h"

#include <windowsx.h>

namespace NinaUI::detail::platform {
namespace {

struct DragState {
    bool tracking = false;
    bool moved = false;
    Point anchor{};
    unsigned dpi = 96;
};

void cancel_drag(HWND window, DragState& state) {
    if (!state.tracking) {
        return;
    }
    state.tracking = false;
    if (GetCapture() == window) {
        // BUTTON 在 WM_CAPTURECHANGED 中自行取消原有按下状态，不再产生 BN_CLICKED。
        ReleaseCapture();
    }
}

void update_drag(Node& node, DragState& state, LPARAM location) {
    const auto parent = require(node.parent);
    const auto window = hwnd(node);
    const auto dpi = window_dpi(window);
    POINT cursor{GET_X_LPARAM(location), GET_Y_LPARAM(location)};
    // 同一 DPI 保留精确像素偏移，避免先后转换两次造成跳动。
    const int anchor_x = MulDiv(state.anchor.x, dpi, state.dpi);
    const int anchor_y = MulDiv(state.anchor.y, dpi, state.dpi);
    if (!state.moved) {
        const auto dx = cursor.x - anchor_x;
        const auto dy = cursor.y - anchor_y;
        if (std::abs(dx) < GetSystemMetrics(SM_CXDRAG) && std::abs(dy) < GetSystemMetrics(SM_CYDRAG)) {
            return;
        }
        state.moved = true;
    }

    // 消息坐标相对于已移动的子窗口。每次按实际 HWND 换算到父窗口，只减去一次抓取点。
    if (!ClientToScreen(window, &cursor) || !ScreenToClient(hwnd(*parent), &cursor)) {
        throw UIError(Error::native_failure, "drag coordinates");
    }
    auto bounds = node.bounds;
    const int right = (std::max)(0, parent->bounds.size.width - bounds.size.width);
    const int bottom = (std::max)(0, parent->bounds.size.height - bounds.size.height);
    bounds.position.x = std::clamp(logical(cursor.x - anchor_x, dpi), 0, right);
    bounds.position.y = scroll_offset(*parent) + std::clamp(logical(cursor.y - anchor_y, dpi), 0, bottom);
    if (bounds.position.x != node.bounds.position.x || bounds.position.y != node.bounds.position.y) {
        set_bounds(node, bounds);
        node.bounds = bounds;
    }
}

LRESULT CALLBACK drag_proc(HWND window, UINT msg, WPARAM first, LPARAM second,
                           UINT_PTR id, DWORD_PTR token) noexcept {
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(window, drag_proc, id);
        return DefSubclassProc(window, msg, first, second);
    }
    const auto node = find(token);
    if (!node || node->destroying || !node->dragging || hwnd(*node) != window) {
        return DefSubclassProc(window, msg, first, second);
    }
    auto state = std::static_pointer_cast<DragState>(node->dragging);
    const bool label = node->kind == Kind::Label;
    try {
        switch (msg) {
        case WM_LBUTTONDBLCLK:
        case WM_LBUTTONDOWN: {
            if (!IsWindowEnabled(window)) {
                return 0;
            }
            state->dpi = window_dpi(window);
            state->anchor = {GET_X_LPARAM(second), GET_Y_LPARAM(second)};
            state->tracking = true;
            state->moved = false;
            if (label) {
                // SS_NOTIFY 在按下时便会通知父窗口。可拖动标签在松开后再确认点击。
                SetCapture(window);
                state->tracking = GetCapture() == window;
                return 0;
            }
            // 交给原生按钮处理焦点、鼠标捕获和按下外观。
            return DefSubclassProc(window, msg, first, second);
        }
        case WM_MOUSEMOVE:
        case WM_LBUTTONUP:
            if (!state->tracking || GetCapture() != window) {
                break;
            }
            if (msg == WM_MOUSEMOVE && !(first & MK_LBUTTON)) {
                cancel_drag(window, *state);
                return 0;
            }
            update_drag(*node, *state, second);
            if (msg == WM_LBUTTONUP) {
                if (state->moved || label) {
                    const bool click = label && !state->moved;
                    cancel_drag(window, *state);
                    RECT client{};
                    if (click && GetClientRect(window, &client) &&
                        PtInRect(&client, {GET_X_LPARAM(second), GET_Y_LPARAM(second)})) {
                        dispatch(token, Event::Click);
                    }
                    return 0;
                }
                state->tracking = false;
            } else if (state->moved || label) {
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            state->tracking = false;
            break;
        case WM_ENABLE:
        case WM_SHOWWINDOW:
            if (first) {
                break;
            }
            [[fallthrough]];
        case WM_CANCELMODE:
        case WM_KILLFOCUS:
        case WM_DESTROY:
            cancel_drag(window, *state);
            break;
        }
    } catch (...) {
        cancel_drag(window, *state);
        capture_exception();
        return 0;
    }
    return DefSubclassProc(window, msg, first, second);
}
} // namespace

void set_draggable(Node& node, bool enable) {
    if (node.kind != Kind::Button && node.kind != Kind::Label) {
        throw UIError(Error::unsupported, "draggable");
    }
    if (enable == static_cast<bool>(node.dragging)) {
        return;
    }
    if (enable) {
        auto state = std::make_shared<DragState>();
        if (!SetWindowSubclass(hwnd(node), drag_proc, 1, node.token)) {
            throw UIError(Error::native_failure, "SetWindowSubclass(drag)");
        }
        node.dragging = std::move(state);
    } else {
        auto state = std::static_pointer_cast<DragState>(node.dragging);
        cancel_drag(hwnd(node), *state);
        if (!RemoveWindowSubclass(hwnd(node), drag_proc, 1)) {
            throw UIError(Error::native_failure, "RemoveWindowSubclass(drag)");
        }
        node.dragging.reset();
    }
}
} // namespace NinaUI::detail::platform
