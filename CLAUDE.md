# CLAUDE.md

C++20 Windows library `textlib` (placeholder name): captures typed text system-wide and
edits it. `autocorrect/` holds the program built on it. See README.md for scope. Open
source under MIT; one repository for both.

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
- Core talks to Win32 only through small interfaces (Injector, KeyTranslator, FieldProbe)
  so tests use fakes. UI Automation is used only to ask about password fields; don't build
  UIA or TSF backends for reading or editing text.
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
  callback reads the foreground window handle (`GetForegroundWindow`, nothing else about
  it) and the tick count, then ONLY pushes an event onto a lock-free SPSC queue (or, during an
  edit, moves the key into the fixed hold buffer and swallows it), signals and returns. No allocation,
  translation, logging, buffer access, or `SendInput` inside the callback (the system
  removes slow hooks after `LowLevelHooksTimeout`).
- Worker thread: drains the queue, translates keys (`ToUnicodeEx` with the focused
  control's thread layout and flag 0x4 so dead-key state isn't consumed), updates the buffer,
  runs edits, invokes the Listener.

## Injection rules

- Injected input carries a per-run tag in `dwExtraInfo` (`core/injection_tag`) giving
  its kind and edit number. The hook does not queue our edit events, only markers.
- `core::Editor` runs an edit on the caller's thread with the session's state lock held:
  drain, recheck focus, check (`EditTooLong`, `KeysHeld` for Ctrl, Alt or Win; Shift is
  allowed), begin holding, wait for `EditStarted`, plan again so keys that got in first
  are retyped, send one `SendInput` batch, wait for `EditDone`, commit, release. Each
  wait is up to 500 ms. Every path after beginning releases.
- Holding (`core::KeyHold`): the hook swallows the user's keys (never injected ones)
  between our start marker and release. A replayer thread in `HookThread` sends them,
  followed by a release marker; keys arriving meanwhile stay held. Holding ends by itself
  after 200 ms (replayer) and unconditionally at 400 ms or 64 held keys (callback), which
  queues `HoldBroken`. Replayed keys are queued and processed as the user's own.
- The two marker events are swallowed and never reach programs.
- A key press (except Shift, Caps Lock and volume), click, focus change or lock before
  `EditDone`, a broken hold or lost events give `Interrupted`; a refused or unseen batch
  gives `InjectionFailed`. Both reset the buffer with `ResetReason::Interrupted`.
- The mouse is not held: interference from it is only detected.
- Replacement text uses `KEYEVENTF_UNICODE` (surrogate pairs = two units); deletion uses
  `VK_BACK`.
- Windows 11 Notepad with spell check and autocorrect on loses or damages injected edits,
  whether sent as `KEYEVENTF_UNICODE` or as key presses; with both off, `send_check` got
  every method right. Check an app's own text features before changing how input is sent.

## Event processing

- `core::EventProcessor` owns the buffer, gate and modifier tracker; `core::Engine` is one
  worker iteration (drain the queue, then the watchdog). Neither owns a thread.
- Focus is the pair (window, focused control) and is rechecked on every key press.
- Listener calls are collected as `core::Notification`s, to be delivered without locks.
  While paused, text and routine resets are silent; the start of a denylist, password,
  unverified-field or manual pause and a session lock are reported. Keys are never
  translated while paused.
- With `skip_password_fields`, `FieldProbe` is asked before every Text and Backspace key
  that nothing else pauses, and by the editor before it holds keys. Password and Unknown
  clear the buffer and pause until it answers Other or focus changes: fail closed.
- The editor sends nothing if `hold_budget_ms` (150) has passed since holding began,
  since probing keys that got in first can outlast the hold.
- Watchdog reinstalls back off from 2 s, doubling to 60 s, until the hooks deliver again.
- `Session` (`src/win32/session.cpp`) runs one worker thread. Listener calls happen only
  there, with no state lock held.
- `apply_edit`, `deny_process` and `allow_process` return `NotStarted` when not running.
  An unsaved denial still applies; an unsaved allowance does not.
- One running Session per process.

## Windows layer

- `HookThread` is the queue's only producer: both hooks, focus events and lock and
  sleep messages arrive on it. Its window is hidden but top-level (message-only windows
  miss power broadcasts). Sleep counts as a lock (`core::LockState`).
- `UiaFieldProbe` is the one deliberate exception to leaving other programs alone: it asks
  UI Automation for the focused element's IsPassword and nothing else (never a name or
  value), on its own MTA thread that owns no window, waiting at most 150 ms. It answers
  Other for this process's own windows, to avoid waiting on the caller's own thread.
- `Win32System` never sends messages to other programs' windows. Every classic console
  window is reported as `conhost.exe`; a Store app whose real process cannot be found is
  unknown, so denied. Class and password rules live in `core/window_rules`.
- `examples/monitor` shows only counts, states and reset reasons, and stops after five
  minutes. Keep it that way.
- `field_check` installs no hooks; it shows what UI Automation says about the focused
  control (program, control kind, password or not, time taken) and must never ask for a
  control's name or value.
- Tests never install hooks. Real capture is checked by hand with the monitor.
- `examples` also builds test windows from `src/win32/tools`: a password box; a typing
  check that compares the buffer with its own box and shows only match or differs and
  lengths; and `autofix`, which fixes two fixed typos in its own box (other programs only
  with `--anywhere`) and shows only counts and results. `send_check` installs no hooks and
  types made-up lines into a blank Notepad document to compare ways of sending text
  (`--keys`: only key presses, twenty lines; `--pacing`: smaller and slower pieces;
  `--text`: the text-character methods).
- To verify by hand: the initial and resynced Caps Lock state (`GetKeyState` off the
  hook thread may lag). If wrong, read it in the keyboard callback instead.

## English input only

- Text is captured only on English keyboard layouts (primary language of the HKL) and
  only if every character produced is printable ASCII. Anything else resets with
  `UnsupportedInput`.
- Dead keys are never composed: the dead key resets, and so does the next text key
  (untranslated) or Backspace.
- Only Shift and Caps Lock reach translation. Every Ctrl, Alt (including AltGr) or Win
  combination resets.
- Limits: a Caps Lock turned off by Shift (a Windows option) is not tracked; apps that
  change text themselves (autocorrect, autocomplete, inserted brackets) make the buffer
  wrong. An edit there can delete the wrong characters,
  which is not detected.

## Input policy

- Only the user's own input is captured. Input injected by another program adds no text and
  resets the buffer (`InjectedInput`); its modifier keys are still tracked. Our own tagged
  events are ignored. This excludes on-screen keyboards, text expanders and remapped keys.
- Enter and Tab reset the buffer. Unlisted keys reset (fail closed).
- A `Text` key that translates to nothing usable must reset.
- A full event queue discards everything queued and reports `EventsLost`.
- `core::HookWatchdog` detects silently removed hooks (heuristic); reinstalling resets the
  buffer, resyncs modifiers and counts as the last hook event.

## Buffer reset triggers

Mouse click, focus change, navigation keys, shortcuts (any Ctrl, Alt or Win combo),
unsupported (non-English) input, IME composition, password field (or one that cannot be
checked), session lock.
A full buffer is not a reset: it drops its oldest half, keeps the new text and bumps the
version, so edits planned earlier are stale. Never clear it for being full.

## Buffer versioning

- Edits are tied to a buffer version. An older version is accepted only if text has just
  been appended since (the appended text is retyped); any other change means `StaleEdit`.
  Version 0 must match exactly. `commit_plan` requires the exact planned version.
- `TextBuffer::backspace()` on an empty buffer returns `ErrorCode::BufferEmpty` and does
  NOT change the version.
- The layer handling real keystrokes MUST call `TextBuffer::invalidate()` when that
  backspace fails: the user's key may have changed text the buffer never saw.
  `invalidate()` bumps the version without touching the contents.

## Edit planning

- `Edit::buffer_version` ties an edit to the buffer state it was based on.
  `Listener` callbacks and `Session::snapshot()` supply the version; `on_text` also fires
  (with empty `appended`) when the user's backspace changes the buffer.
- `core::plan_edit` deletes from the caret back to the edit start, then types the
  replacement and the old tail. One backspace per code point; no prefix trimming.
- Never type control characters or line/paragraph separators: an edit whose replacement
  or retyped tail contains one is `InvalidEdit` (a retyped newline could send a message).
- `core::commit_plan` updates the buffer only after the plan was typed successfully.
- Limitation: apps that delete a whole emoji sequence or cluster with one backspace will
  delete too much when it lies in the retyped region.

## Process denylist

- `Options::denylist_extra` adds a program's own defaults (autocorrect denies
  `notepad.exe`); the user file can remove them like shipped ones.
- `ProcessDenylist` (public, pure C++) matches executable file names ignoring ASCII case
  only. Shipped defaults live in `config/denylist.ini` and are embedded at build time; the
  user file holds only `[add]` and `[remove]`.
- `core::CaptureGate` is the entry point for keystroke input. While the focused process is
  denied or unknown, the buffer is cleared, input is dropped and edits return `Paused`.
- The Win32 layer only supplies the process name (`core::ForegroundProcess`). It must check
  on each keystroke (cached per window), because focus notifications can arrive late, and
  drop denied keys before translating them.
- Not yet done (belongs to `Session`): loading and saving the files, thread safety,
  `start()` failing on an unreadable or invalid configured defaults file, and
  `deny_process`/`allow_process` saving immediately.
- Limits: renamed executables slip through; terminals embedded in other apps and
  browser-based password managers or remote desktops are not detected; Store apps may
  report `ApplicationFrameHost.exe`.

## Known limitations (document, don't hide)

UIPI (no input to/from elevated windows), password fields that do not declare themselves
(custom widgets, revealed passwords), a program still reporting the previous field for a
moment after focus moves,
IME composition invisible, grapheme-vs-codepoint backspace differences, paste/voice/emoji
panel change text without key events.

## Autocorrect program (`autocorrect/`)

- Uses only textlib's public header; textlib never depends on it. `corrector/` has no
  Windows and no textlib; `app/` has the logic; only `app/win32` may include `windows.h`.
- The word at the very start of the buffer is never corrected: after a reset or a trim it
  may be a fragment. Tests and tools must put a space before a word.
- Corrects after Space only. Order: ignored words, then the typo list (lower-case or
  capitalised), then guessing (lower-case only). Backspace immediately after a correction
  undoes it, and that word is then ignored until the program exits. Notices no newer
  than our own edit are ignored.
- Guessing (`corrector/noisy_channel`): a noisy channel model, P(word) from the counts
  times P(typed | word) for one slip (swap, missing, extra, wrong letter), against an
  "unknown real word" hypothesis from a letter-trigram model. Only words in no list, 4
  to 24 letters; the best needs a 0.90 share. Parameters are set by hand: nothing is
  fitted to unlicensed or user data. Choose settings with `autocorrect_evaluate` on the
  tuning half only; run `--final` to report, never to tune, and never tune against
  `tools/unchanged_final.txt` or copy either unchanged list into `leave_alone.txt`.
- The privacy rules apply. Typed words are wiped; the only write is a word the user asks
  to ignore. No logs.
- `data/typos.txt` was written for this project and is embedded at build time. Never list
  a real word as a typo. Do not copy lists or data without checking their terms.
- `data/words/` is third-party data under its own terms (`NOTICE.txt`; keep it with the
  files), except `leave_alone.txt`. `suggest.txt` and `real.txt` are generated by
  `tools/make_word_lists.py`; do not edit them by hand. They are copied next to the
  program at build time. Never copy `tools/unchanged_words.txt` into `leave_alone.txt`.
- Mitton's misspelling files state no terms: use them only locally, never commit them.
- Machine learning (later): train in Python, run in C++, only on public or generated data,
  never on the user's typing. The Aalto keystroke data is research/non-commercial only;
  decide before publishing a model trained on it.

## Testing

Catch2 v3 (pinned via FetchContent). Add tests under `tests/`; table-driven `SECTION`s
for buffer/planner logic. Tests must not require a real keyboard hook.

## Style

`/W4 /permissive- /utf-8` (MSVC), `-Wall -Wextra -Wpedantic` (GCC). Keep warnings at zero.
