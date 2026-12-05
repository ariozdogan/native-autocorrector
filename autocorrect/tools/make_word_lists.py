"""Builds data/words/suggest.txt and real.txt from SCOWL's Hunspell dictionaries.

Download these zips from https://github.com/en-wl/wordlist/releases (release
rel-2026.02.25) and extract all of them into one folder:

    hunspell-en_US, en_GB-ise, en_CA              (size 60)
    hunspell-en_US-large, en_GB-large, en_CA-large (size 70)

Then run:  python -I make_word_lists.py <that folder> <output folder>

Prefixes and suffixes are expanded here. Compound rules (used for ordinals) are
not, and words with characters other than letters and apostrophes are dropped.
"""
import io
import os
import re
import sys

SIZE_60 = ["en_US", "en_GB-ise", "en_CA"]
SIZE_70 = ["en_US-large", "en_GB-large", "en_CA-large"]
WORD = re.compile(r"^[a-z']{1,32}$")


def read(path):
    with io.open(path, encoding="utf-8") as f:
        return f.read().lstrip("﻿").splitlines()


def expand(folder, name):
    """Returns (all forms, forms of words marked as taboo), lower-cased."""
    rules, cross, skip, taboo_flag = {}, {}, set(), None
    for line in read(os.path.join(folder, name + ".aff")):
        p = line.split()
        if not p:
            continue
        if p[0] in ("ONLYINCOMPOUND", "NEEDAFFIX"):
            skip.add(p[1])
        elif p[0] == "NOSUGGEST":
            taboo_flag = p[1]
        elif p[0] == "FLAG":
            sys.exit("unsupported flag format in " + name)
        elif p[0] in ("PFX", "SFX"):
            if len(p) == 4 and p[3].isdigit():
                cross[p[1]] = p[2] == "Y"
                continue
            if "/" in p[3]:
                sys.exit("unsupported continuation affix in " + name)
            strip = "" if p[2] == "0" else p[2]
            add = "" if p[3] == "0" else p[3]
            cond = p[4] if len(p) > 4 else "."
            pattern = "(?:%s)$" % cond if p[0] == "SFX" else "^(?:%s)" % cond
            rules.setdefault(p[1], []).append((p[0], strip, add, re.compile(pattern)))

    words, taboo = set(), set()
    for line in read(os.path.join(folder, name + ".dic"))[1:]:
        if not line.split():
            continue
        word, _, flags = line.split()[0].partition("/")
        if skip & set(flags):
            continue
        forms = [(word, None)]  # form, the suffix flag that made it
        for f in flags:
            for kind, strip, add, rx in rules.get(f, []):
                if kind == "SFX" and word.endswith(strip) and rx.search(word):
                    forms.append((word[: len(word) - len(strip)] + add, f))
        for f in flags:
            for kind, strip, add, rx in rules.get(f, []):
                if kind != "PFX":
                    continue
                for form, suffix in list(forms):
                    if suffix is not None and not (cross[suffix] and cross[f]):
                        continue
                    if form.startswith(strip) and rx.search(form):
                        forms.append((add + form[len(strip):], suffix))
        lowered = {form.lower() for form, _ in forms}
        lowered = {w for w in lowered if WORD.match(w)}
        words |= lowered
        if taboo_flag and taboo_flag in flags:
            taboo |= lowered
    return words, taboo


def write(path, words):
    with io.open(path, "w", encoding="ascii", newline="\n") as f:
        f.write("".join(w + "\n" for w in sorted(words)))
    print("%s: %d words" % (path, len(words)))


def main(source, target):
    small, large, taboo = set(), set(), set()
    for names, into in ((SIZE_60, small), (SIZE_70, large)):
        for name in names:
            words, marked = expand(source, name)
            into |= words
            taboo |= marked
    suggest = small - taboo
    write(os.path.join(target, "suggest.txt"), suggest)
    write(os.path.join(target, "real.txt"), (small | large) - suggest)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
