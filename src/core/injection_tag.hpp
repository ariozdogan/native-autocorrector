// Pure core: the dwExtraInfo values that mark our own injected input. The low
// nine bits of the per-run base are zero; they flag and number the last event of
// an edit.
#pragma once

#include <cstdint>
#include <optional>

namespace textlib::core {

// Turns a random value into a usable base. Never zero.
std::uintptr_t make_tag_base(std::uintptr_t random);

// The tag for the last event of edit `edit_id`. Other events carry the base.
std::uintptr_t marker_tag(std::uintptr_t base, std::uint8_t edit_id);

struct TagInfo {
  bool ours = false;
  std::optional<std::uint8_t> marker;  // set on the last event of an edit
};

// `injected` is the hook's injected flag. Input that is not injected is never ours.
TagInfo read_tag(bool injected, std::uintptr_t extra, std::uintptr_t base);

}  // namespace textlib::core
