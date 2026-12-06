// Exception-free result type for the library boundary. No Win32 headers here.
#pragma once

namespace textlib {

enum class ErrorCode {
  Ok = 0,
  AlreadyStarted,
  NotStarted,
  HookInstallFailed,
  InvalidEdit,       // span out of range of the buffer
  StaleEdit,         // buffer changed since the edit was planned
  Interrupted,       // user typed while the edit was being applied
  InjectionFailed,   // SendInput rejected (e.g. UIPI, elevated target)
  Paused,            // capture paused (password field, denied process or manual)
  BufferEmpty,       // backspace on an empty buffer; nothing changed
  Overflow,          // text did not fit the buffer, so the oldest was dropped
  InvalidName,       // not usable as an executable name (empty, a path, ...)
  NotListed,         // name is not on the denylist
  ConfigNotFound,    // a configured denylist file could not be read
  ConfigInvalid,     // a denylist file could not be parsed
  ConfigWriteFailed, // the user denylist file could not be saved
  NotSupported,      // not available in this version
  KeysHeld,          // Ctrl, Alt or Windows is down; nothing was sent
  EditTooLong,       // more backspaces than Options::max_edit_backspaces
};

struct Status {
  ErrorCode code = ErrorCode::Ok;
  constexpr bool ok() const noexcept { return code == ErrorCode::Ok; }
};

}  // namespace textlib
