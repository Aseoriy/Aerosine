"""Puts the rows that only work in the Windows build, or need a real ViceHook, right in docs/menu.json (tools/export_menu.sh runs it last).

The export comes from a Linux build, where First Person, the cash rows, Relationship, Sprint Indoors and Surface Grip can't run, so
it marks them N/A. On Windows they work: they get the words and the tag the code gives them there (src/firstperson.cpp,
src/player.cpp, src/relationship.cpp). The export has no real ViceHook behind it either (0.15.0): the rows that use its newer calls
lose their N/A, and Diagnostics > ViceHook Features says what it does with the ViceHook in the zips. Running it again changes nothing.   python3 tools/fix_menu_export.py [menu.json]
"""
import json
import pathlib
import sys

CASH = (" The game's own cash display updates after your next purchase or when you open a shop. Pocket cash caps at "
        "$20,000. Build 1.0.2.1 only.")
BUCK = (" Booked as a deposit, so you can spend it, withdraw it and move it to savings. Bank screens update when you "
        "open them. Build 1.0.2.1 only.")
# (page title, row): (description on Windows or None to keep it, tag on Windows or None)
ROWS = {
    ("First Person", "First Person"): ("The game's hidden first-person view, through your character's eyes. Pauses in the freecam and in "
                                       "vehicles unless First Person In Vehicles is on. Build 1.0.2.1 only.", None),
    ("First Person", "First Person In Vehicles"): (None, None),
    ("First Person", "First Person View"): (None, None),
    ("Movement", "Sprint Indoors"): (None, None),
    ("Performance", "Surface Grip"): (None, None),
    ("Cash & Bank", "Add Cash"): ("Pays the Cash Amount to your character the way the game pays you. Works from $0, and for any ped "
                                  "with a wallet." + CASH, "exp"),
    ("Cash & Bank", "Set Cash"): ("Sets your wallet to exactly the Cash Amount. An empty wallet ($0) can't be set: use Add Cash "
                                  "first." + CASH, "exp"),
    ("Cash & Bank", "Lock Cash"): (None, "exp"),
    ("Cash & Bank", "Add BuckMe"): ("Pays the BuckMe Amount into your story character's BuckMe account." + BUCK, "exp"),
    ("Cash & Bank", "Set BuckMe"): ("Raises your BuckMe balance to the BuckMe Amount. It never lowers it." + BUCK, "exp"),
    ("Cash & Bank", "Lock BuckMe"): (None, "exp"),
    ("Relationship", "Relationship"): (None, None),
    ("Relationship", "Set Relationship"): (None, "exp"),
    ("Relationship", "Lock Relationship"): (None, "exp"),
    # 0.15.0: off only without ViceHook's newer calls
    ("KERO Radio", "KERO Radio"): (None, None),
    ("KERO Radio", "Play KERO Radio"): (None, None),
    ("KERO Radio", "Volume"): (None, None),
    ("KERO Radio", "Shuffle"): (None, None),
    ("Handling Tuner", "Setup"): (None, None),
    ("Handling Tuner", "Weight"): (None, None),
    ("Handling Tuner", "Brakes"): (None, None),
    ("Handling Tuner", "Steering"): (None, None),
    ("Handling Tuner", "Handbrake"): (None, None),
    ("Handling Tuner", "Gears"): (None, None),
    ("Vehicle Spawner", "My License Plate"): (None, None),
    ("Recording & Capture", "Take Screenshot"): (None, None),
    ("Mission", "Pause Mission Timers"): (None, "exp"),
}
# Diagnostics > ViceHook Features, as buildVhxPage (src/settings.cpp) writes it when everything is ready
FEATURES, READY = "ViceHook Features", "Ready to Use"
GRIP = 30, 500, 10  # kRange in src/handling_tune.h
ALL_READY, HAS_THIS = "Everything Kerosene uses from ViceHook is ready.", "Your ViceHook.dll has this."

path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).parent.parent / "docs" / "menu.json"
text = path.read_bytes().decode("utf-8")


def dump(row):
    return json.dumps(row, ensure_ascii=False, separators=(",", ":"))


LAB_ONLY = {"Test: 64 Pieces"}  # the simulator has it as a lab build does (src/fulltest.cpp); players don't

fixed = 0
for page in json.loads(text)["pages"].values():
    for row in page["items"]:
        old = dump(row)
        if row["label"] in LAB_ONLY:
            for gone in ("," + old, old + ","):
                if text.count(gone) == 1:
                    text = text.replace(gone, "")
                    fixed += 1
                    break
            else:
                sys.exit(f"{row['label']}: its line was not found once in {path}")
            continue
        features = page["title"] == FEATURES
        if features or row["label"] == FEATURES and row.get("info", "").startswith("0 of "):
            if row["label"] in (FEATURES, READY):
                total = row["info"].split(" of ")[1]
                row["info"] = f"{total} of {total}"
            else:
                row["info"] = "ready"
            if features:
                row["desc"] = ALL_READY if row["label"] == READY else HAS_THIS
            if dump(row) == old:
                continue
            if text.count(old) != 1:
                sys.exit(f"{row['label']}: its line was not found once in {path}")
            text = text.replace(old, dump(row))
            fixed += 1
            continue
        if (page["title"], row["label"]) == ("Handling Tuner", "Grip") and row["values"][0] == "100%":
            low, high, step = GRIP  # without ViceHook's handling calls it can't go below 100%
            row["values"] = [f"{v}%" for v in range(low, high + 1, step)]
            row["value"] = row["values"].index("100%")
            if text.count(old) != 1:
                sys.exit(f"{row['label']}: its line was not found once in {path}")
            text = text.replace(old, dump(row))
            fixed += 1
            continue
        if row.get("badge") != "na" or (page["title"], row["label"]) not in ROWS:
            continue
        desc, tag = ROWS[page["title"], row["label"]]
        if text.count(old) != 1:
            sys.exit(f"{row['label']}: its line was not found once in {path}")
        if desc:
            row["desc"] = desc
        if tag:
            row["badge"] = tag
        else:
            del row["badge"]
        if row.get("info") == "N/A":
            row["info"] = "Off"
        text = text.replace(old, dump(row))
        fixed += 1
json.loads(text)
path.write_bytes(text.encode("utf-8"))
print(f"menu json: {fixed} rows that need Windows put right")
