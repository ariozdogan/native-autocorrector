# textlib

A C++20 Windows library (name is a placeholder) that wraps the Win32 input APIs so a
system-wide spellcheck/autocorrect tool can capture typed text and edit it.

**Status:** early. Input hooks, English typed text, the buffer, the process denylist and
basic edits are implemented. Only English keyboard layouts and printable ASCII are
captured. Keys typed during an edit are held briefly and replayed after it; a mouse click
at that moment can still disturb it, which is reported.

## Autocorrect program

[autocorrect/](autocorrect/README.md) is a tray program built on the library.

## v1 scope

- Capture typed text system-wide with a low-level keyboard hook
- Keep a buffer of the text before the caret
- Replace a span via backspaces + `SendInput`, then retype what followed
- Clear the buffer when it can't be trusted (mouse click, focus change, navigation, shortcuts)

Out of scope: spellchecking, ML, TSF, and UI Automation beyond the password check.

## Build and test

Requires CMake 3.25+, Visual Studio 2026 or 2022 with the C++ workload (or MinGW-w64 + Ninja), and network access on
first configure (Catch2 is fetched).

```
cmake --preset msvc
cmake --build --preset msvc-debug
ctest --preset msvc-debug
```

## Trying the hooks

After building, run `build/msvc/examples/Debug/textlib_monitor.exe`. It shows counts,
states and reset reasons, never text, and stops after five minutes.
`textlib_typing_check.exe`, in the same folder, checks that captured text is correct, and
`textlib_autofix.exe` tries edits.

## Licence

MIT. See [LICENSE](LICENSE). The word lists in `autocorrect/data/words/` are third-party
data under their own terms; see [NOTICE.txt](autocorrect/data/words/NOTICE.txt).

## Privacy

Typed text is kept in memory only, never logged or saved. See `CLAUDE.md` for details.

Password fields are skipped: classic ones by their window, others (such as in browsers) by
asking Windows UI Automation about the focused field. If there is no answer, nothing is
captured. Fields that do not declare themselves as passwords, including passwords shown
as plain text, are not detected.

## Layout

```
include/textlib/   public headers (no windows.h)
src/               implementation (core/ is pure C++, win32/ is the only Win32 code)
tests/             Catch2 unit tests
examples/          manual test programs
autocorrect/       the autocorrect program
```
