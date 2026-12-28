#!/usr/bin/env python3
"""全部読む係: 走行中に聞いてはいけないものを聞かないこと、全部の番号に順番が回ること、別の年式でも対応表から見つけること、
名前の値が 2026-12-24 の実車の答えから正しく出ること。"""
import json, pathlib, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
HANA = ROOT / "components" / "hana"
FIX = json.loads((HERE / "fixtures" / "ze1_all_charging.json").read_text())


class All(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.exe = pathlib.Path(cls.dir.name) / "all"
        subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Wno-format-truncation", "-Wno-missing-field-initializers", "-g", "-O1", "-fsanitize=address,undefined", f"-I{HANA/'include'}", HERE / "all_harness.c",
                        *[HANA / f"hana_{n}.c" for n in ("pack", "all", "raw", "decode")], "-lm", "-o", cls.exe], check=True)
        cls.data = "".join(f"{k.split(':')[0]} {k.split(':')[1]} {d[4 if k.split(':')[1][:2] == '21' else 6:]}\n" for k, d in FIX["answers"].items())

    def go(self, *mode):
        r = subprocess.run([self.exe, *map(str, mode)], input=self.data, capture_output=True, text=True, timeout=120, env={"ASAN_OPTIONS": "detect_leaks=0"})
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        return json.loads(r.stdout)

    def test_tables_are_fresh(self):
        subprocess.run([sys.executable, ROOT / "tools" / "cars.py", "--check"], check=True, capture_output=True)

    def test_driving(self):
        for ms in (35, 70, 150):
            with self.subTest(ms):
                g = self.go("drive", ms)
                self.assertEqual((g["wrong"], g["never"], g["unproven"], g["steering"]), (0, 0, 0, 0), g)
                self.assertLess(g["speed_every_s"], 2.0 if ms < 100 else 4, g)
                if ms < 100: self.assertEqual(g["rare"], 0, g)
                self.assertLess(g["worst_s"], 300, g)               # 電波が遅くても、全部に順番が回る

    def test_busy_road(self):
        """走行中に、番号の 3 つに 1 つが見るたびに変わっても、静かな番号の順番は 3 分以内に来る。画面が頼んだ値は、待たされない"""
        for ms in (70, 120):
            with self.subTest(ms):
                g = self.go("busy", ms)
                self.assertEqual((g["wrong"], g["never"], g["unproven"]), (0, 0, 0), g)
                self.assertLess(g["missing"], 12, g)                 # まだ答えたことのない番号（40 に 1 つ）は、走行中は聞かない
                self.assertLess(g["worst_s"], 180 if ms == 70 else 260, g)
                self.assertLess(g["asked_every_s"], 1.6 if ms == 70 else 2.6, g)
                self.assertLess(g["asked_worst_s"], 8 if ms == 70 else 12, g)

    def test_parked(self):
        g = self.go("parked")
        self.assertEqual((g["never"], g["missing"]), (0, 0), g)
        self.assertGreater(g["steering"], 1000)                      # P で、画面が欲しがっている
        self.assertTrue(0 < g["learned_s"] < 90, g)
        self.assertTrue(0 < self.go("parked", 120)["learned_s"] < 150)     # 本体の Bluetooth の速さで
        self.assertEqual(g["live"], g["live_again"])

    def test_reading_everything_again(self):
        """before・after: 全部の読み直しは 1 分より前に終わり、その間も画面の値は止まらない"""
        for mode in ("parked", "drive"):
            with self.subTest(mode):
                g = self.go(mode, 70)
                self.assertGreater(g["redo"], 300, g)
                self.assertTrue(0 < g["redo_s"] < 50, g)
                self.assertGreater(g["meanwhile"], 5, g)

    def test_driving_off_while_learning(self):
        g = self.go("shift")
        self.assertEqual((g["wrong"], g["unproven"]), (0, 0), g)

    def test_another_year(self):
        """一覧を持たない車でも、対応表をたどって番号を見つける"""
        g = self.go("other")
        self.assertGreater(g["live"], 300, g)

    def test_named_values(self):
        g = {k: v[0] if len(v) == 1 else v for k, v in self.go("decode").items()}
        near = dict(battAmps=-8.796, regenLimitKw=68.34, powerLimitKw=125, bms12v=13.08, hx=71.04, socExact=39.3619, capacityAh=96.6117, chargerLimitKw=38.4, cellHighMv=3676, cellLowMv=3661,
                    kwhLeft=10.64, gids=133, kwhFull=32.7, dashExact=32.03, soh=83.69, weakCellSoh=78.03, weakCellAh=90.0778, sohModel=92.79, sohCorrection=-9.10, battAgeDays=2190, fullCharges=52, histKm=8000, histMinutes=525600)      # the car's history is invented, its battery isn't
        for k, v in near.items(): self.assertAlmostEqual(g[k], v, delta=max(abs(v) * 1e-3, 0.006), msg=k)
        self.assertAlmostEqual(g["soh"], g["sohModel"] + g["sohCorrection"], places=2)             # 健康度 = 計算式 + 補正
        self.assertAlmostEqual(g["capacityAh"], g["soh"] / 100 * 115.44, places=2)
        self.assertEqual(len(g["cellVolts"]), 96)
        self.assertAlmostEqual(sum(g["cellVolts"]), 352.27, delta=0.05)
        self.assertEqual(sum(g["minutesByTempSoc"]), g["histMinutes"])                             # 表の合計 = 全部の時間
        self.assertEqual(g["restVolts"], sorted(g["restVolts"]))
        self.assertEqual(g["sohByYear"][1:], [None] * 4)
        self.assertEqual((g["weakCellPairs"], g["packOhm"]), ([], None))                           # 一覧が全部「無い」なら空、始まりの仮の値は値ではない


if __name__ == "__main__":
    unittest.main()
