#include "window_rules.hpp"

namespace textlib::core {
namespace {

// Window class and program names are compared ignoring ASCII case.
char32_t fold(char32_t c) { return c >= U'A' && c <= U'Z' ? c + (U'a' - U'A') : c; }

// `lower` must already be lower case.
bool starts_with(std::u32string_view s, std::u32string_view lower) {
  if (s.size() < lower.size()) return false;
  for (std::size_t i = 0; i < lower.size(); ++i)
    if (fold(s[i]) != lower[i]) return false;
  return true;
}

bool equals(std::u32string_view s, std::u32string_view lower) {
  return s.size() == lower.size() && starts_with(s, lower);
}

bool is_edit_class(std::u32string_view name) {
  return equals(name, U"edit") || equals(name, U"tedit") ||
         starts_with(name, U"richedit") ||
         starts_with(name, U"windowsforms10.edit.") ||
         starts_with(name, U"windowsforms10.richedit");
}

}  // namespace

bool is_console_class(std::u32string_view class_name) {
  return equals(class_name, U"consolewindowclass");
}

bool is_password_control(std::u32string_view class_name, std::uint32_t style) {
  constexpr std::uint32_t password_style = 0x20;  // ES_PASSWORD
  return (style & password_style) != 0 && is_edit_class(class_name);
}

bool is_store_host(std::u32string_view exe_or_path) {
  const auto slash = exe_or_path.find_last_of(U"/\\");
  if (slash != std::u32string_view::npos) exe_or_path.remove_prefix(slash + 1);
  return equals(exe_or_path, U"applicationframehost.exe");
}

}  // namespace textlib::core
