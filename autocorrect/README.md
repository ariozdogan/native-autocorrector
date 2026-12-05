# autocorrect

A Windows tray program that fixes common typing mistakes as you type, built on `textlib`.
It uses a list of known typos and word lists to guess others; there is no machine learning
yet.

## Run it

After building: `build/msvc/autocorrect/Debug/autocorrect.exe`. An icon appears in the
notification area; click it for the menu.

## What it does

When you press Space after a word:

1. A listed typo is replaced (`teh ` becomes `the `), in lower case or capitalised.
2. Otherwise, an unknown lower-case word of 4 to 24 letters is guessed, if one likely
   word is a single slip away: two letters swapped, one missing, one extra, or a
   neighbouring key. If no candidate clearly wins, it is left alone.

Press Backspace straight away to get your own spelling back; that word is then left alone
until the program exits.

Menu: pause or resume, switch guessing off, always ignore the last undone word, open the
settings folder, quit.

## Your files

In `%APPDATA%\native-autocorrector\`, all optional:

- `typos.txt`: your own entries, one `typo -> fix` per line.
- `ignore.txt`: words never to correct, one per line.
- `denylist.ini`: programs to add to or remove from the denylist.

Changes take effect after restarting. The program keeps no log and never saves what you
type; it writes to `ignore.txt` only when you choose "always ignore".

## Word lists

In `data/words/`, copied to a `data` folder next to the program. If they cannot be read,
only listed typos are fixed. Their terms are in
[NOTICE.txt](data/words/NOTICE.txt).

| File | Contents |
|---|---|
| `frequency.txt` | SymSpell's word counts, used to rank fixes |
| `suggest.txt` | SCOWL size 60 words, which may be offered as fixes |
| `real.txt` | other SCOWL words up to size 70, only left alone |
| `leave_alone.txt` | our own programming terms and slang, only left alone |

`tools/make_word_lists.py` rebuilds the two SCOWL files.

## Measuring

`autocorrect_evaluate` (built with the program) reports how many typos are fixed, wrongly
changed or left. With the current lists and rules:

| Test | Fixed | Wrongly changed |
|---|---|---|
| 4,000 made-up typos | 80.2% | 0.5% |
| 1,664 one-slip spelling errors (Roger Mitton's Wikipedia and Aspell files) | 82.6% | 2.9% |
| 109 words that should stay (names, slang, tech, brands) | | 11.9% |

The made-up typos use the same kinds of slip the program looks for, and the rules were
chosen with similar tests, so expect worse in real use. Mitton's files are not included;
pass a copy as the program's argument.

## Notepad is left alone

Windows 11 Notepad's own spell check and autocorrect damage corrections made while they
are on, so Notepad is denied by default. If you turn both off in Notepad's settings, you
can allow it by putting this in `denylist.ini` in the settings folder and restarting:

```
[remove]
notepad.exe
```

## Limits

- Other editors with their own autocorrect may clash in the same way; none has been
  tested.
- Words with two or more slips, and real words used wrongly (`form` for `from`), are not
  fixed.
- Names, brands and new terms can be changed by guessing.
- Capitalised words are only fixed if listed.
- The last word before Enter is not corrected.
- Words typed while a correction is being made may be missed.
- Programs with their own autocorrect can conflict, and a wrong edit there is not detected.
- English only, and only where `textlib` can capture (see the main README).
