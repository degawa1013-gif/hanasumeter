#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The satellite receiver's sentences (components/hana/hana_nmea.c): what a real one says, in any order, cut up, without a position, and noise."""
import calendar, math, pathlib, random, subprocess, tempfile, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def say(text): return f"${text}*{__import__('functools').reduce(lambda a, c: a ^ ord(c), text, 0):02X}\r\n"
def dm(x, wide): x = abs(x); return f"{int(x):0{wide}d}{(x - int(x)) * 60:08.5f}"
def rmc(t, lat, lon, kmh, head, date="261226", who="GN", ok="A"): return say(f"{who}RMC,{t},{ok},{dm(lat, 2)},{'NS'[lat < 0]},{dm(lon, 3)},{'EW'[lon < 0]},{kmh / 1.852:.3f},{head},{date},,,A")
def gga(t, lat, lon, h, sats=12, hdop=0.9, q=1, who="GN"): return say(f"{who}GGA,{t},{dm(lat, 2)},{'NS'[lat < 0]},{dm(lon, 3)},{'EW'[lon < 0]},{q},{sats:02d},{hdop},{h:.1f},M,38.2,M,,")


class Gps(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = f"{cls.tmp.name}/gps"
        subprocess.run(["gcc", "-std=gnu17", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{ROOT/'components/hana/include'}", ROOT / "test/gps_harness.c", ROOT / "components/hana/hana_nmea.c", "-lm", "-o", cls.exe], check=True)

    def go(self, text):
        out = subprocess.run([self.exe], input=text if isinstance(text, bytes) else text.encode("latin1"), capture_output=True, check=True).stdout.decode().splitlines()
        return [[float(x) for x in l.split()] for l in out[:-1]], [int(x) for x in out[-1].split()[1:]]

    def test_both_sentences_make_one_position(self):
        lat, lon = 35.6812362, 139.7671248
        for order in (0, 1):                                                                    # some receivers send GGA first
            pair = [rmc("070003.000", lat, lon, 61.2, "23.4"), gga("070003.000", lat, lon, 128.4)]
            p, n = self.go(say("GPGSV,3,1,12,01,40,083,46*") + "".join(pair[::-1] if order else pair) + say("GNVTG,23.4,T,,M,33.0,N,61.2,K,A"))
            self.assertEqual(len(p), 1)
            fix, utc, a, o, h, v, head, hdop, sats = p[0]
            self.assertEqual((fix, utc, h, sats), (1, calendar.timegm((2026, 12, 26, 7, 0, 3)), 128.4, 12))
            self.assertAlmostEqual(a, lat, places=6); self.assertAlmostEqual(o, lon, places=6)
            self.assertAlmostEqual(v, 61.2, places=1); self.assertAlmostEqual(head, 23.4, places=1); self.assertAlmostEqual(hdop, 0.9, places=1)

    def test_the_other_side_of_the_world(self):
        p, _ = self.go(rmc("120000", -33.8567844, -70.6483, 0, "") + gga("120000", -33.8567844, -70.6483, 567))
        self.assertAlmostEqual(p[0][2], -33.8567844, places=6); self.assertAlmostEqual(p[0][3], -70.6483, places=6)
        self.assertTrue(math.isnan(p[0][6]), "no heading while standing")

    def test_no_position_yet(self):
        p, n = self.go(say("GNRMC,,V,,,,,,,,,,N") + say("GNGGA,,,,,,0,00,25.5,,,,,,") + say("GNRMC,070010.000,V,,,,,,,261226,,,N") + say("GNGGA,070010.000,,,,,0,03,9.9,,,,,,") + say("GNRMC,070011.000,V,,,,,,,261226,,,N"))
        self.assertTrue(p and all(x[0] == 0 for x in p), p)
        self.assertEqual(n[1:], [5, 0])

    def test_one_kind_only(self):
        p, _ = self.go("".join(gga(f"0700{s:02d}.000", 36, 140 + s / 1000, 100 + s) for s in range(5)))
        self.assertEqual([x[4] for x in p], [100, 101, 102, 103])
        p, _ = self.go("".join(rmc(f"0700{s:02d}.00", 36, 140 + s / 1000, 50, "90.0") for s in range(5)))
        self.assertEqual(len(p), 4); self.assertTrue(math.isnan(p[0][4]))

    def test_old_receivers_live_in_the_past(self):
        p, _ = self.go(rmc("070000", 36, 140, 0, "", date="120507") + gga("070000", 36, 140, 1))      # 1024 weeks too early
        self.assertEqual((p[0][0], p[0][1]), (1, 0))

    def test_new_year_and_leap_day(self):
        for date, want in (("311226", (2026, 12, 31)), ("010127", (2027, 1, 1)), ("290228", (2028, 2, 29)), ("010328", (2028, 3, 1))):
            p, _ = self.go(rmc("235959", 36, 140, 0, "", date=date) + gga("235959", 36, 140, 1))
            self.assertEqual(p[0][1], calendar.timegm((*want, 23, 59, 59)))

    def test_damaged_lines_never_count(self):
        rnd = random.Random(4)
        good = [rmc(f"07{m:02d}{s:02d}.000", 35.6 + s / 1e4, 139.7, 60, "10.0") + gga(f"07{m:02d}{s:02d}.000", 35.6 + s / 1e4, 139.7, 100) for m in range(10) for s in range(60)]
        text = bytearray("".join(good).encode())
        for _ in range(900): text[rnd.randrange(len(text))] = rnd.randrange(256)
        p, n = self.go(bytes(text))
        self.assertGreater(len(p), 300); self.assertGreater(n[2], 100)
        for x in p:
            if x[0]: self.assertTrue(35.59 < x[2] < 35.61 and 139.69 < x[3] < 139.71, x)

    def test_noise_is_harmless(self):
        rnd = random.Random(5)
        for k in range(20):
            alphabet = [bytes(range(256)), b"$*,0123456789.GNRMCA\r\n"][k % 2]
            p, n = self.go(bytes(rnd.choice(alphabet) for _ in range(60000)))
            self.assertLessEqual(sum(x[0] for x in p), 0)
        self.go(b"$" * 1000 + b"$GNRMC" + b"," * 500 + b"*00\r\n" + say("GNRMC" + "," * 60).encode() + say("GNGGA" + "," * 9).encode() + b"$GNGGA")

    def test_ten_times_a_second(self):
        p, _ = self.go("".join(rmc(f"0700{s:02d}.{k}00", 36, 140, 50, "1.0") + gga(f"0700{s:02d}.{k}00", 36, 140, 10) for s in range(3) for k in range(10)))
        self.assertEqual(len(p), 30)


if __name__ == "__main__": unittest.main()
