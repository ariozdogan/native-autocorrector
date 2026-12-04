// Pure core: the parts of key translation that need no Windows. Only English
// input is supported: anything else is reported as Unsupported.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "interfaces.hpp"
#include "modifiers.hpp"

namespace textlib::core {

// The key state array Windows translates with. Only Shift and Caps Lock are set:
// keys held with Ctrl, Alt or Win never reach translation.
using KeyState = std::array<std::uint8_t, 256>;
KeyState build_key_state(const ModifierState& modifiers);

// Any English variant, judged by the primary language of the identifier.
bool is_english_language(std::uint16_t language_id);

// Reads a ToUnicodeEx result: negative is a dead key; otherwise `result` units of
// `units` were produced. Text only if every one is printable ASCII.
Translation interpret_translation(int result, std::u16string_view units);

}  // namespace textlib::core
