# autocorrect

A Windows tray program that fixes common typing mistakes as you type, built on `textlib`.
It uses a list of known typos, and a noisy channel model over word lists to guess others;
there is no machine learning yet.

## Run it

After building: `build/msvc/autocorrect/Debug/autocorrect.exe`. An icon appears in the
notification area; click it for the menu.

## What it does

When you press Space after a word:

1. A listed typo is replaced (`teh ` becomes `the `), in lower case or capitalised.
2. Otherwise, an unknown lower-case word of 4 to 24 letters may be guessed (see below).

Press Backspace straight away to get your own spelling back; that word is then left alone
until the program exits.

Menu: pause or resume, switch guessing off, always ignore the last undone word, open the
settings folder, quit.

## How guessing works

Each word one slip away (two letters swapped, one missing, one extra or one wrong) is
scored as how common it is, times how likely it is to come out as what was typed. The
chance of each slip depends on its kind and on the keyboard: neighbouring keys, vowel
mix-ups and doubled letters are likelier. One more explanation competes with them: that
you typed a real word the lists lack, judged by how word-like its letters are. The best
candidate is used only if its share of the probability is at least 90%.

The probabilities are set by hand (`corrector/noisy_channel`); nothing is learned from
typing data. The previous word is not taken into account.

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

`autocorrect_evaluate` (built with the program) reports how often the intended word ranks
first or in the top three, and how many typos are fixed, wrongly changed or left. The
data is split in two: settings are chosen on the tuning half, and `--final` measures the
other. `--sweep` compares settings on the tuning half. On the final half:

| Test | Ranked first | Fixed | Wrongly changed |
|---|---|---|---|
| 4,000 made-up typos | 95.1% | 78.6% | 0.3% |
| 1,087 one-slip spelling errors (half of Roger Mitton's Wikipedia and Aspell files) | 89.9% | 75.1% | 2.9% |
| 107 words that should stay (names, slang, tech, brands) | | | 8.4% |

These figures are for guessing alone, except the last row. The made-up typos use the same
kinds of slip the program looks for, and the design was first tried on all of the
spelling errors, so expect worse in real use. Mitton's files are not included; pass a
copy as the program's argument.

## Limits

- Password fields are skipped where the program declares them (checked in Chrome and
  Firefox). Custom fields and passwords shown as plain text are not detected; pause the
  app before typing those.
- The first word after Enter, a click, an arrow key or a window switch is not corrected,
  because it may be the end of a word whose beginning was not seen.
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
