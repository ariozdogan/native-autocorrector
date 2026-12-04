// Pure core: the dwExtraInfo values that mark our own injected input. The low
// twelve bits of the per-run base are zero; they give the kind and edit number.
#pragma once

#include <cstdint>

namespace textlib::core {

enum class TagKind : std::uint8_t {
  Body,       // part of an edit
  EditEnd,    // the last event of an edit
  EditStart,  // starts holding the user's keys; never reaches programs
  Replay,     // a held key being replayed: treated as the user's
  Release,    // follows a replay; never reaches programs
};

// Turns a random value into a usable base. Never zero.
std::uintptr_t make_tag_base(std::uintptr_t random);

// Body and Replay carry no edit number.
std::uintptr_t make_tag(std::uintptr_t base, TagKind kind, std::uint8_t edit_id = 0);

struct TagInfo {
  bool ours = false;
  TagKind kind = TagKind::Body;
  std::uint8_t edit_id = 0;
};

// `injected` is the hook's injected flag. Input that is not injected is never ours.
TagInfo read_tag(bool injected, std::uintptr_t extra, std::uintptr_t base);

}  // namespace textlib::core
