// textlib public API (v1, declarations only).
//
// RULES: this header must never include <windows.h> or any Win32 header.
// Nothing here is implemented yet; see CLAUDE.md for the plan.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace textlib {

// ---------------------------------------------------------------- status ---

enum class ErrorCode {
  Ok = 0,
  AlreadyStarted,
  NotStarted,
  HookInstallFailed,
  InvalidEdit,       // span out of range of the buffer
  StaleEdit,         // buffer changed since the edit was planned
  Interrupted,       // user typed while the edit was being applied
  InjectionFailed,   // SendInput rejected (e.g. UIPI, elevated target)
  Paused,            // capture paused (password field or manual pause)
};

// Exception-free result type for the library boundary.
struct Status {
  ErrorCode code = ErrorCode::Ok;
  constexpr bool ok() const noexcept { return code == ErrorCode::Ok; }
};

// ----------------------------------------------------------------- types ---

// Text is UTF-32: one element is one code point. Offsets are code points
// counted from the start of the buffer (the text before the caret).
struct Edit {
  std::size_t start;
  std::size_t length;
  std::u32string replacement;
};

enum class ResetReason {
  Manual,
  MouseClick,
  FocusChange,
  Navigation,    // arrows, Home/End, PgUp/PgDn, ...
  Shortcut,      // Ctrl+V, Ctrl+Z, ... (not AltGr)
  PasswordField,
  Ime,
  Overflow,
  SessionLock,
  Interrupted,
};

// Receives events on the library's worker thread. Implementations must not
// call back into Session::stop() from a callback.
class Listener {
 public:
  virtual ~Listener() = default;
  // Text was appended to the buffer. `buffer` is the full buffer afterwards.
  virtual void on_text(std::u32string_view appended, std::u32string_view buffer) = 0;
  // The buffer was cleared because it can no longer be trusted.
  virtual void on_reset(ResetReason reason) = 0;
};

// Utility conversions at the API edge (UTF-8 <-> UTF-32, UTF-16 <-> UTF-32).
std::u32string from_utf8(std::string_view s);
std::string to_utf8(std::u32string_view s);
std::u32string from_utf16(std::u16string_view s);
std::u16string to_utf16(std::u32string_view s);

// --------------------------------------------------------------- session ---

class Session {
 public:
  struct Options {
    std::size_t max_buffer = 256;     // code points kept before the caret
    bool skip_password_fields = true; // clear and pause until focus changes
  };

  explicit Session(Options options);
  Session() : Session(Options{}) {}
  ~Session();
  Session(Session&&) noexcept;
  Session& operator=(Session&&) noexcept;
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  // Installs the hooks on a dedicated thread and starts the worker thread.
  Status start();
  void stop();

  // `listener` must outlive the session or be cleared with nullptr.
  void set_listener(Listener* listener);

  // Snapshot copy of the text before the caret.
  std::u32string buffer() const;

  // Replaces [start, start+length) with `replacement` using backspaces and
  // SendInput, then retypes whatever followed the span.
  Status apply_edit(const Edit& edit);

  void clear_buffer(ResetReason reason = ResetReason::Manual);
  void pause();
  void resume();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace textlib
