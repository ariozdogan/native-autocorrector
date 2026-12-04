#include "key_classifier.hpp"

namespace textlib::core {
namespace {

constexpr KeyAction ignore() { return {KeyAction::Ignore, ResetReason::Manual}; }
constexpr KeyAction reset(ResetReason reason) { return {KeyAction::Reset, reason}; }

bool in(std::uint16_t key, std::uint16_t first, std::uint16_t last) {
  return key >= first && key <= last;
}

bool is_text_key(std::uint16_t key) {
  return key == vk::Space || in(key, vk::Digit0, vk::Digit9) || in(key, vk::A, vk::Z) ||
         in(key, vk::Numpad0, vk::Divide) || in(key, vk::Oem1, vk::Oem3) ||
         in(key, vk::AbntC1, vk::AbntC2) || in(key, vk::Oem4, vk::Oem8) ||
         key == vk::Oem102;
}

}  // namespace

KeyAction classify(const InputEvent& event, const ModifierState& modifiers) {
  if (event.origin == Origin::Self) return ignore();
  if (event.kind != EventKind::KeyDown && event.kind != EventKind::MouseDown)
    return ignore();
  // Only the user's own input is captured.
  if (event.origin == Origin::OtherProgram) return reset(ResetReason::InjectedInput);
  if (event.kind == EventKind::MouseDown) return reset(ResetReason::MouseClick);

  const auto key = event.vk;
  switch (key) {
    case vk::Shift:
    case vk::LShift:
    case vk::RShift:
    case vk::Control:
    case vk::LControl:
    case vk::RControl:
    case vk::Capital:
      return ignore();
    case vk::Menu:
    case vk::LMenu:
    case vk::RMenu:
      // With Ctrl down this is AltGr; alone it can open a menu.
      return modifiers.ctrl() ? ignore() : reset(ResetReason::Shortcut);
    case vk::ProcessKey:
      return reset(ResetReason::Ime);
    case vk::Packet:  // a character sent by software, never a physical key
      return reset(ResetReason::InjectedInput);
    case vk::Back:
      if (modifiers.ctrl() || modifiers.alt() || modifiers.win())
        return reset(ResetReason::Shortcut);
      return {KeyAction::Backspace, ResetReason::Manual};
    case vk::Left:
    case vk::Right:
    case vk::Up:
    case vk::Down:
    case vk::Home:
    case vk::End:
    case vk::Prior:
    case vk::Next:
    case vk::Insert:
    case vk::Delete:
    case vk::Return:
    case vk::Tab:
    case vk::Escape:
      return reset(ResetReason::Navigation);
    default:
      break;
  }

  if (in(key, vk::VolumeMute, vk::VolumeUp)) return ignore();
  // Ctrl and Alt together may be AltGr; exactly one of them is a shortcut.
  if (is_text_key(key) && !modifiers.win() && modifiers.ctrl() == modifiers.alt())
    return {KeyAction::Text, ResetReason::Manual};
  // Windows keys, function keys, shortcuts and anything unlisted.
  return reset(ResetReason::Shortcut);
}

}  // namespace textlib::core
