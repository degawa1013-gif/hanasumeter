#!/usr/bin/env python3
"""Muse の作業場所で使う解読プログラム（hanadata.py）。実車の答え 1 回ぶんと、作った変化で確かめる。"""
import csv, gzip, io, json, os, pathlib, subprocess, sys, tempfile, types, unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = ROOT / "components" / "hana" / "hanadata.py"
FIX = json.loads((ROOT / "test" / "fixtures" / "ze1_all_charging.json").read_text())["answers"]


class Data(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        d = pathlib.Path(cls.tmp.name) / "logs" / "raw" / "2026-12-24"
        d.mkdir(parents=True)
        cut = lambda k, h: h[4 if k.split(":")[1][:2] == "21" else 6:]
        base = [f"0.0,{k.replace(':', ',')},{cut(k, h)}\n" for k, h in FIX.items()]
        head = "# hana-raw 1, start 2026-12-24T23:01:00+0900, trip 20261224-230100, part {}. x\ns,ecu,request,hex\n"
        with gzip.open(d / "20261224-230100-000.csv.gz", "wt") as f:
            f.write(head.format(0) + "".join(base) + "5.0,797,22121A,0190\n5.5,797,221254,0a00\n7.2,797,22121A,01c2\n9.0,745,2109,0e00000000800000000006600280\n")
        with open(d / "20261224-230100-001.csv", "w") as f:          # 圧縮できなかった 1 本と、途中で切れた行
            f.write(head.format(1).replace("23:01:00", "23:06:00") + "".join(base) + "3.0,797,22121A,0000\n4.0,797,2212")
        cls.dir = str(d.parent)

    def go(self, *a):
        r = subprocess.run([sys.executable, TOOL, *a, "--dir", self.dir], capture_output=True, text=True, env=dict(os.environ, TZ="UTC"))      # Muse の計算機の時計がどこの時刻でも
        self.assertEqual(r.returncode, 0, r.stderr)
        return list(csv.DictReader(io.StringIO(r.stdout)))

    def test_get(self):
        r = self.go("get", "speed,torque,soc,power,797:22121A 0 u16 0.1", "--every", "1")
        at = {x["time"][11:]: x for x in r}
        self.assertEqual((at["23:01:06.0"]["speed (km/h)"], at["23:01:06.0"]["torque (Nm)"]), ("40.0", "40.0"))
        self.assertEqual(at["23:01:08.0"]["speed (km/h)"], "45.0")
        self.assertEqual(at["23:01:08.0"]["797:22121A 0 u16 0.1"], "45.0")
        self.assertAlmostEqual(float(r[0]["power (kW)"]), -3.099, places=2)
        self.assertEqual(r[-1]["speed (km/h)"], "0.0")
        self.assertLess(len(r), 330)

    def test_last_and_lists(self):
        r = {x["name"]: x["value"] for x in self.go("last")}
        self.assertEqual((r["soh"], r["kwhLeft"], r["speed"]), ("83.69", "10.64", "0.0"))
        self.assertEqual(len(json.loads(r["cellVolts"])), 96)

    def test_moved(self):
        r = self.go("moved", "23:01:04", "23:01:10")
        self.assertEqual({x["request"] for x in r}, {"797:22121A", "797:221254", "745:2109"})
        self.assertIn("hazard 0 > 1", [x["known names"] for x in r if x["request"] == "745:2109"][0])

    def test_cells_and_leafspy(self):
        r = self.go("cells")
        self.assertEqual((r[0]["mv1"], r[0]["spread_mv"], r[0]["lowest_cell"]), ("3669", "16", "79"))
        r = self.go("leafspy", "--every", "10")
        self.assertEqual((r[0]["CP mV Diff"], r[0]["Judgment Value"], r[0]["Odo(km)"], r[0]["SOH"], r[0]["Gids"]), ("16", "3660", "40000", "83.69", "133.0"))
        self.assertEqual((r[0]["SOC"], r[0]["AHr"], r[0]["RegenWh"]), ("393619.0", "966117.0", "0"))      # LeafSpy の目盛り。充電は回生に数えない
        self.assertTrue(any(v.startswith("-") for k, v in r[0].items() if k.startswith("CP") and k[2:].isdigit()), "a cell being balanced is negative")

    def test_weak_cells(self):
        """作った走行: 28 番だけ抵抗が 3 割大きい → 見つける。全部が同じくらい → 騒がない。電流が足りない → 言わない"""
        import random
        def drive(weak, most):
            rnd, out, t, amp = random.Random(5), [], 0.0, 0.0
            rest = [3700 + rnd.gauss(0, 3) for _ in range(96)]
            res = [1.25 * (1 + rnd.gauss(0, 0.03)) * (weak if k == 27 else 1) for k in range(96)]
            for n in range(150):
                amp += (rnd.uniform(-60, most) - amp) * 0.5
                out.append(f"{t:.1f},79B,2101,000000000000{int(-amp * 1000) & 0xffffffff:08x}\n")
                t += 1.2
                if n % 3 == 0: out.append(f"{t:.1f},79B,2102," + "".join(f"{round(rest[k] - res[k] * amp + rnd.gauss(0, 1)):04x}" for k in range(96)) + "00000000\n")
                t += 1.0
            return out
        for weak, most, say in ((1.3, 250, "suspicious: cell 28 (+"), (1.0, 250, "no weak cell"), (1.3, 5, "not enough yet")):
            with self.subTest(say), tempfile.TemporaryDirectory() as d:
                f = pathlib.Path(d) / "2026-12-25" / "20261225-080000-000.csv"
                f.parent.mkdir()
                f.write_text("# hana-raw 1, start 2026-12-25T08:00:00+0900, trip 20261225-080000, part 0. x\ns,ecu,request,hex\n" + "".join(drive(weak, most)))
                r = subprocess.run([sys.executable, TOOL, "weak", "--dir", d], capture_output=True, text=True)
                self.assertIn(say, r.stdout + r.stderr)

    def test_weak_cells_only_look_weak_in_a_battery_warm_at_one_end(self):
        """after quick charges one end of the battery is 16 K warmer: the cells at the cold end have more resistance, and nothing is wrong with them"""
        import random
        rnd, out, t, amp = random.Random(7), [], 0.0, 0.0
        for n in range(150):
            amp += (rnd.uniform(-60, 250) - amp) * 0.5
            out.append(f"{t:.1f},79B,2101,000000000000{int(-amp * 1000) & 0xffffffff:08x}\n")
            if n % 10 == 0: out.append(f"{t + 0.3:.1f},79B,2104," + ("014c2d" "017626" "ffffff" "01c21b") + "\n")      # 45, 38 and 27 degrees
            t += 1.2
            if n % 3 == 0: out.append(f"{t:.1f},79B,2102," + "".join(f"{round(3700 - 0.6 * (1.28 if k == 50 else 1) * amp + rnd.gauss(0, 1)):04x}" for k in range(96)) + "00000000\n")
            t += 1.0
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "2026-12-26" / "20261226-080000-000.csv"
            f.parent.mkdir()
            f.write_text("# hana-raw 1, start 2026-12-26T08:00:00+0900, trip 20261226-080000, part 0. x\ns,ecu,request,hex\n" + "".join(out))
            r = subprocess.run([sys.executable, TOOL, "weak", "--dir", d], capture_output=True, text=True)
        self.assertNotIn("suspicious", r.stdout + r.stderr)
        self.assertRegex(r.stderr, r"not enough yet: 0 readings.*50 more are left out: the battery's sensors were up to 1[78] K apart")

    def test_weak_cells_over_days_with_different_charge(self):
        """残量の違う日をまとめても、電池の電圧の差を抵抗と取り違えない"""
        import random
        rnd = random.Random(3)
        with tempfile.TemporaryDirectory() as d:
            for day, level, most in ((24, 3700, 250), (25, 4000, 80)):
                out, t, amp = [], 0.0, 0.0
                for n in range(150):
                    amp += (rnd.uniform(-60, most) - amp) * 0.5
                    out.append(f"{t:.1f},79B,2101,000000000000{int(-amp * 1000) & 0xffffffff:08x}\n")
                    t += 1.2
                    if n % 3 == 0: out.append(f"{t:.1f},79B,2102," + "".join(f"{round(level - 1.25 * (1.34 if k == 27 else 1) * amp + rnd.gauss(0, 1)):04x}" for k in range(96)) + "00000000\n")
                    t += 1.0
                f = pathlib.Path(d) / f"2026-12-{day}" / f"202612{day}-080000-000.csv"
                f.parent.mkdir()
                f.write_text(f"# hana-raw 1, start 2026-12-{day}T08:00:00+0900, trip 202612{day}-080000, part 0. x\ns,ecu,request,hex\n" + "".join(out))
            r = subprocess.run([sys.executable, TOOL, "weak", "--date", "all", "--dir", d], capture_output=True, text=True).stdout
        self.assertRegex(r, r"suspicious: cell 28 \(\+3[0-9] %\)")
        self.assertRegex(r, r"A mean cell has 1\.2")

    def test_untidy_recordings(self):
        """時計が合う前の記録・壊れた 1 本・日付をまたいだ走行・頭のくり返し"""
        with tempfile.TemporaryDirectory() as d:
            def part(day, trip, n, start, body, gz=True):
                f = pathlib.Path(d) / day / f"{trip}-{n:03d}.csv{'.gz' if gz else ''}"
                f.parent.mkdir(exist_ok=True)
                t = f"# hana-raw 1, start {start}+0900, trip {trip}, part {n}. x\ns,ecu,request,hex\n" + body
                f.write_bytes(gzip.compress(t.encode()) if gz else t.encode())
                return f
            part("no-date", "noclock-000012", 0, "1970-01-01T09:00:12", "0.0,743,220E01,009c3f\n0.0,797,22121A,0173\n", False)
            one = "0.0,743,220E01,009c40\n0.0,797,22121A,0000\n"
            part("2026-12-24", "20261224-235500", 0, "2026-12-24T23:55:00", one + "30.0,797,22121A,0190\n40.0,743,220E01,009c41\n")
            part("2026-12-24", "20261224-235500", 1, "2026-12-25T00:00:00", "0.0,743,220E01,009c41\n0.0,797,22121A,0190\n70.0,797,22121A,01c2\n100.0,797,22121A,0000\n")
            bad = part("2026-12-24", "20261224-235500", 2, "2026-12-25T00:05:00", "".join(f"{i}.0,797,22121A,{i:04x}\n" for i in range(3000)))
            bad.write_bytes(bad.read_bytes()[:900])
            go = lambda *a: subprocess.run([sys.executable, TOOL, *a, "--dir", d], capture_output=True, text=True, env=dict(os.environ, TZ="America/New_York"))
            table = lambda r: list(csv.DictReader(io.StringIO("".join(l for l in r.stdout.splitlines(True) if l[:1] != "#"))))
            r = {x["name"]: x for x in table(go("last", "odo,speed"))}
            self.assertEqual((r["odo"]["value"], r["odo"]["changed"][:19]), ("40001", "2026-12-24 23:55:40"))      # 新しいファイルの頭で「変わった」ことにならない
            r = go("trips")
            self.assertIn("damaged", r.stderr)
            self.assertEqual([x["trip"] for x in table(r)], ["noclock-000012", "20261224-235500"])
            r = table(go("moved", "00:00:50", "00:01:20"))
            self.assertEqual([x["request"] for x in r], ["797:22121A"])
            self.assertIn("from 23:55:00 to", go("moved", "09:00:00", "09:01:00").stderr)
            r = table(go("get", "speed", "--every", "0", "--trip", "20261224-235500"))
            self.assertEqual([x["time"] for x in r], sorted(x["time"] for x in r))
            r = {x["request"]: x for x in table(go("raw"))}
            self.assertEqual((r["743:220E01"]["changes"], r["743:220E01"]["names"], r["743:220E01"]["computer"]), ("1", "odo", "METER"))
            self.assertEqual(len(table(go("raw", "meter:220e01"))), 3)

    def test_route(self):
        """作った走行: 斜めに置いた本体・ずれた回転センサーから、道の形と高さと、電気の使い道を出す"""
        import math
        from roads import drive, KG, G
        out, truth, t, s, h, e = drive()
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "2026-12-26" / "20261226-160000-000.csv"
            f.parent.mkdir()
            f.write_text("# hana-raw 1, start 2026-12-26T16:00:00+0900, trip 20261226-160000, part 0. x\ns,ecu,request,hex\n" + "".join(out))
            go = lambda *a: subprocess.run([sys.executable, TOOL, *a, "--dir", d], capture_output=True, text=True, check=True).stdout.split("\n", 1)
            note, body = go("route")
            r = list(csv.DictReader(io.StringIO(body)))
            km = s / 1000
            self.assertAlmostEqual(float(r[-1]["km"]), km, delta=km * 0.02)
            self.assertLess(math.hypot(float(r[-1]["x_m"]), float(r[-1]["y_m"])), s * 0.03, "two laps end where they began")
            at = {int(x["time"][14:16]) * 60 + float(x["time"][17:]): x for x in r}
            off = [float(at[round(t)]["height_m"]) - h for t, h in truth if round(t) in at]
            self.assertLess(max(map(abs, off)), 12, note)                              # 9 km で
            drift = off[-1] / len(off)
            self.assertLess((sum((x - drift * i) ** 2 for i, x in enumerate(off)) / len(off)) ** 0.5, 2.0, "ups and downs are in the right places")
            self.assertLess(max(map(abs, off)), 3 * float(r[-1]["height_error_m"]) + 1, "the stated error is honest")
            _, body = go("route", "--heights", f"16:00=100,16:{int(t // 60):02d}:{int(t % 60):02d}={100 + h:.0f}")
            r = list(csv.DictReader(io.StringIO(body)))
            self.assertAlmostEqual(float(r[0]["height_m"]), 100, delta=2)
            self.assertAlmostEqual(float(r[-1]["height_m"]), 100 + h, delta=2)
            _, body = go("energy")
            r = list(csv.DictReader(io.StringIO(body)))[0]
            self.assertAlmostEqual(float(r["battery"]), e, delta=e * 0.05)
            self.assertAlmostEqual(float(r["tyres"]), 0.011 * KG * G * s / 3.6e6, delta=0.02)
            self.assertAlmostEqual(sum(float(r[k]) for k in ("climate", "accessories", "motor_and_inverter_loss", "tyres", "air", "height", "brakes_gears_other")), float(r["battery"]), delta=0.02)

    def test_route_with_a_satellite_receiver(self):
        """4 時間 180 km。GPS があれば、高さは最後までずれていかず、場所は東西南北のまま。GPS だけのがたつきも残らない"""
        import math
        from roads import drive
        out, truth, t, s, h, e = drive(rounds=38, gps=120)
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "2026-12-26" / "20261226-160000-000.csv"
            f.parent.mkdir()
            head = "# hana-raw 1, start 2026-12-26T16:00:00+0900, trip 20261226-160000, part 0. x\ns,ecu,request,hex\n"
            go = lambda *a: subprocess.run([sys.executable, TOOL, *a, "--dir", d], capture_output=True, text=True, check=True).stdout.split("\n", 1)
            worst = {}
            for gps in (True, False):
                f.write_text(head + "".join(x for x in out if gps or ",gps," not in x))
                note, body = go("route")
                r = list(csv.DictReader(io.StringIO(body)))
                now = lambda x: (int(x["time"][11:13]) - 16) * 3600 + int(x["time"][14:16]) * 60 + float(x["time"][17:])
                at = {round(now(x)): x for x in r}
                first = 0 if gps else -120
                worst[gps] = max(abs(float(at[round(t)]["height_m"]) - 120 - first - h) for t, h in truth if round(t) in at)
                if not gps: continue
                self.assertIn("satellite receiver", note)
                self.assertLess(worst[True], 8, note)
                self.assertLess(abs(float(r[-1]["height_m"]) - 120 - h), 6)
                steps = [abs(float(b["height_m"]) - float(a["height_m"])) for a, b in zip(r, r[1:])]
                self.assertLess(max(steps), 1.5, "a smooth line")
                self.assertAlmostEqual(float(r[0]["lat"]), 35.68124, places=3); self.assertAlmostEqual(float(r[60]["y_m"]) / float(r[60]["x_m"]), 1 / math.tan(math.radians(30)), delta=0.1)
                self.assertIn("points in", go("gpx", "--every", "10", "--out", f"{d}/t.gpx")[0])
                import xml.dom.minidom
                f.write_text(head + "".join(x for x in out if ",gps," not in x or 3600 < float(x.split(",")[0]) < 7200))      # plugged in for the second hour only
                part = [x for x in csv.DictReader(io.StringIO(go("route")[1]))]
                self.assertTrue(all(x["lat"] == "" for x in part if now(x) < 3540 or now(x) > 7260), "no place is made up")
                self.assertTrue(all(x["lat"] != "" for x in part if 3605 < now(x) < 7195))
                f.write_text(head + "".join(out))
                self.assertGreater(len(xml.dom.minidom.parse(f"{d}/t.gpx").getElementsByTagName("trkpt")), t / 10 * 0.95)
            self.assertGreater(worst[False], worst[True] * 3, worst)

    # ---- recordings as the gadget writes them: a value only when it has changed ----

    def write(self, folder, rows, start="2026-12-26T16:00:00", trip="20261226-160000", part=0, uptime=None, zone="+0900"):
        """rows: (second, computer, request, hex)"""
        last, out, road = {}, [], {"22121A", "221254", "221255", "221119", "221275", "221276"}      # these are written at every look while the car moves
        for t, e, r, h in sorted(rows, key=lambda x: x[0]):
            if e != "GADGET" and last.get((e, r)) == h and not (r in road and last.get(("797", "22121A"), "0000") != "0000"): continue
            last[e, r] = h
            out.append(f"{t:.1f},{e},{r},{h}\n")
        f = pathlib.Path(folder) / f"{trip[:4]}-{trip[4:6]}-{trip[6:8]}" / f"{trip}-{part:03d}.csv"
        f.parent.mkdir(exist_ok=True)
        f.write_text(f"# hana-raw 1, start {start}{zone}, trip {trip}, part {part}. x\n" + (f'# gadget {{"version":"0.5.0","uptime_s":{uptime}}}\n' if uptime is not None else "") + "s,ecu,request,hex\n" + "".join(out))
        return f

    def tables(self, folder, *a):
        r = subprocess.run([sys.executable, TOOL, *a, "--dir", folder], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])
        return [l for l in r.stdout.splitlines() if l[:1] == "#"], list(csv.DictReader(io.StringIO("".join(l + "\n" for l in r.stdout.splitlines() if l[:1] != "#"))))

    @staticmethod
    def moved(rows, by): return [(float(c[0]) + by, *c[1:]) for c in (l.strip().split(",") for l in rows)]

    @staticmethod
    def power(t, kw): return (t, "79B", "2101", f"000000000000{round(-kw * 1e6 / 350) & 0xffffffff:08x}{'00' * 8}{35000:04x}{'00' * 11}{500000 + int(t):06x}{'00' * 8}")

    def test_a_charge_with_the_car_on_is_no_consumption(self):
        """the car stands with a single 0 in the record, is charged for 20 minutes with the ignition on, and drives off 20 s after the charger has stopped"""
        from roads import drive
        out, _, t, s, _, _ = drive(rounds=2)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, self.moved(out, 0))
            e = float(self.tables(d, "energy")[1][0]["battery"])                 # what the same drive uses without a charge
        rows = self.moved(out, 0) + [self.power(t + k, 0.5 + k % 2 / 50) for k in range(2, 30, 2)] + [self.power(t + 30 + k, -40 - k % 3) for k in range(0, 1200, 2)] + [self.power(t + 1230 + k, 0.5 + k % 2 / 50) for k in range(0, 20, 2)] + self.moved(out, t + 1250)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, rows)
            note, trips = self.tables(d, "trips")
            _, energy = self.tables(d, "energy")
            _, charges = self.tables(d, "charges")
        self.assertAlmostEqual(float(trips[0]["kwh_used"]), 2 * e + 0.5 * 50 / 3600, delta=0.01)      # and half a kilowatt while it stands
        self.assertAlmostEqual(float(trips[0]["kwh_charged"]), 41 * 1200 / 3600, delta=0.1)
        self.assertAlmostEqual(float(energy[0]["battery"]), 2 * e + 0.5 * 50 / 3600, delta=0.01)
        self.assertGreater(float(energy[0]["motor_and_inverter_loss"]), 0.05)
        self.assertAlmostEqual(float(charges[0]["kwh"]), 41 * 1200 / 3600, delta=0.1)
        self.assertAlmostEqual(float(trips[0]["km"]), 2 * s / 1000, delta=0.02 * s / 1000)
        hours = float(note[0].split(" km in ")[1].split(" hours")[0])
        self.assertLess(hours, 2 * t / 3600 + 0.1, "20 minutes at the charger are no driving")

    def test_no_zero_after_the_car_has_started(self):
        """while the car stands, only the battery's looks show that it still stands. They come more often than the looks at the speed: the last of them are already in the drive.
        A zero there made climb() lose its way for the rest of the journey (thousands of metres)"""
        import importlib.util, types
        spec = importlib.util.spec_from_file_location("hanadata", TOOL); L = importlib.util.module_from_spec(spec); spec.loader.exec_module(L); L.use(L.car_file("nissan-leaf-ze1"))
        start, go = 100.0, lambda t: max(0.0, t - 100.0) * 1.3                                     # m/s
        for look in (0.3, 1.1, 2.0, 2.9, 3.7):                                                    # when the first look at the speed comes, seconds after the start
            with self.subTest(look=look), tempfile.TemporaryDirectory() as d:
                speeds = [0.0, start + look - 4] + [start + look + 4 * k for k in range(12)]
                self.write(d, [(t, "797", "22121A", f"{round(go(t) * 36):04x}") for t in speeds] + [(t, "797", "221254", f"{round(go(t) * 3 * 64):04x}") for t in speeds] + [self.power(k * 1.2, 0.5 + k % 5 / 100) for k in range(130)])
                (_, got), = L.drives(types.SimpleNamespace(dir=d, date=None, trip=None))
                zeros = [t - L.head_of(str(next(pathlib.Path(d).glob("*/*"))))[0].timestamp() for t, v in got["v"] if not v]
                self.assertGreater(len(zeros), 60); self.assertLess(max(zeros), start + 0.7)

    def test_the_battery_counts_while_nobody_asks(self):
        """on 26 December 2026 somebody talked for 80 of 451 minutes on the road: 12 % of the energy was missing, and every such gap was a hill of 21 m that isn't there"""
        from roads import drive
        silent = [(a, a + 50 + a % 70) for a in range(120, 2300, 210)]
        far = {}
        for counter in (False, True):
            out, truth, t, s, h, e = drive(motorway=2400, motion=False, counter=counter, silent=silent)
            with tempfile.TemporaryDirectory() as d:
                self.write(d, [tuple([float(l.split(",")[0])] + l.strip().split(",")[1:]) for l in out])
                _, trips = self.tables(d, "trips")
                _, energy = self.tables(d, "energy")
                _, road = self.tables(d, "route")
            at = {round(float(x["time"][14:16]) * 60 + float(x["time"][17:])): float(x["height_m"]) for x in road}
            true = {round(a): b for a, b in truth}
            first = min(at)
            off = [at[b] - at[a] - (true[b - first] - true[a - first]) for a, b in ((round(a) + first - 2, round(b) + first + 2) for a, b in silent) if a in at and b in at]
            far[counter] = (sum(x * x for x in off) / len(off)) ** 0.5
            if counter:
                self.assertAlmostEqual(float(trips[0]["kwh_used"]), e, delta=e * 0.02)
                self.assertAlmostEqual(float(energy[0]["battery"]), e, delta=e * 0.02)
        self.assertLess(far[True], 3, far)
        self.assertLess(far[True], far[False] / 3, far)

    def heights(self, road, truth):
        """how far each second's height is from the true one, and the stated errors"""
        at = {(int(x["time"][11:13]) - 16) * 3600 + int(x["time"][14:16]) * 60 + round(float(x["time"][17:])): x for x in road}
        return [(float(at[round(t)]["height_m"]) - h, float(at[round(t)]["height_error_m"])) for t, h in truth if round(t) in at]

    def test_talking_while_driving_makes_no_hill(self):
        """streets and country roads with stops, the motion sensor on, somebody talks for 20 to 90 s again and again. The mean of what the motor did in such a gap was taken for a second witness of every single second:
        it taught the motion sensor an offset it doesn't have, and from then on the right readings were thrown away. 4 km too high after 26 km of country road, "give or take 88 m\""""
        from roads import drive, TOWN, COUNTRY
        for name, legs, rounds, hills, silent in (("town", TOWN, 18, 0.03, [(76, 112), (299, 341), (477, 556), (779, 825), (959, 1029), (1155, 1191), (1388, 1433), (1537, 1587)]),
                                                  ("country", COUNTRY, 15, 0.04, [(83, 156), (358, 439), (674, 754), (983, 1068), (1197, 1284), (1422, 1442), (1544, 1618)])):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                out, truth, t, s, h, e = drive(rounds=rounds, legs=legs, hills=hills, counter=True, silent=silent)
                self.write(d, self.moved(out, 0))
                (note,), road = self.tables(d, "route")
                _, (energy,) = self.tables(d, "energy")
                off = self.heights(road, truth)
                self.assertNotIn("no usable motion record", note)
                self.write(d, self.moved(drive(rounds=rounds, legs=legs, hills=hills, counter=True)[0], 0))      # the same drive in silence
                _, (quiet,) = self.tables(d, "energy")
                self.assertLess(abs(off[-1][0]), off[-1][1], note)
                self.assertLess(sum(abs(o) > max(5, err) for o, err in off), len(off) * 0.32, "one standard deviation, on the way, too"); self.assertFalse([o for o, err in off if abs(o) > 2 * max(5, err)])
                self.assertAlmostEqual(float(energy["battery"]), e, delta=e * 0.02)
                self.assertAlmostEqual(float(energy["height_m"]), h, delta=float(energy["height_error_m"]))
                self.assertAlmostEqual(float(energy["brakes_gears_other"]), float(quiet["brakes_gears_other"]), delta=0.4)

    def test_somebody_nudges_the_gadget(self):
        """by 8 degrees, less than what counts as a new place: the motion sensor's offset is another one from then on. All readings that said so were thrown away as impossible, until the end of the drive"""
        from roads import drive, COUNTRY
        a, ta, t, _, h, _ = drive(rounds=5, legs=COUNTRY)
        b, tb, *_ = drive(rounds=5, legs=COUNTRY, tilt=(0.6, -0.25 + 0.14, 0.9))
        with tempfile.TemporaryDirectory() as d:
            self.write(d, self.moved(a, 0) + self.moved(b, t))
            (note,), road = self.tables(d, "route")
        off = self.heights(road, ta + [(x + t, y + h) for x, y in tb])
        self.assertLess(abs(off[-1][0]), off[-1][1], note)

    def test_talking_before_the_torque_was_read(self):
        """the first question goes to the battery, the second to the speed. Who talks right after switching on is on the road before the motor's torque has been read for the first time"""
        from roads import drive, COUNTRY
        out, truth, *_ = drive(rounds=6, legs=COUNTRY, counter=True, silent=[(2.5, 80)])
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [r for r in self.moved(out, 0) if r[0] > 80 or r[2] not in ("221254", "221255")])
            (note,), road = self.tables(d, "route")
        off = self.heights(road, truth)
        self.assertLess(abs(off[-1][0]), off[-1][1], note)

    def test_what_comes_back_in_a_gap_is_no_charge(self):
        """no charger anywhere. A talk that begins at a red light and ends while the car brakes for the next one; a descent without a link, from the viewpoint where the car stood, and one that ends at the lights.
        After a gap the battery answers first, and what is known of the speed is as old as the gap"""
        from roads import drive, TOWN
        pass_ = ((20, 0, 0), (12, 1.3, 0), (260, 0, 0), (13, -1.2, 0), (30, 0, 0), (12, 1.3, 0), (240, 0, 0), (13, -1.2, 0), (30, 0, 0))      # up to the viewpoint, a stop, down, a stop
        steep = lambda s: 0.05 if s < 4200 else -0.06
        for name, kw in (("talks from red light to red light", dict(rounds=9, legs=TOWN, silent=[(96 * k + 3, 96 * k + 79) for k in (1, 3, 6)])),
                         ("down the pass, the link lost at the viewpoint", dict(rounds=1, legs=pass_, slope=steep, silent=[(321, 561)])),
                         ("down the pass, the link back at the lights", dict(rounds=1, legs=pass_, slope=steep, silent=[(370, 610)]))):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                out, _, t, s, _, e = drive(counter=True, **kw)
                rows = [r for r in self.moved(out, 0) if r[1] != "GADGET" or name[0] == "t" or not any(a + 20 < r[0] < b for a, b in kw["silent"])]
                self.write(d, rows)
                _, (trip,) = self.tables(d, "trips")
                _, (energy,) = self.tables(d, "energy")
                self.assertEqual(trip["kwh_charged"], "0.0")
                self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=0.03)
                self.assertAlmostEqual(float(energy["battery"]), e, delta=0.03)

    def test_a_charge_that_begins_or_ends_in_a_gap(self):
        """the car stays on at the charger, as the manual asks, and somebody talks or the link is away while the charger starts or stops. What it gave is a charge in trips, and no consumption in energy"""
        from roads import drive
        there = ((20, 0, 0), (15, 1.2, 0), (300, 0, 0), (15, -1.2, 0))
        legs = there + ((60, 0, 0), (900, 0, 0, 40), (45, 0, 0)) + there + ((20, 0, 0),)      # it stands from 350, is charged from 410 to 1310, drives off at 1375
        charged = (40 - 0.3) * 900 / 3600                                                             # the lamps go on meanwhile; motor and inverter take next to nothing while they stand
        for name, gap in (("no gap", (0, 0)), ("over the beginning", (380, 560)), ("rolling up to it", (330, 590)), ("over the end", (1140, 1350)), ("a talk over the end", (1260, 1320)), ("back on the road", (1180, 1440)), ("all of it", (330, 1430))):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                out, _, t, s, _, e = drive(rounds=1, legs=legs, hills=0, counter=True, silent=[gap])
                self.write(d, [r for r in self.moved(out, 0) if r[1] != "GADGET" or r[0] < 370 or r[0] > 1375])
                (note,), (trip,) = self.tables(d, "trips")
                _, energy = self.tables(d, "energy")
                near = 0.3 if name in ("back on the road", "all of it") else 0.06           # what it used in this gap can't be told from what it got
                self.assertEqual("weren't read. km lacks them" in note or "weren't read. km and kwh_used lack them; km_per_kwh is for the rest" in note, name == "all of it", note)
                self.assertAlmostEqual(float(trip["kwh_charged"]), charged, delta=near)
                self.assertAlmostEqual(float(trip["kwh_used"]), e + charged, delta=near)
                battery = sum(float(x["battery"]) for x in energy)
                self.assertGreater(battery, 0.75 * (e + charged)); self.assertLess(battery, e + charged + 0.06)
                for x in energy: self.assertGreater(float(x["motor_and_inverter_loss"]), 0); self.assertAlmostEqual(float(x["km_per_kwh"]), s / 1000 / (e + charged), delta=0.8 if len(energy) == 1 else 1.6)      # who begins a line at full speed had paid for it before

    def test_the_battery_corrects_its_count(self):
        """a point or two more or less in a short gap would be a power no car has: that is no consumption, no charge and no hill. But a gap between two hard pushes of the pedal really holds far less than both"""
        from roads import drive, COUNTRY
        for name, kw in (("two points more", dict(motorway=600, hills=0, silent=[(300, 340)], jump=(320, 2))), ("two points less", dict(motorway=600, hills=0, silent=[(300, 340)], jump=(320, -2))),
                         ("right after switching on", dict(rounds=1, legs=((60, 0, 0), (15, 1.2, 0), (300, 0, 0), (15, -1.2, 0), (20, 0, 0)), silent=[(20, 34)], jump=(28, 1))),
                         ("no correction, two hard pushes", dict(rounds=4, legs=COUNTRY, silent=[(117 + 26, 117 + 75), (234 + 26, 234 + 75)]))):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                out, truth, t, s, h, e = drive(counter=True, motion=False, **kw)
                self.write(d, self.moved(out, 0))
                _, (trip,) = self.tables(d, "trips")
                _, (energy,) = self.tables(d, "energy")
                self.assertEqual(trip["kwh_charged"], "0.0")
                self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=0.05); self.assertAlmostEqual(float(energy["battery"]), e, delta=0.05)
                if name[:2] != "no": self.assertAlmostEqual(float(energy["height_m"]), h, delta=5)

    def test_waiting_with_the_heater_on(self):
        """the link is away for more than five minutes while the car waits: it stands still afterwards, too, although no look at the speed says so. And if it has driven off meanwhile, it doesn't jump from 0 to 50 km/h"""
        from roads import drive
        out, truth, t, _, h, e = drive(rounds=4)
        wait = [(0, "797", "22121A", "0000"), (0, "797", "221151", "08")] + [self.power(k, 2.5 + k % 7 / 100) for k in range(0, 2400, 2)]      # 2 of 2.5 kW for the heater
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [r for r in wait if not 600 < r[0] < 1000] + self.moved(out, 2400))
            _, energy = self.tables(d, "energy")
        self.assertAlmostEqual(float(energy[-1]["climate"]), 2 * (1400 + t) / 3600, delta=0.02)
        self.assertAlmostEqual(float(energy[-1]["battery"]), 2.53 * 1400 / 3600 + e, delta=0.08)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [r for r in wait if r[0] < 600] + [r for r in self.moved(out, 1000) if r[0] > 1030])
            _, r = self.tables(d, "route")
        r = [x for x in r if x["time"] > "2026-12-26 16:16:40"]
        self.assertGreater(float(r[0]["speed_kmh"]), 40)
        self.assertAlmostEqual(float(r[-1]["height_m"]) - float(r[0]["height_m"]), h - next(b for a, b in truth if a > 30), delta=25)

    def test_minutes_that_nobody_read(self):
        """16 minutes of a trip are missing. By the battery's own count and the odometer they are in the sums; whatever isn't, is said. trips and energy tell the same story"""
        from roads import drive
        out, _, t, s, _, e = drive(motorway=2400, counter=True, silent=[(300, 1260)])
        km = [(k, "743", "220E01", f"{int(40000.4 + max(0, k - 16) * 24 * 1.021 / 1000):06x}") for k in range(5, 2430, 60) if not 300 < k < 1260]
        for name, more, has in (("with the odometer", km, "km and kwh_used have them all the same, by the odometer and by the battery's own count"), ("without", [], "kwh_used has them, by the battery's own count, km doesn't; km_per_kwh is for the rest")):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                self.write(d, self.moved(out, 0) + more)
                (note,), (trip,) = self.tables(d, "trips")
                _, (energy,) = self.tables(d, "energy")
                self.assertIn("20261226-160000: 16 minutes of it weren't read. " + has, note)
                self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=e * 0.02)
                self.assertAlmostEqual(float(trip["km_per_kwh"]), s / 1000 / e, delta=0.3); self.assertIn(f"({float(trip['km_per_kwh']):.2f} km/kWh)", note)
                self.assertAlmostEqual(float(trip["km_per_kwh"]), float(energy["km_per_kwh"]), delta=0.3)
                if more: self.assertAlmostEqual(float(trip["km"]), s / 1000, delta=2, msg="whole kilometres, looked at once a minute"); self.assertAlmostEqual(float(energy["km"]), s / 1000, delta=0.3)

    def test_a_stop_in_a_gap(self):
        """the link is away for four minutes, at 86 km/h before and after, and in between the car stood at the roadside: the odometer knows better than the speed. Without a gap of that length it isn't asked, it may
        have stopped answering"""
        from roads import drive
        out, _, t, s, _, e = drive(rounds=1, legs=((20, 0, 0), (20, 1.2, 0), (300, 0, 0), (20, -1.2, 0), (190, 0, 0), (20, 1.2, 0), (300, 0, 0), (24, -1.0, 0)), counter=True, silent=[(335, 580)])
        way = lambda k: min(k, 340) * 24 - 720 + max(0, min(k, 850) - 560) * 24
        with tempfile.TemporaryDirectory() as d:
            self.write(d, self.moved(out, 0) + [(k, "743", "220E01", f"{int(40000.4 + max(0, way(k)) * 1.021 / 1000):06x}") for k in range(5, 890, 60) if not 335 < k < 580])
            _, (trip,) = self.tables(d, "trips")
        self.assertAlmostEqual(float(trip["km"]), s / 1000, delta=1.2); self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=0.05)

    def test_only_the_battery_was_left_out(self):
        """for three minutes a screen wants other numbers, and the battery isn't asked; the speed is read all the time. Its way was counted once by the speed and once more as a guess (26 December 2026: 116.6 for
        113.7 km), and nobody noticed where the odometer agreed within 3 km"""
        from roads import drive
        out, _, t, s, _, e = drive(motorway=900, counter=True)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [r for r in self.moved(out, 0) if r[1] != "79B" or not 300 < r[0] < 470])
            _, (trip,) = self.tables(d, "trips")
        self.assertAlmostEqual(float(trip["km"]), s / 1000 * 0.9957, delta=0.15); self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=0.03)

    def test_known_heights(self):
        """a rest ends a drive, so the second drive holds only the mark of its end: that says nothing about how far it climbed. It was taken for a start within 100 m of that height, "give or take 1 m". A mark that fits
        no drive is named, and on a journey of two days a mark belongs to one of them"""
        import re
        from roads import drive
        out, _, t, _, h, _ = drive(motorway=600, counter=True, slope=lambda s: 0.03)
        climbs = lambda note: [(float(a), float(b)) for a, b in re.findall(r"from start to end ([-+]\d+) m \(give or take (\d+)", note)]
        with tempfile.TemporaryDirectory() as d:
            self.write(d, self.moved(out, 0)); self.write(d, self.moved(out, 0), "2026-12-26T16:20:00", "20261226-162000")
            marks = f"16:00=100,16:10:40={100 + h:.0f},16:15={100 + h:.0f},16:30:40={100 + 2 * h:.0f}"
            (note,), _ = self.tables(d, "route", "--heights", marks)
            (first, second) = climbs(note)
            self.assertAlmostEqual(first[0], h, delta=2); self.assertLess(first[1], 3)
            self.assertAlmostEqual(second[0], h, delta=second[1]); self.assertGreater(second[1], 10)
            for note in (note, self.tables(d, "energy", "--heights", marks)[0][0]): self.assertRegex(note, rf"NOT USED, because it fits no drive \(12-26 16:00 to 16:10, 12-26 16:20 to 16:30\): 16:15={100 + h:.0f}\.")
            _, energy = self.tables(d, "energy", "--heights", marks)
            self.assertEqual([int(x["height_error_m"]) for x in energy], [round(first[1]), round(second[1])])
            self.write(d, self.moved(out, 0), "2026-12-27T16:00:00", "20261227-160000")
            r = subprocess.run([sys.executable, TOOL, "route", "--date", "2026-12-26,2026-12-27", "--heights", "16:00=100", "--dir", d], capture_output=True, text=True)
            self.assertEqual(r.returncode, 1); self.assertIn("16:00=100: on which day? The recordings are from 2026-12-26, 2026-12-27: write 2026-12-26 16:00=100", r.stderr)
            (note,), _ = self.tables(d, "route", "--date", "2026-12-26,2026-12-27", "--heights", f"2026-12-26 16:00=100, 2026-12-26 16:10:40={100 + h:.0f}")
            self.assertEqual([b < 3 for _, b in climbs(note)], [True, False, False], note)
            self.assertAlmostEqual(climbs(note)[2][0], h, delta=30)

    def test_a_long_road_without_a_stop(self):
        """once round a lake, half an hour without a stop: the turn sensor's zero comes from standing still before and after, not from the mean of the road, which would iron out every bend. Without any stop it can
        only be the mean, and that is said. gpx tells why it refuses the known places"""
        import math
        from roads import drive
        out, _, t, s, _, _ = drive(rounds=1, legs=((20, 0, 0), (20, 1.2, 0), (1800, 0, math.radians(0.2)), (24, -1.0, 0), (20, 0, 0)), hills=0, gps=120, counter=True)
        rows, place = [r for r in self.moved(out, 0) if r[2] != "gps"], {round(r[0]): [int.from_bytes(bytes.fromhex(r[3][k:k + 8]), "big", signed=True) / 1e7 for k in (0, 8)] for r in self.moved(out, 0) if r[2] == "gps"}
        known = lambda *at: ";".join(f"16:{k // 60:02d}:{k % 60:02d}={place[k][0]:.5f},{place[k][1]:.5f}" for k in at)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, rows)
            (note,), road = self.tables(d, "route", "--places", known(10, 940, 1870))
            self.assertLess(math.hypot(float(road[-1]["x_m"]), float(road[-1]["y_m"])), s * 0.1, note)
            self.assertIn("laid on the map", note); self.assertNotIn("long bends are missing", note)
            off = [math.hypot((float(x["lat"]) - place[k][0]) * 111000, (float(x["lon"]) - place[k][1]) * 90400) for x in road for k in [int(x["time"][14:16]) * 60 + int(float(x["time"][17:]))] if k in place]
            self.assertLess(max(off), 1500)
            self.assertIn("points in", subprocess.run([sys.executable, TOOL, "gpx", "--places", known(10, 940, 1870), "--out", f"{d}/t.gpx", "--dir", d], capture_output=True, text=True).stdout)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [r for r in rows if 60 < r[0] < 1810])
            (note,), _ = self.tables(d, "route")
            self.assertIn("nowhere did it stand still for five seconds, so the turn sensor's zero comes from the drive itself: long bends are missing from the shape", note)
            for places, why in ((known(70, 940, 1800), "the shape does not fit the places (it would have to be stretched"), (known(70), "it takes two or more"), (known(70, 71), "too close together"), (known(3, 1870), "NOT USED, because it fits no drive")):
                r = subprocess.run([sys.executable, TOOL, "gpx", "--places", places, "--out", f"{d}/t.gpx", "--dir", d], capture_output=True, text=True)
                self.assertEqual(r.returncode, 1); self.assertIn("the places given can't be used", r.stderr); self.assertIn(why, r.stderr)

    def test_every_drive_in_its_own_time(self):
        """the clocks went back between two drives (or a border lay in between): each is shown in the time it was driven in, and told heights find it"""
        from roads import drive
        out, *_, h, _ = drive(rounds=1)
        with tempfile.TemporaryDirectory() as d:
            self.write(d, self.moved(out, 0), "2026-10-31T18:00:00", "20261031-180000", uptime=50, zone="-0400"); self.write(d, self.moved(out, 0), "2026-11-01T08:00:00", "20261101-080000", uptime=50, zone="-0500")
            _, trips = self.tables(d, "trips")
            self.assertEqual([x["start"][:16] for x in trips], ["2026-10-31 18:00", "2026-11-01 08:00"])
            self.assertEqual([x["start"][:16] for x in self.tables(d, "energy", "--date", "all")[1]], ["2026-10-31 18:00", "2026-11-01 08:00"])
            self.assertEqual([x["start"][:16] for x in self.tables(d, "health", "--date", "all")[1]], ["2026-10-31 18:00", "2026-11-01 08:00"])
            (note,), road = self.tables(d, "route", "--date", "all", "--heights", f"2026-10-31 18:00=100,2026-11-01 08:00=300")
            self.assertNotIn("NOT USED", note)
            self.assertEqual([round(float(next(x["height_m"] for x in road if x["trip"][:8] == day))) for day in ("20261031", "20261101")], [100, 300])

    def test_the_car_commands_on_the_file_of_the_leaf(self):
        """NEWCAR.md tells Muse to run them, also with a file from the gallery"""
        with tempfile.TemporaryDirectory() as d:
            w = pathlib.Path(d)
            (w / "cars").mkdir()
            for f in ("hanadata.py", "hanacar.py", "cars/nissan-leaf-ze1.car.tsv", "cars/standard-obd.car.tsv"): (w / f).write_bytes((TOOL.parent / f).read_bytes())
            for args, say in ((["check", w / "cars/nissan-leaf-ze1.car.tsv"], "a proper car file"), (["study", "--dir", self.dir], "requests answered"), (["prove", "--dir", self.dir], "names: "), ([], "nissan-leaf-ze1: Nissan Leaf")):
                r = subprocess.run([sys.executable, w / "hanadata.py", "car", *args], capture_output=True, text=True, env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
                self.assertEqual(r.returncode, 0, r.stderr[-1500:]); self.assertIn(say, r.stdout)
                if args and args[0] == "prove": self.assertIn("\nbattTherm1,79B:2104,", r.stdout)

    def test_the_weight_of_a_leaf_proves_nothing(self):
        """CAR.md tells every owner that car prove checks the names here. By the weight of an empty car it worked out what a step of the current is, 0.2 A instead of 0.256, and took the "sure" away from the right name.
        Here four people and their luggage are on the way"""
        from roads import drive, TOWN, COUNTRY
        def full(r):
            amps = int.from_bytes(bytes.fromhex(r[3][12:20]), "big", signed=True)
            return *r[:3], r[3][:12] + f"{round(amps * 1.4) & 0xffffffff:08x}" + r[3][20:36] + f"{round(35000 + amps * 0.0083):04x}" + r[3][40:]      # and the voltage gives way
        rows = [full(r) if r[1] == "79B" else r for r in self.moved(drive(rounds=8, legs=TOWN + COUNTRY, counter=True)[0], 0)]
        with tempfile.TemporaryDirectory() as d:
            w = pathlib.Path(d); (w / "cars").mkdir(); (w / "logs/raw").mkdir(parents=True)
            for f in ("hanadata.py", "hanacar.py", "cars/nissan-leaf-ze1.car.tsv", "cars/standard-obd.car.tsv"): (w / f).write_bytes((TOOL.parent / f).read_bytes())
            self.parts(w / "logs/raw", rows)
            said = subprocess.run([sys.executable, w / "hanadata.py", "car", "prove"], capture_output=True, text=True).stdout
            self.assertRegex(said, r"\nvolts,79B:2101,2,2,.holds"); self.assertRegex(said, r"\nbattAmps,79B:2101,2,2,"); self.assertNotRegex(said, "(?m)^[^#].*doesn't hold")

    def test_the_manual_counts_like_the_program(self):
        """power_kw is negative while the car brakes: adding it up takes the regeneration off already. The manual took it off once more, 29 % too good in town"""
        line = next(l for l in (TOOL.parent / "README_vm.md").read_text(encoding="utf-8").splitlines() if l.startswith("- 電費（km/kWh）="))
        self.assertIn("= 距離 ÷ 使った電力量。", line); self.assertNotIn("÷（", line)

    def test_a_lost_link_makes_no_hill(self):
        """the adapter is away for 85 s while the car changes its speed, and nobody knows what the motor did"""
        from roads import drive
        out, truth, t, s, h, _ = drive(rounds=4)
        for hole in ((400, 485), (430, 515), (460, 545)):
            with self.subTest(hole=hole), tempfile.TemporaryDirectory() as d:
                self.write(d, [r for r in self.moved(out, 0) if r[1] == "GADGET" and r[0] < hole[0] + 20 or not hole[0] < r[0] < hole[1]])
                _, r = self.tables(d, "route")
                self.assertAlmostEqual(float(r[-1]["height_m"]), h, delta=25)
                self.assertLess(max(abs(float(x["slope_%"])) for x in r), 6)

    def test_the_clock_set_on_the_way(self):
        """the trip begins before the gadget knows the time, or the phone corrects its clock by minutes: one drive, no gap, right lengths"""
        rows = [(k, "797", "22121A", f"{500 + k % 7:04x}") for k in range(300)] + [self.power(k, 10 + k % 3) for k in range(0, 300, 3)]
        for first, trip in (("1970-01-01T09:00:20", "noclock-000001"), ("2026-12-26T15:50:00", "20261226-155000"), ("2026-12-26T16:20:00", "20261226-162000")):
            with self.subTest(first=first), tempfile.TemporaryDirectory() as d:
                day = "no-date" if trip.startswith("no") else "2026-12-26"
                begin = __import__("datetime").datetime.fromisoformat(first)
                for n, (start, up) in enumerate(((first, 20), ((begin + __import__("datetime").timedelta(seconds=300)).isoformat(), 320), ("2026-12-26T16:10:00", 620))):
                    f = self.write(d, rows if n < 2 else [r for r in rows if r[0] < 280] + [(280, "797", "22121A", "0000")], start, "20261226-160000", n, up)      # the last part ends with a car that stands
                    (pathlib.Path(d) / day).mkdir(exist_ok=True)
                    f.write_text(f.read_text().replace("trip 20261226-160000", f"trip {trip}")); f.rename(pathlib.Path(d) / day / f"{trip}-{n:03d}.csv")
                note, r = self.tables(d, "trips")
                self.assertEqual((len(r), r[0]["minutes"], r[0]["start"][:19], r[0]["end"][:19]), (1, "14.7", "2026-12-26 16:00:00", "2026-12-26 16:14:40"))
                self.assertIn("no gap", self.tables(d, "health", "--date", "all")[0][0].lower())

    # ---- what these recordings don't hold: empty is better than 0.0, and every sum says what it lacks ----

    def parts(self, folder, rows, start="2026-12-26T16:00:00", trip="20261226-160000", drop=(), **more):
        """a trip as the gadget sends it: a new part every five minutes, each with everything known at its beginning. drop: parts that haven't come"""
        import datetime
        known, n = {}, 0
        rows = sorted(rows, key=lambda x: x[0])
        while n * 300 <= rows[-1][0]:
            part = [r for r in rows if n * 300 <= r[0] < n * 300 + 300]
            if n not in drop: self.write(folder, [(0.0, *k, h) for k, h in known.items()] + [(t - n * 300, *r) for t, *r in part], (datetime.datetime.fromisoformat(start) + datetime.timedelta(seconds=300 * n)).isoformat(), trip, n, **more)
            known.update({(r[1], r[2]): r[3] for r in part if r[1] != "GADGET"}); n += 1
        return n

    @staticmethod
    def odometer(t, km): return (t, "743", "220E01", f"{int(km):06x}")

    def test_a_part_that_has_not_come(self):
        """asked at the front door "how far was that?": the last part is closed a minute after the car was switched off, and the phone has left with the driver. 4 of 7 km, without a word. The same when the last part
        that came ends at a red light, when the oldest ones were dropped, and when the adapter was away for so long that the gadget began a new trip"""
        from roads import drive
        out, _, t, s, _, _ = drive(rounds=3, counter=True)                                       # 18 minutes, four parts
        rows, stands = self.moved(out, 0), self.moved(drive(rounds=1, legs=((20, 0, 0), (20, 1.2, 0), (200, 0, 0), (24, -1, 0), (90, 0, 0), (20, 1.2, 0), (200, 0, 0), (24, -1, 0), (20, 0, 0)), counter=True)[0], 0)
        lost = "its end is missing. It may still be on the gadget (files_waiting in hana.status"
        for name, rows_, drop, say in (("all of it", rows, (), None), ("the last one", rows, (3,), lost), ("what came ends at a red light", stands, (1, 2), lost), ("the first two", rows, (0, 1), "about 10 minutes are missing at its beginning")):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                self.parts(d, rows_, drop=drop)
                for what in ("trips", "energy", "health", "route"):
                    (note, *_), _ = self.tables(d, what)
                    (self.assertIn(f"20261226-160000: {say}", note) if say else self.assertNotRegex(note, "missing|NOT all"))
        with tempfile.TemporaryDirectory() as d:                                                       # 21 km that nobody recorded
            self.parts(d, rows + [self.odometer(5, 40000), self.odometer(1000, 40000 + s / 1000)]); self.parts(d, rows + [self.odometer(5, 40021 + s / 1000)], "2026-12-26T16:40:00", "20261226-164000")
            for what in ("trips", "energy", "health"): self.assertIn("21 km were driven between 20261226-160000 and 20261226-164000 that nobody recorded", self.tables(d, what)[0][0])
        with tempfile.TemporaryDirectory() as d:                                                       # two gadgets in one car
            for start in ("16:00:00", "16:00:04"): self.parts(d, rows + [self.odometer(5, 40000)], f"2026-12-26T{start}", "20261226-" + start.replace(":", ""))
            self.assertIn("20261226-160000 and 20261226-160004 went on at the same time: two gadgets, in one car (then this drive is counted twice) or in two", self.tables(d, "trips")[0][0])

    def test_the_adapter_falls_out_on_the_way(self):
        """the gadget writes its own rows for three more minutes, so the record seemed to be complete: 2.2 km for a drive of 11, without a word"""
        from roads import drive
        rows = self.moved(drive(rounds=2, counter=True)[0], 0)
        falls = next(r[0] for r in rows if r[0] > 200 and r[2] == "22121A" and int(r[3], 16) > 300)
        with tempfile.TemporaryDirectory() as d:
            self.parts(d, [r for r in rows if r[0] <= falls + (180 if r[1] == "GADGET" else 1)])
            for what in ("trips", "energy", "health", "route"): self.assertIn("20261226-160000: its end is missing. It may still be on the gadget (files_waiting in hana.status; the next drive brings it), or nobody could read the car", self.tables(d, what)[0][0])

    def test_a_trip_that_never_got_a_clock(self):
        """the gadget had been without electricity and no phone came: the trip stays in no-date/ and stands before all the others, with more km than they have. One car was "two cars" from then on"""
        from roads import drive
        out, _, t, s, _, _ = drive(rounds=1, counter=True)
        def go(d, trip, km, ah=96):
            rows = [(*r[:3], r[3][:68] + f"{ah * 10000:08x}" + r[3][76:]) if r[1] == "79B" else r for r in self.moved(out, 0)] + [self.odometer(3, km), self.odometer(t - 5, km + round(s / 1000))]
            f = self.write(d, rows, "1970-01-01T09:00:12" if trip[0] == "n" else f"{trip[:4]}-{trip[4:6]}-{trip[6:8]}T08:00:00", trip)
            if trip[0] == "n": (pathlib.Path(d) / "no-date").mkdir(exist_ok=True); f.rename(pathlib.Path(d) / "no-date" / f.name); f.parent.rmdir()
        by = round(s / 1000)
        for name, trips in (("in the middle", (("20261224-080000", 40000), ("noclock-000001", 40000 + by), ("20261226-080000", 40000 + 2 * by))), ("the last one", (("20261224-080000", 40000), ("20261226-080000", 40000 + by), ("noclock-000001", 40000 + 2 * by)))):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                for x in trips: go(d, *x)
                for what in ("trips", "last", "charges"): self.assertNotRegex(self.tables(d, what, "--date", "all")[0][0] if what != "last" else " ".join(self.tables(d, what)[0]), "two cars|nobody recorded")
                self.assertEqual(len(self.tables(d, "trips", "--date", "all")[1]), 3)
        with tempfile.TemporaryDirectory() as d:                                                       # the very first one, and the car has been driven a lot since then
            for x in (("noclock-000001", 40000), ("20260920-080000", 40000 + by), ("20261220-080000", 44500)): go(d, *x)
            note = self.tables(d, "trips", "--date", "all")[0][0]
            self.assertNotIn("two cars", note); self.assertIn(f"{4500 - 2 * by} km were driven between 20260920-080000 and 20261220-080000 that nobody recorded", note); self.assertEqual(note.count("nobody recorded"), 1)
        with tempfile.TemporaryDirectory() as d:                                                       # a friend's car without a clock is another car all the same
            for x in (("20261224-080000", 40000), ("noclock-000001", 112345, 78), ("20261226-080000", 40000 + by)): go(d, *x)
            self.assertIn("these recordings seem to come from two cars", self.tables(d, "trips", "--date", "all")[0][0])

    def test_switched_on_with_the_car_is_no_restart(self):
        """44 commutes were 43 "restarts", and a real one had no chance among them"""
        with tempfile.TemporaryDirectory() as d:
            for n in range(4): self.write(d, [(k, "797", "22121A", "0000" if k > 100 or k < 5 else f"{300 + k:04x}") for k in range(0, 120, 3)] + [self.power(k, 3 + k % 5) for k in range(0, 130, 2)], f"2026-12-{20 + n}T08:00:00", f"202612{20 + n}-080000", uptime=20)
            self.assertIn("No restart and no gap inside a trip", self.tables(d, "health", "--date", "all")[0][0])
            self.write(d, [(k, "797", "22121A", "0000") for k in (0, 1)] + [self.power(k, 3 + k % 5) for k in range(0, 60, 2)], "2026-12-23T08:02:11", "20261223-080000", 1, uptime=9)
            self.assertIn("1 thing to look at: restarted before 2026-12-23 08:02:11.0", self.tables(d, "health", "--date", "all")[0][0])

    def test_electricity_that_nobody_measured(self):
        """the battery's computer said "busy" once too often and was left alone: 0.8 kWh for 57 minutes, 69 km/kWh, or a round 0.0. And without its looks a red light was driving: 11.4 km for 9.6"""
        from roads import drive, TOWN
        out, _, t, s, _, e = drive(rounds=9, legs=TOWN, counter=True)                             # 14 minutes with 27 stops
        rows = self.moved(out, 0)
        for name, some, say in (("never", [r for r in rows if r[1] != "79B"], "nobody read the battery, so nothing is known about its electricity"), ("until minute 5", [r for r in rows if r[1] != "79B" or r[0] < 300], "for 9 of its 14 minutes nobody read the battery, so its kWh are left empty")):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                self.write(d, some)
                (note,), (trip,) = self.tables(d, "trips")
                self.assertEqual((trip["kwh_used"], trip["kwh_charged"], trip["km_per_kwh"]), ("", "", ""))
                self.assertIn("20261226-160000: " + say, note); self.assertNotIn("kWh used", note)
                self.assertAlmostEqual(float(trip["km"]), s / 1000, delta=0.1, msg="a car that waits at the lights doesn't drive")
                self.assertAlmostEqual(float(note.split(" km in ")[1].split(" hours")[0]), t / 3600 * 0.7, delta=0.06)
                (note,), (line,) = self.tables(d, "energy")
                self.assertEqual((line["battery"], line["motor_and_inverter_loss"], line["km_per_kwh"]), ("", "", "")); self.assertIn("minutes nobody read the battery, so what it gave is left empty", note)
                self.assertAlmostEqual(float(line["km"]), s / 1000, delta=0.1); self.assertGreater(float(line["tyres"]), 0.1)
                self.write(d, rows, "2026-12-26T17:00:00", "20261226-170000")                      # beside a good one: only that one makes the mean
                (note,), (_, good) = self.tables(d, "trips")
                self.assertIn(f"{float(good['kwh_used']):.1f} kWh used ({good['km_per_kwh']} km/kWh)", note)

    def test_a_speed_that_nobody_read(self):
        """the car's main computer is silent, the battery's isn't: no 0.0 km, no 0.63 km/kWh, and what braking gives back is no charge"""
        from roads import drive, TOWN
        out, _, t, s, _, e = drive(rounds=9, legs=TOWN, counter=True)
        rows = self.moved(out, 0)
        for name, some, say in (("never", [r for r in rows if r[1] != "797"], "nobody read the speed, so nothing is known about its km"), ("until minute 5", [r for r in rows if r[1] != "797" or r[0] < 300], "for 9 of its 14 minutes nobody read the speed, so its km are left empty")):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                self.write(d, some)
                (note,), (trip,) = self.tables(d, "trips")
                self.assertEqual((trip["km"], trip["km_per_kwh"], trip["kwh_charged"]), ("", "", "0.0")); self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=0.05)
                self.assertIn("20261226-160000: " + say, note); self.assertIn("no km, because nobody read the speed", note)
                self.assertEqual(self.tables(d, "charges")[1], [])
                self.write(d, some + [self.odometer(q, 50000.5 + q / t * s / 1000) for q in range(0, int(t), 30)])      # its meter was read all the time
                (note,), (trip,) = self.tables(d, "trips")
                self.assertAlmostEqual(float(trip["km"]), s / 1000, delta=1); self.assertIn("nobody read the speed, so its km are the odometer's and its hours of driving aren't complete", note)

    def test_two_leafs_in_one_folder(self):
        """the gadget was lent to a friend for one drive: "suspicious: cell 28" was said about the owner's healthy battery, and the friend's health was the owner's. Two cars are told apart by their odometers"""
        import random
        from roads import drive
        out, _, t, s, _, _ = drive(rounds=2, counter=True)
        def car(weak, odo, ah):
            rnd = random.Random(int(odo)); rest = [3700 + rnd.gauss(0, 3) for _ in range(96)]; rows, amp = [self.odometer(3, odo), self.odometer(400, odo + s / 1000)], 0.0
            for r in self.moved(out, 0): rows.append((*r[:3], r[3][:68] + f"{round(ah * 1e4):08x}" + r[3][76:]) if r[1] == "79B" else r)
            now = 0.0
            for r in sorted(rows, key=lambda r: r[0]):
                if r[1] == "79B": amp = -int.from_bytes(bytes.fromhex(r[3][12:20]), "big", signed=True) / 1000
                if r[0] > now + 5 and r[1] == "79B": now = r[0]; rows.append((r[0] + 0.4, "79B", "2102", "".join(f"{round(rest[k] - 0.9 * (weak if k == 27 else 1) * amp + rnd.gauss(0, 1)):04x}" for k in range(96)) + "00000000"))
            return rows
        with tempfile.TemporaryDirectory() as d:
            mine = car(1.0, 50014, 104)
            self.write(d, mine, "2026-12-25T08:00:00", "20261225-080000"); self.write(d, mine, "2026-12-25T18:00:00", "20261225-180000")
            for what in ("trips", "last", "charges"): self.assertFalse([l for l in self.tables(d, what, "--date", "all")[0] if "two cars" in l])
            self.assertIn("no weak cell", " ".join(self.tables(d, "weak", "--date", "all")[0]))
            self.write(d, car(1.4, 112345, 78), "2026-12-26T12:00:00", "20261226-120000")
            for what in ("trips", "last", "charges", "weak"):
                note = self.tables(d, what)[0][0]
                self.assertRegex(note, r"^# these recordings seem to come from two cars: 50014 km, battery 104 Ah \(20261225-080000, 20261225-180000\); 112345 km, battery 78 Ah \(20261226-120000\)")
            self.assertNotIn("nobody recorded", " ".join(self.tables(d, "trips")[0]))
            self.write(d, car(1.0, 50020, 104), "2026-12-26T18:00:00", "20261226-180000")          # the owner is back: this is his battery
            notes = " ".join(self.tables(d, "weak", "--date", "all")[0])
            self.assertIn("Judged here is only the last of them", notes); self.assertIn("no weak cell", notes)
            silent = [r for r in car(1.0, 50026, 104) if r[1] != "743"]                              # its meter said nothing; and then only a door was opened. Whose battery is it?
            self.write(d, silent, "2026-12-27T08:00:00", "20261227-080000"); self.write(d, [(2, "797", "22121A", "0000"), (3, "797", "221151", "00")], "2026-12-27T09:00:00", "20261227-090000")
            notes = " ".join(self.tables(d, "weak", "--date", "all")[0])
            self.assertIn("50020 km, battery 104 Ah (20261226-180000, 20261227-080000, 20261227-090000 and others)", notes); self.assertIn("no weak cell", notes)

    def test_west_over_a_border(self):
        """the second trip begins half an hour later and has an earlier name, because the clocks there are an hour behind. "Where did I park?" was answered with the place before"""
        at = lambda k, lat: (k, "GADGET", "gps", f"{round(lat * 1e7):08x}{round(-87.5e7) & 0xffffffff:08x}2af800000000" + "0c09")
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [(0, "743", "220E01", "009c40"), at(5, 40.0), at(700, 40.1)], "2026-12-26T10:00:00", "20261226-100000", zone="-0500", uptime=30)
            self.write(d, [(0, "743", "220E01", "009c4c"), at(5, 40.1), at(700, 40.2)], "2026-12-26T09:30:00", "20261226-093000", zone="-0600", uptime=30)
            last = {x["name"]: x["value"] for x in self.tables(d, "last", "lat,odo")[1]}
            self.assertEqual((last["lat"], last["odo"]), ("40.2", "40012"))
            self.assertEqual([x["trip"] for x in self.tables(d, "trips")[1]], ["20261226-100000", "20261226-093000"])
        with tempfile.TemporaryDirectory() as d:                                                       # the same at midnight: the later trip lies in the folder of the day before
            self.write(d, [at(5, 40.0)], "2026-12-27T00:10:00", "20261227-001000", zone="-0500"); self.write(d, [at(5, 40.2)], "2026-12-26T23:40:00", "20261226-234000", zone="-0600")
            self.assertEqual(self.tables(d, "last", "lat")[1][0]["value"], "40.2")

    def test_how_far_can_I_get(self):
        """the obvious sum, what is left times what a kWh is good for, comes out 16 % too far: the car's own count falls faster than the battery gives"""
        manual = next(l for l in (TOOL.parent / "README_vm.md").read_text(encoding="utf-8").splitlines() if "どこまで走れる" in l)
        self.assertLess(manual.index("`range`"), manual.index("`kwhLeft` ÷ 1.16"))
        for word in ("時刻", "寒", "坂", "高速"): self.assertIn(word, manual)
        names = subprocess.run([sys.executable, TOOL, "names", "range"], capture_output=True, text=True).stdout
        for name, by in (("kwhLeft", "1.16"), ("meterKwhLeft", "1.17")): self.assertRegex(names, rf"(?m)^{name} .*divide by {by} before you work out a range")

    def test_the_manuals_go_to_every_owner(self):
        """they must not tell a stranger the author's car, country or dates as if they were his"""
        for f in ("README_vm.md", "CAR.md", "NEWCAR.md"):
            t = (TOOL.parent / f).read_text(encoding="utf-8")
            for words in ("2025 年", "この車は 20", "on this car nearly", "The tyres have no", "this car on 20", "What this car answers"): self.assertNotIn(words, t, f)

    def test_damaged_lines(self):
        with tempfile.TemporaryDirectory() as d:
            f = self.write(d, [(k, "797", "22121A", f"{500 + k % 7:04x}") for k in range(100)] + [self.power(k, 10) for k in range(0, 100, 3)] + [(5, "743", "220E01", "009c40")])
            f.write_text(f.read_text() + "101.0,743,220E01,008c\n102.0\n9e999,797,22121A,0010\n")
            for what in (["trips"], ["health"], ["charges"], ["get", "speed"], ["route"], ["energy"]): self.tables(d, *what)

    def test_a_charge_goes_on_while_the_adapter_is_away(self):
        with tempfile.TemporaryDirectory() as d:
            self.write(d, [(0, "797", "22121A", "0000"), (0, "797", "22114E", "03")] + [self.power(k, -37.5 - k % 4 / 100) for k in range(0, 1800, 2) if not 600 < k < 770])
            r = self.tables(d, "charges")[1]
        self.assertEqual(len(r), 1)
        self.assertAlmostEqual(float(r[0]["kwh"]), 18.75, delta=0.1); self.assertAlmostEqual(float(r[0]["mean_kw"]), 37.5, delta=0.2)

    def test_health(self):
        with tempfile.TemporaryDirectory() as d:
            for n, (at, up, last) in enumerate((("08:00:00", 100, 299), ("08:05:00", 400, 200), ("08:10:00", 12, 60))):
                f = pathlib.Path(d) / "2026-12-25" / f"20261225-080000-{n:03d}.csv"
                f.parent.mkdir(exist_ok=True)
                f.write_text(f"# hana-raw 1, start 2026-12-25T{at}+0900, trip 20261225-080000, part {n}. x\n# gadget " + json.dumps(dict(uptime_s=up, started_by="crash" if n == 2 else "power-on", internal_min=28000, battery=90)) + f"\ns,ecu,request,hex\n0.0,797,22121A,0000\n" + "".join(f"{s}.0,797,22121A,{s:04x}\n" for s in range(1, last + 1, 4) if n != 1 or not 40 < s < 135) + f"{last}.0,797,22121A,0000\n")
            r = subprocess.run([sys.executable, TOOL, "health", "--dir", d], capture_output=True, text=True, check=True).stdout
        self.assertIn("3 things to look at: nothing new from the car for 100 s from 2026-12-25 08:05:37.0; restarted before 2026-12-25 08:10:00.0 (crash); 100 s missing before 2026-12-25 08:10:00.0", r)
        self.assertEqual(len(r.splitlines()), 5)

    def test_standing_still_counts(self):
        """何も変わらない間も行が出る（平均や時間が狂わない）。車が眠っていた間は出ない"""
        with tempfile.TemporaryDirectory() as d:
            f = pathlib.Path(d) / "2026-12-25" / "20261225-080000-000.csv"
            f.parent.mkdir()
            f.write_text("# hana-raw 1, start 2026-12-25T08:00:00+0900, trip 20261225-080000, part 0. x\ns,ecu,request,hex\n0.0,797,22121A,0000\n"
                         + "".join(f"{i * 4}.0,79B,2101,000000000000{i:08x}\n" for i in range(100)) + "2000.0,797,22121A,0190\n")
            r = list(csv.DictReader(io.StringIO(subprocess.run([sys.executable, TOOL, "get", "speed", "--dir", d], capture_output=True, text=True).stdout)))
            self.assertTrue(397 <= len(r) <= 405, len(r))

    def test_charges_on_the_way(self):
        """走行の途中に急速充電がはさまっても、使った電気と充電した電気を分ける。下り坂の回生は充電に数えない。真夜中をまたいでも足し合わせられる"""
        def power(t, amps, soc): return f"{t}.0,79B,2101,000000000000{int(amps * 1000) & 0xffffffff:08x}{'00' * 8}{35000:04x}{'00' * 11}{int(soc * 1e4):06x}{'00' * 8}\n"
        with tempfile.TemporaryDirectory() as d:
            for day, trip in (("2026-12-26", "20261226-230000"), ("2026-12-27", "20261227-003000")):
                f = pathlib.Path(d) / day / f"{trip}-000.csv"
                f.parent.mkdir()
                out, soc = [f"0.0,797,22121A,0000\n0.0,797,22114E,00\n0.0,79B,2104,00000b00000b00000b00000b0b\n0.0,79B,2103,{'00' * 10}0e740e6a{'00' * 14}\n"], 60.0
                for t in range(0, 3000, 2):
                    if t < 1200: v, amps = 72 + t % 3, -40 if t % 200 < 160 else 30          # 走行。坂では回生
                    elif t < 2400: v, amps = 0, 100 if t < 2000 else 50                       # 充電
                    else: v, amps = 36, -20
                    soc += amps * 350 * 2 / 3.6e6 / 34 * 100
                    if t == 1200: out.append(f"{t}.0,797,22114E,03\n")
                    out.append(f"{t}.0,797,22121A,{v * 10:04x}\n" + power(t, amps, soc))
                f.write_text(f"# hana-raw 1, start {day}T{trip[9:11]}:{trip[11:13]}:00+0900, trip {trip}, part 0. x\ns,ecu,request,hex\n" + "".join(out))
            go = lambda *a: subprocess.run([sys.executable, TOOL, *a, "--dir", d], capture_output=True, text=True, check=True).stdout.split("\n", 1)
            total, body = go("trips")
            r = list(csv.DictReader(io.StringIO(body)))
            self.assertEqual(len(r), 2)
            used, charged = 350 / 3.6e6 * (40 * 960 - 30 * 240 + 20 * 600), 350 / 3.6e6 * (100 * 800 + 50 * 400)
            self.assertAlmostEqual(float(r[0]["kwh_used"]), used, delta=0.05)
            self.assertAlmostEqual(float(r[0]["kwh_charged"]), charged, delta=0.05)
            self.assertAlmostEqual(float(r[0]["km"]), 73 / 3 + 6, delta=0.4)
            self.assertIn(f"{2 * charged:.1f} kWh charged", total)
            self.assertEqual(go("trips", "--date", "2026-12-26,2026-12-27")[1], body)
            self.assertEqual(len(go("trips", "--date", "2026-12-27")[1].splitlines()), 2)
            r = list(csv.DictReader(io.StringIO(go("charges")[1])))
            self.assertEqual([(x["kind"], x["minutes"], x["most_kw"]) for x in r], [("fast", "20.0", "35.0")] * 2)
            self.assertAlmostEqual(float(r[0]["kwh"]), charged, delta=0.05)
            c = list(csv.DictReader(io.StringIO("\n".join(go("charges", "curve", "--trip", "20261226-230000", "--every", "60")))))
            self.assertEqual((len(c), c[0]["kw"], c[-1]["kw"], c[0]["battery_temp"], c[0]["spread_mv"]), (20, "35.0", "17.5", "11", "10"))

    def test_trips_and_names(self):
        self.assertEqual(next(csv.DictReader(io.StringIO(subprocess.run([sys.executable, TOOL, "trips", "--dir", self.dir], capture_output=True, text=True).stdout.split("\n", 1)[1])))["trip"], "20261224-230100")
        for words in (["温度"], ["motor", "temperature"], ["temperature"]):
            self.assertIn("motorTemp", subprocess.run([sys.executable, TOOL, "names", *words], capture_output=True, text=True).stdout)

    def test_the_tables_are_the_same_as_in_the_gadget(self):
        """名前の値が、本体（C）と同じになる"""
        import test_all
        test_all.All.setUpClass()
        c = test_all.All("test_named_values").go("decode")
        p = {x["name"]: x["value"] for x in self.go("last", "--trip", "20261224-230100")}
        for k, v in c.items():
            if k in ("speed", "torque", "hazard") or k not in p: continue
            w = json.loads(p[k]) if p[k].startswith("[") else [None if p[k] == "" else float(p[k])]
            self.assertEqual(len(w), len(v), k)
            for a, b in zip(w, v):
                if a is None or b is None: self.assertEqual(a, b, k)
                else: self.assertAlmostEqual(a, b, delta=max(1e-5, abs(b) * 1e-5), msg=k)


class OtherCars(unittest.TestCase):
    """recordings made with another car file: read with that file, never mixed with the Leaf's"""
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.w = w = pathlib.Path(cls.tmp.name)
        (w / "cars").mkdir()
        for f in ("hanadata.py", "hanacar.py"): (w / f).write_bytes((TOOL.parent / f).read_bytes())
        (w / "cars/acme-dot-2019.car.tsv").write_bytes((ROOT / "test/carfiles/good-small.tsv").read_bytes())
        (w / "cars/nissan-leaf-ze1.car.tsv").write_bytes((TOOL.parent / "cars/nissan-leaf-ze1.car.tsv").read_bytes())
        head = "# hana-raw 1, start 2026-12-{}T10:00:00-0500, trip {}, part 0. x\n# gadget {{\"version\":\"0.6.0\"{},\"uptime_s\":60}}\ns,ecu,request,hex\n"
        def put(day, trip, car, body):
            d = w / "logs/raw" / f"2026-12-{day}"
            d.mkdir(parents=True, exist_ok=True)
            (d / f"{trip}-000.csv").write_text(head.format(day, trip, f',"car":"{car}"' if car else "") + "".join(sorted(body.splitlines(True), key=lambda x: float(x.split(",")[0]))))
        rows = "0.0,7C0,220E01,007530\n0.0,7C0,2101,0000ffff0008ff64ff00\n"
        for i in range(120): rows += f"{i * 5}.0,7E0,010D,{min(60, i * 5) if i < 118 else 0:02x}\n{i * 5}.5,7E0,010C,{(800 + i * 10) * 4:04x}\n"
        put(26, "20261226-100000", "acme-dot-2019", rows + "300.0,7C0,2101,000034080000c800ff64\n590.0,7C0,220E01,00753a\n")
        put(27, "20261227-100000", "gone-car", "0.0,7E0,010D,00\n")
        put(25, "20261225-100000", None, "0.0,797,22121A,0190\n5.0,797,22121A,0000\n")

    def go(self, *a, code=0):
        r = subprocess.run([sys.executable, self.w / "hanadata.py", *a], capture_output=True, text=True, env=dict(os.environ, TZ="UTC", PYTHONDONTWRITEBYTECODE="1"))
        self.assertEqual(r.returncode, code, r.stderr)
        return r

    def test_its_own_names(self):
        r = list(csv.DictReader(io.StringIO(self.go("get", "speed,rpm,fuelLitres,tyreBar,doorDriver,odo", "--date", "2026-12-26", "--every", "10").stdout)))
        at = {x["time"][11:19]: x for x in r}
        self.assertEqual((at["10:04:00"]["speed (km/h)"], at["10:04:00"]["fuelLitres (L)"], at["10:05:10"]["fuelLitres (L)"]), ("60", "", "21.0"), "low byte first, and ffff is nothing")
        self.assertEqual(json.loads(at["10:05:10"]["tyreBar (bar)"]), [4.0, None, None, 2.0])
        self.assertEqual((at["10:04:00"]["doorDriver"], at["10:05:10"]["doorDriver"]), ("1", "0"))
        self.assertEqual(at["10:09:50"]["odo (km)"], "30010")

    def test_an_electric_car_with_other_answers(self):
        """a car that tells its charge in an answer of its own: after a gap the current comes first, and the charge is still the old one. And a car whose charge nobody can use: a gap of 4.5 minutes keeps its kilometres
        and its electricity"""
        from roads import drive
        FILE = "# car file 1\ncar\tkia-sample-2020\tan invented car\telectric\nbus\t11\t500\necu\tBMS\t7E4\t7EC\tfree\t5\t-\tbattery\necu\tVCM\t7E2\t7EA\tfree\t5\t-\tvehicle control\nnum\t7E4\t2101/1 2105/5 2106/60\nnum\t7E2\t2101/2 2102/2 2103/2\n" + "".join(
            "sig\t" + "\t".join((n, a, r, str(at), k, f, "0", u, "1", "0", "", "", "1", n, "")) + f"\nrole\t{n}\t{n}\n" for n, a, r, at, k, f, u in (("amps", "7E4", "2101", 0, "s32", "-0.001", "A"), ("volts", "7E4", "2101", 4, "u16", "0.01", "V"),
            ("soc", "7E4", "2105", 0, "u32", "0.0001", "%"), ("ahr", "7E4", "2106", 0, "u32", "0.0001", "Ah"), ("speed", "7E2", "2101", 0, "u16", "0.1", "km/h"), ("torque", "7E2", "2102", 0, "s16", "0.015625", "Nm"), ("rpm", "7E2", "2103", 0, "s16", "1", "rpm"))) \
            + "".join(f"const\t{k}\t{v}\n" for k, v in (("mass", 1595), ("air", 0.3973), ("tyres", 0.011), ("motor", 26.37), ("rpm_kmh", 69.95)))
        for name, consts, silent in (("the charge in an answer of its own", "const\tohms\t0.083\nconst\tidle\t1360\n", [(a, a + 60) for a in range(120, 1200, 240)]), ("no count to use", "", [(200, 470), (700, 970)])):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                out, _, t, s, h, e = drive(motorway=1200, hills=0, counter=True, silent=silent)
                w, rows, told = pathlib.Path(d), [], -9
                for l in out:
                    at, c, r, x = l.strip().split(",")
                    if r == "2101":
                        rows.append(f"{at},7E4,2101,{x[12:20]}{x[36:40]}\n")
                        if float(at) > told + 5: told = float(at); rows += [f"{told + 0.1:.1f},7E4,2105,{x[60:68]}\n", f"{told + 0.1:.1f},7E4,2106,{x[68:76]}\n"]
                    else: rows.append(l if c == "GADGET" else f"{at},7E2,{dict([('22121A', '2101'), ('221254', '2102'), ('221255', '2103')]).get(r, '2104')},{x}\n")
                (w / "cars").mkdir(); (w / "logs/raw/2026-12-26").mkdir(parents=True)
                for f in ("hanadata.py", "hanacar.py"): (w / f).write_bytes((TOOL.parent / f).read_bytes())
                (w / "cars/kia-sample-2020.car.tsv").write_text(FILE + consts)
                (w / "logs/raw/2026-12-26/20261226-100000-000.csv").write_text('# hana-raw 1, start 2026-12-26T10:00:00+0900, trip 20261226-100000, part 0. x\n# gadget {"version":"0.6.0","car":"kia-sample-2020","uptime_s":60}\ns,ecu,request,hex\n' + "".join(rows))
                go = lambda c: next(csv.DictReader(io.StringIO("".join(l for l in subprocess.run([sys.executable, w / "hanadata.py", c], capture_output=True, text=True, check=True).stdout.splitlines(True) if l[0] != "#"))))
                trip, energy = go("trips"), go("energy")
                self.assertAlmostEqual(float(trip["kwh_used"]), e, delta=e * 0.02); self.assertAlmostEqual(float(energy["battery"]), e, delta=e * 0.02)
                self.assertAlmostEqual(float(trip["km"]), s / 1000, delta=0.2); self.assertAlmostEqual(float(energy["km_per_kwh"]), s / 1000 / e, delta=0.2)
                self.assertAlmostEqual(float(energy["height_m"]), 0, delta=float(energy["height_error_m"]))

    def test_trips_without_a_battery(self):
        out = self.go("trips", "--date", "2026-12-26").stdout
        self.assertNotIn("kWh", out.splitlines()[0])
        t = next(csv.DictReader(io.StringIO("\n".join(l for l in out.splitlines() if l[0] != "#"))))
        self.assertAlmostEqual(float(t["km"]), 9.3, delta=0.6)
        self.assertEqual((t["soc_start"], t["kwh_used"]), ("", ""))

    @staticmethod
    def program(name):
        """one of the two programs, to try a part of it alone"""
        import importlib.util
        spec = importlib.util.spec_from_file_location(name, TOOL.parent / f"{name}.py"); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
        return m

    def workspace(self, d, files, rows, car, trip="20261226-100000"):
        """a folder as the gadget fills it: the two programs, car files, one recording"""
        w = pathlib.Path(d)
        (w / "cars").mkdir(exist_ok=True); (w / "logs/raw/2026-12-26").mkdir(parents=True, exist_ok=True)
        for f in ("hanadata.py", "hanacar.py"): (w / f).write_bytes((TOOL.parent / f).read_bytes())
        for f, text in files.items(): (w / f"cars/{f}.car.tsv").write_text(text)
        last, out = {}, []
        for t, tx, req, h in sorted(rows, key=lambda r: r[0]):
            if tx != "GADGET" and last.get((tx, req)) == h and not (req in ("010D", "010C") and last.get((tx, "010D"), "00") != "00"): continue      # the road's numbers are written at every look while the car moves
            last[tx, req] = h; out.append(f"{t:.1f},{tx},{req},{h}\n")
        if rows: (w / f"logs/raw/2026-12-26/{trip}-000.csv").write_text(f'# hana-raw 1, start 2026-12-26T{trip[9:11]}:{trip[11:13]}:00+0900, trip {trip}, part 0. x\n# gadget {{"version":"0.6.0","car":"{car}","uptime_s":60}}\ns,ecu,request,hex\n' + "".join(out))
        def go(*a, code=0):
            r = subprocess.run([sys.executable, w / "hanadata.py", *a], capture_output=True, text=True, env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
            self.assertEqual(r.returncode, code, r.stderr[-1500:])
            return r.stdout + r.stderr * bool(code)
        return go

    def test_a_range_in_the_middle_of_an_answer(self):
        """the Leaf's meter often says that it has no range, in an answer of its own. In another car the first two bytes of the answer are anything: with 0000 there all of it stood still from the start of the drive, with
        a5a5 it was empty. That a number sometimes says nothing stands in the car file (~)"""
        sig = lambda name, at, kind, factor, unit, none="": f"sig\t{name}\t7C0\t2101\t{at}\t{kind}\t{factor}\t0\t{unit}\t1\t0\t{none}\t\t1\t{name}\t\n"
        head = "# car file 1\ncar\tacme-volt-2021\tAcme Volt\telectric\necu\tMETER\t7C0\t7C8\tparked\t5\t-\tmeter\nnum\t7C0\t2101/1"
        for first in ("0000", "a5a5", "0102"):
            with self.subTest(first=first), tempfile.TemporaryDirectory() as d:
                file = head + "\n" + sig("speed", 2, "u8", 1, "km/h") + sig("range", 3, "u16", 1, "km") + sig("charge", 5, "u8", 0.5, "%") + "role\trange\trange\nrole\tspeed\tspeed\n"
                go = self.workspace(d, {"acme-volt-2021": file}, [(k, "7C0", "2101", f"{first}{60 if 60 < k < 1100 else 0:02x}{212 - k // 40:04x}{140 - k // 60:02x}") for k in range(0, 1200, 2)], "acme-volt-2021")
                self.assertEqual({x["name"]: x["value"] for x in csv.DictReader(io.StringIO(go("last")))}, {"speed": "0", "range": "183", "charge": "60.5"})
        for mark, last in (("~", "150"), ("", "")):
            with self.subTest(mark=mark), tempfile.TemporaryDirectory() as d:
                go = self.workspace(d, {"acme-volt-2021": head + mark + "\n" + sig("range", 0, "u16", 1, "km", "0,65535") + "role\trange\trange\n"}, [(0, "7C0", "2101", "0097"), (9, "7C0", "2101", "0096"), (20, "7C0", "2101", "0000")], "acme-volt-2021")
                self.assertEqual(go("get", "range", "--every", "0").splitlines()[-1].split(",")[2], last)

    def test_a_petrol_car_at_red_lights(self):
        """people talk at red lights. An unchanged 0 isn't in the record, so what was driven until somebody read the speed again was gone: 139.8 of 162.9 km, without a word. The revs of a running engine show that nobody
        asked. When the engine stops at the lights, silence means nothing"""
        standard = (TOOL.parent / "cars/standard-obd.car.tsv").read_text()
        for name, talks, stops in (("three talks", (2, 5, 8), False), ("no talk", (), False), ("no talk, and the engine stops at every light", (), True)):
            with self.subTest(name), tempfile.TemporaryDirectory() as d:
                t, v, way, rows = 0, 0.0, 0.0, []
                for n in range(12):
                    begin = t
                    for long_, a in ((30, 0), (10, 1.4), (40, 0), (10, -1.4), (15, 0)):
                        for _ in range(long_):
                            v = max(0.0, v + a); way += v / 1000; t += 1
                            if n in talks and begin + 10 < t < begin + 60: continue                      # it begins 20 s before the light turns green
                            rows += [(t, "7E0", "010D", f"{round(v * 3.6):02x}"), (t + 0.4, "7E0", "010C", f"{0 if stops and not v else 3000 + t * 7 % 40 + round(v * 300):04x}")]
                note, body = self.workspace(d, {"standard-obd": standard}, rows, "standard-obd")("trips").split("\n", 1)
                self.assertAlmostEqual(float(next(csv.DictReader(io.StringIO(body)))["km"]), way, delta=way * 0.02)
                (self.assertIn if talks else self.assertNotIn)("weren't read. km has a guess for them, by the speed before and after", note)

    def test_names_from_the_drivers_words(self):
        """the first word that fitted won: the parking brake was the brake pedal, the interior light the headlights, the left rear door the left indicator, litres of petrol were the charge in %"""
        L = self.program("hanacar")
        for words, name in {"parking brake": "parkingBrake", "handbrake": "parkingBrake", "サイドブレーキ": "parkingBrake", "サイド": "parkingBrake", "brake": "brakePedal", "brake pedal": "brakePedal", "ブレーキ": "brakePedal", "brake light": "brakeLight", "lights": "headlights", "headlights": "headlights",
                            "low beam": "headlights", "ライト": "headlights", "ヘッドライト": "headlights", "interior light": "interiorLight", "fog lights": "fogLights", "reading light": "readingLight", "ルームライト": "switchX", "室内灯": "switchX", "high beam": "highBeam", "ハイビーム": "highBeam", "left indicator": "blinkerLeft",
                            "right turn signal": "blinkerRight", "左ウインカー": "blinkerLeft", "右ウィンカー": "blinkerRight", "left": "blinkerLeft", "door": "doorDriver", "driver's door": "doorDriver", "運転席のドア": "doorDriver", "left rear door": "leftRearDoor", "right door": "rightDoor", "左のドア": "doorLeft",
                            "右後ろのドア": "doorRearRight", "passenger door": "doorPassenger", "助手席のドア": "doorPassenger", "tailgate": "backDoor", "バックドア": "backDoor", "back left door": "backLeftDoor", "right window": "rightWindow", "back window defogger": "defogger", "rear defroster": "defogger", "曇り止め": "defogger",
                            "heated seat left": "heatedSeatLeft", "backrest": "backrest", "air conditioner": "acSwitch", "a/c": "acSwitch", "ac": "acSwitch", "エアコン": "acSwitch", "seat belt": "seatBelt", "wipers": "wiper", "fan": "fan", "hazard lights": "hazard", "horn": "horn"}.items():
            with self.subTest(words): self.assertEqual(L.Study.switch_name(words), name)
        for words, unit, name, u in (("odometer", "km", "odo", "km"), ("オドメーター", "km", "odo", "km"), ("総走行距離", "km", "odo", "km"), ("走行距離", "km", "odo", "km"), ("トリップの走行距離", "km", "trip", "km"), ("mileage", "km", "odo", "km"), ("gas mileage", "mpg", "gasMileage", "mpg"), ("charge", "%", "dash", "%"), ("充電", "%", "dash", "%"), ("燃料の残量", "L", "fuel", "L"), ("燃料の残量", "%", "fuelLevel", "%"), ("fuel", "litres", "fuel", "L"), ("fuel", "", "fuel", ""), ("残量", "%", "dash", "%"), ("battery", "%", "dash", "%"),
                                     ("battery voltage", "V", "batteryVoltage", "V"), ("battery temperature", "C", "temperature", "°C"), ("battery health", "%", "soh", "%"), ("charge", "kWh", "charge", "kWh"), ("range", "km", "range", "km"), ("航続可能距離", "km", "range", "km"), ("outside", "C", "outside", "°C"), ("外気温", "度", "outside", "°C"), ("trip", "km", "trip", "km"), ("odometer", "km, before the drive", "odo", "km"), ("outside", "C (dash)", "outside", "°C"), ("speed", "km/h", "speed", "km/h"), ("consumption", "L/100km", "consumption", "L/100km")):
            with self.subTest(words, unit=unit): self.assertEqual(L.Study.dash_name(words, unit)[:2], (name, u))
        way = lambda *said: [round(q[2], 1) for q in L.Study.road_said(types.SimpleNamespace(rec=types.SimpleNamespace(tests=[[i, x, None, 0] for i, x in enumerate(said)])))]
        self.assertEqual((way("odometer=48210 km", "odometer=48230 km"), way("odometer=29956.5 mi", "オドメーター=29976,5 mi"), way("走行距離=48210 km", "mileage=48230 km"), way("gas mileage=20 mpg", "gas mileage=40 mpg")), ([20.0], [32.2], [20.0], []))

    def test_a_reading_with_a_foreign_byte(self):
        """a number of two bytes read one byte too early, low byte first: its upper byte is still there, so it goes along with the speed, and its scale may look clean by chance. The motor's revs were the speed in one hybrid
        of 90. And the upper byte alone, 2.5 km/h a step, is the same speed as both bytes: "doesn't hold" was said of the right name"""
        import math, random
        L, D = self.program("hanacar"), self.program("hanadata")
        same = lambda f, kind="u8": L.Study.same(types.SimpleNamespace(D=D, sample=lambda r: r), ["speedMeter", "7C0", "2101", 0, "u16", 0.01, 0.0, "km/h", 1, 0, (), 1], dict(byte=0, type=kind, factor=f, offset=0.0, count=1), [(k, k.to_bytes(2, "big")) for k in range(0, 12800, 15)])
        self.assertEqual((same(2.5), same(5.0), same(0.0125, "u16")), (True, False, False))
        r = random.Random(1)
        speed = lambda t: 30 + 17 * math.sin(t / 37) + 5 * math.sin(t / 11)
        rows = [x for k in range(1500) for x in ((k * 2, "7E0", "010D", f"{int(speed(k * 2)):02x}"), (k * 2 + 0.4, "7E2", "2104", f"{r.randrange(256):02x}{int(speed(k * 2 + 0.4) * 63.3):04x}{r.randrange(256):02x}"))]
        with tempfile.TemporaryDirectory() as d:
            go = self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [(0, "7E0", "010D", "00")], "standard-obd")
            go("car", "new", "daihatsu-sample", "Sample", "hybrid")
            go = self.workspace(d, {}, rows, "daihatsu-sample", "20261226-160000")
            go("car", "study")
            found = json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"]
            self.assertEqual([(f["what"], f["byte"], f["type"], f["sure"]) for f in found if f["sure"]], [("speedLike", 1, "u16", 1)], found)

    def test_a_tank_is_no_battery(self):
        """a hybrid empties its battery and keeps it at 30 % from then on. Its tank fell in the same minutes, and was the charge. But such a battery goes up and down all the time, and a tank only falls"""
        import math
        L, D = self.program("hanacar"), self.program("hanadata")
        def charge(kind, amps):
            s, out, q = L.Study.__new__(L.Study), {"7E2:2104": [], "7C0:2107": []}, 0.0
            for k in range(0, 1200, 4):
                q += amps(k) * 4 / 3600
                out["7E2:2104"].append((k, round(amps(k) * 10).to_bytes(2, "big", signed=True))); out["7C0:2107"].append((k, bytes([200 - round(q * 2)])))
            s.D, s.rec, s.car, s.all, s.before, s.taken = D, types.SimpleNamespace(trip_of=lambda t: 0), types.SimpleNamespace(kind=kind), out, {}, {}
            s.accel, s.found = L.Series("acceleration", "", [(k, 1.0) for k in range(1200)], hold=False), [dict(at="7E2:2104", byte=0, type="s16", factor=1.0, family="power", sure=1)]
            s.charge()
            return [(f["at"], f["what"]) for f in s.found[1:]]
        falls, swings = lambda k: 150 * math.exp(-k / 200) - 2, lambda k: 150 * math.sin(k / 90) + 10
        self.assertEqual([charge("electric", falls), charge("hybrid", falls), charge("hybrid", swings)], [[("7C0:2107", "chargeRaw")], [], [("7C0:2107", "chargeRaw")]])

    def test_the_foot_has_the_last_word(self):
        """the voltage is lower while the engine works hard: one of its bits is on in every braking and off in every speeding up, like the pedal. But the driver has worked the pedal, and it didn't follow"""
        def speed(t): t = max(0, t - 200) % 50; return 50 * t / 12 if t < 12 else 50 if t < 32 else max(0.0, 50 - 6.25 * (t - 32))
        said, rows = [], []
        for k in range(6):
            t = 20 + 14 * k
            said += [(t, "GADGET", "said", f"brake pedal {'off' if k % 2 else 'on'}".encode().hex()), (t + 5, "GADGET", "done", "0000"), (t + 90, "GADGET", "said", f"lights {'off' if k % 2 else 'on'}".encode().hex()), (t + 95, "GADGET", "done", "0000")]
        for n in range(1500):
            v, before = speed(n), speed(n - 1)
            foot, light = v < before - 1 or 20 <= n < 104 and (n - 20) // 14 % 2 == 0, 110 <= n < 194 and (n - 110) // 14 % 2 == 0
            rows += [(n, "7E0", "010D", f"{int(v):02x}"), (n + 0.3, "7E0", "2101", f"{0x41 | foot << 3 | light << 1:02x}{139 if v > before + 1 else 142 + n % 2:02x}")]
        with tempfile.TemporaryDirectory() as d:
            go = self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [], None)
            go("car", "new", "daihatsu-sample", "Sample", "petrol")
            go = self.workspace(d, {}, said + rows, "daihatsu-sample")
            go("car", "study", "--all")
            found = json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"]
            self.assertEqual([(f["what"], f["byte"], f["type"], f["sure"]) for f in found if f["type"][:3] in ("bit", "not")], [("brakePedal", 0, "bit3", 2), ("headlights", 0, "bit1", 2)], found)

    def test_two_readings_that_hardly_differ(self):
        """9 degrees outside and later 10: every number that drifts holds that, and three places were called sure. 63 % and then 41 % can't be held by chance as easily"""
        standard = (TOOL.parent / "cars/standard-obd.car.tsv").read_text()
        said = lambda t, text: [(t, "GADGET", "said", text.encode().hex()), (t + 2, "GADGET", "done", "0000")]
        rows = [(k, "7C0", "2101", f"{49 + (k > 300):02x}{9 + (k > 250):02x}{18 + (k > 400) * 2:02x}{(k * 37) & 255:02x}{6300 - min(560, max(0, k - 40)) * 220 // 56:04x}{(k * 91) & 255:02x}") for k in range(0, 640, 10)]
        with tempfile.TemporaryDirectory() as d:
            go = self.workspace(d, {"standard-obd": standard}, [], None)
            go("car", "new", "daihatsu-sample", "Sample", "electric")
            go = self.workspace(d, {}, rows + said(12, "outside=9 C") + said(22, "charge=63 %") + said(602, "outside=10 C") + said(612, "charge=41 %") + said(32, "time to full=49 min") + said(622, "time to full=50 min") + said(42, "odometer: 48210 km"), "daihatsu-sample")
            told = go("car", "study", "--all")
            self.assertIn("outside: 3 places hold 9, 10: too little to tell. Read it aloud again when it has changed by a good deal", told); self.assertIn('"odometer: 48210 km" was not understood', told)
            found = json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"]
            self.assertIn((0, "min", 1.0), [(f["byte"], f["unit"], f["factor"]) for f in found if f["what"] == "timeToFull"], "minutes were taken for miles")
            self.assertEqual({f["sure"] for f in found if f["what"] == "outside"} - {0}, set(), found)
            self.assertEqual([(f["byte"], f["type"], f["factor"]) for f in found if f["what"] == "soc" and f["sure"]], [(4, "u16", 0.01)])

    def test_three_cold_mornings(self):
        """after a night outdoors everything in the car is as cold as the air. The gearbox oil held all three numbers the driver read, too, and was called "outside", sure, though it shows 53 degrees 20 minutes later"""
        said = lambda t, text: [(t, "GADGET", "said", text.encode().hex()), (t + 2, "GADGET", "done", "0000")]
        with tempfile.TemporaryDirectory() as d:
            self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [], None)("car", "new", "daihatsu-sample", "Sample", "petrol")
            for n, cold in enumerate((-8, 3, 11)):
                rows = [x for k in range(0, 1200, 10) for x in ((k, "7C0", "2101", f"{cold + 40:02x}{k * 7 & 255:02x}"), (k + 1, "7E1", "2104", f"{k * 11 & 255:02x}{round((cold + min(1, max(0, k - 60) / 900) * (53 - cold)) + 50):02x}"))]
                go = self.workspace(d, {}, rows + said(22, f"outside={cold} C"), "daihatsu-sample", f"20261226-{8 + n:02d}0000")
            go("car", "study", "--all")
            found = json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"]
            self.assertEqual({(f["at"], f["sure"]) for f in found if f["what"] == "outside"}, {("7C0:2101", 1), ("7E1:2104", 1)}, found)

    def test_much_the_same_is_not_the_same(self):
        """on two days a number went along with the official speed as well as 0.99, by a clean factor: sure. But it was up to 5 km/h beside it all the time: so the upper byte of the air flow was called the revs in some
        hybrids. Of such a one nobody can say more than "probably\""""
        import math
        speed = lambda t: max(0, 45 + 40 * math.sin(t / 60) + 8 * math.sin(t / 13))
        with tempfile.TemporaryDirectory() as d:
            self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [], None)("car", "new", "daihatsu-sample", "Sample", "petrol")
            for day in (0, 1):
                rows = [x for k in range(20, 1500) for x in ((k, "7E0", "010D", f"{round(speed(k)):02x}"), (k + 0.3, "7E2", "2104", f"{k * 37 & 255:02x}{round(speed(k + 0.3)):02x}{k * 91 & 255:02x}{max(0, round(speed(k + 0.3) + 5 * math.sin(k / 5))):02x}"))]
                go = self.workspace(d, {}, [(0, "7E0", "010D", "00")] + rows, "daihatsu-sample", "20261226-100000")
                if day: raw = pathlib.Path(d) / "logs/raw"; (raw / "2026-12-27").mkdir(); f = raw / "2026-12-26/20261226-100000-000.csv"; (raw / "2026-12-27/20261227-100000-000.csv").write_text(f.read_text().replace("2026-12-26T", "2026-12-27T").replace("trip 20261226", "trip 20261227"))
                if not day: go("car", "study", "--all"); go("car", "write")
                go("car", "prove")
            found = {f["byte"]: f["name"] for f in json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"] if f["at"] == "7E2:2104"}
            grade = {x[1]: x[13] for x in (l.split("\t") for l in (pathlib.Path(d) / "cars/daihatsu-sample.car.tsv").read_text().splitlines()) if x[0] == "sig"}
            self.assertEqual((sorted(found), grade[found[1]], grade[found[2]]), ([1, 2], "2", "1"), (found, grade))

    def test_two_sittings_and_a_month_between_them(self):
        """the car was driven without the gadget: the odometer jumps by 14,000 km from one recording to the next, and is the odometer all the same. The first evening the car was switched off before everything had been
        read once more"""
        standard = (TOOL.parent / "cars/standard-obd.car.tsv").read_text()
        said = lambda t, text: [(t, "GADGET", "said", text.encode().hex()), (t + 2, "GADGET", "done", "0000")]
        with tempfile.TemporaryDirectory() as d:
            self.workspace(d, {"standard-obd": standard}, [], None)("car", "new", "daihatsu-sample", "Sample", "electric")
            for trip, first, late in (("20261226-100000", 46682, 1), ("20261226-180000", 61342, 2)):
                go = self.workspace(d, {}, [(k, "7C0", "2101", f"{k * 7 & 255:02x}{first + k // 50:08x}{k * 13 & 255:02x}") for k in range(0, 1000, 10)] + said(12, f"odometer={first:,} km") + said(985, f"odometer={first + 19} km")[:late], "daihatsu-sample", trip)
            go("car", "study"); go("car", "write")
            self.assertIn("\nsig\todo\t7C0\t2101\t2\tu24\t1\t0\tkm\t1\t0\t\t\t2\t", (pathlib.Path(d) / "cars/daihatsu-sample.car.tsv").read_text())

    def test_the_first_file_of_an_electric_car(self):
        """the gadget was in a petrol car yesterday. Its official numbers don't belong into the electric car's file: with them the gadget would take that car for asleep. Only when somebody says that it answers them, too. And
        before anything has been recorded the tables say just that"""
        standard = (TOOL.parent / "cars/standard-obd.car.tsv").read_text()
        with tempfile.TemporaryDirectory() as d:
            go = self.workspace(d, {"standard-obd": standard}, [(k, "7E0", "010C", f"{3000 + k:04x}") for k in range(100)], "standard-obd")
            go("car", "new", "nissan-sakura-2022", "Nissan Sakura", "electric"); go("car", "new", "hyundai-ioniq-2021", "Hyundai Ioniq", "electric", "official")
            one, two = ((pathlib.Path(d) / f"cars/{n}.car.tsv").read_text() for n in ("nissan-sakura-2022", "hyundai-ioniq-2021"))
            self.assertNotIn("\nnum\t", one); self.assertNotIn("0100-01E0", one); self.assertIn("\nnum\t7E0\t010D", two); self.assertIn("\nrole\tspeed\tspeed", two)
        with tempfile.TemporaryDirectory() as d:
            go = self.workspace(d, {"standard-obd": standard}, [], None)
            for what in (["trips"], ["last"], ["get", "speed"]):
                r = go(*what, code=1); self.assertRegex(r, "no recordings|nothing", what); self.assertNotIn("nissan-leaf", r)

    def test_a_byte_that_happens_to_repeat_the_odometer(self):
        """behind 00 00 cc 60 stands a cc that never moves: read backwards the last two bytes give 52,320, too. But they can't count further than 65,536"""
        said = lambda t, text: [(t, "GADGET", "said", text.encode().hex()), (t + 2, "GADGET", "done", "0000")]
        with tempfile.TemporaryDirectory() as d:
            self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [], None)("car", "new", "daihatsu-sample", "Sample", "electric")
            go = self.workspace(d, {}, [(k, "7C0", "2101", f"{52320 + k // 50:08x}cc{k * 13 & 255:02x}") for k in range(0, 1000, 10)] + said(12, "odometer=52320 km") + said(985, "odometer=52339 km"), "daihatsu-sample")
            go("car", "study")
            found = json.loads((pathlib.Path(d) / "cars/daihatsu-sample.study.json").read_text())["found"]
            self.assertEqual([(f["byte"], f["type"], f["sure"]) for f in found if f["what"] == "odo"], [(1, "u24", 2)], found)

    def test_the_upper_byte_is_seldom_needed(self):
        """revs in steps of 10 in two bytes: up to 2,550 the lower byte alone says the same. "doesn't hold: here rpm is u8 x10" was said of the right name, and the next car write put that in its place"""
        import math
        revs = lambda t: 1500 + 750 * math.sin(t / 40) + 280 * math.sin(t / 9) + (900 if 700 < t < 760 else 0)
        rows = [x for k in range(1500) for x in ((k, "7E0", "010D", f"{round(40 + 25 * math.sin(k / 70)):02x}"), (k + 0.2, "7E0", "010C", f"{round(revs(k + 0.2) * 4):04x}"), (k + 0.4, "7E0", "2101", f"{k * 37 & 255:02x}{round(revs(k + 0.4) / 10):04x}{k * 91 & 255:02x}"))]
        with tempfile.TemporaryDirectory() as d:
            self.workspace(d, {"standard-obd": (TOOL.parent / "cars/standard-obd.car.tsv").read_text()}, [], None)("car", "new", "daihatsu-sample", "Sample", "petrol")
            f = pathlib.Path(d) / "cars/daihatsu-sample.car.tsv"
            f.write_text(f.read_text().rstrip("\n") + "\nsig\trpmEngine\t7E0\t2101\t1\tu16\t10\t0\trpm\t1\t0\t\t\t1\trevs\t\n")
            go = self.workspace(d, {}, rows, "daihatsu-sample")
            self.assertRegex(go("car", "prove"), r"\nrpmEngine,7E0:2101,1,1,.?holds")
            go("car", "study"); go("car", "write")
            self.assertEqual([l.split("\t")[1:7] for l in f.read_text().splitlines() if l[:4] == "sig\t" and "\t7E0\t2101\t" in l], [["rpmEngine", "7E0", "2101", "1", "u16", "10"]])

    def test_a_first_file(self):
        """an electric car that gives no official numbers gets none into its file: the gadget would wait for them for ever. If this one does, whoever asked its driver says so. That some are recorded says nothing: it may have been another car"""
        standard = (TOOL.parent / "cars/standard-obd.car.tsv").read_text()
        for kind, seen, official in (("petrol", None, True), ("hybrid", None, True), ("electric", None, False), ("electric", "standard-obd", False), ("electric official", None, True), ("electric", "nissan-leaf-ze1", False)):
            with self.subTest(kind, seen=seen), tempfile.TemporaryDirectory() as d:
                go = self.workspace(d, {"standard-obd": standard}, [(0, "7E0", "010D", "00")] * bool(seen), seen)
                go("car", "new", "daihatsu-sample", "Sample", *kind.split())
                f = (pathlib.Path(d) / "cars/daihatsu-sample.car.tsv").read_text()
                self.assertEqual(("0100-01E0" in f, "\nnum\t7E0" in f, "\nrole\tspeed\tspeed\n" in f, "\ncodes\t" in f), (official,) * 4)
                self.assertIn("\necu\tC7C0\t7C0\t7C8\tfree\t5\t2100-2160\t", f)
        with tempfile.TemporaryDirectory() as d:                        # the line that loads it has the path by which the gadget knows it
            w = pathlib.Path(d) / "workspace/hana-log"; w.mkdir(parents=True)
            go = self.workspace(w, {"standard-obd": standard}, [], None)
            go("car", "new", "daihatsu-sample", "Sample", "petrol"); (w / "gallery-3.tsv").write_text((w / "cars/daihatsu-sample.car.tsv").read_text())
            self.assertIn('{"action":"load","text":"workspace/hana-log/cars/daihatsu-sample-b.car.tsv"}', go("car", "take", str(w / "gallery-3.tsv")))

    def test_what_this_car_cannot_tell(self):
        for what, why in (("charges", "current and voltage"), ("cells", "single cells"), ("weak", "single cells"), ("leafspy", "Nissan Leaf"), ("energy", "doesn't know enough")):
            with self.subTest(what): self.assertIn(why, self.go(what, "--date", "2026-12-26", code=1).stderr)
        out = self.go("route", "--date", "2026-12-26").stdout
        self.assertIn("No height", out)

    def test_cars_are_not_mixed(self):
        r = self.go("last", "speed", "--date", "all", "--car", "acme-dot-2019")
        self.assertIn("left out: 2 files recorded with gone-car, nissan-leaf-ze1", r.stderr)
        self.assertIn("there is no car file gone-car", self.go("last", code=1).stderr)
        self.assertIn("speed,0,km/h", self.go("last", "speed", "--date", "2026-12-25").stdout.replace("0.0", "0"), "a record that doesn't say its car is a Leaf's")
        o = self.go("car").stdout
        self.assertIn("recordings with acme-dot-2019: 2026-12-26", o); self.assertIn("acme-dot-2019: Acme Dot (2019), 660 cc; 2 computers", o)


if __name__ == "__main__":
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
    unittest.main()
