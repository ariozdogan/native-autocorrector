// Pure core: what a window's class and program name mean for capture. No Win32.
#pragma once

#include <cstdint>
#include <string_view>

namespace textlib::core {

// Classic console windows are all reported as this program, whatever runs in them.
inline constexpr std::u32string_view kConsoleProcess = U"conhost.exe";

// The window class of a classic console.
bool is_console_class(std::u32string_view class_name);

// An edit-style control with the password style. The style bit means something
// else on other kinds of window, so the class is checked too.
bool is_password_control(std::u32string_view class_name, std::uint32_t style);

// The host process of Store apps, which hides the real program. Takes a file
// name or a full path.
bool is_store_host(std::u32string_view exe_or_path);

}  // namespace textlib::core
