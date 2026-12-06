// textlib public API (v1).
//
// RULES: this header must never include <windows.h> or any Win32 header.
// This version captures English text only; see CLAUDE.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <textlib/denylist.hpp>
#include <textlib/status.hpp>

namespace textlib {

// ----------------------------------------------------------------- types ---

// Text is UTF-32: one element is one code point. Offsets are code points
// counted from the start of the buffer (the text before the caret).
struct Edit {
  std::size_t start;
  std::size_t length;
  std::u32string replacement;
  // The buffer version this edit was based on. A mismatch is StaleEdit.
  std::uint64_t buffer_version = 0;
};

// The buffer and its version, read together.
struct Snapshot {
  std::u32string text;
  std::uint64_t version = 0;
};

enum class ResetReason {
  Manual,
  MouseClick,
  FocusChange,
  Navigation,    // arrows, Home/End, PgUp/PgDn, ...
  Shortcut,      // Ctrl+V, Ctrl+Z, ... (not AltGr)
  PasswordField,
  Ime,
  SessionLock,
  Interrupted,
  DeniedProcess,  // the focused process is on the denylist
  InjectedInput,  // another program injected input
  EventsLost,     // the event queue filled up, or the hooks were reinstalled
  UnsupportedInput,  // a key that did not produce plain English text
  UnverifiedField,   // could not find out whether the field is a password field
};

// Receives events on the library's worker thread. Implementations must not
// call back into Session::stop() from a callback.
class Listener {
 public:
  virtual ~Listener() = default;
  // The user changed the buffer. `appended` is empty when it changed some other
  // way (backspace). `buffer` and `version` describe the state afterwards. When
  // the buffer was full, older text is gone and offsets have moved.
  virtual void on_text(std::u32string_view appended, std::u32string_view buffer,
                       std::uint64_t version) = 0;
  // The buffer was cleared because it can no longer be trusted.
  virtual void on_reset(ResetReason reason, std::uint64_t version) = 0;
};

// Utility conversions at the API edge (UTF-8 <-> UTF-32, UTF-16 <-> UTF-32).
// Malformed input becomes U+FFFD.
std::u32string from_utf8(std::string_view s);
std::string to_utf8(std::u32string_view s);
std::u32string from_utf16(std::u16string_view s);
std::u16string to_utf16(std::u32string_view s);

// --------------------------------------------------------------- session ---

// Thread-safe. Only one Session per process can be running. All Listener calls
// come from the worker thread. Do not destroy a Session from a callback; a
// moved-from Session may only be destroyed or assigned to.
class Session {
 public:
  struct Options {
    // Code points kept before the caret. When full, the oldest half is dropped,
    // so the buffer may begin part way through a word, as it may after a reset.
    std::size_t max_buffer = 256;
    // Never capture in password fields. Classic password boxes are recognised by
    // their window. For others, UI Automation is asked before every captured key
    // and every edit, which can take up to 150 ms; without an answer nothing is
    // captured (UnverifiedField) and nothing is typed. start() fails with
    // NotSupported if UI Automation is unavailable. Windows of the calling
    // process are only checked the first way.
    bool skip_password_fields = true;
    std::size_t max_edit_backspaces = 64;  // longest edit apply_edit will type
    // Empty: use the built-in copy of config/denylist.ini. If set but unreadable
    // or invalid, start() fails.
    std::filesystem::path denylist_defaults;
    // The user's additions and removals. A missing file is fine. Empty: changes
    // are not saved.
    std::filesystem::path denylist_user;
    // File names this program denies on top of the defaults. The user file can
    // remove them. start() fails with InvalidName if one is not a file name.
    std::vector<std::u32string> denylist_extra;
  };

  // Counts and states only, never text.
  struct Stats {
    std::uint64_t events = 0, text_keys = 0, backspaces = 0, resets = 0,
                  hook_reinstalls = 0;
    bool running = false, paused = false;
  };

  explicit Session(Options options);
  Session() : Session(Options{}) {}
  ~Session();
  Session(Session&&) noexcept;
  Session& operator=(Session&&) noexcept;
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  // Installs the hooks on a dedicated thread and starts the worker thread.
  // AlreadyStarted if this or another Session is running.
  Status start();
  // Ignored when called from a Listener callback.
  void stop();

  // Returns after any callback running on another thread has finished.
  // `listener` must outlive the session or be cleared with nullptr.
  void set_listener(Listener* listener);

  // Copy of the text before the caret, with its version.
  Snapshot snapshot() const;

  // Replaces [start, start+length) with `replacement` in the focused program, by
  // sending backspaces and then typing the replacement and whatever followed the
  // span. Text typed since the edit's version is kept and retyped; any other
  // change makes it StaleEdit. Waits up to half a second, and may be called from
  // a Listener callback. Does not call the listener on success; use snapshot()
  // for the new version.
  //
  // The user's keys are held for the moment the edit takes and replayed behind
  // it. Replayed keys appear to other programs as software input.
  //
  // Nothing is sent on NotStarted, Paused, StaleEdit, InvalidEdit (span out of
  // range, or it would type a control character or line break), EditTooLong or
  // KeysHeld (Ctrl, Alt or Windows is down; try again later).
  // Interrupted: a click or focus change got in ahead of the edit, which may
  // have changed the wrong text, or holding had to end early. InjectionFailed:
  // Windows refused the input or it was never seen to arrive. Both reset the
  // buffer. The mouse is not held.
  //
  // Programs that change text themselves (autocomplete, autocorrect) can make an
  // edit delete the wrong characters. This cannot be detected.
  Status apply_edit(const Edit& edit);

  void clear_buffer(ResetReason reason = ResetReason::Manual);
  // Also works before start(), so a session can start paused.
  void pause();
  void resume();
  Stats stats() const;

  // Changes apply at once and are saved to Options::denylist_user. If saving
  // fails (ConfigWriteFailed), a denial still applies but an allowance does not.
  // NotStarted before start(); denied_processes() is then empty.
  Status deny_process(std::u32string_view exe);
  Status allow_process(std::u32string_view exe);
  std::vector<ProcessDenylist::Entry> denied_processes() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace textlib
