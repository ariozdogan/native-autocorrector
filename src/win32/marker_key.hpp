// Win32: the key code our marker events use.
#pragma once

#include <windows.h>

namespace textlib::win32 {

// Unassigned by Windows. The hooks swallow markers, so programs never see it.
inline constexpr WORD kMarkerKey = 0xE8;

}  // namespace textlib::win32
