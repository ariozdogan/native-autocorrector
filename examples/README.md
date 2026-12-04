# Examples

- `monitor`: manual test of the input hooks. Shows counts, paused state and reset
  reasons, never keys, text or program names. Ctrl+C stops it; it also stops after five
  minutes.
- `textlib_password_box`: a window with a normal box and a classic password box, for
  checking password detection with the monitor. Source: `src/win32/tools/`.
- `textlib_typing_check`: a window that compares the library's buffer with its own text
  box, showing only match or differs and the lengths. Source: `src/win32/tools/`.
- `textlib_autofix`: fixes "teh" and "adn" to try edits, in its own box unless started
  with `--anywhere`; `--delay` waits a second first. Source: `src/win32/tools/`.
