#include "injection_tag.hpp"

namespace textlib::core {
namespace {

constexpr std::uintptr_t kLowBits = 0x1FF, kMarkerBit = 0x100, kIdBits = 0xFF;

}  // namespace

std::uintptr_t make_tag_base(std::uintptr_t random) {
  const std::uintptr_t base = random & ~kLowBits;
  return base != 0 ? base : kLowBits + 1;
}

std::uintptr_t marker_tag(std::uintptr_t base, std::uint8_t edit_id) {
  return base | kMarkerBit | edit_id;
}

TagInfo read_tag(bool injected, std::uintptr_t extra, std::uintptr_t base) {
  if (!injected || (extra & ~kLowBits) != base) return {};
  const std::uintptr_t low = extra & kLowBits;
  if (low == 0) return {true, std::nullopt};
  if ((low & kMarkerBit) == 0) return {};
  return {true, static_cast<std::uint8_t>(low & kIdBits)};
}

}  // namespace textlib::core
