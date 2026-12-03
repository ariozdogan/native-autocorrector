// Internal UTF helpers. The public conversions are declared in textlib.hpp.
#pragma once

#include <string>
#include <string_view>

namespace textlib::core {

// Like from_utf8, but returns false on any malformed input instead of silently
// substituting U+FFFD. `out` is replaced either way.
bool decode_utf8(std::string_view in, std::u32string& out);

}  // namespace textlib::core
