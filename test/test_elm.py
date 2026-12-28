#!/usr/bin/env python3
"""ファームの解読とアダプタの手順を、実車の記録と偽の ELM327 で確かめる（JS 版と同じ値になるか）。"""
import json, pathlib, re, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
FIX = json.loads((HERE / "fixtures" / "ze1_on.json").read_text())

TABLE = [670, 620, 569, 517, 467, 419, 374, 332, 294, 260]          # resistance at 5, 10 ... 50 degrees


class Elm(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        d = pathlib.Path(cls.dir.name)
        cls.rec = d / "rec.txt"
        cls.rec.write_text("".join(f"# {r['tx']} {r['rx']} {r['req']}\n" + "".join(l + "\n" for l in r["lines"])
                                   for r in FIX["responses"]) + "# 743 763 220E2D\n763 10 16 62 0E 2D 04 24 12\n763 21 0D 64 64 00 00 00 00\n763 22 00 00 00 00 20 00 00\n763 23 00 00\n")
        cls.exe = d / "h"
        subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-format-truncation", "-Werror", "-g", "-fsanitize=address,undefined",
                        f"-I{HANA/'include'}", HERE / "harness.c", *[HANA / f"hana_{n}.c" for n in ("elm", "decode", "pack", "raw", "all")], "-lm",
                        "-o", cls.exe], check=True)
        cls.want = FIX["decoded"]          # 別に書いた JavaScript 版の答え（2026-12-21）

    def run_mode(self, mode):
        out = subprocess.run([self.exe, self.rec, mode], check=True, capture_output=True, text=True).stdout
        cmds = [l[2:] for l in out.splitlines() if l.startswith("> ")]
        for c in cmds:   # 送ってよいのは読み取り（後ろの 1 桁は、アダプタに言う枠の数）と、決まった AT だけ
            self.assertRegex(c, r"^21[0-9A-F]{2}[1-9A-F]?$|^22[0-9A-F]{4}[1-9A-F]?$|^AT(WS|E0|I|H1|S1|CAF1|CM700|CF700|FCSD30000[05]|FCSM1|DPN|SP6|RV|SH\w{3}|CRA\w{3}|FCSH\w{3})$")
        return json.loads(out.split("\n= ")[1]), cmds

    def check(self, g):
        w = self.want
        for k, j, n in (("soc", "soc", 2), ("hx", "hx", 2), ("ahr", "ahr", 2), ("soh", "soh", 2), ("current_a", "current_a", 2),
                        ("power_kw", "power_kw", 2), ("v12", "v12", 2), ("a12", "a12", 2)):
            self.assertAlmostEqual(g[k], w[j], delta=0.0051, msg=k)
        for i in range(4):
            key = f"sensor{i+1}"
            self.assertEqual(bool(g["has"] & (8 << i)), key in w["bat_temps_c"], key)
            if key in w["bat_temps_c"]:
                # the JavaScript of 2025 used a straight line, up to 3 degrees low when hot. The resistance behind its number, looked up in the table that agrees with the car's own degrees
                r = round(710 - w["bat_temps_c"][key] / 0.102)
                k = max([0] + [k for k in range(9) if r <= TABLE[k]])
                want = 5 + 5 * k + 5 * (TABLE[k] - r) / (TABLE[k] - TABLE[k + 1])
                self.assertAlmostEqual(g["t"][i], want, delta=0.11)
        self.assertEqual((g["cmin"], g["cmax"], g["shift"], g["qc"], g["ac"], g["odo"], g["range"]),
                         (w["cells_mv"]["min"], w["cells_mv"]["max"], w["shift"], w["qc_count"], w["ac_count"], w["odo_km"], w.get("range_km", 0)))

    def test_same_as_js(self):
        g, _ = self.run_mode("normal")
        self.check(g)
        self.assertEqual((g["answered"], g["inits"], g["atsp"], g["refused"], g["volts"]), (13, 1, 0, 1, 12.9))

    def test_charging_with_the_car_on(self):
        """2026-12-22 に実車で取った、200V の充電中（車 ON）の応答。"""
        fix = json.loads((HERE / "fixtures" / "ze1_charging_on.json").read_text())
        rec = pathlib.Path(self.dir.name) / "charge.txt"
        rec.write_text("".join(f"# {r['tx']} {r['rx']} {r['req']}\n" + "".join(l + "\n" for l in r["lines"]) for r in fix["responses"]))
        out = subprocess.run([self.exe, rec, "normal"], check=True, capture_output=True, text=True).stdout
        g = json.loads(out.split("\n= ")[1])
        self.assertEqual((g["plug"], g["mode"], g["obc"], g["shift"]), (2, 2, 2.6, "P"))
        self.assertAlmostEqual(g["soc"], 25.24, delta=0.005)
        self.assertAlmostEqual(g["power_kw"], -2.51, delta=0.005)

    def test_noise(self):
        for m in ("nul", "stopped", "lvreset", "drop", "hang"):
            with self.subTest(m):
                g, _ = self.run_mode(m)
                self.check(g)
                self.assertEqual(g["inits"], 2 if m == "lvreset" else 1)

    def test_adapter_restart_between_requests(self):
        """アダプタだけが起動し直した: 気づいて設定し直し、全部のコンピュータ宛て（7DF）に送り続けない"""
        for m, wide in (("banner", 0), ("mute", 1)):
            with self.subTest(m):
                g, _ = self.run_mode(m)
                self.check(g)
                self.assertEqual((g["inits"], g["wide"]), (2, wide))

    def test_adapter_restart_in_the_middle_of_a_question(self):
        """its address is "all computers" (7DF) again: the question isn't repeated before everything has been set up anew"""
        for m in ("resets", "resetslate"):
            with self.subTest(m):
                g, _ = self.run_mode(m)
                self.check(g)
                self.assertEqual((g["inits"], g["wide"]), (2, 0))

    def test_lost_frame_is_not_a_value(self):
        g, _ = self.run_mode("dropall")
        self.assertEqual(g["has"] & (0xF << 3), 0)
        self.assertEqual(g["t"], [0, 0, 0, 0])

    def test_reply_length_is_announced(self):
        """長い答えの 22 の要求で 1 度だけ試し、使えるなら、覚えた枠の数を付けて聞く。数を知らないアダプタには 1 度でやめ、21 の要求に余計な 1 桁を付けて車へ送らせない"""
        g, cmds = self.run_mode("normal")
        self.check(g)
        self.assertEqual((g["count"], g["leaked"]), (1, 0))
        self.assertIn("21018", cmds)
        self.assertGreater(g["counted"], 9)
        self.assertEqual(sum(c.startswith("ATCRA") for c in cmds), 0)
        g, cmds = self.run_mode("narrow")   # 受け取る範囲を広げられないアダプタ
        self.check(g)
        self.assertGreater(sum(c.startswith("ATCRA") for c in cmds), 3)
        for m in ("old", "pads", "hush", "answers", "ignores", "deaf"):
            with self.subTest(m):
                g, cmds = self.run_mode(m)
                self.check(g)
                self.assertEqual((g["count"], g["counted"], g["leaked"]), (2, 1, 0))
        g, cmds = self.run_mode("grow")     # 前より長い答え: 途中で切らずに聞き直す
        self.check(g)
        self.assertIn("21041", cmds)
        g, cmds = self.run_mode("oldgrow")  # 枠の数を付けられないアダプタでも、続きを求める宛先を直して聞き直す
        self.check(g)
        self.assertEqual((g["count"], g["counted"]), (2, 1))

    def test_trouble_codes_at_the_gate(self):
        """three fixed questions and no other, whoever asks and however: 19 02 FF at a single computer, 03 and 07 at the addresses the law has for engines. Never 04 or 14, which erase; nothing at all in a car that doesn't stand"""
        out = subprocess.run([self.exe, self.rec, "codes"], check=True, capture_output=True, text=True).stdout
        moving, standing, nobody = re.split(r"^= .*\n", out, flags=re.M)[:3]
        self.assertEqual([l for l in moving.splitlines()], []); self.assertEqual(nobody, ""); self.assertIn("= standing 0, looked 1", out); self.assertIn("= nobody knows 1", out)
        at, asked = "7DF", set()
        for c in (l[2:] for l in standing.splitlines() if l.startswith("> ")):
            if c.startswith("ATSH"): at = c[4:]
            elif not c.startswith("AT"): asked.add((at, c))
        self.assertEqual({c for _, c in asked}, {"1902FF", "03", "07"})
        self.assertEqual({a for a, c in asked if c != "1902FF"}, {"7E0", "7E3", "7E7", "DA10F1"})
        self.assertEqual({a for a, c in asked if c == "1902FF"}, {"7E0", "7E3", "7E7", "79B", "752", "DA10F1", "DA28F1"}, "never all computers at once")

    def test_silent_car_gets_one_request(self):
        g, _ = self.run_mode("silent")
        self.assertEqual((g["silent"], g["obd"], g["has"]), (1, 1, 0))

    def test_protocol(self):
        self.assertEqual(self.run_mode("proto")[0]["atsp"], 1)


if __name__ == "__main__":
    unittest.main()
