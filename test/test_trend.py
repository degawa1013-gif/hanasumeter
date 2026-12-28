#!/usr/bin/env python3
"""値の履歴と走行の集計（積分・長い空き・まとめ方・16 ビットに詰めても戻ること）、見本の値。"""
import pathlib, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"


class Trend(unittest.TestCase):
    def test_trend(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "t"
            subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{HANA/'include'}",
                            HERE / "trend_harness.c", HANA / "hana_trend.c", HANA / "hana_rules.c", HANA / "hana_csv.c", "-lm", "-o", exe], check=True)
            out = subprocess.run([exe], check=True, capture_output=True, text=True).stdout.splitlines()
        self.assertEqual(out, ["cols 1", "6.00 km 1.000 kWh 360 s", "7.00 km used 1.000 regen 0.333 max 10 min -20",
                               "107 first 10 last -20 0", "1 0", "0 0", "0.0 1", "4096 1", "1 1 1 0", "1 1 1", "charging", "0 0 61203"])


if __name__ == "__main__":
    unittest.main()
