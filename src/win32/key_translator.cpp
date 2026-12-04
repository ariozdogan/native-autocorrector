#include "key_translator.hpp"

#include <windows.h>

#include <iterator>
#include <string_view>

#include "core/translation.hpp"

namespace textlib::win32 {

Win32Translator::Win32Translator(core::FocusProbe& focus) : focus_(focus) {}

core::Translation Win32Translator::translate(const core::InputEvent& event,
                                             const core::ModifierState& modifiers) {
  const auto control = focus_.focused_control(event.window);
  const DWORD thread =
      control != 0 ? GetWindowThreadProcessId(reinterpret_cast<HWND>(control), nullptr) : 0;
  if (thread == 0) return {};  // thread 0 would mean our own layout
  const HKL layout = GetKeyboardLayout(thread);
  if (!core::is_english_language(LOWORD(reinterpret_cast<ULONG_PTR>(layout)))) return {};

  const core::KeyState state = core::build_key_state(modifiers);
  wchar_t units[8] = {};
  // Leaves the keyboard state alone, so that translating cannot disturb a dead
  // key the user is typing.
  constexpr UINT keep_state = 0x4;
  const int result =
      ToUnicodeEx(event.vk, event.scan, state.data(), units,
                  static_cast<int>(std::size(units)), keep_state, layout);

  char16_t copy[std::size(units)];
  for (std::size_t i = 0; i < std::size(units); ++i)
    copy[i] = static_cast<char16_t>(units[i]);
  auto translated =
      core::interpret_translation(result, std::u16string_view(copy, std::size(copy)));
  // Typed text: leave no copies behind.
  SecureZeroMemory(units, sizeof(units));
  SecureZeroMemory(copy, sizeof(copy));
  return translated;
}

}  // namespace textlib::win32
