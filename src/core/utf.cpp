#include "utf.hpp"

#include <textlib/textlib.hpp>

namespace textlib {
namespace {

constexpr char32_t kReplacement = 0xFFFD;

bool is_scalar(char32_t c) { return c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF); }

}  // namespace

namespace core {

bool decode_utf8(std::string_view in, std::u32string& out) {
  out.clear();
  out.reserve(in.size());
  bool valid = true;
  std::size_t i = 0;
  while (i < in.size()) {
    const auto lead = static_cast<unsigned char>(in[i]);
    if (lead < 0x80) {
      out += static_cast<char32_t>(lead);
      ++i;
      continue;
    }

    std::size_t trailing = 0;
    // Allowed range of the first continuation byte; excludes overlong forms,
    // surrogates and values past U+10FFFF.
    unsigned lo = 0x80, hi = 0xBF;
    char32_t cp = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
      trailing = 1;
      cp = lead & 0x1Fu;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      trailing = 2;
      cp = lead & 0x0Fu;
      if (lead == 0xE0) lo = 0xA0;
      if (lead == 0xED) hi = 0x9F;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      trailing = 3;
      cp = lead & 0x07u;
      if (lead == 0xF0) lo = 0x90;
      if (lead == 0xF4) hi = 0x8F;
    }

    std::size_t used = 1;
    bool complete = trailing > 0;
    for (std::size_t k = 0; k < trailing; ++k) {
      if (i + used >= in.size()) {
        complete = false;
        break;
      }
      const auto next = static_cast<unsigned char>(in[i + used]);
      if (next < lo || next > hi) {
        complete = false;
        break;
      }
      cp = (cp << 6) | (next & 0x3Fu);
      lo = 0x80;
      hi = 0xBF;
      ++used;
    }

    out += complete ? cp : kReplacement;
    valid = valid && complete;
    i += used;
  }
  return valid;
}

}  // namespace core

std::u32string from_utf8(std::string_view s) {
  std::u32string out;
  core::decode_utf8(s, out);
  return out;
}

std::string to_utf8(std::u32string_view s) {
  std::string out;
  out.reserve(s.size());
  const auto put = [&out](char32_t v) { out += static_cast<char>(v); };
  for (char32_t c : s) {
    if (!is_scalar(c)) c = kReplacement;
    if (c < 0x80) {
      put(c);
    } else if (c < 0x800) {
      put(0xC0 | (c >> 6));
      put(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      put(0xE0 | (c >> 12));
      put(0x80 | ((c >> 6) & 0x3F));
      put(0x80 | (c & 0x3F));
    } else {
      put(0xF0 | (c >> 18));
      put(0x80 | ((c >> 12) & 0x3F));
      put(0x80 | ((c >> 6) & 0x3F));
      put(0x80 | (c & 0x3F));
    }
  }
  return out;
}

std::u32string from_utf16(std::u16string_view s) {
  std::u32string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) {
    const char32_t unit = s[i];
    if (unit < 0xD800 || unit > 0xDFFF) {
      out += unit;
    } else if (unit <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 &&
               s[i + 1] <= 0xDFFF) {
      out += 0x10000 + ((unit - 0xD800) << 10) + (s[i + 1] - 0xDC00);
      ++i;
    } else {
      out += kReplacement;
    }
  }
  return out;
}

std::u16string to_utf16(std::u32string_view s) {
  std::u16string out;
  out.reserve(s.size());
  for (char32_t c : s) {
    if (!is_scalar(c)) c = kReplacement;
    if (c < 0x10000) {
      out += static_cast<char16_t>(c);
    } else {
      c -= 0x10000;
      out += static_cast<char16_t>(0xD800 + (c >> 10));
      out += static_cast<char16_t>(0xDC00 + (c & 0x3FF));
    }
  }
  return out;
}

}  // namespace textlib
