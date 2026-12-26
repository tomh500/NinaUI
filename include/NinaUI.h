#pragma once

// MSVC 可从目标文件中的默认库指令解析静态库，用户只需设置包含目录和库目录。
// CMake 目标和 VS 项目引用已指定精确路径。手动控制链接的宿主也可定义此宏。
#if defined(_WIN32) && defined(_MSC_VER) && !defined(NINA_NO_AUTOLINK)
#pragma comment(lib, "NinaUI.lib")
#endif

// 在标准库之前保存用户已有的宏，包含完成后原样恢复。
// 仅局部禁用 min/max。其他 SDK 映射保留原值，内部总是显式调用 Unicode 接口。
#ifdef _WIN32
#pragma push_macro("NOMINMAX")
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "nina/core/encoding.h"
#include "nina/core/platform.h"
#include "nina/core/application.h"
#include "nina/widgets/window.h"
#include "nina/widgets/menu.h"
#include "nina/widgets/controls.h"
#include "nina/widgets/button_drawing.h"
#include "nina/widgets/views.h"
#include "nina/widgets/extras.h"
#include "nina/widgets/containers.h"
#include "nina/widgets/chrome.h"
#include "nina/widgets/layout.h"
#include "nina/core/session.h"

#ifdef _WIN32
#pragma pop_macro("max")
#pragma pop_macro("min")
#pragma pop_macro("NOMINMAX")
#endif
