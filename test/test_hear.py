#!/usr/bin/env python3
"""雑音の中で話し終わりを見つける: エアコン・走行音でも止まる、話の途中で切らない、雑音だけなら送らない、雑音が減る。要: numpy"""
import pathlib, subprocess, tempfile, unittest
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
R = 16000
rng = np.random.default_rng(5)


def voice(sec):   # 声に似せた音。0.45 秒の間を 1 回はさむ
    n = int(sec * R); t = np.arange(n) / R
    ph = 2 * np.pi * np.cumsum(140 + 12 * np.sin(2 * np.pi * 2.1 * t)) / R
    x = sum(np.sin(ph * k + k) / k ** 0.6 for k in range(1, 20))
    x *= np.maximum(0, np.sin(2 * np.pi * 3.3 * t)) ** 0.5
    x[int(n * .5):int(n * .5) + int(.45 * R)] = 0
    return x / np.sqrt((x ** 2).mean())


def noise(n, slope, depth, hz):
    f = np.maximum(np.fft.rfftfreq(n, 1 / R), 20)
    y = np.fft.irfft(np.fft.rfft(rng.normal(size=n)) / f ** slope, n); y /= np.sqrt((y ** 2).mean())
    p = np.arange(0, n + R, int(R / hz))
    return y * 10 ** (depth * np.interp(np.arange(n), p, rng.normal(size=len(p))) / 20)


class Hear(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.TemporaryDirectory(); cls.exe = pathlib.Path(cls.d.name) / "h"
        subprocess.run(["gcc", "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{HANA/'include'}",
                        HERE / "hear_harness.c", HANA / "hana_hear.c", "-lm", "-o", cls.exe], check=True)

    def run_on(self, x, before=None):          # before: 前の会話の音（雑音の見当が引き継がれる）
        more = []
        if before is not None: (pathlib.Path(self.d.name) / "b").write_bytes(np.clip(before, -32768, 32767).astype(np.int16).tobytes()); more = [str(pathlib.Path(self.d.name) / "b")]
        q = subprocess.run([self.exe, *more], input=np.clip(x, -32768, 32767).astype(np.int16).tobytes(), capture_output=True, check=True)
        at, how, _ = q.stderr.split()
        return int(at), int(how), np.frombuffer(q.stdout, np.int16).astype(float)

    def test_stops_after_speech(self):
        for name, slope, depth, snr in (("静か", .5, 0, 45), ("エアコン", .5, 1.5, 10), ("強いエアコン", .35, 3, 10), ("走行音", 1.2, 2.5, 6)):
            with self.subTest(name):
                v = voice(4); n = len(v) + int(6.3 * R); x = noise(n, slope, depth, 2) * 10 ** (-snr / 20); x[int(.3 * R):int(.3 * R) + len(v)] += v
                at, how, _ = self.run_on(x * 2500)
                self.assertEqual(how, 1); self.assertGreater(at, 4300); self.assertLess(at, 4300 + 2800)

    def test_loud_fan_after_a_quiet_talk(self):
        quiet = noise(3 * R, .5, 0, 2) * 8
        for snr in (15, 8, 4):
            with self.subTest(snr):
                v = voice(2.5); n = len(v) + 6 * R; x = noise(n, .5, 1.5, 2) * 10 ** (-snr / 20); x[int(.3 * R):int(.3 * R) + len(v)] += v
                at, how, _ = self.run_on(x * 2500, quiet)
                self.assertEqual(how, 1); self.assertGreater(at, 2800); self.assertLess(at, 2800 + 1800)

    def test_a_pause_to_think_doesnt_end_it(self):
        a, b = voice(2), voice(2); x = np.concatenate([np.zeros(int(.4 * R)), a, np.zeros(int(.8 * R)), b, np.zeros(4 * R)]); x += noise(len(x), .5, 1.5, 2) * 10 ** (-10 / 20)
        at, how, _ = self.run_on(x * 2500)
        self.assertEqual(how, 1); self.assertGreater(at, 5200)

    def test_a_radio_in_the_background_doesnt_hold_it_open(self):
        v = voice(2.5); n = len(v) + 8 * R; x = noise(n, .5, 0, 2) * .02 + np.resize(voice(4), n) * .08; x[int(.3 * R):int(.3 * R) + len(v)] += v
        at, how, _ = self.run_on(x * 2500)
        self.assertEqual(how, 1); self.assertLess(at, 2800 + 2200)

    def test_noise_alone(self):
        for slope, depth in ((.5, 1.5), (1.2, 2.5), (1.8, 2)):          # エアコン、走行音、低いうなり
            x = noise(8 * R, slope, depth, 2) * 1500
            _, how, y = self.run_on(x)
            self.assertEqual(how, 2)
            self.assertLess(20 * np.log10(np.sqrt((y[R:] ** 2).mean()) / np.sqrt((x[R:] ** 2).mean())), -4)


if __name__ == "__main__":
    unittest.main()
