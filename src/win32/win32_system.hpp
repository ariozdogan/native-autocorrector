// Win32: answers the core's questions about windows, processes and the system.
// None of these send messages to other programs' windows.
#pragma once

#include "core/interfaces.hpp"
#include "hook_thread.hpp"

namespace textlib::win32 {

class Win32System final : public core::ForegroundProcess,
                          public core::FocusProbe,
                          public core::SystemState {
 public:
  // `hooks` tracks lock and sleep; it must outlive this.
  explicit Win32System(const HookThread& hooks);

  std::optional<std::u32string> process_name(core::WindowId window) override;

  core::WindowId foreground() override;
  core::WindowId focused_control(core::WindowId window) override;
  bool is_password(core::WindowId control) override;

  core::ModifierState modifiers() override;
  bool session_locked() override;
  std::uint32_t last_input_ms() override;

 private:
  const HookThread& hooks_;
};

}  // namespace textlib::win32
