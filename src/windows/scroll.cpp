#include "backend.h"

namespace NinaUI::detail::platform {
namespace {
struct ScrollState {
    int offset = 0;
    int remainder = 0;
    bool moving = false;
};

// Window 的 data 只在可滚动窗口上使用。控件自己的 data 仍持有字体。
std::shared_ptr<ScrollState> state_for(Node& window) {
    if (!window.data) {
        window.data = std::make_shared<ScrollState>();
    }
    return std::static_pointer_cast<ScrollState>(window.data);
}

void reposition(Node& window, ScrollState& state, int offset) {
    if (state.offset == offset) {
        return;
    }
    state.offset = offset;
    if (state.moving) {
        return;
    }
    struct Guard {
        ScrollState& state;
        Node& window;
        ~Guard() {
            state.moving = false;
            // SWP_NOREDRAW 也抑制旧位置和边框的刷新。即使移动中断也要恢复整棵窗口树。
            if (!window.destroying && window.handle) {
                RedrawWindow(hwnd(window), nullptr, nullptr,
                             RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
            }
        }
    } guard{state, window};
    state.moving = true;
    // 背景画布固定，逐个移动真实子窗口。原生通知可能销毁控件或再次请求滚动。
    do {
        offset = state.offset;
        std::vector<std::uint64_t> children;
        for (const auto& item : nodes) {
            if (item.second->parent == window.token) {
                children.push_back(item.first);
            }
        }
        const auto dpi = window_dpi(hwnd(window));
        for (auto token : children) {
            if (window.destroying || state.offset != offset) {
                break;
            }
            if (auto child = find(token); child && child->handle && !child->destroying) {
                position_control(*child, child->viewport.value_or(child->bounds), dpi, true);
            }
        }
    } while (!window.destroying && offset != state.offset);
}
} // namespace

int scroll_offset(const Node& window) {
    return window.scrollable && window.data ? static_cast<ScrollState*>(window.data.get())->offset : 0;
}

void scroll_to(Node& window, int offset) {
    if (!window.scrollable || window.destroying || offset == scroll_offset(window)) {
        return;
    }
    auto state = state_for(window);
    SCROLLINFO info{sizeof(SCROLLINFO), SIF_POS};
    info.nPos = offset;
    const auto actual = SetScrollInfo(hwnd(window), SB_VERT, &info, TRUE);
    if (!window.destroying) {
        reposition(window, *state, actual);
    }
}

void update_scroll(Node& window) {
    if (!window.scrollable || window.destroying) {
        return;
    }
    auto state = state_for(window);
    // nMax 是含端点的最后一行。范围缩短时让系统同时收回滚动条并限制偏移。
    SCROLLINFO info{sizeof(SCROLLINFO), SIF_RANGE | SIF_PAGE | SIF_POS};
    info.nMax = (std::max)(0, window.content_height - 1);
    info.nPage = static_cast<UINT>((std::max)(1, window.bounds.size.height));
    info.nPos = state->offset;
    const auto actual = SetScrollInfo(hwnd(window), SB_VERT, &info, TRUE);
    if (!window.destroying) {
        reposition(window, *state, actual);
    }
}

void scroll_message(Node& window, UINT message, WPARAM first) {
    auto state = state_for(window);
    const int page = window.bounds.size.height;
    constexpr int line = 24;
    std::int64_t target = state->offset;
    if (message == WM_MOUSEWHEEL) {
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        state->remainder += GET_WHEEL_DELTA_WPARAM(first);
        const auto ticks = state->remainder / WHEEL_DELTA;
        state->remainder %= WHEEL_DELTA;
        target -= ticks * (std::min<std::int64_t>)(page, std::int64_t{lines} * line);
    } else {
        switch (LOWORD(first)) {
        case SB_TOP: target = 0; break;
        case SB_BOTTOM: target = window.content_height; break;
        case SB_LINEUP: target -= line; break;
        case SB_LINEDOWN: target += line; break;
        case SB_PAGEUP: target -= page; break;
        case SB_PAGEDOWN: target += page; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK: {
            SCROLLINFO info{sizeof(SCROLLINFO), SIF_TRACKPOS};
            if (!GetScrollInfo(hwnd(window), SB_VERT, &info)) {
                return;
            }
            target = info.nTrackPos;
            break;
        }
        default: return;
        }
    }
    scroll_window(window, static_cast<int>(std::clamp<std::int64_t>(target, 0, window.content_height)));
}
} // namespace NinaUI::detail::platform
