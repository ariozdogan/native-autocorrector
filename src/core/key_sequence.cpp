#include "key_sequence.hpp"

#include <utility>

#include "input_event.hpp"

namespace textlib::core {

KeySequence::~KeySequence() { wipe(); }

KeySequence& KeySequence::operator=(KeySequence&& other) noexcept {
  if (this != &other) {
    wipe();
    strokes = std::move(other.strokes);
  }
  return *this;
}

void KeySequence::wipe() noexcept {
  // Volatile writes so the compiler cannot drop them, even in the destructor.
  for (auto& stroke : strokes) {
    *static_cast<volatile std::uint16_t*>(&stroke.vk) = 0;
    *static_cast<volatile char16_t*>(&stroke.unit) = 0;
  }
}

KeySequence build_keys(const EditPlan& plan) {
  std::size_t presses = plan.backspaces;
  for (char32_t c : plan.text) presses += c > 0xFFFF ? 2 : 1;

  KeySequence out;
  // Reserved once, so growth cannot leave partial copies of the text behind.
  out.strokes.reserve(presses * 2);
  const auto press = [&](std::uint16_t vk, char16_t unit) {
    out.strokes.push_back({vk, unit, true, false});
    out.strokes.push_back({vk, unit, false, false});
  };
  for (std::size_t i = 0; i < plan.backspaces; ++i) press(vk::Back, 0);
  for (char32_t c : plan.text) {
    if (c > 0xFFFF) {
      const char32_t offset = c - 0x10000;
      press(0, static_cast<char16_t>(0xD800 + (offset >> 10)));
      press(0, static_cast<char16_t>(0xDC00 + (offset & 0x3FF)));
    } else {
      press(0, static_cast<char16_t>(c));
    }
  }
  if (!out.strokes.empty()) out.strokes.back().last = true;
  return out;
}

}  // namespace textlib::core
