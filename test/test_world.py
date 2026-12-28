#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""People outside Japan: the clock follows the time zone the phone tells, the gadget speaks English unless phone or setting say Japanese, and shows miles and degrees Fahrenheit on request.
What is recorded and what programs get stays in km/h, km and °C. The real reading code in the simulated car (test_othercars.py), and the built-in screen as a program."""
import json, os, pathlib, re, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import test_car, test_othercars, test_page

STATUS = "cmd hana.status {}"


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class World(test_othercars.OtherCars):
    def test_time_zone(self):
        """New York in winter, half an hour's zone, and back to Japan. Before the phone has said anything: Japan"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.go("petrol", f"0 drive 0;60 {STATUS};100 zone -300;160 {STATUS};200 zone 330;260 {STATUS};300 zone 540;360 {STATUS}", 420, folder=w)
            times = [g["cmds"][t]["payload"]["last_values"]["time"] for t in (60, 160, 260, 360)]
            self.assertEqual([t[-6:] for t in times], ["+09:00", "-05:00", "+05:30", "+09:00"])
            self.assertTrue(times[1].startswith("2026-12-24T10:"), times[1])
            self.assertEqual([g["cmds"][t]["payload"]["settings"]["language"] for t in (60, 160, 260, 360)], ["en (auto)", "en (auto)", "en (auto)", "ja (auto)"])
            self.assertEqual(sorted({r.split(",")[0][-6:] for r in g["rows"]}), ["+05:30", "+09:00", "-05:00"])
            self.go("petrol", "0 drive 0;30 zone -480", 100, folder=w, KEEP=1, EPOCH=1798124400 + 9000)
            g = self.go("petrol", f"0 drive 200;30 {STATUS}", 60, folder=w, KEEP=1, EPOCH=1798124400 + 20000)         # after a restart, without the phone
            self.assertTrue(g["cmds"][30]["payload"]["last_values"]["time"].endswith("-08:00"))

    def test_recordings_of_a_journey_across_a_border(self):
        """the raw record of one drive in two time zones: hanadata.py puts it in the right order"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            self.go("petrol", "0 drive 0;30 zone 60;500 zone 0", 1000, folder=w)
            raw = w / "ws/logs/raw/2026-12-24"
            raw.mkdir(parents=True)
            for f in sorted((w / "fs/q").glob("log-raw@*")): (raw / f.name.split("@")[1]).write_bytes(f.read_bytes())
            r = subprocess.run([sys.executable, test_car.HANA / "hanadata.py", "get", "speed", "--every", "5", "--dir", w / "ws/logs/raw", "--date", "all"], capture_output=True, text=True, env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertGreater(len(r.stdout.splitlines()), 150)
            r = subprocess.run([sys.executable, test_car.HANA / "hanadata.py", "health", "--dir", w / "ws/logs/raw", "--date", "all"], capture_output=True, text=True, env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
            self.assertRegex(r.stdout, "1 thing to look at: .*: its end is missing"); self.assertNotRegex(r.stdout, "restarted|s missing before")      # it is still driving at the end. No restart and no gap

    def test_language_and_units(self):
        c = lambda x: "cmd hana.configure " + json.dumps(x)
        g = self.go("petrol", f'0 drive 0;30 {STATUS};40 {c({"language": "ja"})};50 {c({"units": "mi, F"})};60 {c({"units": "furlong"})};70 {c({"language": "fr"})};80 {c({"language": "auto", "units": "C"})};90 {STATUS}', 120)
        s = lambda t: (g["cmds"][t]["payload"]["settings"]["language"], g["cmds"][t]["payload"]["settings"]["units"], g["cmds"][t]["payload"]["alerts"][1]["say"])
        self.assertEqual(s(30), ("en (auto)", "km,C", "The battery is hot"))
        self.assertEqual(s(40), ("ja", "km,C", "電池が熱い"))
        self.assertEqual(s(50), ("ja", "mi,F", "電池が熱い"))
        self.assertIn("km or mi", g["cmds"][60]["error"]["message"]); self.assertIn("ja, en or auto", g["cmds"][70]["error"]["message"])
        self.assertEqual(s(90), ("en (auto)", "mi,C", "The battery is hot"))
        self.assertLess(g["cmds"][90]["payload"]["last_values"].get("outside_c", 9), 12, "values for Muse stay in °C")

    @unittest.skipUnless(pathlib.Path(test_page.SIM).exists() and pathlib.Path(test_page.FONTS).exists(), "no simulator: components/canvas/sim/build.sh")
    def test_screens(self):
        """a page can ask; the built-in screen does"""
        page = "console.log(car.info.language, car.info.units.distance, car.info.units.temperature, typeof car.speed); function draw(){ ctx.fillRect(0,0,9,9); }"
        with tempfile.TemporaryDirectory() as w:
            f = pathlib.Path(w) / "p.js"
            f.write_text(page)
            for args, want in (([], "ja km C number"), (["--taste", "en"], "en km C number"), (["--taste", "en,mi,F"], "en mi F number"), (["--with", '{"language":"en","units":"mi"}'], "en mi C number")):
                r = subprocess.run([test_page.SIM, "--fonts", test_page.FONTS, *args, f], capture_output=True, text=True)
                self.assertIn(want, r.stdout + r.stderr)
            for taste, has in (("ja", "話す"), ("en,mi,F", "Talk")):
                r = subprocess.run([test_page.SIM, "--fonts", test_page.FONTS, "--taste", taste, test_car.HANA / "standard.js"], capture_output=True, text=True)
                self.assertNotIn("error", (r.stdout + r.stderr).lower().replace("\"errors\": []", ""), r.stdout[:600])


for name in [n for n in dir(test_othercars.OtherCars) if n.startswith("test_")]: setattr(World, name, None)

class Letters(unittest.TestCase):
    def test_every_letter_is_there(self):
        """the gadget's own letters hold only those that its screens use. Whoever changes a word there runs fonts.py"""
        src = pathlib.Path(__file__).resolve().parents[1] / "components/hana"
        words = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', (src / "hana_ui.c").read_text() + (src / "hana_rules.c").read_text()))
        have = {chr(int(x, 16)) for x in re.findall(r"/\* U\+([0-9A-F]+)", (src / "hana_font_jp.c").read_text())}
        self.assertEqual("".join(sorted({c for c in words if ord(c) > 0x7e} - have)), "")


if __name__ == "__main__":
    unittest.main()
