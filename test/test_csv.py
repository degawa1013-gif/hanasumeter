#!/usr/bin/env python3
"""記録の書式: 列の数、読んでいない値は空、時刻、充電の見つけ方。"""
import csv, io, pathlib, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"


class Csv(unittest.TestCase):
    def test_rows(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "c"
            subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{HANA/'include'}",
                            HERE / "csv_harness.c", HANA / "hana_csv.c", "-o", exe], check=True)
            lines = subprocess.run([exe], check=True, capture_output=True, text=True).stdout.splitlines()
        rows = list(csv.DictReader(io.StringIO("\n".join(lines[:4])), strict=True))
        for r in rows:
            self.assertNotIn(None, r)
            self.assertNotIn(None, r.values())
        a, b, c = rows
        self.assertEqual((a["time"], a["state"], a["soc_pct"], a["power_kw"], a["gear"], a["soh_pct"], a["ahr"], a["bat_t2_c"]),
                         ("2026-12-22T08:15:03+09:00", "driving", "78.25", "12.35", "D", "88.02", "101.60", ""))
        self.assertEqual((b["time"], b["t_s"], b["speed_kmh"], b["soc_pct"], b["ahr"]), ("", "8", "", "78.25", ""))
        self.assertEqual(c["state"], "charging")
        self.assertEqual(lines[4], "19")          # 入りきらなくても壊さない
        self.assertEqual(a["note"], "峠")
        self.assertEqual((a["lat"], a["lon"], a["height_m"], b["lat"], b["height_m"]), ("35.681236", "139.767125", "128", "", ""))      # 差し込み口の GPS から
        self.assertEqual(lines.pop(5), "a  b 峠の|")   # 区切りの字を消し、文字の途中で切らない
        self.assertEqual(lines[5], "10.2 normal")  # 28.25% × 101.6Ah × 355V
        self.assertEqual(lines[6], "0")


if __name__ == "__main__":
    unittest.main()
