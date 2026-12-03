#include "input_event.hpp"

namespace textlib::core {

Origin origin_of(bool injected, std::uintptr_t extra, std::uintptr_t own_tag) {
  if (!injected) return Origin::User;
  return extra == own_tag ? Origin::Self : Origin::OtherProgram;
}

}  // namespace textlib::core
