# CLAUDE.md

C++20 Windows library `textlib` (placeholder name): captures typed text system-wide and
edits it, for a spellcheck/autocorrect tool. See README.md for scope.

## Git rules (strict)

- Do NOT run `git init`, `git add`, `git commit`, add remotes, or push. The owner manages
  the repository. Read-only commands (`git status`, `git diff`, `git log`) are fine once a
  repo exists.

## Build commands

```
cmake --preset msvc                  # configure (VS 2026 generator, x64); fetches Catch2
cmake --build --preset msvc-debug    # build
ctest --preset msvc-debug            # run tests
cmake --build --preset msvc-release  # release build
cmake --preset mingw && cmake --build --preset mingw && ctest --preset mingw   # secondary
```

MSVC is the primary toolchain; keep MinGW compiling where practical.

## Architecture

- Three layers: public API (`include/textlib`), pure core (`src/core`, no Win32),
  Win32 backend (`src/win32`, the only place `windows.h` is allowed).
- Core talks to Win32 only through small interfaces (Injector, KeyTranslator, Clock) so
  tests use fakes. Future backends (UIA/TSF) implement the same interfaces; don't build
  them in v1.
- Static library, C++20 (no `std::expected`; use `textlib::Status`), no exceptions across
  the public boundary.

## Hard rules

- Public headers must NOT include `windows.h` or other Win32 headers.
- Buffer and edit logic must be unit-testable without Win32 (no Win32 in `src/core`).
- Strings are UTF-32 (`char32_t`); offsets are code points. Convert at the API edge.
- **Privacy:** never log, print, persist, or dump typed text or buffer contents (not even
  in debug builds or test failure messages for real input). Zero the buffer when cleared.
  Skip password fields where detectable.

## Threading model

- Hook thread: installs `WH_KEYBOARD_LL` and `WH_MOUSE_LL`, runs a `GetMessage` loop. The
  callback ONLY pushes an event onto a lock-free SPSC queue and returns. No allocation,
  translation, logging, buffer access, or `SendInput` inside the callback (the system
  removes slow hooks after `LowLevelHooksTimeout`).
- Worker thread: drains the queue, translates keys (`ToUnicodeEx` with the foreground
  thread's layout and flag 0x4 so dead-key state isn't consumed), updates the buffer,
  runs edits, invokes the Listener.

## Injection rules

- All injected input carries a magic `dwExtraInfo` tag; the hook ignores tagged events.
- Edits are a state machine (Idle -> Applying -> Idle). Real keys typed during an edit
  are queued; if one interleaves with injected input, reset the buffer and return
  `ErrorCode::Interrupted`. Stale edits (buffer generation changed) return `StaleEdit`.
- Replacement text uses `KEYEVENTF_UNICODE` (surrogate pairs = two events); deletion uses
  `VK_BACK`.

## Buffer reset triggers

Mouse click, focus change, navigation keys, shortcuts (Ctrl+/Alt+ combos, except AltGr =
Ctrl+Alt), IME composition, password field, session lock, overflow past `max_buffer`.

## Known limitations (document, don't hide)

UIPI (no input to/from elevated windows), no password detection in browsers/UWP without UIA,
IME composition invisible, grapheme-vs-codepoint backspace differences, paste/voice/emoji
panel change text without key events.

## Testing

Catch2 v3 (pinned via FetchContent). Add tests under `tests/`; table-driven `SECTION`s
for buffer/planner logic. Tests must not require a real keyboard hook.

## Style

`/W4 /permissive- /utf-8` (MSVC), `-Wall -Wextra -Wpedantic` (GCC). Keep warnings at zero.
