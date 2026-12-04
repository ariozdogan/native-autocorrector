#include "injection_tag.hpp"

namespace textlib::core {
namespace {

constexpr std::uintptr_t kLowBits = 0xFFF, kIdBits = 0xFF, kKindBits = 0xF;
constexpr int kKindShift = 8;

bool numbered(TagKind kind) { return kind != TagKind::Body && kind != TagKind::Replay; }

}  // namespace

std::uintptr_t make_tag_base(std::uintptr_t random) {
  const std::uintptr_t base = random & ~kLowBits;
  return base != 0 ? base : kLowBits + 1;
}

std::uintptr_t make_tag(std::uintptr_t base, TagKind kind, std::uint8_t edit_id) {
  return base | (static_cast<std::uintptr_t>(kind) << kKindShift) |
         (numbered(kind) ? edit_id : 0);
}

TagInfo read_tag(bool injected, std::uintptr_t extra, std::uintptr_t base) {
  if (!injected || (extra & ~kLowBits) != base) return {};
  const auto number = (extra >> kKindShift) & kKindBits;
  if (number > static_cast<std::uintptr_t>(TagKind::Release)) return {};
  const auto kind = static_cast<TagKind>(number);
  const auto id = static_cast<std::uint8_t>(extra & kIdBits);
  if (!numbered(kind) && id != 0) return {};
  return {true, kind, id};
}

}  // namespace textlib::core
