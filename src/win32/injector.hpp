// Win32: types edits with SendInput.
#pragma once

#include <windows.h>

#include <cstdint>

#include "core/interfaces.hpp"
#include "hook_thread.hpp"

namespace textlib::win32 {

class Win32Injector final : public core::Injector {
 public:
  // `hooks` recognise our input and signal `edit_done` (auto reset) when a
  // marker arrives. Both must outlive this.
  Win32Injector(HookThread& hooks, HANDLE edit_done);

  void begin_hold(std::uint8_t edit_id) override;
  void release_hold(std::uint8_t edit_id) override;
  bool send(std::span<const core::KeyStroke> strokes, std::uint8_t edit_id) override;
  void wait_for_input(std::uint32_t timeout_ms) override;
  std::uint32_t now_ms() override;

 private:
  HookThread& hooks_;
  std::uintptr_t tag_base_;
  HANDLE edit_done_;
};

}  // namespace textlib::win32
