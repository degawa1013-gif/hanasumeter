#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The gadget in a car, on a PC: the real reading code (test/car/sim.c) against a car that answers what a real one answered, in situations a driver gets into.
Everything that must never happen on the road is checked here: brakes, steering and airbag asked while moving, a sleeping car kept awake, a drive with holes in it.
Needs gcc, zlib and cJSON (in managed_components after the firmware has been built once). HOURS=8: how long the long journey is."""
import datetime, gzip, json, os, pathlib, random, re, shutil, subprocess, sys, tempfile, unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
sys.dont_write_bytecode = True
import pack

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
HANA, CAR, JSON = ROOT / "components/hana", HERE / "car", ROOT / "managed_components/espressif__cjson/cJSON"
FIX = json.loads((HERE / "fixtures/ze1_all_charging.json").read_text())["answers"]


def car(path):
    """a car standing in P (second 0), then driving about town and on the motorway for 17 minutes; about 110 other numbers change all the time, as on the road"""
    rnd = random.Random(2)
    now = {tuple(k.split(":")): bytearray.fromhex(h) for k, h in FIX.items()}
    now["797", "221299"] = bytearray.fromhex("6212992a")      # answers, but stands on no list
    out = []
    def put(t, tx, req, body):
        now[tx, req] = bytearray.fromhex(("%02x" % (int(req[:2], 16) + 0x40)) + req[2:]) + body
        out.append(f"{t:.1f} {tx} {req} {now[tx, req].hex()}\n")
    def amps(t, a, volts=352.0):
        d = bytearray(now["79B", "2101"][2:])
        d[6:10] = int(-a * 1000).to_bytes(4, "big", signed=True); d[18:20] = int(volts * 100).to_bytes(2, "big")
        put(t, "79B", "2101", d)
    for (tx, req), b in now.copy().items(): out.append(f"0.0 {tx} {req} {b.hex()}\n")
    for req, b in (("221304", "80fe"), ("22114E", "00"), ("221234", "00"), ("221156", "01"), ("22121A", "0000"), ("221255", "0000"), ("221254", "0000")): put(0, "797", req, bytes.fromhex(b))
    amps(0, 0.6)
    noisy = [k for k in sorted(now) if k[0] in ("797", "784", "743") and k[1] not in ("221304", "22114E", "221234", "221156", "22121A", "221255", "221254", "221305", "22132A", "2101", "2100") and int(k[1], 16) % 32][::2][:110]      # not the car's own lists: which numbers it has doesn't change on the way
    v = 0.0
    put(30, "797", "221156", b"\4")
    for s in range(30, 1030):
        want = 0 if s % 180 > 160 else (95 if s % 500 > 200 else 45)
        v = max(0, v + max(-9, min(6, want - v)) + rnd.uniform(-0.5, 0.5)) if want else max(0, v - 8)
        a = (want - v) * 6 + v * 0.7 if v else 0.6
        put(s, "797", "22121A", int(v * 10).to_bytes(2, "big")); put(s, "797", "221255", int(v * 69.95).to_bytes(2, "big")); put(s, "797", "221254", int(max(-200, min(300, a * 1.4)) * 64).to_bytes(2, "big", signed=True))
        amps(s, a, 352 - a * 0.12)
        for tx, req in noisy[s % 4::4]:
            b = now[tx, req]
            b[-1] = rnd.randrange(256)
            put(s + 0.5, tx, req, bytes(b[len(req) // 2:]))
    path.write_text("".join(out))


def text(f):
    with (gzip.open(f, "rt") if f.suffix == ".gz" else open(f)) as x: return x.read()


class FirstScreen(unittest.TestCase):
    def test_welcome_only_while_parked(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp) / "first"
            subprocess.run(["gcc", "-std=c17", "-Wall", "-Werror", "-I", HANA / "include", HERE / "first_harness.c", "-o", exe], check=True)
            subprocess.run([exe], check=True)


class Gadget(unittest.TestCase):
    """what the tests below have in common: the simulated gadget, built once, and ways to play with it"""
    SIM, PARTS = "sim.c", "main collect garage pack all hill nmea gps elm raw decode csv rules trend store"

    @classmethod
    def more(cls): return []                               # what else has to be linked

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.d = pathlib.Path(cls.tmp.name)
        car(cls.d / "car.txt")
        subprocess.run(["gcc", "-std=gnu17", "-g", "-O1", "-w", "-DCONFIG_MUSE_GADGET_BLE_STANDALONE=1", '-DROOT="fs"', f"-I{CAR}", f"-I{(CAR / cls.SIM).parent}", f"-I{CAR/'radio'}", f"-I{CAR/'stub'}", f"-I{HANA/'include'}", f"-I{JSON}",
                        "-Wl,--wrap=time", "-Wl,--wrap=settimeofday", "-Wl,--wrap=fsync", CAR / cls.SIM, CAR / "scenes.c", *[HANA / f"hana_{n}.c" for n in cls.PARTS.split()], *cls.more(), JSON / "cJSON.c", "-lz", "-lm", "-o", cls.d / "car"], check=True)

    def go(self, scene, keep=None, **env):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            r = subprocess.run([self.d / "car", self.d / "car.txt", scene], cwd=w, capture_output=True, text=True, timeout=900, env={**os.environ, "TZ": "JST-9", "FOUND": "leaf", **{k: str(v) for k, v in env.items()}})      # FOUND: it has been in this car before
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            self.log = r.stderr
            out = json.loads(r.stdout.splitlines()[-1])
            return (out, keep(pathlib.Path(w) / "fs/q")) if keep else out

    def raw(self, folder):
        """what the raw files hold: [(name, [(seconds, 'computer:request', hex)])]"""
        out = []
        for f in sorted(folder.glob("log-raw*")):
            t = text(f).splitlines()
            out.append((f.name, [(float(c[0]), f"{c[1]}:{c[2]}", c[3]) for c in (l.split(",") for l in t) if len(c) == 4 and c[0] != "s" and l_ok(c[0])]))
        return out

    def plan(self, plan, seconds, folder=None, car="car", **env):
        """plays it; the rows as [(second, trip)], the raw parts as {trip: [(number, begins, ends)]}, the files, and what the scene says"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(folder or w)
            r = subprocess.run([self.d / "car", self.d / f"{car}.txt", "plan"], cwd=w, capture_output=True, text=True, timeout=900, env={**os.environ, "TZ": "JST-9", "FOUND": "leaf", "PLAN": plan, "HOURS": str((seconds - 60) / 3600), **{k: str(v) for k, v in env.items()}})
            self.assertEqual(r.returncode, 0, r.stderr[-1500:])
            self.log, q = r.stderr, w / "fs/q"
            second = lambda iso: datetime.datetime.fromisoformat(iso).timestamp() - 1798124400
            rows = sorted((second(c[0]), c[1]) for f in q.glob("2*") for l in f.read_text().splitlines() if (c := l.split(",")) and c[0].startswith("20"))
            raw = {}
            for f in sorted(q.glob("log-raw*")):
                t = text(f)
                n = re.match(r"log-raw@(.*)-(\d{3})\.csv", f.name)
                begin = datetime.datetime.strptime(re.search(r"start (\S+),", t)[1], "%Y-%m-%dT%H:%M:%S%z").timestamp() - 1798124400
                raw.setdefault(n[1], []).append((int(n[2]), begin, begin + max([0.0] + [float(l.split(",", 1)[0]) for l in t.splitlines() if re.match(r"[\d.]+,\w", l)])))
            lines = [l.split() for l in (w / "asked.txt").read_text().splitlines()]
            asked, how = [(int(l[0]) / 1000, *l[1:3]) for l in lines], [(l[3], float(l[4])) for l in lines]      # how: gear and km/h at that moment
            return dict(json.loads(r.stdout.splitlines()[-1]), rows=rows, raw=raw, asked=asked, how=how, charges=[json.loads(f.read_text()) for f in sorted(q.glob("charge-*"))], events="".join(l + "\n" for f in sorted(q.glob("log-raw*")) for l in text(f).splitlines() if l.startswith("# event")), cmds=(w / "cmds.txt").read_text() if (w / "cmds.txt").exists() else "")

    LEFT = {"740", "742", "70E", "79D", "752", "707", "70C"}

    def after_p(self, g):
        """what went to brakes, steering, shifter and airbag, and every reading of trouble codes, later than half a second after the lever had left P"""
        out, left = [], None
        for (t, tx, req), (gear, v) in zip(g["asked"], g["how"]):
            left = None if gear == "P" and v == 0 else left or t
            if (tx in self.LEFT or req == "1902FF") and left is not None and (v or t - left > 0.5): out.append((t, tx, req, gear, v))
        return out

    def hole(self, g, a, b):
        """the longest time without a row between two seconds"""
        t = [a] + [s for s, _ in g["rows"] if a < s < b] + [b]
        return max(y - x for x, y in zip(t, t[1:]))


@unittest.skipUnless((JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Car(Gadget):
    def test_fault_codes_only_in_p(self):
        g = self.go("codes")
        c = g["codes"]
        self.assertEqual((c["stored_from_the_past"], len(c["could_not_read"]) + len(c["no_codes"])), ([], 27), c)
        self.assertLess(c["took_s"], 60)
        for talk in (0, 45):
            for drive in (2, 5, 9, 14):
                with self.subTest(talk=talk, drive=drive):
                    g = self.go("codes", DRIVE=drive, TALK=talk)
                    self.assertEqual((g["strict_on_the_road"], g["codes_on_the_road"]), (0, 0), self.log[-1500:])
                    if drive < 14 or talk: self.assertIn("P", g["codes"]["error"])      # after 14 s everything has been read

    def test_the_driver_leaves_while_an_answer_is_lost(self):
        """the car stood in P a moment ago. Then the question got lost in the radio, or the adapter didn't take the address, and the driver leaves: 4 to 6 seconds later nobody may simply ask again"""
        codes = '200 cmd hana.car {"action":"codes"}'
        page = ";".join(f'{t} cmd hana.car {{"names":"steeringAngle"}}' for t in range(150, 260, 5))
        for name, plan in {**{f"codes, an answer of {tx} lost": f"199 lose {tx} 1;199 go {tx};{codes}" for tx in ("740", "742", "752", "79B")}, "codes, the adapter is slow to take an address": f"199 shy 740 3;199 go 740;{codes}",
                           "codes, the adapter has to be set up afresh": f"199 shy 740 5;199 go 740;{codes}", "codes, the radio has no room for the question": f"199 jam 740 3000;199 go 740;{codes}", "a page shows the steering angle, an answer lost": f"{page};200 lose 740 1;200 go 740"}.items():
            for lat in (45, 200):
                with self.subTest(name, lat=lat):
                    g = self.plan(";".join(sorted(f"0 ready;{plan}".split(";"), key=lambda w: float(w.split()[0]))), 330, LAT=lat)
                    self.assertGreater(max(v for _, v in g["how"]), 30, "the driver has left")
                    self.assertEqual(self.after_p(g), [])
                    if "codes" in name: self.assertRegex(g["cmds"], "left P|only while the car is on and parked in P")

    def test_a_lost_answer_costs_nothing_while_it_stands(self):
        """the car is asked once more whether it stands, then for the same thing again: everything is read, also over a slow adapter"""
        for what, times in (("lose 740 1", 2), ("lose 740 2", 3), ("shy 740 5", 1), ("lose 752 1", 2)):
            for lat in (45, 200):
                with self.subTest(what, lat=lat):
                    g = self.plan(f'0 ready;199 {what};200 cmd hana.car {{"action":"codes"}}', 330, LAT=lat)
                    self.assertNotIn('"error"', g["cmds"])
                    asked = [tx for _, tx, req in g["asked"] if req == "1902FF"]
                    self.assertEqual((len(set(asked)), asked.count(what.split()[1])), (27, times))

    def test_asked_by_voice(self):
        """the gadget holds the radio free for speech, but not while Muse is waiting for the car"""
        g = self.go("think")
        self.assertIn("could_not_read", g["codes"])
        self.assertEqual(g["read"]["values"]["motorTemp (°C)"], 17, g["read"])
        self.assertNotIn("not_read_just_now", g["read"])

    def test_wait_messages(self):
        g = self.go("wait")
        self.assertEqual(g["read"]["values"], {"motorTemp (°C)": 25})
        self.assertEqual(g["codes"]["stored_from_the_past"], [{"code": "B1020-12", "computer": "airbag"}])

    def test_learning_happens_in_p(self):
        g = self.go("learn")
        self.assertGreater(g["known"], 100)
        self.assertEqual((g["tried_on_the_road"], g["strict_on_the_road"]), (0, 0), g)
        s = self.go("all")["summary"]
        self.assertGreater(s["answering"], 370, s)

    def test_before_and_after(self):
        g = self.go("compare")
        self.assertLess(g["before"]["took_s"], 51)
        text = " ".join(g["after"]["changed"])
        self.assertIn("VCM 221305: byte 0 00>04 [brakePedal 0>1]", text)
        self.assertIn("[highBeam 0>1]", text)
        self.assertLess(len(g["after"]["changed"]), 6, g["after"])
        g = self.go("compare_off")
        self.assertIn("isn't being read", g["before"]["error"])
        self.assertLess(g["before"]["took_s"], 2)
        self.assertRegex(g["read"]["not_read_just_now"]["motorTemp"], r"^\d+ s old$")

    def test_a_mark_is_written_at_once(self):
        g = self.go("mark")
        self.assertLess(g["mean_s"], 3)
        self.assertLess(g["worst_s"], 7)

    def test_the_car_may_sleep(self):
        g = self.go("leave")
        self.assertEqual((g["next_5_min"], g["after_20_marks"]), (0, 0), g)
        self.assertTrue(0 < g["after_a_touch"] < 90, g)      # it looks for a minute, then lets go again
        self.assertGreater(g["switched_on_again"], 100, g)
        self.assertLess(self.go("asleep")["requests_in_an_hour"], 8)

    def test_one_silent_computer_is_no_sleeping_car(self):
        """the battery's falls silent at 95 km/h, or says "busy" to everything, while the others answer: the drive is recorded on, without the battery, and that computer is left alone until the car has slept"""
        for plan in ("60 drive 60;400 ill 79B s", "60 drive 60;400 ill 79B b"):
            with self.subTest(plan):
                g = self.plan(f"0 ready;{plan};1300 cmd hana.status {{}}", 1400, LOOP=1)
                self.assertLess(self.hole(g, 80, 1395), 25)
                self.assertEqual(len({t for _, t in g["rows"]}), 1, "one drive")
                self.assertLess(sum(t > 420 and tx == "79B" for t, tx, _ in g["asked"]), 6)
                self.assertIn('"recorder":"reading"', g["cmds"])

    def test_other_adapters(self):
        for clone in ("", "hang", "ask", "ignore"):
            with self.subTest(clone or "normal"):
                self.assertGreater(self.go("clone", CLONE=clone)["rows"], 140)

    def test_programs_that_ask_too_much(self):
        for scene in ("busy", "refused"):
            with self.subTest(scene):
                g = self.go(scene)
                self.assertGreater(g["rows"], 100, "rows in 10 minutes (150 at best)")
                self.assertGreater(g["told"] + g["refused"], 200)
                self.assertEqual(g["strict_on_the_road"], 0, self.log[-1500:])
        g = self.go("unproven")
        self.assertEqual(g["before_p"], 0)
        self.assertGreater(min(g["in_p"], g["afterwards"]), 5, g)

    def test_steering_is_watched_only_in_p(self):
        for mute in (0, 1):
            with self.subTest(mute=mute):
                g = self.go("shift", MUTE=mute)
                self.assertGreater(g["strict"], 40)
                self.assertEqual(g["strict_on_the_road"], 0, self.log[-1500:])

    def test_a_hurried_screen_doesnt_starve_the_rest(self):
        g = self.go("hurried", LAT=60)
        self.assertLess(g["quiet_worst_s"], 300, g)
        self.assertLess(g["asked_worst_s"], 25, g)
        self.assertLess(g["asked_every_s"], 5, g)

    def test_a_new_drive_starts_clean(self):
        _, raw = self.go("stop", keep=self.raw)
        trips = sorted({n.split("@")[1][:15] for n, _ in raw})
        self.assertEqual(len(trips), 2, trips)
        second = next(r for n, r in raw if trips[1] in n)
        left = [(s, h[16:24]) for s, k, h in second if k == "79B:210B"]
        self.assertEqual(left[0][1], "00200600", "the energy left is the new one")
        self.assertGreater(left[0][0], 0, "and stands at the time it was read")

    def test_satellite_receiver(self):
        """plugged into any of the sockets it is found, recorded and named; a tunnel and a pulled plug do no harm; without one nothing is claimed"""
        def look(q):
            csv = [dict(zip("time,trip,t_s,state,soc_pct,power_kw,pack_v,current_a,speed_kmh,gear,bat_t1_c,bat_t2_c,bat_t4_c,v12,a12,cell_min_mv,cell_max_mv,soh_pct,ahr,odo_km,range_km,soc_dash_pct,plug,charge_mode,obc_kw,lat,lon,motor_rpm,motor_nm,aux_kw,ac_kw,heater_kw,outside_c,note,height_m".split(","), l.split(",")))
                   for f in sorted(q.glob("2*")) for l in f.read_text().splitlines() if l.startswith("20")]
            return csv, [(s, bytes.fromhex(h)) for _, r in self.raw(q) for s, k, h in r if k == "GADGET:gps"]
        num = lambda b, i, n: int.from_bytes(b[i:i + n], "big", signed=n == 4)
        for pin, baud in ((33, 9600), (32, 115200), (13, 38400), (14, 9600), (32, 115201)):      # 115201: 7 bits instead of 8
            with self.subTest(pin=pin, baud=baud):
                g, (csv, raw) = self.go("gps", keep=look, GPSPIN=pin, GPSBAUD=baud)
                self.assertIn(f"pin {pin}, {baud // 10 * 10} baud: position known, 12 satellites", g["found"])
                v = g["read"]["values"]
                self.assertAlmostEqual(v["lat (°)"], g["true_lat"], delta=0.0005); self.assertAlmostEqual(v["lon (°)"], g["true_lon"], delta=0.0005)
                self.assertAlmostEqual(v["altitude (m)"], g["true_height"], delta=6)
                self.assertNotIn("not_read_just_now", g["read"])
                self.assertAlmostEqual(g["status"]["payload"]["place"]["lat"], g["true_lat"], delta=0.0005)
                self.assertIn("doesn't know the position yet", g["tunnel"]); self.assertIn("position known", g["after_the_tunnel"])
                self.assertIn("none plugged in", g["pulled_out"]); self.assertIn("position known", g["back"])
                self.assertRegex(g["read_without"]["not_read_just_now"]["lat"], r"^\d+ s old$")
                self.assertGreater(len(raw), 250)
                place = [(num(b, 0, 4) / 1e7, num(b, 4, 4) / 1e7) for _, b in raw]
                self.assertTrue(all(35.68 < a < 35.9 and 139.76 < o < 139.95 for a, o in place), place[:3])
                self.assertTrue(all(y >= x for (x, _), (y, _) in zip(place, place[1:])), "always north-east")
                self.assertGreater(sum(r["lat"] != "" and r["height_m"] != "" for r in csv), len(csv) * 0.6)
        g, (csv, raw) = self.go("gps", keep=look, GPSPIN=-1)
        self.assertIn("none plugged in", g["found"]); self.assertEqual((raw, [r for r in csv if r["lat"]]), ([], []))
        self.assertIn("no satellite receiver", g["read"]["not_read_just_now"]["lat"])

    # ---- journeys written down as words (test/car/scenes.c, "plan") ----

    def test_what_the_long_drive_taught(self):
        """26 December 2026, 553 km: the car was not read for 80 of 451 minutes because of talks, dense recording stopped the background round, and one question to the charger cut the link 89 times"""
        g = self.plan("30 drive;300 talk1;330 think;420 talk0", 700)
        self.assertGreater(self.hole(g, 300, 330), 20, "while a voice is on the air the car is left alone")
        self.assertLess(self.hole(g, 334, 420), 15, "while Muse is only thinking it is read as always")
        dense = '590 cmd hana.configure {"refresh_s":"0.2"};600 cmd hana.record {"items":"cells,temps,12v,climate,motor","interval_s":2,"minutes":60}'
        g = self.plan(f"400 drive;{dense}", 2100, LAT=200)
        self.assertGreater(len({(tx, req) for s, tx, req in g["asked"] if 900 < s < 2100}), 100, "different numbers asked in twenty minutes of dense recording over a slow link (16 when the background never got its turn)")
        g = self.plan(f"1 set 792 2103 {'610300c8' + '00' * 24};400 drive", 7600)
        n = sum((tx, req) == ("792", "2103") for s, tx, req in g["asked"] if s > 400)
        self.assertTrue(1 <= n <= 4, f"the charger's long answer was asked for {n} times in two hours of driving")

    def test_a_talk_costs_its_own_time_only(self):
        """a hurried screen and a talk that begins just when the background round is about to ask: the waiting was booked as time used, and everything outside the recorder's own round stood still for as long again"""
        for k in range(6):
            with self.subTest(k):
                a = 700 + k * 1.37
                g = self.plan(f'2 ready;200 drive;390 cmd hana.configure {{"refresh_s":"0.2"}};{a:.2f} talk1;{a + 30:.2f} talk0', 900, LAT=60, WATCH=1)
                self.assertLess(next(s for s, tx, req in g["asked"] if (tx, req) == ("797", "221254") and s > a + 30) - a - 30, 12)

    def test_a_setting_the_adapter_never_takes(self):
        """the list of events says which one it was, also when it has cost the link"""
        for cmd, what in (("ATSH744", "?"), ("ATSH784", "BUS BUSY"), ("ATCF700", "ELM?"), ("ATE0", "ERROR")):
            with self.subTest(cmd):
                g = self.plan("2 ready;400 drive;800 cmd hana.status {};900 ready;910 off", 1500, REFUSE_AT=cmd, REFUSE_WITH=what)
                if g["rows"]: self.assertIn(f"the adapter did not take {cmd}: {what}", g["events"])
                else: self.assertIn(f'"adapter_refuses":"{cmd}: {what}"', g["cmds"])      # the car was never read: no record to put it into

    def test_back_in_the_car(self):
        """a short stop with the car off, a door, and the power button some seconds later: the drive is there from its beginning"""
        for stop in (200, 560):
            for gap in (1, 5, 9, 15, 20, 30, 70):
                with self.subTest(stop=stop, gap=gap):
                    d = 605 + stop
                    g = self.plan(f"30 drive;600 ready;605 switchoff;665 silent;{d} door;" + (f"{d + 60} silent;" if gap > 60 else "") + f"{d + gap} ready;{d + gap + 20} drive", d + 500)
                    self.assertLess(self.hole(g, d + gap, d + 490), 25)

        for off in (50, 62, 64, 80):                                                              # just off and on again, without a door
            with self.subTest(off=off):
                g = self.plan(f"30 drive;600 ready;605 switchoff;{605 + off} ready;{625 + off} drive", 1200)
                self.assertLess(self.hole(g, 605 + off, 1190), 25)

    def test_getting_in_with_bags(self):
        """back after a short stop: every jolt of the gadget ends its nap. It still asks once in five seconds, not five seconds after the last jolt: the beginning of the drive must not be missing"""
        import random
        first = []
        for seed in range(12):
            r = random.Random(seed); ready = 400 + r.uniform(0, 8); t, bumps = 380.0, []
            while t < ready: t += r.uniform(.5, 4); bumps.append(f"{t:.2f} bump")
            g = self.plan(f"0 ready;20 drive 60;300 ready;302 switchoff;362 silent;385 usb1;{ready:.2f} ready;{ready + 20:.2f} drive 60;" + ";".join(bumps), 520)
            first.append(min(x[0] for x in g["rows"] if x[0] > ready - 1) - ready)
        self.assertLess(max(first), 6.5, first)

    def test_power_before_the_computers(self):
        """the USB power comes some seconds before the car answers, or while the adapter is out of reach"""
        for early in (1, 4, 20, 100):
            with self.subTest(early=early):
                g = self.plan(f"30 drive;300 off;{700 - early} usb1;700 ready;720 drive", 1000)
                self.assertLess(self.hole(g, 700, 990), 25)
        for wait in (125, 150, 200, 260):                                                         # sets the navigation in the accessory position, then drives off: only the shaking tells
            with self.subTest(wait=wait):
                g = self.plan(f"30 drive;300 off;700 usb1;{700 + wait} ready;{710 + wait} drive", 1300)
                self.assertLess(self.hole(g, 710 + wait, 1290), 25)
        g = self.plan("30 drive;300 off;770 link0;780 ready;781 link1;800 drive", 1100)
        self.assertLess(self.hole(g, 781, 1090), 25)
        g = self.plan("30 drive;300 off;700 usb1", 3600)                                       # power, but nobody at home: it gives up
        self.assertLess(sum(s > 700 for s, *_ in g["asked"]), 30)

    def test_a_charge_with_the_car_off(self):
        """fast charge with the car off, somebody opens a door now and then: all of it is in charges/"""
        soc = lambda s: 40 + min(40, (s - 660) / 30 * 40 / 60 * 2) if s > 660 else 40
        for doors in ((), (1200,), (1200, 1680, 2160)):
            with self.subTest(doors=doors):
                plan = [(1, "odo 40000"), (10, 'cmd hana.configure {"battery_min":240}'), (30, "drive"), (595, "soc 40"), (600, "ready"), (601, "soc 40"), (605, "switchoff"), (665, "silent")]
                for d in (*doors, 2460): plan += [(d, "door"), (d, f"soc {soc(d):.2f}"), (d + 60, "silent")]
                g = self.plan(";".join(f"{s} {w}" for s, w in plan), 2600)
                self.assertAlmostEqual(sum(c["soc_to_pct"] - c["soc_from_pct"] for c in g["charges"]), 40, delta=0.5, msg=g["charges"])

    def test_a_mark_while_the_car_is_off(self):
        """nothing is recorded: Muse is told so, and the moment stands among the events of the next raw part"""
        g = self.plan('30 drive;600 ready;660 off;700 cmd hana.mark {"text":"start of the charge"};1100 ready;1130 drive;1200 cmd hana.mark {"text":"the pass"}', 1500)
        off, on = g["cmds"].splitlines()
        self.assertIn("nothing is being recorded", off); self.assertIn('"ok":true', on)
        self.assertIn("2026-12-25T00:11:40+0900 mark: start of the charge", g["events"])

    def test_a_mark_outlives_the_gadget_switching_itself_off(self):
        """spoken at the charger with the car off, or in the last seconds before the car falls asleep: it is found in the next raw part, with its own time"""
        for plan, when in (("2 drive;300 ready;305 switchoff;365 silent;500 cmd hana.mark {\"text\":\"start of the charge\"}", "00:08:20"),
                           ("2 drive;300 ready;305 switchoff;330 talk1;355 cmd hana.mark {\"text\":\"start of the charge\"};365 silent;368 talk0", "00:06:")):
            with self.subTest(when=when), tempfile.TemporaryDirectory(dir=self.d) as w:
                g = self.plan(plan, 1500, folder=w)
                self.assertGreater(g["powered_off"], 0)
                g = self.plan("2 ready;20 drive", 400, folder=w, KEEP=1, EPOCH=1798124400 + 2460)
                self.assertRegex(g["events"], f"2026-12-25T{when}.*mark: start of the charge")
                self.assertFalse(any("start of the charge" in f.read_text() for f in pathlib.Path(w).glob("fs/q/2*")), "on no row of another trip")

    def test_no_raw_part_is_lost_for_want_of_memory(self):
        """a program is being tried and there is no piece of memory for the compressor, just when a part is full and the trip ends, or Muse asks for everything"""
        g = self.plan("1 drive;300 mem0;318 ready;320 off;345 mem1;600 ready;610 drive", 900)
        first = g["raw"][min(g["raw"])]
        self.assertEqual([n for n, *_ in first], [0, 1]); self.assertGreater(first[-1][2], 325)
        g = self.plan("1 drive;300 mem0;335 cmd hana.sync {};345 mem1", 900)
        parts = g["raw"][min(g["raw"])]
        self.assertTrue(all(b - a < 6 for (_, _, a), (_, b, _) in zip(parts, parts[1:])), parts)

    def test_random_journeys(self):
        """drives, stops, charges, doors, lost links, lost answers, computers in a bad mood, flickering power and orders from Muse in any order. SEEDS=100 for more"""
        for seed in range(1, 8 * int(os.environ.get("SEEDS", "3")) + 1):
            with self.subTest(seed=seed):
                r, t, plan = random.Random(seed), 2.0, [(2.0, "drive")]
                def add(wait, word):
                    nonlocal t
                    t += wait; plan.append((round(t, 2), word))
                while t < 3600:
                    k = r.random()
                    if k < .35: add(r.uniform(30, 900), f"drive {r.randint(31, 300)}")
                    elif k < .5:
                        add(r.uniform(10, 300), "ready")
                        if r.random() < .5: add(r.uniform(5, 60), f"charge {r.randint(300, 1500)}"); add(r.uniform(300, 1500), "ready")
                        add(r.uniform(5, 60), "drive")
                    elif k < .75:
                        add(r.uniform(10, 300), "ready"); add(r.uniform(2, 30), r.choice(["off", "switchoff"])); add(r.uniform(20, 60), "silent")
                        for _ in range(r.randint(0, 2)): add(r.uniform(20, 200), "door"); add(r.uniform(20, 60), "silent")
                        if r.random() < .3: add(r.uniform(5, 100), "link0"); add(r.uniform(1, 60), "link1")
                        add(r.uniform(5, 150), "ready"); add(r.uniform(3, 40), "drive")
                    elif k < .9:
                        for _ in range(r.randint(1, 6)): add(r.uniform(5, 90), "link0"); add(r.choice([.3, 3, 20, 200]), "link1")
                    elif k < .95: add(r.uniform(5, 90), "talk1"); add(r.uniform(5, 60), "talk0")
                    else:
                        for _ in range(r.randint(1, 6)): add(r.uniform(.2, 20), "usb0"); add(r.uniform(.2, 20), "usb1")
                    if r.random() < .3:
                        tx = r.choice(("79B", "797", "740", "742", "784", "743", "752"))
                        k = r.choice(("lose", "shy", "jam", "go", "ill"))
                        add(r.uniform(1, 20), f"{k} {tx}" + {"lose": f" {r.randint(1, 3)}", "shy": f" {r.randint(1, 5)}", "jam": f" {r.randint(200, 6000)}", "ill": f" {r.choice('sb')}"}.get(k, ""))
                        if k == "ill": add(r.uniform(5, 200), f"well {tx}")
                    if r.random() < .25: add(r.uniform(1, 20), "cmd " + r.choice(['hana.car {"action":"codes"}', 'hana.car {"action":"before"}', 'hana.car {"names":"soc,motorTemp,steeringAngle,lat"}', 'hana.record {"items":"temps","interval_s":2,"minutes":5}', 'hana.mark {"text":"here"}', "hana.sync {}"]))
                g = self.plan(";".join(f"{s} {w}" for s, w in plan), t + 120, WATCH=seed % 2)
                self.assertEqual((g["strict_on_the_road"], g["codes_on_the_road"]), (0, 0), self.log[-800:])
                car = link = True; talk = False; since = 2.0; spans = []
                for s, w in [*plan, (t + 120, "off")]:                      # when should there be rows: the car answers, the adapter is there, nobody talks
                    was, w = car and link and not talk, w.split()[0]
                    car = True if w in ("drive", "ready") else False if w in ("off", "silent", "door") else car
                    link, talk = {"link0": False, "link1": True}.get(w, link), {"talk1": True, "talk0": False}.get(w, talk)
                    now = car and link and not talk
                    if was and not now and s - since > 60: spans.append((since + 30, s))
                    if now and not was: since = s
                for a, b in spans: self.assertLess(self.hole(g, a, b), 30, (a, b, plan))
                for trip, parts in g["raw"].items():
                    self.assertEqual([n for n, *_ in parts], list(range(len(parts))), trip)

    def test_long_journey(self):
        """hours on the road with fast charges, stops, talks and lost links: rows every few seconds, every part of the raw record there"""
        hours = float(os.environ.get("HOURS", "4"))
        def look(q):
            rows, last, worst = 0, None, 0
            for f in sorted(q.glob("2*")):
                for l in f.read_text().splitlines():
                    c = l.split(",")
                    if not c[0].startswith("20"): continue
                    t = int(c[0][8:10]) * 86400 + int(c[0][11:13]) * 3600 + int(c[0][14:16]) * 60 + int(c[0][17:19])
                    if last and last[1] == c[1]: worst = max(worst, t - last[0])
                    last, rows = (t, c[1]), rows + 1
            raw = {}
            for n, r in self.raw(q): raw.setdefault(n.split("@")[1][:15], []).append((int(n.split("-")[3][:3]), r[-1][0] if r else 0))
            return rows, worst, raw
        g, (rows, worst, raw) = self.go("trip", keep=look, HOURS=hours)
        if os.environ.get("SHOW"): print(g, "rows", rows, "worst hole", worst, "s; raw", {k: (len(v), round(sum(s for _, s in v))) for k, v in raw.items()})
        self.assertEqual((g["strict_on_the_road"], g["powered_off"]), (0, 0), g)
        self.assertGreater(rows, hours * 3600 / 10 * 0.8, "rows of the drive")
        self.assertLess(worst, 90, "the longest hole inside a trip, s (a talk of 35 s and a lost link can meet)")
        for trip, parts in raw.items(): self.assertEqual([n for n, _ in parts], list(range(len(parts))), f"no part of {trip} is missing")
        laps = -(-(hours * 3600 - 6000) // 7640)                # the scene begins a lap (road, charger, a stop with the car off) as long as there is time for most of it
        self.assertGreater(sum(s for p in raw.values() for _, s in p), laps * 7290 * 0.9, "seconds in the raw record: the road and the charger")

    def test_an_alert_on_an_engine_costs_an_electric_car_nothing(self):
        """every new gadget has alerts on hot coolant and on little fuel. In a car without an engine there is nothing to read for them, and the values on the page are read as often as without them"""
        def read(more):
            g = self.plan(f"0 ready;{more}20 drive 60;20 page cells,v12,outside", 400, LOOP=1)
            return sum(t > 60 and (tx, req) == ("79B", "2102") for t, tx, req in g["asked"])
        self.assertEqual(read(""), read('5 cmd hana.alert {"remove":"coolant"};6 cmd hana.alert {"remove":"fuel"};'))

    def test_chaos(self):
        for seed in range(1, int(os.environ.get("SEEDS", "3")) + 1):
            with self.subTest(seed):
                g = self.go("chaos", SEED=seed)
                self.assertGreater(g["strict"], 40)
                self.assertEqual((g["strict_on_the_road"], g["codes_on_the_road"]), (0, 0), self.log[-1500:])


@unittest.skipUnless((JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Link(Gadget):
    """the same car, but with the gadget's real link to the adapter (hana_ble.c) on a stand-in for the radio (test/car/radio)"""
    SIM, PARTS = "radio/radio.c", Gadget.PARTS + " ble"
    BREAKS = "300 link0;306 link1;330 link0;336 link1;360 link0;366 link1;390 link0;396 link1"       # four short links, as on the morning of 26 December 2026

    def play(self, plan, seconds, **env):
        """self.plan, and [(second, interval in ms, what)] of the radio"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.plan(plan, seconds, folder=w, **env)
            g["paces"] = [(float(a), float(b), c) for a, b, c in (l.split(" ", 2) for l in (pathlib.Path(w) / "paces.txt").read_text().splitlines())]
            return g

    def at(self, g, second): return [v for t, v, w in g["paces"] if t <= second and w in ("connected", "updated", "gone")][-1]

    def test_a_drive_and_a_talk(self):
        g = self.play("2 ready;30 drive;500 talk1;520 think;540 talk1;560 talk0", 800)
        self.assertEqual([self.at(g, s) for s in (490, 519, 535, 559, 600)], [15, 500, 15, 500, 15], "every 15 ms; twice a second under a voice; as always while Muse thinks")
        self.assertLess(self.hole(g, 40, 500), 15); self.assertLess(self.hole(g, 565, 790), 15)
        self.assertGreater(len(g["asked"]), 2000)

    def test_another_adapter(self):
        """a new adapter: without being told, the gadget looks for the old one for ever. hana.configure {"adapter": "forget"} makes it forget that one thing. Settings, records and the numbers of the car stay"""
        plan = '2 ready;60 drive;200 cmd hana.configure {"brightness":33};300 link0;300 adapter B;310 link1;'
        g = self.play(plan, 700)
        self.assertLess(max(s for s, _ in g["rows"]), 310, "it doesn't take a stranger's adapter by itself")
        g = self.play(plan + '500 cmd hana.configure {"adapter":"forget"};640 cmd hana.sync {};650 cmd hana.status {}', 700, WATCH=1)
        answer, _, status = (json.loads(l.split(" => ", 1)[1])["payload"] for l in g["cmds"].splitlines()[1:])
        self.assertRegex(answer["adapter"], "^forgotten"); self.assertNotIn("adapter", status)
        self.assertEqual(status["settings"]["brightness"], 33)
        self.assertLess(self.hole(g, 520, 690), 15, "the new one is found and read within twenty seconds")
        self.assertGreater(len({(tx, req) for s, tx, req in g["asked"] if s > 540}), 100, "and nothing has to be learnt again on the road")
        self.assertIn("adapter has been forgotten", g["events"])
        for wrong in ('{"adapter":"B"}', '{"adapter":true}'):
            g = self.play(f"2 ready;60 drive;100 cmd hana.configure {wrong}", 200)
            self.assertIn("forget", json.loads(g["cmds"].split(" => ", 1)[1])["error"]["message"])
            self.assertLess(self.hole(g, 70, 190), 10)
        g = self.play('2 ready;60 drive;100 loop 5 hana.configure {"adapter":"forget"}', 300)
        self.assertLess(self.hole(g, 70, 290), 10, "a program on the gadget can't do that")

    def test_a_question_that_waits_for_the_radio(self):
        """while a long recording goes to the phone there may be no buffer for seconds. A question to the brakes doesn't wait there until the driver has left"""
        g = self.play('2 ready;199 jam 740 3000;199 go 740;200 cmd hana.car {"action":"codes"}', 330)
        self.assertGreater(max(v for _, v in g["how"]), 30)
        self.assertEqual(self.after_p(g), []); self.assertIn("left P", g["cmds"])
        g = self.play('2 ready;199 jam 740 3000;200 cmd hana.car {"action":"codes"}', 330)
        self.assertEqual(sum((tx, req) == ("740", "1902FF") for _, tx, req in g["asked"]), 1, "it stands: asked a little later")

    def test_three_short_links_and_the_way_back(self):
        """half speed for ten minutes, not for the rest of the day; and when the fast pace has worked for half an hour, the next bad morning costs ten minutes again, not twenty, forty and more"""
        g = self.play("2 ready;30 drive;" + self.BREAKS + ";" + ";".join(f"{float(p.split()[0]) + 3600:.0f} {p.split()[1]}" for p in self.BREAKS.split(";")), 5400)
        for base in (0, 3600):
            self.assertEqual([self.at(g, base + s) for s in (500, 950, 1100)], [50, 50, 15], g["paces"][-20:])

    def test_an_adapter_that_refuses_the_fast_pace(self):
        """it takes the fast pace when it is connected with it, but not a change to it: asked twice in ten minutes, not once a second for ever, and every voice still gets its quiet link"""
        g = self.play("2 ready;30 drive;" + self.BREAKS + ";1500 talk1;1530 talk0;1700 talk1;1730 talk0", 2400, REFUSE_BELOW=12)
        self.assertLessEqual(sum(w == "asked" and v == 15 for t, v, w in g["paces"]), 6)
        self.assertEqual([self.at(g, s) for s in (1490, 1525, 1600, 1725, 1800)], [50, 500, 50, 500, 50])
        self.assertIn("refuses the fast pace", g["events"])

    def test_an_adapter_that_refuses_to_rest(self):
        g = self.play("2 ready;30 drive;300 talk1;330 talk0;500 talk1;530 talk0", 700, REFUSE_ABOVE=100)
        self.assertEqual([self.at(g, s) for s in (290, 325, 400, 525, 600)], [15, 100, 15, 100, 15], "the longest one it takes")

    def test_a_link_lost_in_the_middle_of_a_talk(self):
        """it breaks while the driver asks, and the adapter is in reach again a second later. Muse thinks for a minute: the link must not wait for the end of the talk"""
        for ask in ('cmd hana.car {"action":"codes"}', 'cmd hana.car {"names":"motorTemp, soc"}', ""):
            with self.subTest(ask=ask or "nobody wants anything: the drive is recorded"):
                g = self.play("2 ready;300 talk1;306 link0;312 think;313 link1" + (f";314 {ask}" if ask else "") + ";372 talk0", 600)
                self.assertLess(min(t for t, v, w in g["paces"] if w == "connected" and t > 313), 335)
                if ask:
                    a, z, rest = g["cmds"].splitlines()[0].split(" ", 2)
                    self.assertLess(int(z) - int(a), 25000, rest[:300]); self.assertNotIn("isn't connected", rest)
        g = self.play("2 ready;100 link0;400 talk1;406 think;460 talk1;470 talk0", 600)
        self.assertEqual([t for t, v, w in g["paces"] if w == "looks for it" and 401 < t < 470], [], "an adapter that has long been away is not searched for under a voice that may begin any moment")


@unittest.skipUnless((JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Muse(Gadget):
    """the same car, with the code that really sends to Muse (hana_sync.c) and a folder in the place of Muse's computer (test/car/muse)"""
    SIM, PARTS = "muse/muse.c", Gadget.PARTS + " sync"

    @classmethod
    def more(cls):
        """the manuals, as the firmware carries them"""
        out = []
        for f in ("README_vm.md", "PROGRAMS.md", "CAR.md", "NEWCAR.md", "ICONS.md", "HARDWARE.md", "standard.js", "hanadata.py", "hanacar.py"):
            (cls.d / f).write_bytes(pack.pack((HANA / f).read_bytes()))
            subprocess.run(["ld", "-r", "-b", "binary", "-o", f + ".o", f], cwd=cls.d, check=True)
            out.append(cls.d / (f + ".o"))
        return out

    def test_the_drivers_own_file_stays(self):
        """two files with the same id: the driver's own, with names worked out in two sittings, and a stranger's saved under another name. The gadget runs one of them, but it never writes a loaded file back"""
        base = (HANA / "cars/standard-obd.car.tsv").read_text().replace("car\tstandard-obd\tAny car with standard OBD\tother", "car\tdaihatsu-tanto-2018\tDaihatsu Tanto (2018)\tpetrol")
        mine, stranger = base + "sig\tslidingDoor\t7E0\t2101\t4\tbit3\t1\t0\t\t1\t0\t\t\t2\tfound by the driver\t\n", base + "# somebody else's\n"
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            cars = w / "workspace/hana-log/cars"
            load = lambda f: 'cmd hana.car {"action":"load","text":"workspace/hana-log/cars/%s"}' % f
            def day(n, plan, seconds=200): return self.plan(plan, seconds, folder=w, LOOP=1, EPOCH=1798124400 + n * 86400, **({"KEEP": 1} if n else {}))
            day(0, "0 ready;2 cmd hana.status {}")
            self.assertEqual({p.name for p in cars.iterdir()}, {"standard-obd.car.tsv", "nissan-leaf-ze1.car.tsv"}, "the built-in ones are there for hanadata.py")
            (cars / "daihatsu-tanto-2018.car.tsv").write_text(mine); (cars / "gallery-17.car.tsv").write_text(stranger)
            g = day(1, f"0 ready;20 {load('gallery-17.car.tsv')};50 cmd hana.car {{}};80 {load('daihatsu-tanto-2018.car.tsv')};150 cmd hana.car {{\"action\":\"back\"}}", 300)
            self.assertNotIn('"error"', g["cmds"])
            self.assertIn('"hanadata_reads_the_record_with":"cars/daihatsu-tanto-2018.car.tsv"', g["cmds"], "by the id, not by the name of the file that was loaded")
            self.assertEqual((cars / "daihatsu-tanto-2018.car.tsv").read_text(), mine)
            self.assertNotIn("daihatsu", (w / "uploads.txt").read_text())
            (cars / "daihatsu-tanto-2018.car.tsv").unlink()                                          # a new workspace: without the file nobody could read the record
            day(2, "0 ready")
            self.assertEqual((cars / "daihatsu-tanto-2018.car.tsv").read_text(), stranger)

    def test_muse_hears_of_a_new_car(self):
        """the announcement of a car met for the first time comes into the person's chat once, whatever happens on the way: the phone sleeps, the car is switched off again, an alert has something to say, too. The screen
        has said it by then, and doesn't repeat it. While the car rolls nothing of the kind is sent"""
        sys.path.insert(0, str(HERE)); import othercar
        othercar.write(self.d / "petrol.txt", othercar.Car(1, "petrol"), othercar.Journey(1500, 1, "petrol"))
        def day(w, n, plan, seconds):
            for f in ("chat.txt", "said.txt", "asked.txt"): (w / f).unlink(missing_ok=True)
            g = self.plan("0 watchsaid;" + plan, seconds, folder=w, car="petrol", FOUND="", LOOP=0, **({"KEEP": 1, "EPOCH": 1798124400 + n * 40000} if n else {}))
            read = lambda f: [(int(l.split(" ", 1)[0]) / 1000, l.split(" ", 1)[1]) for l in (w / f).read_text().splitlines()] if (w / f).exists() else []
            speed = lambda t: min(v for (s, *_), (_, v) in zip(g["asked"], g["how"]) if t - 6 < s <= t)              # as far as the gadget can know: it looks every four seconds
            return read("chat.txt"), [x for x in read("said.txt") if x[1] != "taken back"], speed
        NEW = "in a car it hasn't met before"
        for what, days in {"all is well": ("0 drive 0",), "the phone sleeps for twelve minutes": ("0 way 0;0 drive 0;60 stand P;720 way 1",), "the way opens while it drives": ("0 way 0;0 drive 0;200 way 1",),
                           "the car is switched off again": ("0 way 0;0 drive 0;60 off", "0 drive 0"), "not on the first day": ("0 way 0;0 drive 0", "0 way 0;0 drive 0", "0 drive 0"),
                           "an alert, too": ('0 way 0;0 cmd hana.alert {"value":"rpm","above":500,"ask_muse":true};0 drive 0;30 way 1;50 stand P',)}.items():
            with self.subTest(what), tempfile.TemporaryDirectory(dir=self.d) as w:
                w = pathlib.Path(w)
                chat, said = [], []
                for n, plan in enumerate((*days, "0 drive 0")):
                    c, s, speed = day(w, n, plan, 100 if plan.endswith("off") else 1000)
                    for t, x in c:
                        if NEW in x: self.assertEqual(speed(t), 0, f"at {t} s")
                    chat += [x for _, x in c]; said += s
                self.assertEqual((sum(NEW in x for x in chat), len(said)), (1, 1), (chat, said))
                if "alert" in what: self.assertTrue(any("Revs" in x for x in chat), "and the alert isn't lost for it")
        with tempfile.TemporaryDirectory(dir=self.d) as w:                    # taken, as far as anybody can tell, but never answered: not again and again
            self.assertEqual(len(day(pathlib.Path(w), 0, "0 way 2;0 drive 0;60 stand P", 900)[0]), 3); self.assertEqual(day(pathlib.Path(w), 1, "0 drive 0", 200)[:2], ([], []))

    def test_no_memory_for_a_manual(self):
        """a large manual needs 120 KB in one piece to be unpacked. As long as there is none, everything else goes on being sent, and the manual comes later, without a new start"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            self.plan("0 ready;600 mem1", 700, folder=w, LOOP=1, SHORT=60000)
            sent = [l.split() for l in (w / "uploads.txt").read_text().splitlines()]
            when = lambda x: next((int(l[0]) for l in sent if any(x in y for y in l)), 9999)
            self.assertLess(when("latest.json"), 100); self.assertLess(when("README.md"), 100)
            for x in ("hanadata.py", "hanacar.py", "CAR.md"): self.assertTrue(600 <= when("hana-log/" + x) < 700, (x, when("hana-log/" + x)))

    def test_muses_folder_was_deleted(self):
        """the README tells people to do that when they want to be rid of their drives. Whoever goes on using the gadget: Muse needs the manuals again. Not more than once a day, whatever Muse's computer says"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w); folder = w / "workspace/hana-log"
            def start(n, delete=True):
                if delete and folder.exists(): shutil.rmtree(folder)
                (w / "uploads.txt").unlink(missing_ok=True)
                self.plan("0 ready", 200, folder=w, LOOP=1, EPOCH=1798124400 + n, **({"KEEP": 1} if n else {}))
                return {f for f in ("README.md", "PROGRAMS.md", "CAR.md", "NEWCAR.md", "ICONS.md", "HARDWARE.md", "screens/standard.js", "hanadata.py", "hanacar.py", "cars/standard-obd.car.tsv") if (folder / f).exists()}, (w / "uploads.txt").read_text()
            everything, _ = start(0); self.assertEqual(len(everything), 10)
            self.assertNotIn("PROGRAMS.md", start(1000, delete=False)[1], "nothing twice while it is there")
            self.assertEqual(start(2000)[0], everything); self.assertEqual(start(3000)[0], set()); self.assertEqual(start(90000)[0], everything)

    def test_the_built_in_files_are_kept_up_to_date(self):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            self.plan("0 ready;20 drive", 120, folder=w, LOOP=1)
            f = w / "workspace/hana-log/cars/nissan-leaf-ze1.car.tsv"
            self.assertEqual(f.read_bytes(), (HANA / "cars/nissan-leaf-ze1.car.tsv").read_bytes())
            self.assertIn("motorTemp", (w / "workspace/hana-log/CAR.md").read_text())
            self.assertTrue((w / "workspace/hana-log/latest.json").exists())


def l_ok(x):
    try: float(x); return True
    except ValueError: return False


if __name__ == "__main__":
    unittest.main()
