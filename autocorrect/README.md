# autocorrect

A Windows tray program that fixes common typing mistakes as you type, built on `textlib`.
This first version uses a fixed list of typos; there is no machine learning yet.

## Run it

After building: `build/msvc/autocorrect/Debug/autocorrect.exe`. An icon appears in the
notification area; click it for the menu.

## What it does

- When you press Space after a listed typo, it is replaced (`teh ` becomes `the `).
  Lower-case and capitalised words only.
- Press Backspace straight away to get your own spelling back.
- Menu: pause or resume, always ignore the last undone word, open the settings folder,
  quit.

## Your files

In `%APPDATA%\native-autocorrector\`, all optional:

- `typos.txt`: your own entries, one `typo -> fix` per line.
- `ignore.txt`: words never to correct, one per line.
- `denylist.ini`: programs to add to or remove from the denylist.

Changes take effect after restarting. The program keeps no log and never saves what you
type; it writes to `ignore.txt` only when you choose "always ignore".

## Limits

- The last word before Enter is not corrected.
- Words typed while a correction is being made may be missed.
- Programs with their own autocorrect can conflict, and a wrong edit there is not detected.
- English only, and only where `textlib` can capture (see the main README).
