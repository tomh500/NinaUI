#pragma once

#include <system_error>
#include <string>

namespace NinaUI {

/// @brief 可在异常和错误码两种调用方式间比较的失败原因。
enum class Error {
    success,
    invalid_object,
    already_initialized,
    not_initialized,
    unsupported,
    native_failure,
    creation_failed,
    wrong_thread,
    destroyed,
    backend_unavailable,
    duplicate_id,
    invalid_argument,
    already_running
};

namespace detail {
class ErrorCategory final : public std::error_category {
public:
    const char* name() const noexcept override {
        return "NinaUI";
    }

    std::string message(int code) const override {
        // 即使应用使用本地执行字符集，错误消息也必须是 UTF-8。
        // C++17 的 u8 字面量元素为 char，C++20 为 char8_t，均可按字节复制。
        const auto utf8 = [](const auto& bytes) {
            return std::string(reinterpret_cast<const char*>(bytes), sizeof(bytes) - 1);
        };
        switch (static_cast<Error>(code)) {
        case Error::success: return utf8(u8"成功");
        case Error::invalid_object: return utf8(u8"对象无效或已移走");
        case Error::already_initialized: return utf8(u8"已有 Application");
        case Error::not_initialized: return utf8(u8"尚未创建 Application");
        case Error::unsupported: return utf8(u8"平台或当前控件不支持该操作");
        case Error::native_failure: return utf8(u8"系统调用失败");
        case Error::creation_failed: return utf8(u8"创建原生资源失败");
        case Error::wrong_thread: return utf8(u8"必须在 UI 线程操作");
        case Error::destroyed: return utf8(u8"原生对象已销毁");
        case Error::backend_unavailable: return utf8(u8"原生界面或绘图后端不可用");
        case Error::duplicate_id: return utf8(u8"ID 已被占用");
        case Error::invalid_argument: return utf8(u8"参数无效");
        case Error::already_running: return utf8(u8"不允许嵌套事件循环");
        }
        return utf8(u8"未知 NinaUI 错误");
    }
};
} // namespace detail

/// @brief 获取程序内所有翻译单元共享的 NinaUI 错误类别。
inline const std::error_category& error_category() noexcept {
    static detail::ErrorCategory category;
    return category;
}

/// @brief 将 NinaUI 失败原因显式转换为标准错误码。
inline std::error_code make_error_code(Error error) noexcept {
    return {static_cast<int>(error), error_category()};
}

/// @brief NinaUI 操作失败，code() 可与 make_error_code 的返回值比较。
class UIError : public std::system_error {
public:
    /// @brief 保存失败原因和发生错误的操作名。
    UIError(Error error, const std::string& operation)
        : std::system_error(make_error_code(error), operation) {}
};

} // namespace NinaUI
