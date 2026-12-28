#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The alerts the gadget watches by itself: once, silent until the value has recovered, no false one from a single jump or an old value, none again because a program sets its own once more, and none that a program could take away from the person."""
import pathlib, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"


class Rules(unittest.TestCase):
    def test_rules(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "r"
            subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{HANA/'include'}",
                            HERE / "rules_harness.c", HANA / "hana_rules.c", "-lm", "-o", exe], check=True)
            out = subprocess.run([exe], check=True, capture_output=True, text=True).stdout.splitlines()
        self.assertEqual(out, ["-1 0 -1 -1 -1 -1 0 once, and silent until it has really recovered", "-1 -1 -1 1 -1 a moment above the limit doesn't count", "-1 nothing was read, nothing is judged", "残量 19.0%, to be told: 1",
                               "1 0 0 -1 -1 the same once more changes nothing", "1 -1 only other words: they are stored, and it isn't told again", "1 -1 0 -1 another limit: 10 once",
                               "unknown value", "8 alerts at most: remove one first", "1 7 0", "45 99 1 0 mine", "9.0 8.6 fuel that moves about is told 2 times", "1 taken 2"])


if __name__ == "__main__":
    unittest.main()
