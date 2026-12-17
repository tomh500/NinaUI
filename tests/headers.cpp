#ifdef _WIN32
#include <windows.h>
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#endif

#include <NinaUI.h>

#ifdef _WIN32
#if !defined(min) || !defined(max) || !defined(ERROR) || !defined(GetMessage) || !defined(SendMessage) || \
    !defined(CreateWindow) || !defined(DrawText)
#error The Windows SDK macros must be preserved
#endif
static_assert(min(3, 5) == 3 && max(3, 5) == 5);
#endif

bool from_other_file(const NinaUI::Window& window) {
    return window.valid() && NinaUI::exists(window.id());
}
