#include "injector.hpp"

#include <vector>

#include "core/injection_tag.hpp"

namespace textlib::win32 {

Win32Injector::Win32Injector(std::uintptr_t tag_base, HANDLE edit_done)
    : tag_base_(tag_base), edit_done_(edit_done) {}

bool Win32Injector::send(std::span<const core::KeyStroke> strokes, std::uint8_t edit_id) {
  if (strokes.empty()) return true;
  std::vector<INPUT> inputs(strokes.size(), INPUT{});
  for (std::size_t i = 0; i < strokes.size(); ++i) {
    const core::KeyStroke& stroke = strokes[i];
    inputs[i].type = INPUT_KEYBOARD;
    KEYBDINPUT& key = inputs[i].ki;
    if (stroke.vk != 0) {
      key.wVk = stroke.vk;
      // Some programs read the scan code rather than the virtual key.
      key.wScan = static_cast<WORD>(MapVirtualKeyW(stroke.vk, MAPVK_VK_TO_VSC));
    } else {
      key.wScan = static_cast<WORD>(stroke.unit);
      key.dwFlags = KEYEVENTF_UNICODE;
    }
    if (!stroke.down) key.dwFlags |= KEYEVENTF_KEYUP;
    key.dwExtraInfo = stroke.last ? core::marker_tag(tag_base_, edit_id) : tag_base_;
  }
  ResetEvent(edit_done_);
  // One call: Windows keeps other input from landing inside it.
  const auto count = static_cast<UINT>(inputs.size());
  const UINT sent = SendInput(count, inputs.data(), sizeof(INPUT));
  SecureZeroMemory(inputs.data(), inputs.size() * sizeof(INPUT));
  return sent == count;
}

void Win32Injector::wait_for_input(std::uint32_t timeout_ms) {
  WaitForSingleObject(edit_done_, timeout_ms);
}

std::uint32_t Win32Injector::now_ms() { return GetTickCount(); }

}  // namespace textlib::win32
