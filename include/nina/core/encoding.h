#pragma once

#include "error.h"
#include <cstdint>
#include <limits>
#include <string_view>

namespace NinaUI {
namespace detail {

// 严格解码 Unicode 标量。拒绝截断、过长编码、代理项及 U+10FFFF 之外的值。
inline constexpr bool next_utf8(std::string_view text, std::size_t& offset, std::uint32_t& value) noexcept {
    const auto first = static_cast<unsigned char>(text[offset++]);
    if (first <= 0x7f) {
        value = first;
        return true;
    }
    if (first < 0xc2 || first > 0xf4) {
        return false;
    }
    const unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    value = first & (0x7f >> (count + 1));
    if (text.size() - offset < count) {
        return false;
    }
    for (unsigned i = 0; i < count; ++i) {
        const auto next = static_cast<unsigned char>(text[offset++]);
        if ((next & 0xc0) != 0x80) {
            return false;
        }
        value = (value << 6) | (next & 0x3f);
    }
    const std::uint32_t minimum = count == 1 ? 0x80 : count == 2 ? 0x800 : 0x10000;
    return value >= minimum && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff);
}

inline void append_utf8(std::string& text, std::uint32_t value) {
    if (value <= 0x7f) {
        text.push_back(static_cast<char>(value));
    } else if (value <= 0x7ff) {
        text.push_back(static_cast<char>(0xc0 | (value >> 6)));
        text.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    } else if (value <= 0xffff) {
        text.push_back(static_cast<char>(0xe0 | (value >> 12)));
        text.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
        text.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    } else {
        text.push_back(static_cast<char>(0xf0 | (value >> 18)));
        text.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3f)));
        text.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
        text.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    }
}

} // namespace detail

/// @brief 检查 UTF-8 字节序列是否由合法 Unicode 标量组成。
inline constexpr bool is_valid_utf8(std::string_view text) noexcept {
    std::size_t offset = 0;
    std::uint32_t value = 0;
    while (offset < text.size()) {
        if (!detail::next_utf8(text, offset, value)) {
            return false;
        }
    }
    return true;
}

namespace detail {
// 系统 UI 字符串还需拒绝内嵌零及超出原生有符号长度的输入。
inline void check_ui_text(std::string_view text) {
    if (text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        text.find('\0') != std::string_view::npos || !is_valid_utf8(text)) {
        throw UIError(Error::invalid_argument, "UTF-8 text");
    }
}
}

namespace detail {
template<class Unit>
inline std::basic_string<Unit> decode_utf8(std::string_view text) {
    static_assert(sizeof(Unit) == 2 || sizeof(Unit) == 4);
    std::basic_string<Unit> result;
    result.reserve(text.size());
    std::size_t offset = 0;
    while (offset < text.size()) {
        std::uint32_t value = 0;
        if (!detail::next_utf8(text, offset, value)) {
            throw UIError(Error::invalid_argument, "UTF-8");
        }
        if (sizeof(Unit) == 4 || value <= 0xffff) {
            result.push_back(static_cast<Unit>(value));
        } else {
            value -= 0x10000;
            result.push_back(static_cast<Unit>(0xd800 + (value >> 10)));
            result.push_back(static_cast<Unit>(0xdc00 + (value & 0x3ff)));
        }
    }
    return result;
}

template<class Unit>
inline std::string encode_utf16(std::basic_string_view<Unit> text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        std::uint32_t value = text[i];
        if (value >= 0xd800 && value <= 0xdbff) {
            if (++i == text.size() || text[i] < 0xdc00 || text[i] > 0xdfff) {
                throw UIError(Error::invalid_argument, "UTF-16");
            }
            value = 0x10000 + ((value - 0xd800) << 10) + (text[i] - 0xdc00);
        } else if (value >= 0xdc00 && value <= 0xdfff) {
            throw UIError(Error::invalid_argument, "UTF-16");
        }
        detail::append_utf8(result, value);
    }
    return result;
}

} // namespace detail

/// @brief 将 UTF-8 转为 UTF-16。非法编码抛出 invalid_argument。
inline std::u16string to_utf16(std::string_view text) {
    return detail::decode_utf8<char16_t>(text);
}

/// @brief 将 UTF-8 转为系统宽字符串。Windows 使用 UTF-16，Linux 使用 UTF-32。
/// @note 保留内嵌零。传给以零结尾的系统接口前，应先排除内嵌零。
inline std::wstring to_wide(std::string_view text) {
    return detail::decode_utf8<wchar_t>(text);
}

/// @brief 将 UTF-16 转为 UTF-8。拒绝未成对的代理项。
inline std::string to_utf8(std::u16string_view text) {
    return detail::encode_utf16(text);
}

/// @brief 将系统宽字符串转换为 UTF-8（Windows UTF-16，Linux UTF-32）。
inline std::string to_utf8(std::wstring_view text) {
    if constexpr (sizeof(wchar_t) == 2) {
        return detail::encode_utf16(text);
    } else {
        std::string result;
        result.reserve(text.size());
        for (wchar_t unit : text) {
            const auto value = static_cast<std::uint32_t>(unit);
            if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
                throw UIError(Error::invalid_argument, "UTF-32");
            }
            detail::append_utf8(result, value);
        }
        return result;
    }
}

/// @brief 校验并复制 UTF-8 字符串（也接受 C++17 的 u8 字面量）。
inline std::string to_utf8(std::string_view text) {
    if (!is_valid_utf8(text)) {
        throw UIError(Error::invalid_argument, "UTF-8");
    }
    return std::string(text);
}

#if defined(__cpp_char8_t)
/// @brief 直接将 C++20 的 u8 字面量转换成系统宽字符串。
inline std::wstring to_wide(std::u8string_view text) {
    if (text.empty()) { return {}; }
    return to_wide(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()));
}

/// @brief 复制 C++20 char8_t 字符串的 UTF-8 字节并校验。
inline std::string to_utf8(std::u8string_view text) {
    std::string result(text.begin(), text.end());
    if (!is_valid_utf8(result)) {
        throw UIError(Error::invalid_argument, "UTF-8");
    }
    return result;
}
#endif

/// @brief 显式将系统本地多字节编码转换为 UTF-8。仅用于确认来源为本地编码的文本。
/// @note Windows 使用当前 ANSI 代码页，GTK 使用当前 locale，无法转换时抛出 UIError。
std::string local_to_utf8(std::string_view text);

} // namespace NinaUI
