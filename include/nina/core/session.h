#pragma once

#include "application.h"
#include <optional>

namespace NinaUI {
namespace detail {
// 函数式入口持有一个正常的 Application，注册表、线程检查和退出逻辑保持唯一。
// 先初始化原生计时器和节点容器，确保线程结束时先析构会话，再释放容器。
inline std::optional<Application>& session() {
    (void)nodes.size();
    platform::prepare_timers();
    (void)notifications.size();
    (void)current_event;
    (void)pending;
    static thread_local std::optional<Application> owner;
    return owner;
}

inline Application& require_session() {
    require_thread();
    auto& owner = session();
    if (!owner) {
        throw UIError(Error::invalid_object, "init");
    }
    return *owner;
}
} // namespace detail

/// @brief 以函数方式启动 UI。每次会话仅调用一次，无需再创建 Application。
inline void init() {
    auto& owner = detail::session();
    if (owner) {
        throw UIError(Error::already_initialized, "init");
    }
    owner.emplace();
}

/// @brief 尝试启动 UI。成功清空 ec，失败把 UIError 的错误码写入 ec。
/// @note 没有可用的原生界面时报告 backend_unavailable。内存分配失败仍可抛出。
inline void init(std::error_code& ec) {
    try {
        init();
        ec.clear();
    } catch (const UIError& error) {
        ec = error.code();
    }
}

/// @brief 运行 init 创建的会话直到退出或关闭最后一个窗口。
inline int run() {
    return detail::require_session().run();
}

/// @brief 等待下一次控件交互，不轮询。关闭最后一个窗口后返回假。
inline bool wait_event() {
    return detail::require_session().wait_event();
}

/// @brief 请求函数式消息循环结束。可从 UI 事件处理代码中调用。
inline void quit(int code = 0) {
    detail::require_session().quit(code);
}

/// @brief 结束 init 创建的会话。回调内请先调用 quit，等循环返回后再关闭。
inline void shutdown() {
    if (detail::running || detail::shutting_down) {
        throw UIError(Error::already_running, "shutdown");
    }
    detail::require_session();
    // 销毁子控件时，回调所持对象的析构可能再次要求关闭。此时父窗口还在外层
    // dispose 的调用栈中，不能让 Application 析构循环等待它自己完成。
    for (const auto& entry : detail::nodes) {
        if (entry.second->destroying) {
            throw UIError(Error::already_running, "shutdown");
        }
    }
    detail::session().reset();
}
} // namespace NinaUI
