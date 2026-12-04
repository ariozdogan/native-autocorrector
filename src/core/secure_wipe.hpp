// Pure core: zeroing strings that held typed text.
#pragma once

#include <cstddef>
#include <string>

namespace textlib::core {

// Zeroes the whole capacity, including residue past size(). Keeps the size.
inline void secure_wipe(std::u32string& s) noexcept {
  const auto size = s.size();
  s.resize(s.capacity());  // never allocates
  // Volatile writes so the compiler cannot drop them.
  volatile char32_t* p = s.data();
  for (std::size_t i = 0; i < s.size(); ++i) p[i] = U'\0';
  s.resize(size);
}

}  // namespace textlib::core
