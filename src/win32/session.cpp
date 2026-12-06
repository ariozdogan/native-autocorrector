// Win32: Session and its worker thread.
#include <textlib/textlib.hpp>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "core/denylist_store.hpp"
#include "core/editor.hpp"
#include "core/engine.hpp"
#include "core/event_processor.hpp"
#include "hook_thread.hpp"
#include "injector.hpp"
#include "key_translator.hpp"
#include "uia_probe.hpp"
#include "win32_system.hpp"

namespace textlib {
namespace {

constexpr DWORD kWorkerWaitMs = 250;

// Set on a worker thread to its session.
thread_local const void* t_worker_of = nullptr;

// Everything that exists only while a session runs.
struct Running {
  Running(const Session::Options& options, const ProcessDenylist& denylist, HANDLE wake,
          HANDLE edit_done)
      : hooks(queue, wake, edit_done),
        system(hooks),
        translator(system),
        processor({options.max_buffer, options.skip_password_fields}, denylist, system,
                  system, translator, system, fields),
        engine(processor, queue, system, hooks),
        injector(hooks, edit_done),
        editor({options.max_edit_backspaces}, engine, processor, queue, system, injector) {}

  ~Running() {
    hooks.stop();
    // Unprocessed events hold typed keys; consuming them zeroes the slots.
    queue.discard_if_lost();
    for (core::InputEvent event; queue.pop(event);) {
    }
  }

  core::InputQueue queue;
  win32::HookThread hooks;
  win32::Win32System system;
  win32::Win32Translator translator;
  win32::UiaFieldProbe fields;
  core::EventProcessor processor;
  core::Engine engine;
  win32::Win32Injector injector;
  core::Editor editor;
};

}  // namespace

// Locks: `lifecycle` serialises start and stop; `state` guards everything the
// worker shares with callers; `listening` is held during each Listener call.
// Neither of the first two is ever held during a callback.
struct Session::Impl {
  explicit Impl(Options o) : options(std::move(o)) {}
  ~Impl() {
    stop();
    if (wake != nullptr) CloseHandle(wake);
    if (edit_done != nullptr) CloseHandle(edit_done);
  }

  bool on_worker() const { return t_worker_of == this; }

  Status start() {
    if (on_worker()) return {ErrorCode::AlreadyStarted};
    const std::lock_guard life(lifecycle);
    if (worker.joinable()) return {ErrorCode::AlreadyStarted};

    ProcessDenylist loaded;
    if (const Status status = core::load_denylist(loaded, options.denylist_defaults,
                                                  options.denylist_user,
                                                  options.denylist_extra);
        !status.ok())
      return status;

    const Status failed{ErrorCode::HookInstallFailed};
    if (wake == nullptr) wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (wake == nullptr) return failed;
    if (edit_done == nullptr) edit_done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (edit_done == nullptr) return failed;

    try {
      {
        const std::lock_guard lock(state);
        denylist = std::move(loaded);
      }
      auto next = std::make_unique<Running>(options, denylist, wake, edit_done);
      // Without it password fields could not be told apart, so nothing starts.
      if (options.skip_password_fields && !next->fields.start())
        return {ErrorCode::NotSupported};
      if (const Status status = next->hooks.start(); !status.ok()) return status;
      {
        const std::lock_guard lock(state);
        running = std::move(next);
        if (manual_pause) running->processor.pause(pending);
        running->processor.initialize(pending);
      }
      quit.store(false);
      worker = std::thread([this] { work(); });
    } catch (...) {
      discard();
      return failed;
    }
    return {};
  }

  void stop() {
    // Checked before locking: another thread may be waiting here for the worker.
    if (on_worker()) return;
    const std::lock_guard life(lifecycle);
    if (worker.joinable()) {
      quit.store(true);
      SetEvent(wake);
      worker.join();
    }
    discard();
  }

  void discard() {
    std::unique_ptr<Running> old;
    core::Notifications unsent;
    {
      const std::lock_guard lock(state);
      old = std::move(running);
      unsent.swap(pending);
    }
  }

  void work() {
    t_worker_of = this;
    while (!quit.load()) {
      WaitForSingleObject(wake, kWorkerWaitMs);
      if (quit.load()) break;
      core::Notifications batch;
      try {
        {
          const std::lock_guard lock(state);
          running->engine.step(GetTickCount(), pending);
          batch.swap(pending);
        }
        deliver(batch);
      } catch (...) {
        // Out of memory: what the buffer holds can no longer be trusted.
        const std::lock_guard lock(state);
        try {
          running->processor.clear(ResetReason::EventsLost, pending);
        } catch (...) {
        }
      }
    }
    t_worker_of = nullptr;
  }

  void deliver(const core::Notifications& batch) {
    for (const auto& n : batch) {
      const std::lock_guard lock(listening);
      if (listener == nullptr) continue;
      try {
        if (n.type == core::Notification::Type::Text)
          listener->on_text(n.appended, n.buffer, n.version);
        else
          listener->on_reset(n.reason, n.version);
      } catch (...) {
        // A listener must not take down the worker.
      }
    }
  }

  // Runs `change` on the processor if running, then wakes the worker to deliver
  // whatever it reported. Call with `state` held.
  template <class F>
  void apply(F change) {
    if (!running) return;
    change(running->processor);
    SetEvent(wake);
  }

  Status edit_denylist(std::u32string_view exe, bool deny) {
    const std::lock_guard lock(state);
    if (!running) return {ErrorCode::NotStarted};
    ProcessDenylist changed = denylist;
    if (const Status status = deny ? changed.add(exe) : changed.remove(exe); !status.ok())
      return status;
    const Status saved = core::save_user_denylist(changed, options.denylist_user);
    // An unsaved denial still applies; an unsaved allowance does not.
    if (!saved.ok() && !deny) return saved;
    denylist = std::move(changed);
    apply([&](core::EventProcessor& p) { p.denylist_changed(pending); });
    return saved;
  }

  const Options options;

  std::mutex lifecycle;
  std::thread worker;
  std::atomic<bool> quit{false};
  HANDLE wake = nullptr;
  HANDLE edit_done = nullptr;

  mutable std::mutex state;
  ProcessDenylist denylist;
  std::unique_ptr<Running> running;
  core::Notifications pending;
  bool manual_pause = false;

  // Recursive, so a callback may call set_listener().
  std::recursive_mutex listening;
  Listener* listener = nullptr;
};

Session::Session(Options options) : impl_(std::make_unique<Impl>(std::move(options))) {}
Session::~Session() = default;
Session::Session(Session&&) noexcept = default;
Session& Session::operator=(Session&&) noexcept = default;

Status Session::start() { return impl_->start(); }
void Session::stop() { impl_->stop(); }

void Session::set_listener(Listener* listener) {
  const std::lock_guard lock(impl_->listening);
  impl_->listener = listener;
}

Snapshot Session::snapshot() const {
  const std::lock_guard lock(impl_->state);
  if (!impl_->running) return {};
  const auto& buffer = impl_->running->processor.buffer();
  return {std::u32string(buffer.view()), buffer.version()};
}

Status Session::apply_edit(const Edit& edit) {
  const std::lock_guard lock(impl_->state);
  if (!impl_->running) return {ErrorCode::NotStarted};
  Status status{ErrorCode::InjectionFailed};
  try {
    status = impl_->running->editor.apply(edit, impl_->pending);
  } catch (...) {
    // Out of memory part way through: the buffer cannot be trusted.
    try {
      impl_->running->processor.clear(ResetReason::Interrupted, impl_->pending);
    } catch (...) {
    }
  }
  SetEvent(impl_->wake);  // to deliver notifications and handle what is queued
  return status;
}

void Session::clear_buffer(ResetReason reason) {
  const std::lock_guard lock(impl_->state);
  impl_->apply([&](core::EventProcessor& p) { p.clear(reason, impl_->pending); });
}

void Session::pause() {
  const std::lock_guard lock(impl_->state);
  impl_->manual_pause = true;
  impl_->apply([&](core::EventProcessor& p) { p.pause(impl_->pending); });
}

void Session::resume() {
  const std::lock_guard lock(impl_->state);
  impl_->manual_pause = false;
  impl_->apply([](core::EventProcessor& p) { p.resume(); });
}

Session::Stats Session::stats() const {
  const std::lock_guard lock(impl_->state);
  Stats stats;
  stats.paused = impl_->manual_pause;
  if (!impl_->running) return stats;
  const auto& counts = impl_->running->processor.stats();
  stats.events = counts.events;
  stats.text_keys = counts.text_keys;
  stats.backspaces = counts.backspaces;
  stats.resets = counts.resets;
  stats.hook_reinstalls = impl_->running->engine.reinstalls();
  stats.running = true;
  stats.paused = impl_->running->processor.paused();
  return stats;
}

Status Session::deny_process(std::u32string_view exe) {
  return impl_->edit_denylist(exe, true);
}

Status Session::allow_process(std::u32string_view exe) {
  return impl_->edit_denylist(exe, false);
}

std::vector<ProcessDenylist::Entry> Session::denied_processes() const {
  const std::lock_guard lock(impl_->state);
  if (!impl_->running) return {};
  return impl_->denylist.entries();
}

}  // namespace textlib
