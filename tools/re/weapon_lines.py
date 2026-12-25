#!/usr/bin/env python3
"""Kerosene 0.15.0: puts Kerosene's own weapon lines into the weapon list and the languages.

weapon_lines.json holds the line Give Weapons shows for a weapon and the names of the shops that sell the unique
variants, in every language. The lines are Kerosene's own words, written from the weapon's stats
(src/weapon_info_catalog.inc) and what the thing is. They aren't the game's descriptions, and those don't belong here.
Change a line in weapon_lines.json, then run this; gen_weapons.py runs it too.

usage: python3 weapon_lines.py [--check] [REPO]
  writes the last field of each row of src/weapons_catalog.inc and the name.weapon_desc and name.weapon_shop keys of
  data/locales/*.ini. --check writes nothing and says which files are out of date (exit code 1).
"""
import glob, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = "# Give Weapons (0.15.0): Kerosene's own weapon lines and the shops' names (tools/re/weapon_lines.py)"
KEYS = ("name.weapon_desc.", "name.weapon_shop.")
ROW = re.compile(r'(?m)^(    \{0x([0-9A-F]{8})u, \d+, (?:"(?:[^"\\]|\\.)*", ){6})"(?:[^"\\]|\\.)*"\}')


def load():
    with open(os.path.join(HERE, "weapon_lines.json"), encoding="utf-8") as f:
        return json.load(f)


def catalog(text, data):
    """weapons_catalog.inc with each weapon's English line (empty where it has none)."""
    seen = set()

    def row(m):
        seen.add(m[2])
        line = data["weapons"].get(m[2], {}).get("en-US", "")
        return m[1] + '"' + line.replace("\\", "\\\\").replace('"', '\\"') + '"}'
    text = ROW.sub(row, text)
    gone = sorted(set(data["weapons"]) - seen)
    if gone:
        print("weapon_lines.json has weapons the list doesn't:", ", ".join(gone), file=sys.stderr)
    return text


def locale(text, lang, data):
    """A locale file with its weapon lines and shop names, under their own header at the end."""
    nl = "\r\n" if "\r\n" in text else "\n"
    kept = [l for l in text.split(nl) if l != HEADER and not l.startswith(KEYS)]
    while kept and not kept[-1]:
        kept.pop()
    new = [f"name.weapon_desc.0X{h}={w[lang]}" for h, w in data["weapons"].items() if w.get(lang)]
    new += [f"name.weapon_shop.{en}={s[lang]}" for en, s in data["shops"].items() if s.get(lang)]
    return nl.join(kept + (["", HEADER] + new if new else []) + [""])


def apply(root, check=False):
    """Returns the files that differ from weapon_lines.json (rewritten, unless check)."""
    data, out = load(), []
    cat = os.path.join(root, "src", "weapons_catalog.inc")
    for path in [cat] + sorted(glob.glob(os.path.join(root, "data", "locales", "*.ini"))):
        with open(path, encoding="utf-8", newline="") as f:
            old = f.read()
        new = catalog(old, data) if path == cat else locale(old, os.path.basename(path)[:-4], data)
        if new != old:
            out.append(os.path.relpath(path, root))
            if not check:
                with open(path, "w", encoding="utf-8", newline="") as f:
                    f.write(new)
    return out


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--check"]
    checking = "--check" in sys.argv
    changed = apply(args[0] if args else os.path.join(HERE, "..", ".."), checking)
    print(("out of date: " if checking else "written: ") + ", ".join(changed) if changed else "weapon lines: all up to date")
    sys.exit(1 if checking and changed else 0)
