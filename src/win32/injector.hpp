// Win32: types edits with SendInput.
#pragma once

#include <windows.h>

#include <cstdint>

#include "core/interfaces.hpp"

namespace textlib::win32 {

class Win32Injector final : public core::Injector {
 public:
  // `tag_base` marks our input for the hooks, which signal `edit_done` (auto
  // reset, outliving this) when the end of an edit arrives.
  Win32Injector(std::uintptr_t tag_base, HANDLE edit_done);

  bool send(std::span<const core::KeyStroke> strokes, std::uint8_t edit_id) override;
  void wait_for_input(std::uint32_t timeout_ms) override;
  std::uint32_t now_ms() override;

 private:
  std::uintptr_t tag_base_;
  HANDLE edit_done_;
};

}  // namespace textlib::win32
