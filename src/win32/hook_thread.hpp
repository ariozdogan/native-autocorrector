// Win32: the thread that owns the input hooks and platform notifications.
#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <thread>

#include <textlib/status.hpp>

#include "core/engine.hpp"
#include "core/interfaces.hpp"
#include "core/lock_state.hpp"

namespace textlib::win32 {

// Installs the low-level keyboard and mouse hooks, focus notifications and lock
// and sleep notifications, and feeds the queue. This thread is the queue's only
// producer. Only one HookThread per process can be running.
class HookThread final : public core::HookControl {
 public:
  // `queue`, `wake` (an event signalled after each push) and `edit_done` (also
  // signalled when the end of an edit arrives) must outlive this.
  HookThread(core::InputQueue& queue, HANDLE wake, HANDLE edit_done);
  ~HookThread() override;
  HookThread(const HookThread&) = delete;
  HookThread& operator=(const HookThread&) = delete;

  // Returns once the hooks are installed. AlreadyStarted if another is running,
  // HookInstallFailed (with everything undone) if any part fails.
  Status start();
  void stop();

  bool locked() const;  // session locked or asleep
  std::uintptr_t tag_base() const;  // marks input this session injects

  std::uint32_t last_hook_event_ms() override;
  void reinstall() override;

 private:
  void run(HANDLE ready);
  bool install();
  void uninstall();
  bool install_hooks();
  void uninstall_hooks();
  void push(const core::InputEvent& event);
  void push_kind(core::EventKind kind, HWND window);
  void apply(std::optional<core::EventKind> change);

  static LRESULT CALLBACK keyboard_proc(int code, WPARAM wparam, LPARAM lparam);
  static LRESULT CALLBACK mouse_proc(int code, WPARAM wparam, LPARAM lparam);
  static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam,
                                      LPARAM lparam);
  static void CALLBACK focus_proc(HWINEVENTHOOK hook, DWORD event, HWND window,
                                  LONG object, LONG child, DWORD thread, DWORD time);

  core::InputQueue& queue_;
  HANDLE wake_;
  HANDLE edit_done_;
  std::uintptr_t own_tag_;

  std::thread thread_;
  DWORD thread_id_ = 0;
  bool started_ = false;  // written by the hook thread before `ready` is signalled

  std::atomic<std::uint32_t> last_event_ms_{0};
  std::atomic<bool> locked_{false};

  // Hook thread only.
  core::LockState lock_state_;
  HWND window_ = nullptr;
  HHOOK keyboard_ = nullptr;
  HHOOK mouse_ = nullptr;
  HWINEVENTHOOK foreground_events_ = nullptr;
  HWINEVENTHOOK focus_events_ = nullptr;
  HPOWERNOTIFY power_ = nullptr;
  bool session_notifications_ = false;
};

}  // namespace textlib::win32
