#!/usr/bin/env python3
"""Kerosene 0.13.0: the full weapon catalog, from the game's own item catalog.

Every weapon the game defines is an item of class "weapon" (joaat 0xE68A4A98) in the story pack's item catalog
(pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/catalog_sp.zmt); the unique variants are weapon mods
(class weapon_mod, 0xC38FD3EF) tagged 0x1F303E41 (the description names the one shop), and the slot each one fits
says which gun it is for (the catalog's slot types 2de9c089 -> slot ids; the award bundles 30ef6f16 put each gun in
its own slot). Names, makers and calibers are the catalog's own label lists (50b297c8), read in each language's text
tables; the game's descriptions are only read for the shop in them. What a row says of a weapon is Kerosene's own
(weapon_lines.json, put in by weapon_lines.py). research/weapons/CATALOG.md has the audit.

Inputs (vicerpf, tools/re/README.md):
  items.json      cat.py catalog_sp.zmt items.json
  cat_sp.json     dec.py catalog_sp.zmt 756e62e7 cat_sp.json
  text dirs       vicerpf convert of the text archives (English: data.rpf/8410e9bb60b98d7e.rpf and story000.rpf/
                  4c1f373f979f756c.rpf; the other languages as in research/wardrobe/NOTES.md)

usage: python3 gen_weapons.py items.json cat_sp.json EN_DIR[,EN_DIR] OUT_ROOT [lang=DIR[,DIR] ...]
  writes OUT_ROOT/src/weapons_catalog.inc and OUT_ROOT/data/weapons.txt, and the name.weapon* keys of
  OUT_ROOT/data/locales/<lang>.ini: en-US gets every name as the menu shows it; each other language listed gets the
  game's own names where it has none, and the game's where the English name changed; keys of hashes that aren't weapons
  (0.12's list had the weapon text table's calibers and makers) go from every locale file.
"""
import collections, glob, json, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import weapon_lines  # noqa: E402

WEAPON, MOD = 0xE68A4A98, 0xC38FD3EF
UNIQUE_TAG = 0x1F303E41
UNARMED = 0x5595784F
# The catalog's label types (50b297c8 -> 063fa3f2 -> c9b8217d: 3165b05d label type, 33429e55 text hashes)
L_SHORT, L_NAME, L_MODEL, L_CLASS, L_MAKER, L_CALIBER, L_GROUP, L_DESC, L_FIRE = (
    0x73186832, 0x1E32A1BB, 0x00DCA6E6, 0x6226C767, 0x5AE7CC58, 0x15E1EF00, 0x52024954, 0x6BB4C3BC, 0xB1359FD7)

# Categories, in menu order (src/weapons.cpp kCats keeps the same order and names).
CATS = ["Pistols", "Revolvers", "SMGs", "Assault Rifles", "Rifles", "Shotguns", "Sniper Rifles", "Machine Guns",
        "Launchers", "Special Guns", "Throwables", "Knives & Blades", "Bats, Clubs & Tools", "Sports & Toys",
        "Gadgets", "Story & NPC Versions", "Hidden & Unused"]
FIREARM = {"Pistol": "Pistols", "Revolver": "Revolvers", "SMG": "SMGs", "Assault Rifle": "Assault Rifles",
           "Tactical Rifle": "Rifles", "Small Game Rifle": "Rifles", "Shotgun": "Shotguns",
           "Sniper Rifle": "Sniper Rifles", "Machine Gun": "Machine Guns", "Launcher": "Launchers"}
SPECIAL = {0xCECD88AB, 0xF591E1D5, 0x9C7767FE}           # Arras Flasher, Coil Shocker, Arras Bullhead
# No maker, no labels but a name, and the type of a shop gun (Kalinga .50, VF-G1, Comshot 12); the second H-AT has the
# H-AT's labels on a type of its own: the versions story missions and NPCs carry.
STORY = {0x7F0243FE, 0xA13BCF8E, 0xE33BF980, 0x5DDF8E20}
GADGETS = {"Binoculars", "Camera", "Flashlight", "Metal Detector", "Gas Can", "Fishing Rod"}
SPORTS_TYPE = 0x5C94FFA2
THROWN_TYPE = 0xD905CE1C
BLADES = {"Machete", "Cleaver", "Switchblade"}


def texts(dirs):
    t = {}
    for d in dirs.split(","):
        for f in glob.glob(os.path.join(d, "**", "*.json"), recursive=True):
            try:
                for k, v in json.load(open(f, encoding="utf-8")).items():
                    if k.lower().startswith("0x") and isinstance(v, str):
                        t[int(k, 16)] = v
            except Exception:
                pass
    return t


def natural(s):
    return [int(p) if p.isdigit() else p.lower() for p in re.split(r"(\d+)", s)]


def clean(s):
    s = re.sub(r"~[A-Za-z_0-9]+~", "", s or "")
    return re.sub(r"\s+", " ", s).strip()


def main():
    items_path, catsp_path, en_dirs, out = sys.argv[1:5]
    langs = dict(a.split("=", 1) for a in sys.argv[5:])
    items = json.load(open(items_path))
    cs = json.load(open(catsp_path))
    EN = texts(en_dirs)
    # The game's weapon text table (data.rpf, 8756a159d58e61f7): what 0.12 listed. A second item of a name that isn't
    # in it is the one numbered ("Shovel #2"), so the names people know stay on the same weapons.
    listed = set()
    for d in en_dirs.split(","):
        for f in glob.glob(os.path.join(d, "**", "8756a159d58e61f7.json"), recursive=True):
            listed |= {int(k, 16) for k in json.load(open(f, encoding="utf-8")) if k.lower().startswith("0x")}
    labels = {}
    for e in cs["50b297c8"]:
        labels[e["6098a50e"]] = {f["3165b05d"]: f["33429e55"] for f in e["063fa3f2"]["c9b8217d"]}
    slot_of = {e["e9806307"]: [x["e9806307"] for x in e["8ea5d8a6"]] for e in cs["2de9c089"]}
    gun_slot = {}
    for e in cs["30ef6f16"]:
        for x in e["063fa3f2"]["ad8a7ab5"]:
            gun_slot.setdefault(x["ac2f285c"], set()).add(x["d3b360c4"])
    by_id = {it["id"]: it for it in items}

    def lab(i, kind, T=EN):
        hs = labels.get(i, {}).get(kind) or []
        return clean(T.get(hs[0], "")) if hs else ""

    # ---- weapons
    weapons = []
    for it in items:
        if it["h16"] != WEAPON or it["id"] == UNARMED:
            continue
        i = it["id"]
        short, model, group = lab(i, L_SHORT), lab(i, L_MODEL), lab(i, L_GROUP)
        if i in STORY:
            cat = "Story & NPC Versions"
        elif group in FIREARM:
            cat = FIREARM[group]
        elif i in SPECIAL:
            cat = "Special Guns"
        elif not short:
            cat = "Hidden & Unused"
        elif it["h12"] == THROWN_TYPE:
            cat = "Throwables"
        elif short in GADGETS:
            cat = "Gadgets"
        elif it["h12"] == SPORTS_TYPE:
            cat = "Sports & Toys"
        elif model == "Knife" or short in BLADES:
            cat = "Knives & Blades"
        else:
            cat = "Bats, Clubs & Tools"
        name = short or model
        if short == "Golf Club" and model:
            name = f"Golf Club ({model})"
        weapons.append(dict(id=i, type=it["h12"], cat=cat, name=name, short=short, model=model, cls=lab(i, L_CLASS),
                            maker=lab(i, L_MAKER), caliber=lab(i, L_CALIBER), fire=lab(i, L_FIRE)))
    # Weapons the game's own weapon list leaves out (no entry in the weapon text table, which is how 0.12 listed them):
    # named by kind. A second item of a name (two Shovels, two Binoculars...) stays in the game's list as it is; the
    # ones without any text are the hidden ones.
    unarmed_n = 0
    for w in sorted(weapons, key=lambda w: w["id"]):
        if w["name"]:
            continue
        if w["type"] == THROWN_TYPE:
            w["name"] = "Unnamed Throwable"
        else:
            unarmed_n += 1
            w["name"] = f"Unarmed Variant {unarmed_n}"
    for w in weapons:
        if w["cat"] == "Story & NPC Versions":
            w["name"] += " (Story Version)"
    # Same name twice: number them, the ones the game's weapon list has first, then by hash ("Claw Hammer #2")
    seen = collections.Counter()
    for w in sorted(weapons, key=lambda w: (w["id"] not in listed, w["id"])):
        seen[w["name"]] += 1
        w["display"] = w["name"] if seen[w["name"]] == 1 else f"{w['name']} #{seen[w['name']]}"
    by_hash = {w["id"]: w for w in weapons}

    # ---- unique variants
    variants = []
    for it in items:
        if it["h16"] != MOD:
            continue
        i = it["id"]
        short, desc = lab(i, L_SHORT), lab(i, L_DESC)
        # A variant: a named part that fits a weapon's own base slot (the slot the award bundles put that weapon in;
        # the weapon's standard base part sits there, unnamed). Shop exclusives are tagged UNIQUE_TAG; the story
        # signatures 0x52E8F0C7; the rest are named for the people, gangs and agencies that carry them.
        if not short:
            continue
        slots = slot_of.get(it["h12"], [])
        bases = sorted({g for s in slots for g in gun_slot.get(s, ()) if g in by_hash})
        if not bases:
            continue
        if len(bases) != 1:
            print(f"! {short} ({i:08X}): {len(bases)} base weapons, left out", file=sys.stderr)
            continue
        tags = {t[0] for t in it["tags"]}
        m = re.search(r"exclusive to (.+?)\.?$", desc)
        kind = 0 if (UNIQUE_TAG in tags or m) else 1 if 0x52E8F0C7 in tags else 2
        variants.append(dict(id=i, name=short, model=lab(i, L_MODEL), base=bases[0], slot=slots[0], kind=kind,
                             shop=m.group(1) if m else "", story=kind == 1))
    variants.sort(key=lambda v: (CATS.index(by_hash[v["base"]]["cat"]), natural(by_hash[v["base"]]["display"]), v["kind"], natural(v["name"])))

    # ---- write src/weapons_catalog.inc
    def q(s):
        return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
    lines = ["// GENERATED by tools/re/gen_weapons.py from the game's item catalog (catalog_sp.zmt) and text tables: every",
             "// weapon item, its catalog category, the catalog's labels (name, model name, class, maker, caliber, firing",
             "// mode), Kerosene's own line about it (tools/re/weapon_lines.json) and the unique variants with their gun and slot.",
             "// research/weapons/CATALOG.md.",
             "static const char* const kCatNames[] = {" + ", ".join(q(c) for c in CATS) + "};",
             "struct CatWeapon { uint32_t hash; uint8_t cat; const char* name; const char* model; const char* cls;",
             "                   const char* maker; const char* caliber; const char* fire; const char* desc; };",
             "static const CatWeapon kCatalog[] = {"]
    for w in sorted(weapons, key=lambda w: (CATS.index(w["cat"]), natural(w["display"]))):
        lines.append(f"    {{0x{w['id']:08X}u, {CATS.index(w['cat'])}, {q(w['display'])}, {q(w['model'])}, {q(w['cls'])}, "
                     f"{q(w['maker'])}, {q(w['caliber'])}, {q(w['fire'])}, {q('')}}},")  # the line: weapon_lines.py
    lines += ["};",
              "// kind: 0 a shop exclusive (shop: where), 1 a story signature, 2 named for who carries it (a person, gang, agency)",
              "struct CatVariant { uint32_t mod; uint32_t base; uint32_t slot; uint8_t kind; const char* name; const char* model;",
              "                    const char* shop; };",
              "static const CatVariant kVariants[] = {"]
    for v in variants:
        lines.append(f"    {{0x{v['id']:08X}u, 0x{v['base']:08X}u, 0x{v['slot']:08X}u, {v['kind']}, {q(v['name'])}, {q(v['model'])}, "
                     f"{q(v['shop'])}}},")
    lines.append("};")
    open(os.path.join(out, "src", "weapons_catalog.inc"), "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")

    # ---- write data/weapons.txt (the readable list; the menu uses the generated table)
    tl = ["# Kerosene weapon catalog (0.13.0): every weapon of GTA VI 1.0.2.1, from the game's item catalog",
          "# (tools/re/gen_weapons.py, research/weapons/CATALOG.md). For reading only: the menu uses src/weapons_catalog.inc.",
          "# Weapons: 0xHASH|name|category|maker|class|caliber",
          "# Unique variants: variant|0xPART|name|0xWEAPON|weapon|0xSLOT|shop exclusive (where) / story signature / named"]
    for c in CATS:
        tl.append(f"\n# {c}")
        for w in sorted((w for w in weapons if w["cat"] == c), key=lambda w: natural(w["display"])):
            tl.append(f"0x{w['id']:08X}|{w['display']}|{c}|{w['maker']}|{w['cls']}|{w['caliber']}")
    tl.append("\n# Unique variants (a weapon with its one-of-a-kind part fitted)")
    for v in variants:
        tl.append(f"variant|0x{v['id']:08X}|{v['name']}|0x{v['base']:08X}|{by_hash[v['base']]['display']}|0x{v['slot']:08X}|"
                  f"{v['shop'] or ('story signature' if v['kind'] == 1 else 'named')}")
    open(os.path.join(out, "data", "weapons.txt"), "w", encoding="utf-8", newline="\n").write("\n".join(tl) + "\n")

    # ---- locales: name.weapon.0X..., name.weapon_label.<English>, name.category.<cat>
    ours = {w["id"] for w in weapons} | {v["id"] for v in variants}
    old_en = {}
    en_path = os.path.join(out, "data", "locales", "en-US.ini")
    if os.path.exists(en_path):
        for line in open(en_path, encoding="utf-8"):
            if line.startswith("name.weapon.0X") and "=" in line:
                k, v = line.rstrip("\n").split("=", 1)
                old_en[k] = v

    def wanted(T):
        """key -> value for one language (empty value: no text in that language; T None: a language without game text)"""
        want = {}
        if T is None:
            return want
        for w in weapons:
            nm = w["display"]
            if T is not EN:
                local = ""
                if w["name"] == w["short"]:
                    local = lab(w["id"], L_SHORT, T)
                elif w["short"] == "Golf Club" and lab(w["id"], L_SHORT, T) and lab(w["id"], L_MODEL, T):
                    local = f"{lab(w['id'], L_SHORT, T)} ({lab(w['id'], L_MODEL, T)})"
                if local and nm != w["name"]:  # the number of a second one ("#2")
                    local += nm[len(w["name"]):]
                nm = local  # names Kerosene made up (Unarmed Variant 3, Story Version) stay English
            want[f"name.weapon.0X{w['id']:08X}"] = nm
            for k in (L_CLASS, L_MAKER, L_CALIBER, L_FIRE):
                en = lab(w["id"], k)
                if en:
                    want[f"name.weapon_label.{en}"] = en if T is EN else lab(w["id"], k, T)
        for v in variants:
            want[f"name.weapon.0X{v['id']:08X}"] = v["name"] if T is EN else lab(v["id"], L_SHORT, T)
        if T is EN:
            for c in CATS:
                want[f"name.category.{c}"] = c
        return want

    def rewrite(lang, T):
        path = os.path.join(out, "data", "locales", f"{lang}.ini")
        if not os.path.exists(path):
            return "no file"
        want = wanted(T)
        kept, dropped, changed, have = [], 0, 0, set()
        for line in open(path, encoding="utf-8"):
            key = line.split("=", 1)[0].strip() if "=" in line and not line.startswith("#") else None
            if key and key.startswith("name.weapon.0X"):
                h = int(key[len("name.weapon.0X"):], 16)
                if h not in ours:
                    dropped += 1
                    continue
                if T is EN or (old_en.get(key) is not None and old_en[key] != en_now[key]):
                    new = want.get(key, "")
                    if not new:  # no text of the game's in that language: English shows
                        dropped += 1
                        continue
                    if line.rstrip("\n") != f"{key}={new}":
                        changed += 1
                    line = f"{key}={new}\n"
            if key:
                have.add(key)
            kept.append(line)
        new_lines = [f"{k}={v}" for k, v in want.items() if v and k not in have]
        if new_lines:
            kept.append("\n# Weapon catalog (0.13.0): the game's own names (tools/re/gen_weapons.py)\n")
            kept += [l + "\n" for l in new_lines]
        open(path, "w", encoding="utf-8", newline="\n").write("".join(kept))
        return f"{len(new_lines)} added, {changed} changed, {dropped} removed"

    en_now = wanted(EN)
    print("en-US:", rewrite("en-US", EN))
    for lang, dirs in langs.items():
        print(f"{lang}:", rewrite(lang, texts(dirs)))
    for lang_file in sorted(glob.glob(os.path.join(out, "data", "locales", "*.ini"))):
        lang = os.path.basename(lang_file)[:-4]
        if lang != "en-US" and lang not in langs:  # no game text (Turkish): only the keys of non-weapons go
            print(f"{lang}:", rewrite(lang, None))
    print("weapon lines:", ", ".join(weapon_lines.apply(out)) or "no change")
    cnt = collections.Counter(w["cat"] for w in weapons)
    print(len(weapons), "weapons:", ", ".join(f"{c} {cnt[c]}" for c in CATS))
    print(len(variants), "unique variants:", sum(v["kind"] == 0 for v in variants), "shop exclusives,",
          sum(v["kind"] == 1 for v in variants), "story signatures,", sum(v["kind"] == 2 for v in variants), "named")


if __name__ == "__main__":
    main()
