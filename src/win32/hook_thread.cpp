#include "hook_thread.hpp"
#include "marker_key.hpp"

#include <wtsapi32.h>

#include <random>

#include "core/injection_tag.hpp"

namespace textlib::win32 {
namespace {

constexpr UINT kStopMessage = WM_APP + 1;
constexpr UINT kReinstallMessage = WM_APP + 2;
constexpr wchar_t kWindowClass[] = L"textlib.hook_window";
constexpr DWORD kReplayPollMs = 10;
constexpr DWORD kReplayRetryMs = 50;

// Hook callbacks carry no context pointer, hence one instance per process.
std::atomic<HookThread*> g_running{nullptr};

// Random per run, so other programs cannot easily imitate our injected input.
std::uintptr_t random_tag() {
  std::random_device device;
  std::uintptr_t tag = 0;
  for (std::size_t i = 0; i < sizeof(tag) / 4; ++i)
    tag = static_cast<std::uintptr_t>((static_cast<std::uint64_t>(tag) << 32) | device());
  return tag;
}

bool query_session_locked() {
  WTSINFOEXW* info = nullptr;
  DWORD bytes = 0;
  if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION,
                                   WTSSessionInfoEx,
                                   reinterpret_cast<LPWSTR*>(&info), &bytes))
    return false;  // lock notifications still arrive
  // WTS_SESSIONSTATE_LOCK is 0 on Windows 10 and later.
  const bool locked = bytes >= sizeof(WTSINFOEXW) && info->Level == 1 &&
                      info->Data.WTSInfoExLevel1.SessionFlags == 0;
  WTSFreeMemory(info);
  return locked;
}

}  // namespace

HookThread::HookThread(core::InputQueue& queue, HANDLE wake, HANDLE edit_done)
    : queue_(queue),
      wake_(wake),
      edit_done_(edit_done),
      own_tag_(core::make_tag_base(random_tag())) {}

HookThread::~HookThread() { stop(); }

Status HookThread::start() {
  HookThread* expected = nullptr;
  if (!g_running.compare_exchange_strong(expected, this))
    return {ErrorCode::AlreadyStarted};

  const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (ready == nullptr) {
    g_running.store(nullptr);
    return {ErrorCode::HookInstallFailed};
  }
  try {
    thread_ = std::thread([this, ready] { run(ready); });
  } catch (...) {
    CloseHandle(ready);
    g_running.store(nullptr);
    return {ErrorCode::HookInstallFailed};
  }
  WaitForSingleObject(ready, INFINITE);
  CloseHandle(ready);

  if (!started_) {
    thread_.join();
    g_running.store(nullptr);
    return {ErrorCode::HookInstallFailed};
  }

  replay_quit_.store(false);
  release_requested_.store(-1);
  replay_wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  if (replay_wake_ != nullptr) {
    try {
      replayer_ = std::thread([this] { replay_loop(); });
    } catch (...) {
    }
  }
  if (!replayer_.joinable()) {
    stop();
    return {ErrorCode::HookInstallFailed};
  }
  return {};
}

void HookThread::stop() {
  if (!thread_.joinable()) return;
  // The message queue exists, so this only fails if it is momentarily full.
  while (!PostThreadMessageW(thread_id_, kStopMessage, 0, 0)) Sleep(10);
  thread_.join();
  started_ = false;
  stop_replayer();  // after the hooks are gone, so nothing new is held
  g_running.store(nullptr);
}

void HookThread::stop_replayer() {
  if (replayer_.joinable()) {
    replay_quit_.store(true);
    SetEvent(replay_wake_);
    replayer_.join();
  }
  if (replay_wake_ != nullptr) CloseHandle(replay_wake_);
  replay_wake_ = nullptr;
}

void HookThread::release_hold(std::uint8_t id) {
  release_requested_.store(id);
  if (replay_wake_ != nullptr) SetEvent(replay_wake_);
}

bool HookThread::locked() const { return locked_.load(); }

std::uintptr_t HookThread::tag_base() const { return own_tag_; }

std::uint32_t HookThread::last_hook_event_ms() { return last_event_ms_.load(); }

void HookThread::reinstall() {
  if (!thread_.joinable()) return;
  last_event_ms_.store(GetTickCount());
  PostThreadMessageW(thread_id_, kReinstallMessage, 0, 0);
}

void HookThread::run(HANDLE ready) {
  thread_id_ = GetCurrentThreadId();
  MSG message;
  PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue

  started_ = install();
  const bool running = started_;
  SetEvent(ready);

  if (running) {
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
      if (message.hwnd == nullptr && message.message == kStopMessage) break;
      if (message.hwnd == nullptr && message.message == kReinstallMessage) {
        uninstall_hooks();
        install_hooks();  // on failure the watchdog tries again later
        continue;
      }
      DispatchMessageW(&message);
    }
  }
  uninstall();
}

bool HookThread::install() {
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = &HookThread::window_proc;
  window_class.hInstance = instance;
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassExW(&window_class)) return false;

  // Hidden, but top-level: message-only windows miss power broadcasts.
  window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, instance, nullptr);
  if (window_ == nullptr) return false;

  session_notifications_ =
      WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION) != FALSE;
  if (!session_notifications_) return false;
  power_ = RegisterSuspendResumeNotification(window_, DEVICE_NOTIFY_WINDOW_HANDLE);
  if (power_ == nullptr) return false;

  // Queried after registering, so no change can fall between the two.
  lock_state_ = {};
  lock_state_.set_session_locked(query_session_locked());
  locked_.store(lock_state_.locked());

  foreground_events_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                       nullptr, &HookThread::focus_proc, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
  focus_events_ = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, nullptr,
                                  &HookThread::focus_proc, 0, 0, WINEVENT_OUTOFCONTEXT);
  if (foreground_events_ == nullptr || focus_events_ == nullptr) return false;

  last_event_ms_.store(GetTickCount());
  return install_hooks();
}

void HookThread::uninstall() {
  uninstall_hooks();
  if (focus_events_ != nullptr) UnhookWinEvent(focus_events_);
  if (foreground_events_ != nullptr) UnhookWinEvent(foreground_events_);
  if (power_ != nullptr) UnregisterSuspendResumeNotification(power_);
  if (session_notifications_) WTSUnRegisterSessionNotification(window_);
  if (window_ != nullptr) DestroyWindow(window_);
  UnregisterClassW(kWindowClass, GetModuleHandleW(nullptr));
  focus_events_ = foreground_events_ = nullptr;
  power_ = nullptr;
  session_notifications_ = false;
  window_ = nullptr;
}

bool HookThread::install_hooks() {
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  keyboard_ = SetWindowsHookExW(WH_KEYBOARD_LL, &HookThread::keyboard_proc, instance, 0);
  mouse_ = SetWindowsHookExW(WH_MOUSE_LL, &HookThread::mouse_proc, instance, 0);
  if (keyboard_ != nullptr && mouse_ != nullptr) return true;
  uninstall_hooks();
  return false;
}

void HookThread::uninstall_hooks() {
  if (keyboard_ != nullptr) UnhookWindowsHookEx(keyboard_);
  if (mouse_ != nullptr) UnhookWindowsHookEx(mouse_);
  keyboard_ = mouse_ = nullptr;
}

void HookThread::push(const core::InputEvent& event) {
  queue_.push(event);  // a full queue is remembered and handled by the worker
  SetEvent(wake_);
}

void HookThread::push_kind(core::EventKind kind, HWND window) {
  core::InputEvent event;
  event.kind = kind;
  event.time_ms = GetTickCount();
  event.window = reinterpret_cast<std::uintptr_t>(window);
  push(event);
}

void HookThread::apply(std::optional<core::EventKind> change) {
  if (!change) return;
  locked_.store(lock_state_.locked());
  push_kind(*change, nullptr);
}

void HookThread::push_marker(core::EventKind kind, std::uint8_t id) {
  core::InputEvent event;
  event.kind = kind;
  event.origin = core::Origin::Self;
  event.scan = id;
  push(event);
  SetEvent(edit_done_);
}

void HookThread::push_key(WPARAM wparam, const KBDLLHOOKSTRUCT& key, core::Origin origin) {
  core::InputEvent event;
  event.kind = (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN) ? core::EventKind::KeyDown
                                                                  : core::EventKind::KeyUp;
  event.origin = origin;
  event.vk = static_cast<std::uint16_t>(key.vkCode);
  event.scan = static_cast<std::uint16_t>(key.scanCode);
  event.extended = (key.flags & LLKHF_EXTENDED) != 0;
  event.time_ms = key.time;
  event.window = reinterpret_cast<std::uintptr_t>(GetForegroundWindow());
  push(event);
}

bool HookThread::intercept(WPARAM wparam, const KBDLLHOOKSTRUCT& key) {
  const bool injected = (key.flags & LLKHF_INJECTED) != 0;
  const core::TagInfo tag = core::read_tag(injected, key.dwExtraInfo, own_tag_);

  if (tag.ours) {
    switch (tag.kind) {
      case core::TagKind::Body:  // our own edit: not queued
        return false;
      case core::TagKind::EditEnd:
        push_marker(core::EventKind::EditDone, tag.edit_id);
        return false;
      case core::TagKind::EditStart:
        hold_.start(tag.edit_id, GetTickCount());
        push_marker(core::EventKind::EditStarted, tag.edit_id);
        SetEvent(replay_wake_);  // to watch the time limit
        return true;
      case core::TagKind::Replay:  // the user's key, arriving now
        push_key(wparam, key, core::Origin::User);
        return false;
      case core::TagKind::Release: {
        const auto release = hold_.on_release_marker(tag.edit_id);
        if (release.broken) push_marker(core::EventKind::HoldBroken, tag.edit_id);
        if (release.replay_again) release_hold(tag.edit_id);
        return true;
      }
    }
  }

  if (!injected) {
    core::HeldKey held;
    held.vk = static_cast<std::uint16_t>(key.vkCode);
    held.scan = static_cast<std::uint16_t>(key.scanCode);
    held.extended = (key.flags & LLKHF_EXTENDED) != 0;
    held.down = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
    switch (hold_.on_key(held, GetTickCount())) {
      case core::KeyHold::Decision::Held:
        return true;  // queued when it is replayed
      case core::KeyHold::Decision::PassBroken:
        push_marker(core::EventKind::HoldBroken, hold_.id());
        release_hold(hold_.id());
        break;
      case core::KeyHold::Decision::Pass:
        break;
    }
  }
  push_key(wparam, key, core::origin_of(injected, key.dwExtraInfo, own_tag_));
  return false;
}

// Runs inside the system's input path: decide, record and return. No allocation,
// translation, logging, buffer access or SendInput here.
LRESULT CALLBACK HookThread::keyboard_proc(int code, WPARAM wparam, LPARAM lparam) {
  HookThread* self = g_running.load(std::memory_order_acquire);
  if (code == HC_ACTION && self != nullptr) {
    self->last_event_ms_.store(GetTickCount());
    if (self->intercept(wparam, *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam)))
      return 1;
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

void HookThread::replay_loop() {
  DWORD retried = 0;
  while (true) {
    WaitForSingleObject(replay_wake_, hold_.holding() ? kReplayPollMs : INFINITE);
    if (replay_quit_.load()) break;
    int requested = release_requested_.exchange(-1);
    const DWORD now = GetTickCount();
    // Holding ends by itself, even if whoever asked for it has stalled.
    if (hold_.expired(now) && now - retried >= kReplayRetryMs) {
      hold_.expire();
      requested = hold_.id();
      retried = now;
    }
    if (requested >= 0 && requested == hold_.id())
      replay(static_cast<std::uint8_t>(requested), true);
  }
  replay(hold_.id(), false);  // stopping: give back whatever is still held
}

// Held keys are typed text: only fixed storage here, zeroed afterwards.
void HookThread::replay(std::uint8_t id, bool with_marker) {
  core::HeldKey keys[core::KeyHold::kCapacity];
  INPUT inputs[core::KeyHold::kCapacity + 1] = {};
  const std::size_t count = hold_.take(keys);
  for (std::size_t i = 0; i < count; ++i) {
    inputs[i].type = INPUT_KEYBOARD;
    inputs[i].ki.wVk = keys[i].vk;
    inputs[i].ki.wScan = keys[i].scan;
    inputs[i].ki.dwFlags = (keys[i].extended ? KEYEVENTF_EXTENDEDKEY : 0) |
                           (keys[i].down ? 0 : KEYEVENTF_KEYUP);
    inputs[i].ki.dwExtraInfo = core::make_tag(own_tag_, core::TagKind::Replay);
  }
  std::size_t total = count;
  if (with_marker) {
    INPUT& marker = inputs[total++];
    marker.type = INPUT_KEYBOARD;
    marker.ki.wVk = kMarkerKey;
    marker.ki.dwFlags = KEYEVENTF_KEYUP;
    marker.ki.dwExtraInfo = core::make_tag(own_tag_, core::TagKind::Release, id);
  }
  if (total != 0 &&
      SendInput(static_cast<UINT>(total), inputs, sizeof(INPUT)) != total)
    hold_.abort();  // refused: do not go on swallowing keys
  SecureZeroMemory(keys, sizeof(keys));
  SecureZeroMemory(inputs, sizeof(inputs));
}

LRESULT CALLBACK HookThread::mouse_proc(int code, WPARAM wparam, LPARAM lparam) {
  HookThread* self = g_running.load(std::memory_order_acquire);
  if (code == HC_ACTION && self != nullptr) {
    // Movement and scrolling only show the watchdog that the hooks are alive.
    self->last_event_ms_.store(GetTickCount());
    if (wparam == WM_LBUTTONDOWN || wparam == WM_RBUTTONDOWN ||
        wparam == WM_MBUTTONDOWN || wparam == WM_XBUTTONDOWN) {
      const auto& mouse = *reinterpret_cast<const MSLLHOOKSTRUCT*>(lparam);
      core::InputEvent event;
      event.kind = core::EventKind::MouseDown;
      event.origin = core::origin_of((mouse.flags & LLMHF_INJECTED) != 0,
                                     mouse.dwExtraInfo, self->own_tag_);
      event.time_ms = mouse.time;
      event.window = reinterpret_cast<std::uintptr_t>(GetForegroundWindow());
      self->push(event);
    }
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

LRESULT CALLBACK HookThread::window_proc(HWND window, UINT message, WPARAM wparam,
                                         LPARAM lparam) {
  HookThread* self = g_running.load(std::memory_order_acquire);
  if (self != nullptr) {
    if (message == WM_WTSSESSION_CHANGE) {
      if (wparam == WTS_SESSION_LOCK)
        self->apply(self->lock_state_.set_session_locked(true));
      else if (wparam == WTS_SESSION_UNLOCK)
        self->apply(self->lock_state_.set_session_locked(false));
      return 0;
    }
    if (message == WM_POWERBROADCAST) {
      if (wparam == PBT_APMSUSPEND)
        self->apply(self->lock_state_.set_asleep(true));
      else if (wparam == PBT_APMRESUMEAUTOMATIC || wparam == PBT_APMRESUMESUSPEND)
        self->apply(self->lock_state_.set_asleep(false));
      return TRUE;
    }
  }
  if (message == WM_CLOSE) return 0;  // only stop() ends this window
  return DefWindowProcW(window, message, wparam, lparam);
}

void CALLBACK HookThread::focus_proc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
  HookThread* self = g_running.load(std::memory_order_acquire);
  if (self != nullptr)
    self->push_kind(core::EventKind::FocusChanged, GetForegroundWindow());
}

}  // namespace textlib::win32
