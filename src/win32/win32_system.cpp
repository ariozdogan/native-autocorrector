#include "win32_system.hpp"

#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

#include "core/window_rules.hpp"

namespace textlib::win32 {
namespace {

HWND handle(core::WindowId id) { return reinterpret_cast<HWND>(id); }
core::WindowId id(HWND window) { return reinterpret_cast<core::WindowId>(window); }

std::u32string convert(const wchar_t* text, std::size_t length) {
  return from_utf16(std::u16string(text, text + length));
}

std::u32string class_name(HWND window) {
  wchar_t name[257];  // class names are at most 256 characters
  const int length = GetClassNameW(window, name, 257);
  return length > 0 ? convert(name, static_cast<std::size_t>(length)) : std::u32string();
}

std::optional<std::u32string> image_path(DWORD process_id) {
  const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
  if (process == nullptr) return std::nullopt;
  std::wstring path(32768, L'\0');
  DWORD length = static_cast<DWORD>(path.size());
  const BOOL found = QueryFullProcessImageNameW(process, 0, path.data(), &length);
  CloseHandle(process);
  if (!found || length == 0) return std::nullopt;
  return convert(path.data(), length);
}

struct ChildSearch {
  DWORD host;
  DWORD found = 0;
};

BOOL CALLBACK find_hosted_process(HWND child, LPARAM param) {
  auto& search = *reinterpret_cast<ChildSearch*>(param);
  DWORD process_id = 0;
  GetWindowThreadProcessId(child, &process_id);
  if (process_id == 0 || process_id == search.host) return TRUE;
  search.found = process_id;
  return FALSE;
}

bool down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

}  // namespace

Win32System::Win32System(const HookThread& hooks) : hooks_(hooks) {}

std::optional<std::u32string> Win32System::process_name(core::WindowId window) {
  const HWND hwnd = handle(window);
  if (hwnd == nullptr) return std::nullopt;
  if (core::is_console_class(class_name(hwnd)))
    return std::u32string(core::kConsoleProcess);

  DWORD process_id = 0;
  if (GetWindowThreadProcessId(hwnd, &process_id) == 0) return std::nullopt;
  auto path = image_path(process_id);
  if (!path || !core::is_store_host(*path)) return path;

  // The real program owns one of the host window's children. If none can be
  // found, report unknown rather than the host.
  ChildSearch search{process_id};
  EnumChildWindows(hwnd, &find_hosted_process, reinterpret_cast<LPARAM>(&search));
  if (search.found == 0) return std::nullopt;
  return image_path(search.found);
}

core::WindowId Win32System::foreground() { return id(GetForegroundWindow()); }

core::WindowId Win32System::focused_control(core::WindowId window) {
  const DWORD thread = window != 0 ? GetWindowThreadProcessId(handle(window), nullptr) : 0;
  if (thread == 0) return window;
  GUITHREADINFO info{};
  info.cbSize = sizeof(info);
  if (!GetGUIThreadInfo(thread, &info) || info.hwndFocus == nullptr) return window;
  return id(info.hwndFocus);
}

bool Win32System::is_password(core::WindowId control) {
  const HWND hwnd = handle(control);
  if (hwnd == nullptr) return false;
  // Reading the style does not message the control.
  const auto style = static_cast<std::uint32_t>(GetWindowLongW(hwnd, GWL_STYLE));
  return core::is_password_control(class_name(hwnd), style);
}

core::ModifierState Win32System::modifiers() {
  core::ModifierState state;
  state.left_shift = down(VK_LSHIFT);
  state.right_shift = down(VK_RSHIFT);
  state.left_ctrl = down(VK_LCONTROL);
  state.right_ctrl = down(VK_RCONTROL);
  state.left_alt = down(VK_LMENU);
  state.right_alt = down(VK_RMENU);
  state.left_win = down(VK_LWIN);
  state.right_win = down(VK_RWIN);
  // May lag on a thread that receives no keyboard input; see step 3.
  state.caps_lock = (GetKeyState(VK_CAPITAL) & 1) != 0;
  return state;
}

bool Win32System::session_locked() { return hooks_.locked(); }

std::uint32_t Win32System::last_input_ms() {
  LASTINPUTINFO info{};
  info.cbSize = sizeof(info);
  return GetLastInputInfo(&info) ? info.dwTime : 0;
}

}  // namespace textlib::win32
