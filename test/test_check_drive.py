#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/check_drive.py: recordings of good evenings pass (made by the real reading code in the simulated cars of test_evening.py), and every way of spoiling them that a recording can show is found, with the right words in
both languages. A tool that says "passed" to everything would be worse than none."""
import gzip, json, pathlib, re, shutil, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent / "tools"))
import check_drive, test_car, test_evening

TOOL = HERE.parent / "tools" / "check_drive.py"


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Check(test_evening.Evening):
    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls.good = {}
        for year in ("2006", "2019", "2019us"):
            w = pathlib.Path(tempfile.mkdtemp(dir=cls.d))
            cls("runTest").whole(year, folder=w)
            cls.good[year] = w / "fs/q"

    def runTest(self): pass

    def check(self, folder, *how):
        r = subprocess.run([sys.executable, TOOL, folder, *how], capture_output=True, text=True, timeout=120)
        self.assertEqual(r.stderr, "")
        return r.returncode, r.stdout

    def spoilt(self, year, change, which=lambda text: '"car":"standard-obd' in text):
        """a copy of a good evening. change(lines of one raw file) -> new lines, in the files that which() picks"""
        w = pathlib.Path(tempfile.mkdtemp(dir=self.d)) / "logs"
        shutil.copytree(self.good[year], w)
        for f in sorted(w.glob("log-raw*.gz")):
            text = gzip.decompress(f.read_bytes()).decode()
            if which(text): f.write_bytes(gzip.compress("\n".join(change(text.split("\n"))).encode()))
        return w

    def numbers(self, number, f):
        """changes the answers to one official number: f(hex) -> hex"""
        return lambda lines: [f"{m[1]}{f(m[2])}" if (m := re.match(rf"([\d.]+,7E0,{number},)(\w+)$", l)) else l for l in lines]

    def test_good_evenings(self):
        for year in self.good:
            with self.subTest(year):
                code, out = self.check(self.good[year], "--evening")
                self.assertEqual(code, 0, out); self.assertNotIn("だめ", out); self.assertNotIn("要確認", out)
                self.assertIn("自分で見分けた", out); self.assertIn("told them apart by itself", out); self.assertIn("エンジンをかけたあと順に上がった", out)
                self.assertIn("結果: 記録から分かるかぎり、合格", out); self.assertIn("Result: passed", out)
        code, out = self.check(self.good["2019us"], "--lang", "en")
        self.assertRegex(out, r"the odometer went on by 1\d\.\d km, the speed says 1\d\.\d km: that fits"); self.assertNotRegex(out, "[ぁ-ん]")

    def test_the_folders_of_the_workspace(self):
        """the same files as they lie in Muse's workspace, and a day that isn't there"""
        w = pathlib.Path(tempfile.mkdtemp(dir=self.d))
        for f in self.good["2019"].iterdir():
            m = re.match(r"(?:log-raw@)?(\d{4})(\d\d)(\d\d)-.*", f.name)
            to = w / ("logs/raw" if f.name.startswith("log") else "data") / f"{m[1]}-{m[2]}-{m[3]}" / f.name.split("@")[-1]
            to.parent.mkdir(parents=True, exist_ok=True); shutil.copy(f, to)
        self.assertEqual(self.check(w, "--evening")[0], 0)
        self.assertEqual(self.check(w, "--evening", "--date", "2026-12-25")[0], 0)
        code, out = self.check(w, "--date", "2026-12-31")
        self.assertEqual(code, 1); self.assertIn("no recordings", out)

    def test_rows_without_a_heading(self):
        """the later pieces of a day's table begin in the middle: their columns are those the gadget writes today"""
        h = (test_car.HANA / "include/hana_csv.h").read_text()
        self.assertEqual("".join(re.findall(r'"([^"]*)"', h[h.index("define HANA_CSV_HEADER"):h.index("typedef")])).replace("\\n", ""), ",".join(check_drive.COLUMNS))

    def test_what_a_recording_can_show(self):
        half = lambda h: f"{int(h, 16) // 2:0{len(h)}x}"
        cases = {
            "the speed is half of what it should be": (self.numbers("010D", half), "合わない", "does not fit"),                                          # by the odometer
            "the revs belong to another number": (self.numbers("010C", lambda h: f"{int(h, 16) * 9 & 0xffff:04x}"), "回転数と車速が合わない", "revs and speed do not fit"),
            "the coolant goes down": (self.numbers("0105", lambda h: f"{180 - int(h, 16):02x}"), "回っているエンジンではありえない", "no running engine does that"),
            "the coolant jumps about": (self.numbers("0105", lambda h: f"{(int(h, 16) * 7) % 90 + 20:02x}"), "温まり方がおかしい", "not how an engine warms up"),
            "the engine lamp comes on": (lambda lines: lines + ["250.0,7E0,0101,8107e100"] if "part 3" in lines[0] else lines, "警告灯が、走っている間に点いた", "the engine lamp came on"),
            "no revs at all": (lambda lines: [l for l in lines if ",7E0,010C," not in l], "回転数が来ていない", "revs: nothing has come"),
            "the brakes have answered": (lambda lines: lines + ["200.0,7B0,2103,00ff"], "聞いてはいけない", "must not be asked"),
            "a chassis number has been asked for": (lambda lines: lines + ["200.0,7E0,22F190,00ff"], "聞いてはいけない", "must not be asked"),
            "a number that stands on no list": (lambda lines: lines + ["200.0,7E0,015E,00ff"], "車の一覧に無い番号", "own list doesn't name"),
            "it crashed": (lambda lines: [re.sub(r'"uptime_s":\d+,"started_by":"[^"]*"', '"uptime_s":3,"started_by":"crash"', l) if "part 2" in lines[0] else l for l in lines], "落ちたあと", "after a crash"),
            "a computer was left alone": (lambda lines: lines[:2] + ["# event 2026-12-25T00:12:00+0900 ENGINE keeps saying busy and is left alone until the car has slept"] + lines[2:], "そっとしておくことにした", "was left alone"),
        }
        for name, (change, ja, en) in cases.items():
            with self.subTest(name):
                w = self.spoilt("2019us", change)
                if "crashed" in name:                                               # the parts of one trip can't tell: a crash begins a new one
                    self.assertTrue(any("crash" in gzip.decompress(f.read_bytes()).decode() for f in w.glob("log-raw*")))
                code, out = self.check(w, "--evening")
                self.assertEqual(code, 1, out); self.assertIn(ja, out); self.assertIn(en, out); self.assertIn("だめが", out)

    def test_a_hole_in_the_drive(self):
        """nobody read the car for three minutes. While somebody talks with Muse that is explained, and only to be looked at"""
        w = pathlib.Path(tempfile.mkdtemp(dir=self.d)) / "q"
        shutil.copytree(self.good["2019"], w)
        for f in w.glob("2*.csv"):
            f.write_text("".join(l for l in f.read_text().splitlines(True) if not "2026-12-25T00:14:00" <= l[:19] <= "2026-12-25T00:17:00"))
        code, out = self.check(w)
        self.assertEqual(code, 1); self.assertRegex(out, r"だめ　  走っている間、いちばん長いすき間は 1[789]\d 秒（00:1[34]）")
        f = sorted(w.glob("log-raw*"))[2]
        text = gzip.decompress(f.read_bytes()).decode().split("\n")
        f.write_bytes(gzip.compress("\n".join(text[:2] + ["# event 2026-12-25T00:17:01+0900 somebody talked to Muse for 170 s"] + text[2:]).encode()))
        code, out = self.check(w)
        self.assertEqual(code, 0, out); self.assertIn("要確認", out); self.assertIn("Muse と話していた間", out)

    def test_the_second_car_was_never_found(self):
        """what the evening looked like before the gadget learnt to look again: the RAV4 left no trip at all. And one that takes the Leaf for something else afterwards"""
        w = pathlib.Path(tempfile.mkdtemp(dir=self.d)) / "q"
        shutil.copytree(self.good["2019"], w)
        for f in w.iterdir():
            if "-000553" in f.name or "00:05:5" in (gzip.decompress(f.read_bytes()).decode() if f.suffix == ".gz" else f.read_text())[:200]: f.unlink()
        code, out = self.check(w, "--evening")
        self.assertEqual(code, 1); self.assertIn("車の順番が違う: 日産リーフ ZE1", out); self.assertIn("走行が、記録に無い", out)
        last = sorted({f.name.split("@")[1][:15] for f in self.good["2019"].glob("log-raw*")})[-1]
        w = self.spoilt("2019", lambda lines: [re.sub(r'"car":"[^"]*"', '"car":"standard-obd"', l) for l in lines], which=lambda text: f"trip {last}" in text[:200])
        code, out = self.check(w, "--evening")
        self.assertEqual(code, 1); self.assertIn("came in another order", out); self.assertIn("must not be asked", out)

    def test_damaged_and_missing_files(self):
        w = pathlib.Path(tempfile.mkdtemp(dir=self.d)) / "q"
        shutil.copytree(self.good["2019"], w)
        parts = sorted(f for f in w.glob("log-raw*") if '"car":"standard-obd' in gzip.decompress(f.read_bytes()).decode())
        parts[1].unlink()
        parts[2].write_bytes(parts[2].read_bytes()[:3000])
        code, out = self.check(w, "--evening")
        self.assertIn("壊れているファイル", out); self.assertIn("parts in between are missing", out)
        with tempfile.TemporaryDirectory(dir=self.d) as empty: self.assertEqual(self.check(empty)[0], 1)


for name in [n for n in dir(test_evening.Evening) if n.startswith("test_") and n not in vars(Check)]: setattr(Check, name, None)      # those have run in their own file


if __name__ == "__main__":
    unittest.main()
