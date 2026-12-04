// Pure core: the key events that carry out an edit plan.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "edit_planner.hpp"

namespace textlib::core {

struct KeyStroke {
  std::uint16_t vk = 0;  // a virtual key, or 0 when `unit` is typed directly
  char16_t unit = 0;     // a UTF-16 code unit
  bool down = true;
  bool last = false;     // the final stroke of the batch, which gets the marker
};

// Holds typed text, so it is move-only and zeroes itself.
class KeySequence {
 public:
  KeySequence() = default;
  ~KeySequence();
  KeySequence(KeySequence&&) noexcept = default;
  KeySequence& operator=(KeySequence&& other) noexcept;
  KeySequence(const KeySequence&) = delete;
  KeySequence& operator=(const KeySequence&) = delete;

  void wipe() noexcept;  // zeroes the strokes, keeping their number

  std::vector<KeyStroke> strokes;
};

// A press and release of Backspace for each deletion, then a press and release
// per UTF-16 unit of the text (two units outside the BMP).
KeySequence build_keys(const EditPlan& plan);

}  // namespace textlib::core
