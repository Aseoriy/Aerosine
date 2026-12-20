"""Writes data/locations_surveyed.txt: the door of each walk-in hotel, from the game's own map data.

usage: python3 tools/gen_surveyed.py <hotel_survey.json> > data/locations_surveyed.txt

hotel_survey.json is a survey of the walk-in hotels (their doors, desks and beds), made with sixng from levels.rpf
(the hotels' interiors and the props placed in them).
Only hotels with a locations.txt id and a street door are written.
"""
import json
import sys


def lines(survey):
    out = []
    for h in survey["hotels"]:
        loc, door = h["kerosene_location"], h["summary"]["entrance"]
        if loc is None or door is None:
            continue
        x, y, z = door["xyz"]
        out.append(f'# {h["hotel"]}, {h["area"]}')
        out.append(f'{loc["id"]}|{x:.2f}|{y:.2f}|{z:.2f}|{door["heading_in_deg"]:.1f}')
    return out


def main(path):
    with open(path, encoding="utf-8") as f:
        survey = json.load(f)
    print("# Kerosene: the doors of walk-in hotels, from the game's map data (tools/gen_surveyed.py). Do not edit by hand.")
    print("# id | x | y | z (the floor) | heading (degrees, facing the door)")
    for line in lines(survey):
        print(line)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
