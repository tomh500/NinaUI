#pragma once

// ABI 修订须与核心平台入口及 Modern 的内联命名空间同步更新。
#if defined(_MSC_VER)
#pragma detect_mismatch("NinaUI_ABI", "1.2.0-1")
#endif

// 下拉框支持保留索引的单项启用状态；旧 SDK 可据此选择兼容入口。
#define NINA_HAS_COMBO_ITEM_ENABLED 1

// MSVC 未启用 /Zc:__cplusplus 时可能始终报告 199711L。
// _MSVC_LANG 才反映实际 /std 选项。此分支只改变编译期检测，
// 无运行时成本，也不改变对象布局。所有受支持版本准确报告后可移除。
#if defined(_MSVC_LANG)
#define NINA_CXX_VERSION _MSVC_LANG
#else
#define NINA_CXX_VERSION __cplusplus
#endif

#if NINA_CXX_VERSION < 201703L
#error NinaUI requires C++17 or newer
#endif

// 指定初始化只影响示例与测试的写法。C++17 按成员赋值，默认值、语义和成本相同。
// 若未来最低标准提高到 C++20，可删除该分支。
#if defined(__cpp_designated_initializers) && __cpp_designated_initializers >= 201707L
#define NINA_HAS_DESIGNATED_INITIALIZERS 1
#else
#define NINA_HAS_DESIGNATED_INITIALIZERS 0
#endif
