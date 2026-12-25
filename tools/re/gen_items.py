#!/usr/bin/env python3
"""Kerosene 0.13.0: the Item Spawner's list, from the game's own item catalog (issue #17).

Every inventory item the story pack's item catalog defines (pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/
catalog_sp.zmt), of the kinds a story character keeps: STAKS cards and treasures (class collectible, 0xA6D43A68),
books, magazines, notes, photos, memberships (document, 0x6E4706C4, and the three films of 0x06031D29), valuables
(0xAF36F79A), story items (mission, 0x8BC157A3), food, drink and boosts (consumable, 0x7C503D13), tools (0xF5E1198B),
contraband, cash, jewelry, hunting carcasses and salvage (0xFE403402) and vouchers (0x547CE092). Weapons, their parts,
clothing, vehicles and ammo have menus of their own; the restaurant menus (0x019332A3), XP, garages, vehicle guns,
money and containers aren't items to give. Names are the catalog's own labels (50b297c8), in each language's text
tables; the game's descriptions stay in the game. research/items/CATALOG.md has the audit.

usage: python3 gen_items.py items.json cat_sp.json EN_DIR[,EN_DIR] OUT_ROOT [lang=DIR[,DIR] ...]
  (inputs as for gen_weapons.py) writes OUT_ROOT/src/items_catalog.inc, OUT_ROOT/data/items.txt and the name.item*
  keys of OUT_ROOT/data/locales/<lang>.ini (en-US: every English name; the others: the game's own text).
"""
import collections, glob, json, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_weapons import texts, natural, clean  # noqa: E402

L_SHORT, L_NAME, L_CHAPTER = 0x73186832, 0x1E32A1BB, 0x66CC76D4

COLLECTIBLE, DOCUMENT, FILM, VALUABLE, MISSION = 0xA6D43A68, 0x6E4706C4, 0x06031D29, 0xAF36F79A, 0x8BC157A3
CONSUMABLE, TOOL, LOOT, VOUCHER = 0x7C503D13, 0xF5E1198B, 0xFE403402, 0x547CE092
CARD_TAG = 0x2021E20B
FOOD, BOOST = 0x64A6B900, 0x79AE5982
DRUGS, CASH, JEWELRY, LOOT_MISC, CARRY = 0xF7F74450, 0xCF6CFB06, 0xAFE0B0D0, 0x64A8F3D0, 0x6960DBE2
PASS_TYPES = {0xFA55CB78, 0xBB508CCF, 0x8293E9C3, 0xC827313E}
QUALITY = re.compile(r"\s*\((Ruined|Good|Pristine)\)$")

# In menu order (src/items.cpp keeps the same order); the EXP ones are marked there.
CATS = ["STAKS Cards", "Treasures & Relics", "Magazines & Comics", "Books & Movies", "Notes, Photos & Letters",
        "Memberships & Passes", "Valuables & Watches", "Story Items", "Food & Drink", "Health & Boosts", "Tools & Lures",
        "Contraband & Cash", "Hunting & Wildlife", "Supplies & Salvage", "Hidden & Unused"]
UNNAMED = {COLLECTIBLE: "Unnamed Relic", DOCUMENT: "Unnamed Document", FILM: "Unnamed Movie", VALUABLE: "Unnamed Valuable",
           MISSION: "Unnamed Story Item", CONSUMABLE: "Unnamed Consumable", TOOL: "Unnamed Tool", LOOT: "Unnamed Loot",
           VOUCHER: "Unnamed Voucher"}


def main():
    items_path, catsp_path, en_dirs, out = sys.argv[1:5]
    langs = dict(a.split("=", 1) for a in sys.argv[5:])
    items = json.load(open(items_path))
    cs = json.load(open(catsp_path))
    EN = texts(en_dirs)
    labels = {}
    for e in cs["50b297c8"]:
        labels[e["6098a50e"]] = {f["3165b05d"]: f["33429e55"] for f in e["063fa3f2"]["c9b8217d"]}

    def raw(i, kind, T):
        hs = labels.get(i, {}).get(kind) or []
        return T.get(hs[0], "") if hs else ""

    def lab(i, kind, T=EN):
        return clean(raw(i, kind, T))

    def name_of(i, T=EN):
        return lab(i, L_SHORT, T) or lab(i, L_NAME, T)

    # ---- every item of the kinds a character keeps, in its category
    rows = []
    for it in items:
        cls, typ, i = it["h16"], it["h12"], it["id"]
        tags = {t[0] for t in it["tags"]}
        if cls not in UNNAMED:
            continue
        name = name_of(i)
        card = cls == COLLECTIBLE and CARD_TAG in tags
        group = ""
        if not name:
            cat = "Hidden & Unused"
        elif cls == COLLECTIBLE:
            cat = "STAKS Cards" if card else "Treasures & Relics"
            if card:
                group = re.sub(r"\s+-\s+[^-]+$", "", name)
        elif cls == FILM:
            cat = "Books & Movies"
        elif cls == DOCUMENT:
            if typ in PASS_TYPES or re.search(r"membership|\bpass\b|ticket|\bcard\b|waiver|voucher", name, re.I):
                cat = "Memberships & Passes"
            elif re.search(r"\bissue\b", name, re.I):
                cat = "Magazines & Comics"
            elif raw(i, L_CHAPTER, EN):
                cat = "Books & Movies"
            else:
                cat = "Notes, Photos & Letters"
        elif cls == VOUCHER:
            cat = "Memberships & Passes"
        elif cls == VALUABLE:
            cat = "Valuables & Watches"
        elif cls == MISSION:
            cat = "Story Items"
        elif cls == CONSUMABLE:
            cat = "Health & Boosts" if typ == BOOST else "Food & Drink"
        elif cls == TOOL:
            cat = "Tools & Lures"
        elif typ == JEWELRY:
            cat = "Valuables & Watches"
        elif typ in (DRUGS, CASH, LOOT_MISC):
            cat = "Contraband & Cash"
        elif typ == CARRY and QUALITY.search(name):
            cat = "Hunting & Wildlife"
            group = QUALITY.sub("", name)
        else:
            cat = "Supplies & Salvage"
        rows.append(dict(id=i, cls=cls, cat=cat, name=name, group=group, card=card))
    # Unnamed ones: by kind, in hash order ("Unnamed Relic 3")
    n_by = collections.Counter()
    for r in sorted(rows, key=lambda r: r["id"]):
        if not r["name"]:
            n_by[r["cls"]] += 1
            r["name"] = f"{UNNAMED[r['cls']]} {n_by[r['cls']]}"
            r["unnamed"] = True
    # Same name twice in a category: numbered by hash ("Old Photo #2")
    seen = collections.Counter()
    for r in sorted(rows, key=lambda r: r["id"]):
        k = (r["cat"], r["name"])
        seen[k] += 1
        r["display"] = r["name"] if seen[k] == 1 else f"{r['name']} #{seen[k]}"
    rows.sort(key=lambda r: (CATS.index(r["cat"]), natural(r["group"]), natural(r["display"])))
    groups = [""] + sorted({r["group"] for r in rows if r["group"]}, key=natural)
    gidx = {g: n for n, g in enumerate(groups)}

    # ---- src/items_catalog.inc
    def q(s):
        return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
    L = ["// GENERATED by tools/re/gen_items.py from the game's item catalog (catalog_sp.zmt) and text tables: every item of",
         "// the kinds a story character keeps (cards, treasures, books, magazines, notes, memberships, valuables, story items,",
         "// food, boosts, tools, contraband, hunting), its category and group (a card's subject, an animal) and the catalog's",
         "// labels. research/items/CATALOG.md.",
         "static const char* const kItemCats[] = {" + ", ".join(q(c) for c in CATS) + "};",
         "static const char* const kItemGroups[] = {" + ", ".join(q(g) for g in groups) + "};",
         "// flags: 1 no name of its own in the game (Hidden & Unused)",
         "struct CatItem { uint32_t hash; uint8_t cat; uint8_t flags; uint16_t group; const char* name; };",
         "static const CatItem kItems[] = {"]
    for r in rows:
        L.append(f"    {{0x{r['id']:08X}u, {CATS.index(r['cat'])}, {1 if r.get('unnamed') else 0}, {gidx[r['group']]}, "
                 f"{q(r['display'])}}},")
    L.append("};")
    open(os.path.join(out, "src", "items_catalog.inc"), "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")

    # ---- data/items.txt (for reading; the menu uses the generated table)
    T = ["# Kerosene item catalog (0.13.0): every item of GTA VI 1.0.2.1 the Item Spawner gives, from the game's item",
         "# catalog (tools/re/gen_items.py, research/items/CATALOG.md). For reading only: the menu uses src/items_catalog.inc.",
         "# 0xHASH|name|category|group"]
    for c in CATS:
        T.append(f"\n# {c}")
        T += [f"0x{r['id']:08X}|{r['display']}|{c}|{r['group']}" for r in rows if r["cat"] == c]
    open(os.path.join(out, "data", "items.txt"), "w", encoding="utf-8", newline="\n").write("\n".join(T) + "\n")

    # ---- locales: name.item.0X..., name.item_group.<English>, name.category.<cat> (English)
    def wanted(Tx):
        want = {}
        if Tx is None:
            return want
        first = {}
        for r in rows:
            if r.get("unnamed"):
                if Tx is EN:
                    want[f"name.item.0X{r['id']:08X}"] = r["display"]
                continue
            nm = r["display"] if Tx is EN else name_of(r["id"], Tx)
            if nm and Tx is not EN and r["display"] != r["name"]:
                nm += r["display"][len(r["name"]):]
            want[f"name.item.0X{r['id']:08X}"] = nm
            if r["group"] and r["group"] not in first:
                first[r["group"]] = r
        for g, r in first.items():
            if Tx is EN:
                want[f"name.item_group.{g}"] = g
            else:
                local = name_of(r["id"], Tx)
                stripped = re.sub(r"\s+-\s+[^-]+$", "", local) if r["card"] else QUALITY_ANY.sub("", local)
                want[f"name.item_group.{g}"] = stripped if stripped and stripped != local else ""
        if Tx is EN:
            for c in CATS:
                want[f"name.category.{c}"] = c
        return want

    def rewrite(lang, Tx):
        path = os.path.join(out, "data", "locales", f"{lang}.ini")
        if not os.path.exists(path):
            return "no file"
        want = wanted(Tx)
        prefixes = ("name.item.", "name.item_desc.", "name.item_group.")
        kept, have, header = [], set(), "# Item Spawner (0.13.0): the game's own names (tools/re/gen_items.py)\n"
        for line in open(path, encoding="utf-8"):
            if line == header or line == "\n" and kept and kept[-1] == "\n":
                continue
            key = line.split("=", 1)[0].strip() if "=" in line and not line.startswith("#") else None
            if key and key.startswith(prefixes):
                continue  # rewritten below
            if key:
                have.add(key)
            kept.append(line)
        new = [f"{k}={v}\n" for k, v in want.items() if v and (k.startswith(prefixes) or k not in have)]
        if new:
            if kept and not kept[-1].endswith("\n"):
                kept[-1] += "\n"
            kept += ["\n", header] + new
        open(path, "w", encoding="utf-8", newline="\n").write("".join(kept))
        return f"{len(new)} keys"

    print("en-US:", rewrite("en-US", EN))
    for lang, dirs in langs.items():
        print(f"{lang}:", rewrite(lang, texts(dirs)))
    for f in sorted(glob.glob(os.path.join(out, "data", "locales", "*.ini"))):
        lang = os.path.basename(f)[:-4]
        if lang != "en-US" and lang not in langs:
            print(f"{lang}:", rewrite(lang, None))
    cnt = collections.Counter(r["cat"] for r in rows)
    print(len(rows), "items:", ", ".join(f"{c} {cnt[c]}" for c in CATS), f"; {len(groups) - 1} groups")


QUALITY_ANY = re.compile(r"\s*\([^)]*\)$")

if __name__ == "__main__":
    main()
