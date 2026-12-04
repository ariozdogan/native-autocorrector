#include "translation.hpp"

#include "input_event.hpp"

namespace textlib::core {

KeyState build_key_state(const ModifierState& modifiers) {
  constexpr std::uint8_t held = 0x80, toggled = 0x01;
  KeyState state{};
  if (modifiers.shift()) state[vk::Shift] = held;
  if (modifiers.left_shift) state[vk::LShift] = held;
  if (modifiers.right_shift) state[vk::RShift] = held;
  if (modifiers.caps_lock) state[vk::Capital] = toggled;
  return state;
}

bool is_english_language(std::uint16_t language_id) {
  constexpr std::uint16_t primary_mask = 0x3FF, english = 0x09;
  return (language_id & primary_mask) == english;
}

Translation interpret_translation(int result, std::u16string_view units) {
  if (result < 0) return {Translation::Kind::DeadKey, {}};
  const auto count = static_cast<std::size_t>(result);
  if (count == 0 || count > units.size()) return {};
  units = units.substr(0, count);
  for (char16_t c : units)
    if (c < 0x20 || c > 0x7E) return {};
  return {Translation::Kind::Text, std::u32string(units.begin(), units.end())};
}

}  // namespace textlib::core
