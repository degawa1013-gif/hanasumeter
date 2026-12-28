#!/usr/bin/env python3
"""声を持ち上げる処理: 割れない・十分に大きくなる・音量 0 で無音。"""
import array, math, pathlib, random, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
RATE = 16000


def voice(sec, level):   # 声に似せた音: 150 Hz の倍音 + 音節ごとの強弱 + 山の高い部分
    r = random.Random(1)
    out = []
    for i in range(int(sec * RATE)):
        t = i / RATE
        syl = max(0, math.sin(2 * math.pi * 3.5 * t)) ** 0.5
        x = sum(math.sin(2 * math.pi * 150 * k * t + k) / k ** 0.7 for k in range(1, 14)) + r.gauss(0, .2)
        out.append(x * syl)
    k = level / (math.sqrt(sum(x * x for x in out) / len(out)) / 32768)
    return array.array("h", (max(-32768, min(32767, int(x * k))) for x in out))


def rms(a):
    return 20 * math.log10(max(1e-9, math.sqrt(sum(x * x for x in a) / len(a)) / 32768))


class Loud(unittest.TestCase):
    def test_loud(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "l"
            subprocess.run(["gcc", "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", f"-I{HANA/'include'}",
                            HERE / "loud_harness.c", HANA / "hana_loud.c", "-lm", "-o", exe], check=True)
            run = lambda a, v: array.array("h", subprocess.run([exe, str(v)], input=a.tobytes(), check=True, capture_output=True).stdout)
            src = voice(4, 10 ** (-24 / 20))   # 実機の返事は平均 -24 dBFS
            out, half, off = run(src, 100), run(src, 60), run(src, 0)
        print(f"平均 {rms(src):.1f} → {rms(out):.1f} dBFS、山 {max(map(abs, out))}")
        self.assertEqual(len(out), len(src))
        self.assertLess(max(map(abs, out)), 31500)            # 割れない
        self.assertEqual(sum(abs(x) >= 32767 for x in out), 0)
        self.assertGreater(rms(out), -13)                    # 元は -24。電力で 10 倍以上
        self.assertLess(rms(half), rms(out) - 10)
        self.assertEqual(max(map(abs, off)), 0)


if __name__ == "__main__":
    unittest.main()
