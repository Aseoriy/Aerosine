import json
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCRIPT = os.environ.get("GEN_SURVEYED", os.path.join(ROOT, "tools", "gen_surveyed.py"))


def hotel(name, kid, xyz, entrance):
    return {
        "hotel": name,
        "area": "Ocean Beach",
        "kerosene_location": {"id": kid, "xyz": xyz} if kid else None,
        "summary": {"entrance": entrance},
    }


SUNLITE = hotel("Sunlite Motel", "L46", [1926.1, 413.5, 0.0], {"xyz": [1914.6, 414.8, 6.14], "heading_in_deg": 352.5})
HARBOR = hotel("Harbor Inn", "L900", [-120.0, -3400.25, 0.0], {"xyz": [-131.257, -3391.5, 12.0], "heading_in_deg": 0.0})
NO_DOOR = hotel("Closed Motel", "L47", [10.0, 20.0, 0.0], None)
NO_ID = hotel("Unlisted Hotel", None, None, {"xyz": [5.0, 6.0, 7.0], "heading_in_deg": 90.0})


class GenSurveyedTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.tmp.cleanup()

    def run_gen(self, hotels):
        path = os.path.join(self.tmp.name, "hotel_survey.json")
        with open(path, "w") as f:
            json.dump({"hotels": hotels}, f)
        return subprocess.run([sys.executable, SCRIPT, path], capture_output=True, text=True)

    def spots(self, hotels):
        r = self.run_gen(hotels)
        self.assertEqual(r.returncode, 0, r.stderr)
        out = {}
        for line in r.stdout.splitlines():
            if not line.strip() or line.startswith("#"):
                continue
            fields = line.split("|")
            self.assertEqual(len(fields), 5, line)
            out[fields[0]] = [float(v) for v in fields[1:]]
        return out

    def test_a_hotel_with_an_id_and_entrance_gets_its_door_spot(self):
        spots = self.spots([SUNLITE, HARBOR])
        self.assertEqual(set(spots), {"L46", "L900"})
        for got, want in ((spots["L46"], [1914.6, 414.8, 6.14, 352.5]), (spots["L900"], [-131.257, -3391.5, 12.0, 0.0])):
            for g, w in zip(got, want):
                self.assertAlmostEqual(g, w, delta=0.01)

    def test_no_line_without_an_entrance(self):
        self.assertNotIn("L47", self.spots([SUNLITE, NO_DOOR]))

    def test_no_line_without_a_kerosene_location(self):
        spots = self.spots([SUNLITE, NO_ID])
        self.assertEqual(set(spots), {"L46"})

    def test_same_input_same_output(self):
        a = self.run_gen([SUNLITE, HARBOR, NO_DOOR, NO_ID])
        b = self.run_gen([SUNLITE, HARBOR, NO_DOOR, NO_ID])
        self.assertEqual(a.returncode, 0, a.stderr)
        self.assertEqual(a.stdout, b.stdout)

    def test_an_entrance_without_a_heading_fails_loudly(self):
        self.assertIn("L46", self.spots([SUNLITE]))
        broken = hotel("Broken Motel", "L48", [1.0, 2.0, 0.0], {"xyz": [1.0, 2.0, 3.0]})
        r =self.run_gen([SUNLITE, broken])
        self.assertNotEqual(r.returncode, 0, r.stdout)


if __name__ == "__main__":
    unittest.main()
