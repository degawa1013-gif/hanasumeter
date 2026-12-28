#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The live slope and height (hana_hill.c) on made-up drives with a known truth: with the motion sensor, without one, and with a gadget that falls over on the way."""
import pathlib, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from roads import drive
HANA = HERE.parent / "components" / "hana"


class Hill(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = pathlib.Path(cls.tmp.name) / "hill"
        subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-format-truncation", "-g", "-fsanitize=address,undefined", f"-I{HANA/'include'}", HERE / "hill_harness.c", *[HANA / f"hana_{n}.c" for n in ("hill", "pack", "all", "raw", "decode")], "-lm", "-o", cls.exe], check=True)

    def go(self, rows):
        r = subprocess.run([self.exe], input="".join(rows), capture_output=True, text=True, check=True)
        return {int(l.split()[0]): tuple(map(float, l.split()[1:])) for l in r.stdout.splitlines()}

    def check(self, rows, truth, most, shape):
        g = self.go(rows)
        pairs = [(g[round(t)][1], h, g[round(t)][2]) for t, h in truth if round(t) in g]
        off = [a - b for a, b, _ in pairs]
        drift = off[-1] / len(off)
        self.assertLess(max(map(abs, off)), most)
        self.assertLess((sum((x - drift * i) ** 2 for i, x in enumerate(off)) / len(off)) ** 0.5, shape)
        self.assertLess(abs(off[-1]), 3 * pairs[-1][2] + 1, "the stated error is honest")

    def test_with_the_motion_sensor(self):
        for seed, tilt in ((4, (0.6, -0.25, 0.9)), (5, (0.5, 0.05, 1.6)), (6, (1.2, 0.0, 0.1))):
            with self.subTest(seed):
                rows, truth, *_ = drive(seed, 3, tilt=tilt)
                self.check(rows, truth, 14, 4)

    def test_without_one(self):
        rows, truth, *_ = drive(4, 3, motion=False)
        self.check(rows, truth, 30, 7)

    def test_readings_that_no_car_can_give(self):
        """one wrong factor in somebody's car file, or a damaged answer: such a reading is left out. Before that the height reached 28,000 km"""
        r = subprocess.run([self.exe, "150"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertLess(float(r.stdout), 30000, "metres, after an hour of driving at random")

    def test_the_battery_counts_while_nobody_asks(self):
        """somebody talks for a minute or two, again and again: nobody reads the car. The charge that is gone afterwards tells what the motor did"""
        silent = [(a, a + 50 + a % 70) for a in range(120, 2300, 210)]
        off = {}
        for counter in (False, True):
            rows, truth, *_ = drive(4, motorway=2400, motion=False, counter=counter, silent=silent)
            g, true = self.go(rows), {round(t): h for t, h in truth}
            jump = [g[b + 8][1] - g[a - 1][1] - true[b + 8] + true[a - 1] for a, b in silent]
            off[counter] = (sum(x * x for x in jump) / len(jump)) ** 0.5
        self.assertLess(off[True], off[False] / 3, off)
        self.assertLess(off[True], 5, off)

    def jumps(self, seed, silent, **how):
        """what each pause does to the climb: from the second before it to eight seconds after it"""
        rows, truth, *_ = drive(seed, counter=True, silent=silent, **how)
        g, true = self.go(rows), {round(t): h for t, h in truth}
        return [g[b + 8][1] - g[a - 1][1] - true[b + 8] + true[a - 1] for a, b in silent if b + 8 in g], g, true

    def test_a_pause_of_any_length(self):
        """an ordinary question takes 10 to 40 seconds. The first version of the bridge put 14 m into every one of them, and with the motion sensor 58 m into a long one; its test knew neither"""
        for motion in (False, True):
            for hills, rms, worst in ((0.03, 1.8, 3), (0.05, 5.5, 7)):
                for long_ in (8, 10, 12, 15, 20, 30, 40, 60, 90, 120, 180):
                    with self.subTest(motion=motion, hills=hills, seconds=long_):
                        off, *_ = self.jumps(5, [(a, a + long_) for a in range(150, 2300, long_ + 90)], motorway=2400, motion=motion, hills=hills)
                        self.assertLess((sum(x * x for x in off) / len(off)) ** 0.5, rms, [round(x, 1) for x in off])
                        self.assertLess(max(map(abs, off)), worst, [round(x, 1) for x in off])

    def test_pauses_in_town(self):
        """lights, bends, brakes: worse than on a motorway, but far better than without the bridge, and the error it states holds"""
        for motion in (False, True):
            for long_, rms, worst in ((15, 4.5, 8), (30, 7, 20), (60, 11, 30), (90, 13, 32)):
                with self.subTest(motion=motion, seconds=long_):
                    off, g, true = self.jumps(5, [(a, a + long_) for a in range(150, 2000, long_ + 73)], rounds=6, motion=motion)
                    self.assertLess((sum(x * x for x in off) / len(off)) ** 0.5, rms, [round(x) for x in off])
                    self.assertLess(max(map(abs, off)), worst, [round(x) for x in off])
                    z = [(g[t][1] - true[t]) / max(g[t][2], 1) for t in g if t in true]
                    self.assertLess((sum(x * x for x in z) / len(z)) ** 0.5, 1.5, "the stated error is honest")

    def test_a_rest_in_the_middle_of_the_pause(self):
        """the link is lost before the exit and comes back on the motorway; in between the car stood for two minutes. A descent must not be invented from a way nobody drove"""
        for hills in (0, 0.03):
            for rest in (30, 120):
                with self.subTest(hills=hills, rest=rest):
                    t = 6 + 20 + 400 + 24
                    off, g, true = self.jumps(4, [(t - 34, t + rest + 40)], motorway=400, rest=rest, hills=hills)
                    self.assertLess(abs(off[0]), 25)
                    self.assertLess(abs(off[0]), 2 * g[t + rest + 48][2], "the stated error is honest")

    def test_the_car_knows_its_speed(self):
        """a torque that can't be (another computer's answer, a car that is towed) drives the filter's own speed away. The next speeds of the car count, not in minutes but at once"""
        rows, truth, *_ = drive(4, motorway=900, motion=False)
        wild = [l if "221254" not in l or not 300 < float(l.split(",", 1)[0]) < 330 else l.rsplit(",", 1)[0] + ",5000\n" for l in rows]
        g = self.go(wild)
        self.assertLess(max(abs(g[t][3] - 24) for t in range(310, 800)), 6)
        self.assertLess(max(abs(g[t][3] - 24) for t in range(340, 800)), 1)

    def test_with_a_satellite_receiver(self):
        """its height, off by 5 m for minutes, holds the climb, with pauses and without; and the doubts of the filter stay sound (test/hill_harness.c)"""
        for motion in (False, True):
            for kw in (dict(motorway=3600), dict(rounds=9)):
                for long_ in (0, 20, 120):
                    with self.subTest(motion=motion, seconds=long_, **kw):
                        rows, truth, *_ = drive(5, motion=motion, counter=True, gps=120, silent=[(a, a + long_) for a in range(150, 3400, long_ + 90)] if long_ else (), **kw)
                        g = self.go(rows)
                        off = [g[round(t)][1] - h for t, h in truth if t > 400 and round(t) in g]
                        self.assertLess((sum(x * x for x in off) / len(off)) ** 0.5, 14)

    def test_a_gadget_that_falls_over(self):
        a, ta, t, s, h, _ = drive(4, 2)
        b, tb, *_ = drive(7, 2, tilt=(2.9, 0.4, -0.5))
        move = lambda l: f"{float(l.split(',', 1)[0]) + t:.1f},{l.split(',', 1)[1]}"
        self.check(a + [move(l) for l in b], ta + [(x + t, y + h) for x, y in tb], 30, 9)


if __name__ == "__main__":
    unittest.main()
