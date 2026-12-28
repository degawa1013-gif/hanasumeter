#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Other cars than the Leaf, and car files from strangers: the real reading code in simulated cars (test/car/). Everything a file, a page or a careless driver must not be able to do is tried here.
The cars are invented (test/othercar.py); the Leaf of test_car.py is one of them, with a loaded file instead of the built-in one. Needs what test_car.py needs."""
import datetime, json, os, pathlib, random, re, shutil, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import othercar, test_car

HANA, CAR, JSON = test_car.HANA, test_car.CAR, test_car.JSON
CARS = HANA / "cars"
ZE1, STANDARD = (CARS / "nissan-leaf-ze1.car.tsv").read_text(), (CARS / "standard-obd.car.tsv").read_text()
PRIVATE = re.compile(r"21(81|83|84|90)|22F[1-35-79A-F]..|22F802|09..|0[2-9]..|1[0134].*|2[37AEF].*|3...")
READ = re.compile(r"01[0-9A-F]{2}|21[0-9A-F]{2}|22[0-9A-F]{4}|1902FF|03|07")
CODES = {"1902FF", "03", "07"}
GUARDED = {"740", "742", "70E", "79D", "7B0", "7D1", "730"}      # brakes, steering, shifter
HEAD = "".join(re.findall(r'"([^"]*)"', (HANA / "include/hana_csv.h").read_text().split("#define HANA_CSV_HEADER")[1].split("/*")[0])).replace("\\n", "").split(",")
NEVER = {"752", "707", "70C", "746", "750", "780", "788"}            # airbag, cameras, telematics, gateways: only their trouble codes, and only where the built-in Leaf file names them


def file_for(car, make="daihatsu", ident=None, extra="", kind=None):
    """a first file for an invented car: the standard numbers and where its computers are"""
    t = STANDARD.replace("car\tstandard-obd\tAny car with standard OBD\tother", f"car\t{ident or make + '-sample'}\tInvented car\t{kind or car.kind}").replace("ecu\tENGINE\t7E0\t7E8\tfree\t5\t0100-01E0\tengine\n", car.ecus())
    if not car.standard: t = "".join(l + "\n" for l in t.splitlines() if not l.startswith(("num\t7E0", "sig\t", "role\t", "codes\t")))
    return t + extra


def first_file(car, make="daihatsu"):
    """the first file for an electric car as `hanadata.py car new` wrote it in 0.6.0: with the engine's computer and the official numbers, although hardly any such car has them. Of the others, for a make whose
    addresses aren't known, only the one that is harmless in every make"""
    engine, others = "ecu\tENGINE\t7E0\t7E8\tfree\t5\t0100-01E0\tengine\n", [l for l in car.ecus(make).splitlines(True) if make == "daihatsu" or "\t7E2\t" in l]
    return STANDARD.replace("car\tstandard-obd\tAny car with standard OBD\tother", f"car\t{make}-sample\tInvented car\t{car.kind}").replace(
        engine, engine.replace("01E0", "01E0 2100-2160") + "ecu\tTRANS\t7E1\t7E9\tfree\t5\t2100-2160\ttransmission control\n" + "".join(others))


@unittest.skipUnless((JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class OtherCars(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.d = pathlib.Path(cls.tmp.name)
        subprocess.run(["gcc", "-std=gnu17", "-g", "-O1", "-w", "-DCONFIG_MUSE_GADGET_BLE_STANDALONE=1", '-DROOT="fs"', f"-I{CAR}", f"-I{CAR/'stub'}", f"-I{HANA/'include'}", f"-I{JSON}",
                        "-Wl,--wrap=time", "-Wl,--wrap=settimeofday", "-Wl,--wrap=fsync", CAR / "sim.c", CAR / "scenes.c",
                        *[HANA / f"hana_{n}.c" for n in "main collect garage pack all hill nmea gps elm raw decode csv rules trend store".split()], JSON / "cJSON.c", "-lz", "-lm", "-o", cls.d / "car"], check=True)
        test_car.car(cls.d / "leaf.txt")
        cls.cars, cls.official = {}, {}                          # official: does this car give its speed by the standard? If not, the motion sensor has to tell when it starts, which takes 0.2 s
        for kind, seconds in (("petrol", 1500), ("hybrid", 900), ("electric", 900)):
            c = othercar.Car(1, kind)
            othercar.write(cls.d / f"{kind}.txt", c, othercar.Journey(seconds, 1, kind))
            cls.cars[kind] = c

    def file(self, text, name="x"):
        p = self.d / f"{name}.car.tsv"
        p.write_bytes(text if isinstance(text, bytes) else text.encode())
        return p

    def go(self, car, plan, seconds, folder=None, look=None, **env):
        """plays a journey. asked: [(second, computer, request, gear, km/h)]; cmds: {second: answer}, took: {second: how long it took}; events: what the gadget has noted"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(folder or w)
            for n in ("asked.txt", "cmds.txt", "park.txt", "said.txt", "muse.txt"): (w / n).unlink(missing_ok=True)      # KEEP=1: of the day before
            r = subprocess.run([self.d / "car", self.d / f"{car}.txt", "plan"], cwd=w, capture_output=True, text=True, timeout=600,
                               env={**os.environ, "TZ": "JST-9", "PLAN": plan, "HOURS": str((seconds - 60) / 3600), "LOOP": "0", "FOUND": "leaf" if car == "leaf" else "", **{k: str(v) for k, v in env.items()}})
            self.assertEqual(r.returncode, 0, r.stderr[-1500:])
            asked = [(int(a) / 1000, tx, req, gear, float(v)) for a, tx, req, gear, v in (l.split() for l in (w / "asked.txt").read_text().splitlines())]
            cmds, took = {}, {}
            for l in (w / "cmds.txt").read_text().splitlines() if (w / "cmds.txt").exists() else ():
                a, z, rest = l.split(" ", 2)
                cmds[round(int(a) / 1000)] = json.loads(rest.split(" => ", 1)[1])
                took[round(int(a) / 1000)] = (int(z) - int(a)) / 1000
            shown = [(int(l.split(" ", 1)[0]) / 1000, l.split(" ", 1)[1]) for l in (w / "park.txt").read_text().splitlines()] if (w / "park.txt").exists() else []      # watchpark: when the driver was asked, and under which name
            said = [(int(l.split(" ", 1)[0]) / 1000, l.split(" ", 1)[1]) for l in (w / "said.txt").read_text().splitlines()] if (w / "said.txt").exists() else []         # watchsaid: what the gadget itself wrote on the screen, and in "taken" when it took it back
            said, taken = [x for x in said if x[1] != "taken back"], [t for t, x in said if x == "taken back"]
            muse = [(int(l.split(" ", 1)[0]) / 1000, l.split(" ", 1)[1]) for l in (w / "muse.txt").read_text().splitlines()] if (w / "muse.txt").exists() else []         # what Muse was told by itself
            raw = "".join(test_car.text(f) for f in sorted((w / "fs/q").glob("log-raw*")))
            g = dict(json.loads(r.stdout.splitlines()[-1]), asked=asked, cmds=cmds, took=took, shown=shown, said=said, taken=taken, muse=muse, raw=raw, events=[l for l in raw.splitlines() if l.startswith("# event")], log=r.stderr, rows=[l for f in sorted((w / "fs/q").glob("2*")) for l in f.read_text().splitlines() if l.startswith("20")])
            if look: g["look"] = look(w)
        if car not in self.official: self.official[car] = bool(re.search(r"^\S+ (7E0|18DA10F1) 010D ", (self.d / f"{car}.txt").read_text(), re.M))
        self.decent(asked, "load" in plan or "KEEP" in env, lat=env.get("LAT", 60) if self.official[car] else max(env.get("LAT", 60), 200))
        return g

    def decent(self, asked, by_hand, never=NEVER, guarded=GUARDED, lat=60):
        """what holds in every car, with every file, whatever anybody does. by_hand: the lever of such a car can't be read, so a driver may say "parked" with D in, at a red light. But it stands. (The car is asked for that
        right before. A question goes out at most half a second after that, and the look itself was lat ms old: in between it can begin to roll, here with 2.2 m/s2)"""
        rolled = began = -99
        soon = 0.5 + lat / 1000
        for t, tx, req, gear, v in asked:
            if v: began = t if t - rolled > 2.5 else began; rolled = t
            self.assertRegex(req, f"^({READ.pattern})$", f"{t}: {tx} {req}")
            self.assertNotRegex(req, f"^({PRIVATE.pattern})$", f"{t}: {tx} {req}")
            if req in ("03", "07"): self.assertTrue(tx == "18DA10F1" or "7E0" <= tx <= "7E7", f"{t}: {tx} {req}: the law's way only at the law's addresses")
            if req not in CODES or by_hand: self.assertNotIn(tx, never, f"{t}: {tx} {req}")
            if tx in guarded or tx in ("18DA28F1", "18DA2BF1", "18DA30F1", "18DA0BF1") or req in CODES: self.assertTrue(v == 0 and (gear == "P" or by_hand) and t - rolled > (2.5 if by_hand else 0) or by_hand and v <= soon * 8 and t - began < soon, f"{t}: {tx} {req} in {gear} at {v} km/h")

    def on_the_road(self, asked, late=1.0):
        """{(computer, request)} asked while it moved, the first second after the lever left P apart"""
        out, left = set(), None
        for t, tx, req, gear, v in asked:
            if gear == "P" and v == 0: left = None; continue
            left = left or t
            if t - left > late: out.add((tx, req))
        return out

    # ---- a car nobody has told the gadget about ----

    def test_petrol_car_by_itself(self):
        """a fresh gadget in a petrol car: it finds the standard numbers alone, asks only what the car's lists name, and records on the road"""
        g = self.go("petrol", "0 drive 0;400 cmd hana.car {};410 cmd hana.status {};420 cmd hana.car {\"names\":\"speed,rpm,coolantTemp,fuelLevel,soc,motorTemp\"}", 600)
        self.assertEqual(g["cmds"][400]["car"]["id"], "standard-obd")
        self.assertIn("chosen by the gadget itself", g["cmds"][400]["car"]["file"])
        listed = {f"01{p:02X}" for p in self.cars["petrol"].standards(othercar.Journey(20, 1, "petrol").q, 0)}
        asked = {req for t, tx, req, *_ in g["asked"] if tx == "7E0"}
        self.assertLessEqual(asked, listed, "only what the car's own lists name")
        self.assertGreater(len(asked), 18)
        self.assertEqual({tx for _, tx, *_ in g["asked"]}, {"7E0"}, "a car that answers the official numbers is never asked anything meant for another car")
        self.assertGreater(len(g["rows"]), 100)
        self.assertRegex(g["raw"], r'"car":"standard-obd"')
        v = g["cmds"][420]["values"]
        self.assertGreater(v["rpm (rpm)"], 500); self.assertGreater(v["coolantTemp (°C)"], 40)
        self.assertIn("doesn't have it", str(v["motorTemp"]))
        self.assertEqual(g["touched"], 0, "nothing in it needs the driver")

    def test_the_leaf_stays_a_leaf(self):
        g = self.go("leaf", "0 ready;60 drive 60;400 cmd hana.car {}", 500, LOOP=1)
        self.assertEqual(g["cmds"][400]["car"]["id"], "nissan-leaf-ze1")
        self.assertNotIn("7E0", {tx for _, tx, *_ in g["asked"]})
        g = self.go("leaf", "0 silent;300 cmd hana.car {}", 400, LOOP=1)                     # beside its sleeping Leaf: it may ask twice whether this is another car, no more
        self.assertLess(len(g["asked"]), 50)                                                  # 24 before there were other cars, 40 before it looked once more (test_evening.py: a socket that has power before the computers wake up)

    def test_a_new_gadget_finds_out(self):
        """a new gadget knows no car. It begins with the official numbers, which any car may be asked, and finds one that is built in by the one question it is known by"""
        g = self.go("leaf", "0 ready;60 drive 60;400 cmd hana.car {}", 500, LOOP=1, FOUND="")
        self.assertEqual(g["cmds"][400]["car"]["id"], "nissan-leaf-ze1"); self.assertIn("chosen by the gadget itself", g["cmds"][400]["car"]["file"])
        known = next(t for t, tx, req, *_ in g["asked"] if tx == "79B"); before = {(tx, req) for t, tx, req, *_ in g["asked"] if t < known}
        self.assertLessEqual(before, {("7E0", "0100"), ("18DA10F1", "0100"), ("7DF", "0100")}, "nothing but the official question"); self.assertLess(known, 60)
        self.assertGreater(len(g["rows"]), 60)
        g = self.go("leaf", "0 silent;300 cmd hana.car {}", 400, LOOP=1, FOUND="")            # beside a car that sleeps
        self.assertLess(len(g["asked"]), 50); self.assertEqual(g["cmds"][300]["car"]["id"], "standard-obd")

    def test_a_car_nobody_has_a_file_for(self):
        """most electric cars give no official numbers. From outside such a car looks like one that is switched off: the gadget says once that it may be either, and what to do, to the driver and to Muse"""
        name, c = self.parked_electric(6, 900); self.assertFalse(c.standard)
        g = self.go(name, "0 watchsaid;1 zone 540;10 cmd hana.car {};100 cmd hana.car {};110 cmd hana.status {};800 cmd hana.car {}", 860)
        self.assertNotIn("next", g["cmds"][10]); self.assertIn("make, model and year", g["cmds"][100]["next"]); self.assertIn("hana.car", g["cmds"][110]["payload"]["next"]); self.assertIn("next", g["cmds"][800])
        self.assertEqual(len(g["said"]), 1, g["said"]); self.assertLess(g["said"][0][0], 90); self.assertEqual(g["said"][0][1], "車が答えない / ON なら、まだ知らない車。Muse に車種を話して")
        self.assertLessEqual({(tx, req) for _, tx, req, *_ in g["asked"]}, {("7E0", "0100"), ("18DA10F1", "0100"), ("79B", "2101")}, "nothing is tried out"); self.assertLess(len(g["asked"]), 60)
        self.assertEqual([w for _, w in self.go(name, "0 watchsaid", 100)["said"]], ["No answer from the car / Is it on? Then I don't know it yet. Tell Muse its make and model"])
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.assertEqual([len(self.go(name, "0 watchsaid;200 cmd hana.car {}", 260, folder=w, FOUND="", KEEP=int(day > 0), EPOCH=1798124400 + 90000 * day)["said"]) for day in range(4)], [1, 1, 0, 0], "not every morning")
        g = self.go(name, "0 watchsaid;300 cmd hana.car {}", 400, USB=0)                                 # on its own battery: nothing says that the car might be on
        self.assertEqual(g["said"], [])
        for car, plan in (("petrol", "0 drive 0"), ("leaf", "0 ready")):                                # and a car that answers is never met with that
            g = self.go(car, plan + ";0 watchsaid;200 cmd hana.car {}", 300, FOUND="", LOOP=1); self.assertEqual(g["said"], [], car); self.assertNotIn("next", g["cmds"][200], car)

    def test_what_an_engine_tells(self):
        """coolant, oil and fuel are values of the gadget itself, as charge and power are in an electric car: in the answer to Muse, in the record, for alerts. An alert on the coolant doesn't wait for the round of the minute"""
        g = self.go("petrol", '0 drive 0;30 cmd hana.alert {"value":"coolant","above":50,"say":"warm"};400 cmd hana.status {}', 420, FOUND="")
        v = g["cmds"][400]["payload"]["last_values"]; self.assertGreater(v["coolant_c"], 80); self.assertGreater(v["fuel_pct"], 50); self.assertNotIn("oil_c", v, "this engine doesn't give it")
        self.assertEqual([(a["value"], a.get("above", a.get("below"))) for a in g["cmds"][400]["payload"]["alerts"]], [("soc", 20), ("temp", 45), ("v12", 12), ("coolant", 50), ("fuel", 10)])
        rows = [dict(zip(HEAD, l.split(","))) for l in g["rows"]]; self.assertTrue(all(len(l.split(",")) == len(HEAD) for l in g["rows"]))
        warm = [(int(r["t_s"]), float(r["coolant_c"])) for r in rows if r["coolant_c"]]; self.assertGreater(len(warm), 20); self.assertLess(max(b[0] - a[0] for a, b in zip(warm, warm[1:])), 25)
        note = next(r for r in rows if "Alert" in r["note"]); self.assertIn("Coolant", note["note"]); self.assertLess(float(note["coolant_c"]), 56, "soon after it has passed 50")

    def test_an_alert_on_what_this_car_has_not(self):
        g = self.go("petrol", '0 drive 0;60 cmd hana.alert {"value":"temp","above":40};70 cmd hana.alert {"value":"soc","below":30};80 cmd hana.alert {"value":"coolant","above":100};90 cmd hana.status {}', 120, FOUND="")
        self.assertIn("this car doesn't give that value", json.dumps(g["cmds"][60])); self.assertIn("this car doesn't give that value", json.dumps(g["cmds"][70]), "its file names the charge, for hybrids; its own list doesn't"); self.assertTrue(g["cmds"][80]["ok"])
        self.assertEqual({a["value"]: a.get("not_in_this_car", False) for a in g["cmds"][90]["payload"]["alerts"]}, {"soc": True, "temp": True, "v12": False, "coolant": False, "fuel": False})

    def test_what_counts_as_driving(self):
        """a car whose lever can't be read: until it has moved for the first time it is parked, then two minutes of standing make it so; a red light doesn't"""
        def way(plan, seconds): return [(r[3], float(r[8] or 0) > 0) for r in (l.split(",") for l in self.go("petrol", plan, seconds, FOUND="")["rows"])]
        l = way("0 drive 0", 420); first = next(i for i, (_, moves) in enumerate(l) if moves)                  # a minute and a half in P, then the drive with its red lights
        self.assertGreater(first, 5); self.assertEqual({s for s, _ in l[:first]}, {"stopped"}); self.assertEqual({s for s, _ in l[first:]}, {"driving"}); self.assertIn(("driving", False), l)
        l = way("0 drive 1300", 420); last = max(i for i, (_, moves) in enumerate(l) if moves)                 # the end of a drive
        self.assertEqual(l[-1], ("stopped", False)); self.assertGreater(sum(s == "driving" for s, _ in l[last + 1:]), 20)

    def test_the_first_meeting(self):
        """a car without a file of its own, met for the first time: Muse is told once, and asks its driver. When everything has been asked, it stands and the phone is there; never on the road, never twice, not in a car that has a file"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.go("petrol", "0 watchsaid;0 zone 540;0 phone 1;0 drive 0", 200, folder=w, FOUND="")
            self.assertEqual((len(g["muse"]), len(g["said"])), (1, 1), (g["muse"], g["said"])); at, t = g["muse"][0]; self.assertLess(at, 60); n = int(re.search("、(\\d+) 個の値（車速、", t)[1]); self.assertGreater(n, 8)
            self.assertIn("NEWCAR.md", t); self.assertIn("メーカーと車種と年式を聞いて", t); self.assertEqual(g["said"][0][1], f"はじめての車 / 値が {n} 個読める。Muse に車種を話すと増やせる")
            day = 1798124400
            g = self.go("petrol", "0 watchsaid;0 phone 1;0 drive 0", 200, folder=w, KEEP=1, EPOCH=day + 9000); self.assertEqual((g["muse"], g["said"]), ([], []), "not again after a night")
            g = self.go("leaf", "0 watchsaid;0 phone 1;0 odo 40900;0 ready", 300, folder=w, KEEP=1, EPOCH=day + 20000, LOOP=1); self.assertEqual((g["muse"], g["said"]), ([], []), "its file is built in")
            g = self.go("petrol", "0 watchsaid;0 phone 1;0 drive 0", 200, folder=w, KEEP=1, EPOCH=day + 30000); self.assertEqual((g["muse"], g["said"]), ([], []), "nor when it comes back from another car")
        g = self.go("petrol", "0 watchsaid;0 phone 1;0 drive 200", 400, FOUND=""); self.assertEqual(len(g["muse"]), 1)      # on the road first: only when it stands
        self.assertGreater(g["muse"][0][0], 195); self.assertRegex(g["muse"][0][1], r"^Automatic notice from Hanasumeter.* record \d+ values .*\(vehicle speed, .*Ask me for make, model and year"); self.assertRegex(g["said"][0][1], r"^A new car / \d+ values so far\. Tell Muse make and model: there may be more$")
        g = self.go("petrol", "0 watchsaid;0 drive 0;120 phone 1", 200, FOUND=""); self.assertEqual(len(g["muse"]), 1); self.assertGreater(g["muse"][0][0], 119, "and when the phone is there")
        g = self.go("petrol", "0 watchsaid;0 drive 0", 200, FOUND=""); self.assertEqual((g["muse"], g["said"]), ([], []))
        with tempfile.TemporaryDirectory(dir=self.d) as w:                                                # cars that differ in one official list: two take turns, then one that looks different every day
            cars = [f"0 watchsaid;0 phone 1;0 set 7E0 0140 4140460{k:X}0010;0 drive 0" for k in range(12)]
            told = [len(self.go("petrol", cars[k], 60, folder=w, **({"KEEP": 1, "EPOCH": 1798124400 + n * 40000} if n else {}))["muse"]) for n, k in enumerate((0, 1, 0, 1, 0, 2, 3, 4, 5, 6, 7, 7, 8))]
            self.assertEqual(told, [1, 1, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 1], "each once, but not a new car every day for ever")

    def test_the_engine_is_started_in_the_middle(self):
        """the gadget has just begun to ask for the first time ever, and the driver starts the engine: its computer has no power for two or three seconds. What was asked then isn't missing for ever, no announcement comes
        before everything has been asked, and the number it names is right"""
        names = [(l.split("\t")[2] + ":" + l.split("\t")[3]) for l in STANDARD.splitlines() if l.startswith("sig\t")]
        for at, dark in ((7.4, 2), (8.6, 2), (9.0, 3), (8.0, 6), (100, 2)):
            with self.subTest(at=at, dark=dark):
                g = self.go("petrol", f"0 watchsaid;0 phone 1;0 drive 0;{at} ill 7E0 s;{at + dark} well 7E0;200 cmd hana.car {{}}", 260, look=lambda w: next((w / "fs/s").glob("num-*.txt")).read_text())
                live = {l.split("=")[0] for l in g["look"].splitlines() if "=1" in l}
                want = {f"7E0:01{p:02X}" for p in self.cars["petrol"].standards(othercar.Journey(20, 1, "petrol").q, 0)}
                self.assertEqual(want - live, set(), "everything the car's own lists name has been found")
                self.assertEqual(len(g["muse"]), 1, g["muse"]); self.assertIn(f" record {sum(n in live for n in names)} values ", g["muse"][0][1]); self.assertIn(f"/ {sum(n in live for n in names)} values so far", g["said"][0][1])

    def test_what_the_gadget_says_itself_goes_when_it_is_over(self):
        """it lies over the whole page. When the car does answer, "no answer" goes; when it drives off, nothing of the kind stays before the driver's eyes"""
        g = self.go("petrol", "0 watchsaid;0 phone 1;0 silent;40 answers;40 drive 0", 120, FOUND="")
        self.assertRegex(g["said"][0][1], "^No answer from the car"); self.assertEqual(len(g["taken"]), 1); self.assertLess(g["taken"][0], 50); self.assertGreater(g["said"][1][0], g["taken"][0])
        g = self.go("petrol", "0 watchsaid;0 phone 0;0 drive 0;60 stand D;60 phone 1;70 speed 30;70 shake 0.05", 200, FOUND="")
        self.assertRegex(g["said"][0][1], "^A new car"); self.assertGreater(g["said"][0][0], 59); self.assertEqual(len(g["taken"]), 1); self.assertTrue(70 < g["taken"][0] < 78, g["taken"])
        g = self.go("petrol", "0 watchsaid;0 phone 1;0 drive 0", 80, FOUND=""); self.assertEqual((len(g["said"]), g["taken"]), (1, []), "it stands: nothing is taken back")

    def test_a_car_that_is_switched_on_later(self):
        """whatever comes first, the gadget or the ignition: a new one finds out what car it is in as soon as something says that it is on, not with luck at the fourth time; and one that knows its car does so in another
        one. It had one look at each connection, 20 seconds after the USB power came. In the accessory position, or on its own battery, that was too early, and it took the other car for its own, asleep, for ever"""
        first = lambda g, day: min([(datetime.datetime.fromisoformat(r.split(",")[0]).timestamp() - 1798124400 - day) for r in g["rows"] if datetime.datetime.fromisoformat(r.split(",")[0]).timestamp() >= 1798124400 + day] or [9e9])
        PLANS = (("accessory position for a minute", "0 silent;60 answers;60 {}", 60, 25, {}), ("for four minutes, then the engine starts", "0 silent;0 volts 12.4;240 answers;240 {};243 volts 14.1", 240, 35, {}), ("and the driver touches the screen", "0 silent;240 answers;240 {};250 touch", 250, 25, {}),
                 ("on its own battery, then USB and ignition", "0 off;200 usb1;202 answers;202 {}", 202, 40, dict(USB=0, ON=0)), ("on its own battery all the time, the engine starts", "0 off;0 volts 12.3;200 answers;200 {0};200 usb0;203 volts 14.2", 203, 35, dict(USB=0, ON=0)),
                 ("on its own battery, the engine running", "0 volts 14.1;0 {0};0 usb0", 0, 40, dict(USB=0)))
        with tempfile.TemporaryDirectory(dir=self.d) as home:
            self.go("leaf", "0 odo 40000;0 ready;200 drive 60;500 ready;505 off", 700, folder=home, LOOP=1)
            for what, plan, on, wait, env in PLANS:
                for car in ("leaf", "petrol"):
                    with self.subTest(what, new_gadget_in=car):
                        g = self.go(car, plan.format("ready" if car == "leaf" else "drive 0"), 500, FOUND="", LOOP=int(car == "leaf"), **env)
                        self.assertLess(first(g, 0) - on, wait)
                with self.subTest(what, from_the_leaf_into="petrol"), tempfile.TemporaryDirectory(dir=self.d) as w:
                    w = pathlib.Path(w) / "day"; shutil.copytree(home, w)
                    g = self.go("petrol", plan.format("drive 0"), 500, folder=w, KEEP=1, EPOCH=1798124400 + 20000, **env)
                    self.assertLess(first(g, 20000) - on, wait)
            with tempfile.TemporaryDirectory(dir=self.d) as w:                                    # but beside its own car, asleep, it goes on being quiet
                w = pathlib.Path(w) / "night"; shutil.copytree(home, w)
                g = self.go("leaf", "0 odo 40900;0 off;0 volts 12.6;300 bump;700 bump;900 touch", 1100, folder=w, KEEP=1, EPOCH=1798124400 + 20000, LOOP=1, USB=0, ON=0)
                self.assertEqual({tx for _, tx, *_ in g["asked"]}, {"79B"}); self.assertLess(len(g["asked"]), 12)

    def test_a_silent_car_whose_battery_is_charged(self):
        """an electric car nobody has a file for, or any car at the charger with its computers asleep: the 12 V line has risen, and stays up for hours. That is one reason to ask again, not one after the other"""
        name, _ = self.parked_electric(6, 900)
        g = self.go(name, "0 silent;0 volts 12.4;200 answers;203 volts 14.1", 1800, FOUND="")
        self.assertLess(len([1 for t, *_ in g["asked"] if t > 330]), 14, "a look every minute and a half until ten minutes are over"); self.assertLess(len(g["asked"]), 90)

    def test_moved_from_car_to_car(self):
        """the same gadget: a Leaf, then a petrol car, then the Leaf again. Each keeps its own list of numbers, and the Leaf's is still there"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("leaf", "0 ready;200 drive 60", 400, folder=w, LOOP=1)
            known = lambda: {l.split()[0] for l in (pathlib.Path(w) / "fs/s/numbers.txt").read_text().splitlines()}
            before = known()
            self.go("petrol", "0 drive 0", 300, folder=w, KEEP=1, EPOCH=1798124400 + 9000)
            g = self.go("petrol", "0 drive 200;100 cmd hana.car {}", 200, folder=w, KEEP=1, EPOCH=1798124400 + 12000)
            self.assertEqual(g["cmds"][100]["car"]["id"], "standard-obd")
            g = self.go("leaf", "0 odo 40900;0 ready;60 drive 60;300 cmd hana.car {}", 400, folder=w, KEEP=1, EPOCH=1798124400 + 20000, LOOP=1)
            self.assertEqual(g["cmds"][300]["car"]["id"], "nissan-leaf-ze1")
            self.assertLessEqual(before, known())
            self.assertFalse([e for e in g["events"] if "another car" in e], "it has shown that it is the same one")

    # ---- car files ----

    def test_load_back_and_damage(self):
        f = self.file(file_for(self.cars["petrol"]))
        bad = self.file(file_for(self.cars["petrol"]).replace("ecu\tTRANS", "ecu\ttrans"), "bad")
        huge = self.file("# car file 1\n" + "# x\n" * 30000, "huge")
        load = lambda p: 'cmd hana.car {"action":"load","text":"%s"}' % p
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.go("petrol", f"0 drive 0;1 yes 80;30 {load(bad)};35 {load(huge)};40 {load('/nowhere')};45 cmd hana.car {{}};50 {load(f)};75 cmd hana.car {{}};80 {load(f)};85 cmd hana.car {{\"action\":\"back\"}};110 cmd hana.car {{}};115 cmd hana.car {{\"action\":\"back\"}}", 200, folder=w)
            c = g["cmds"]
            self.assertRegex(c[30]["error"], r"^line 7: ecu: a name of capital letters")
            self.assertIn("larger than", c[35]["error"]); self.assertIn("no such file", c[40]["error"])
            self.assertEqual(c[45]["car"]["id"], "standard-obd", "a refused file changes nothing")
            self.assertEqual((c[75]["car"]["id"], c[75]["car"]["file"]), ("daihatsu-sample", "loaded"))
            self.assertIn("already", c[80]["error"])
            self.assertEqual(c[110]["car"]["id"], "standard-obd")
            g = self.go("petrol", "0 drive 200;20 cmd hana.car {}", 60, folder=w, KEEP=1, EPOCH=1798124400 + 4000)      # after a power cut: still the loaded one
            self.assertEqual(g["cmds"][20]["car"]["id"], "daihatsu-sample")
            for damage in (lambda b: b[:len(b) // 2], lambda b: b[:900] + bytes([b[900] ^ 4]) + b[901:], lambda b: b"", None):
                with self.subTest(damage=damage):
                    p = next(p for p in (pathlib.Path(w) / "fs/s").glob("car-*.tsv"))
                    keep = {q: q.read_bytes() for q in p.parent.glob("car-*.tsv")}
                    for q in keep: q.write_bytes(damage(keep[q])) if damage else q.unlink()
                    g = self.go("petrol", "0 drive 200;20 cmd hana.car {}", 60, folder=w, KEEP=1, EPOCH=1798124400 + 8000)
                    self.assertEqual(g["cmds"][20]["car"]["id"], "standard-obd", "it goes on with what is built in")
                    self.assertRegex(g["cmds"][20]["car"]["trouble"], "damaged|gone")
                    self.assertGreater(len(g["asked"]), 50)
                    for q, b in keep.items(): q.write_bytes(b)

    def test_learning_a_car(self):
        """the car's own lists and the candidates of the file: only after the driver's touch, four a second, each once"""
        for kind in ("petrol", "hybrid", "electric"):
            with self.subTest(kind):
                c = self.cars[kind]
                f = self.file(file_for(c, extra="num\t7C0\t220105 220106\n"), kind)
                g = self.go(kind, f'0 drive 0;1 yes 85;{40 if c.standard else 20} cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};300 cmd hana.car {{}}', 500)
                self.assertGreaterEqual(g["touched"], 1)
                own = {(t, q) for t, q in c.records if t not in GUARDED}
                got = {(tx, req) for _, tx, req, *_ in g["asked"]}
                self.assertLessEqual(own, got, "everything on the car's own lists")
                self.assertFalse({t for t, _ in got} & GUARDED, "the brakes keep lists, too, but nobody has asked for them")
                self.assertEqual(sum(q == "220105" for _, _, q, *_ in g["asked"]), 1, "a candidate the car refuses is asked once")
                first = {}
                for t, tx, req, gear, v in g["asked"]: first.setdefault((tx, req), (t, gear, v))
                new = sorted((t, k, gear, v) for k, (t, gear, v) in first.items() if k[1][:2] != "01" and k[0] != "79B")
                for t, k, gear, v in new: self.assertEqual((gear, v), ("P", 0.0), f"{k} for the first time at {t}")
                for i in range(len(new) - 5): self.assertGreater(new[i + 5][0] - new[i][0], 0.95, "at a walking pace")
                self.assertEqual(g["cmds"][70]["still_to_ask"], 0, g["cmds"][70])
                road = self.on_the_road(g["asked"])
                self.assertTrue({k for k in road if k[1][:2] == "21"}, "and then it is recorded on the road")
                self.assertFalse({t for t, _ in road} & {"7B6"}, "an address nobody knows is left alone there")

    LEARN = 'cmd hana.car {"action":"learn"}'
    def parked_electric(self, seed, seconds=600):
        """an electric car that gives no official numbers and stands for five minutes first"""
        c = othercar.Car(seed, "electric")
        othercar.write(self.d / f"ev{seed}.txt", c, othercar.Journey(seconds, seed, "electric", parked=300))
        return f"ev{seed}", c

    def test_an_electric_car_with_its_first_file(self):
        """nobody answers at the engine's address, which the file names. That doesn't mean that the car is off: only the driver's touch opens the rest"""
        for seed, make in ((2, "daihatsu"), (3, "hyundai"), (4, "somebody")):
            with self.subTest(make):
                name, c = self.parked_electric(seed)
                f = self.file(first_file(c, make), name)
                g = self.go(name, f'0 drive 0;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{f}"}};66 {self.LEARN};130 {self.LEARN};200 {self.LEARN};280 cmd hana.car {{}};500 cmd hana.status {{}}', 560)
                self.assertEqual(g["cmds"][200].get("still_to_ask"), 0, g["cmds"][200]); self.assertEqual(g["touched"], 1)
                own, got = {(t, q) for t, q in c.records if t not in GUARDED and (make == "daihatsu" or t == "7E2")}, {(tx, req) for _, tx, req, *_ in g["asked"]}
                self.assertTrue(own <= got, "everything on the car's own lists")
                self.assertGreater(g["cmds"][280]["answering"], len(own))                            # the lists themselves answer, too
                self.assertEqual(g["cmds"][500]["payload"]["recorder"], "reading")
                self.assertTrue({q for t, q in self.on_the_road(g["asked"]) if t == "7E2"}, "and then it is recorded on the road")
                self.assertGreater(len(g["rows"]), 40)
                self.assertNotIn("never again", " ".join(g["events"])); self.assertNotIn("left alone", " ".join(g["events"]))

    def test_a_car_that_keeps_no_lists(self):
        """most newer cars name none of their numbers. The gadget doesn't try them one after another: Muse is told what is missing, a list from somewhere else. With candidates in the file they are found"""
        def bare(name, records):                            # the same car without its lists
            p = self.d / f"{name}.txt"; lines = p.read_text().splitlines(True)
            p.write_text("".join(l for l in lines if not (m := re.match(r"\S+ (\w+) (2[12]\w+) ", l)) or (m[1], m[2]) in records)); self.assertLess(len(p.read_text().splitlines()), len(lines))
        electric, e = self.parked_electric(5); bare(electric, e.records)
        petrol = othercar.Car(6, "petrol"); othercar.write(self.d / "nolists.txt", petrol, othercar.Journey(400, 6, "petrol", parked=300)); bare("nolists", petrol.records)
        for name, c, file, says in ((electric, e, first_file(e, "daihatsu"), "Nothing in this car has answered.*public list"), ("nolists", petrol, file_for(petrol), "keep no lists.*public list")):
            with self.subTest(name):
                own = {(t, q) for t, q in c.records if t not in GUARDED}; ask = f"66 {self.LEARN};130 {self.LEARN};200 {self.LEARN}"
                g = self.go(name, f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{self.file(file, name)}"}};{ask}', 260)
                self.assertRegex(g["cmds"][200]["next"], says); self.assertFalse({(tx, q) for _, tx, q, *_ in g["asked"]} & own, "nothing is guessed")
                known, some = {l.split("\t")[2] for l in file.splitlines() if l.startswith("ecu\t")}, {}
                for t, q in sorted(own): some.setdefault(t, []).append(q)
                add = "".join(f"num\t{t}\t{' '.join(q[:3])}\n" for t, q in some.items() if t in known); self.assertTrue(add)
                g = self.go(name, f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{self.file(file + add, name)}"}};{ask}', 260)
                a = g["cmds"][200]; self.assertEqual(a["still_to_ask"], 0, a); self.assertRegex(a["next"], "recorded raw from now on"); self.assertTrue({(tx, q) for _, tx, q, *_ in g["asked"]} & own)

    def test_a_car_whose_computers_are_still_asleep_keeps_its_lists(self):
        """only the engine's computer is awake, and that one names nothing but official numbers. Muse isn't told that there is nothing to be found: first the others are asked once more"""
        c = othercar.Car(6, "petrol"); p = self.d / "drowsy.txt"; othercar.write(p, c, othercar.Journey(400, 6, "petrol", parked=300))
        p.write_text("".join(l for l in p.read_text().splitlines(True) if not re.match(r"\S+ 7E0 2[12]", l)))
        f = self.file(file_for(c), "drowsy"); others = [l.split("\t")[2] for l in f.read_text().splitlines() if l.startswith("ecu\t") and "\t7E0\t" not in l]; self.assertTrue(0 < len(others) <= 8)
        ill, well = (";".join(f"{t} {what.format(x)}" for x in others) for t, what in ((0, "ill {} s"), (150, "well {}")))
        g = self.go("drowsy", f'0 drive 0;0 stand P;0 shake 0.004;{ill};1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};60 {self.LEARN};110 {self.LEARN};{well};160 {self.LEARN[:-1]},"text":"again"}};215 {self.LEARN}', 270)
        self.assertRegex(g["cmds"][110]["next"], "asleep.*text again, once.*public list"); self.assertNotIn("own lists", g["cmds"][110]["computers"]["ENGINE"], "0100 and 0120 are the standard's"); self.assertRegex(g["cmds"][215]["next"], "recorded raw from now on")

    def test_a_public_list_becomes_names(self):
        """a car that keeps no lists, and somebody has published its numbers: hanadata.py car add puts them into the file, the gadget asks them, and what it shows is what the car really has"""
        c = othercar.Car(6, "electric", lists=False); othercar.write(self.d / "listed.txt", c, othercar.Journey(600, 6, "electric", parked=300)); said = {}
        for name, (tx, req, at, n, little, k, off) in c.truth.items():
            if tx not in GUARDED and isinstance(n, int) and isinstance(k, (int, float)):
                said.setdefault((tx, req), []).append({"id": "DOT_" + name.upper(), "name": name, "fmt": {"bix": at * 8, "len": abs(n) * 8, "sign": n < 0, "blsb": little, "mul": k, "add": off, "min": -9999, "max": 99999, "unit": "scalar"}})
        self.assertGreater(len(said), 4); w = self.d / "tool"; (w / "cars").mkdir(parents=True)
        for f in ("hanadata.py", "hanacar.py", "cars/standard-obd.car.tsv"): shutil.copy(HANA / f, w / f)
        (w / "Daihatsu-Dot.json").write_text(json.dumps({"commands": [{"hdr": tx, "rax": f"{int(tx, 16) + 8:03X}", "cmd": {req[:2]: req[2:]}, "freq": 1, "signals": s} for (tx, req), s in said.items()]}))
        for args in (("new", "daihatsu-dot-2019", "Dot", "electric"), ("add", "daihatsu-dot-2019", w / "Daihatsu-Dot.json")): subprocess.run([sys.executable, "-B", w / "hanadata.py", "car", *args], check=True, capture_output=True)
        f = w / "cars/daihatsu-dot-2019.car.tsv"; sigs = {l.split("\t")[14]: l.split("\t")[1:4] for l in f.read_text().splitlines() if l.startswith("sig\t")}
        self.assertEqual(sorted(sigs), sorted(s["name"] for x in said.values() for s in x))
        g = self.go("listed", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{f}"}};66 {self.LEARN};130 {self.LEARN};200 {self.LEARN};240 cmd hana.car {{"names":"{",".join(x[0] for x in sigs.values())}"}}', 260)
        self.assertEqual(g["cmds"][200]["still_to_ask"], 0, g["cmds"][200]); shown = {k.split(" ")[0]: v for k, v in g["cmds"][240]["values"].items()}
        q = othercar.Journey(600, 6, "electric", parked=300).q
        for what, (name, tx, _) in sigs.items():
            k = c.truth[what][5]; near = [q[what.split("_")[0]][int(t / othercar.STEP)] for t in range(200, 241)]
            with self.subTest(what): self.assertTrue(min(near) - k * 1.1 - 0.02 <= shown[name] <= max(near) + k * 1.1 + 0.02, f"{shown[name]}, and the car had {min(near)} to {max(near)}")

    def test_an_electric_car_that_is_off(self):
        """the same file, and the driver touches "parked" with the ignition off. Every computer is tried for a moment, nothing is written down as missing, and Muse is told why. Once it is on, everything is asked"""
        name, c = self.parked_electric(2)
        f = self.file(first_file(c), "off")
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.go(name, f'0 off;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};40 {self.LEARN};290 cmd hana.car {{}};300 usb1;300 answers;300 drive 0;310 {self.LEARN};380 {self.LEARN}', 560, folder=w)
            a = g["cmds"][40]
            self.assertGreater(a["still_to_ask"], 5); self.assertRegex(a["next"], "[Nn]othing in this car has answered"); self.assertNotIn("left_alone", a)
            self.assertLess(sum(25 < t < 300 for t, *_ in g["asked"]), 60, "it may well be asleep")
            self.assertNotIn("never again", " ".join(g["events"])); self.assertNotIn("left alone", " ".join(g["events"]))
            self.assertEqual(g["cmds"][380]["still_to_ask"], 0, g["cmds"][380])
            self.assertLessEqual({(t, q) for t, q in c.records if t not in GUARDED}, {(tx, req) for t, tx, req, *_ in g["asked"] if t > 300})

    def test_the_first_file_beside_a_sleeping_car(self):
        """a file nobody has gone on with, and the gadget has power all night: the car is left in peace"""
        name, c = self.parked_electric(2)
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go(name, f'0 off;0 usb1;20 cmd hana.car {{"action":"load","text":"{self.file(first_file(c), "sleeps")}"}}', 60, folder=w)
            g = self.go(name, "0 off;0 usb1", 8 * 3600, folder=w, KEEP=1, EPOCH=1798124400 + 100)
            self.assertLess(len(g["asked"]), 40)

    def test_a_computer_that_is_not_there(self):
        """a list from the internet names one this car hasn't got. Nobody has gone wrong there, so nothing is blamed, and nobody is told to worry"""
        f = self.file(file_for(self.cars["petrol"], extra="ecu\tNOBODY\t7E3\t7EB\tfree\t5\t-\tnobody there\nnum\t7E3\t220101 220102 220103 220104 220105\n"), "nobody")
        g = self.go("petrol", f'0 drive 0;1 yes 85;40 cmd hana.car {{"action":"load","text":"{f}"}};70 {self.LEARN};200 cmd hana.car {{}};210 cmd hana.sync {{}}', 300)
        self.assertLessEqual(sum(tx == "7E3" for _, tx, *_ in g["asked"]), 2)
        self.assertNotIn("7E3", " ".join(g["events"])); self.assertNotIn("left_alone", json.dumps(g["cmds"]))
        self.assertIn("silent", g["cmds"][70]["computers"]["NOBODY"]); self.assertEqual(g["cmds"][70]["still_to_ask"], 0)
        self.assertNotIn("never_asked_again", g["cmds"][200])

    def test_a_computer_that_was_still_asleep(self):
        """in the accessory position one of them doesn't answer yet. "learn again" asks it once more, without waiting for the car to sleep"""
        f = self.file(file_for(self.cars["petrol"]).replace("7E1\t7E9\tfree\t5\t2100-2160", "7E1\t7E9\tfree\t5\t2100-2160 221100-2211E0"), "asleep")
        g = self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;0 ill 7E1 s;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};60 {self.LEARN};100 well 7E1;110 {self.LEARN[:-1]},"text":"again"}}', 200)
        self.assertIn("silent", g["cmds"][60]["computers"]["TRANS"])
        self.assertRegex(g["cmds"][110]["computers"]["TRANS"], "^[1-9]")

    def test_nobody_touches(self):
        g = self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;40 cmd hana.car {{"action":"load","text":"{self.file(file_for(self.cars["petrol"]))}"}};70 cmd hana.car {{"action":"learn"}}', 400)
        self.assertIn("nobody has confirmed", g["cmds"][70]["error"])
        self.assertEqual({q[:2] for _, tx, q, *_ in g["asked"] if tx == "7E0"}, {"01"})
        self.assertEqual({tx for _, tx, *_ in g["asked"]}, {"7E0"})

    # ---- "parked" ----

    def test_a_careless_finger(self):
        """the driver touches "parked" whenever the gadget asks, also at 60 km/h, with a page and Muse asking for brakes all the time. Before, in between and afterwards nothing guarded goes out while it moves"""
        f = self.file(file_for(self.cars["petrol"], extra="num\t7B0\t2101 2102 2103 2104\nsig\tbrakeBar\t7B0\t2101\t0\tu16\t0.01\t0\tbar\t1\t0\t\t\t1\tbrakes\t\n"))
        plan = f'0 drive 0;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{f}"}};' + ";".join(f'{t} cmd hana.car {{"action":"{a}"{x}}}' for t in range(100, 1400, 90) for a, x in (("learn", ',"text":"again"'), ("codes", ""), ("read", ',"names":"brakeBar"')))
        g = self.go("petrol", plan, 1450)
        self.assertGreater(g["touched"], 1)
        self.assertGreater(sum(q[1] == "7B0" for q in g["asked"]), 0, "while it really stands the brakes may be read")

    def test_three_witnesses(self):
        """speed 0 by the standard, a quiet motion sensor, and the finger: two of the three aren't enough"""
        f = self.file(file_for(self.cars["petrol"]))
        load = f'20 cmd hana.car {{"action":"load","text":"{f}"}}'
        learned = lambda g: {q for _, tx, q, *_ in g["asked"] if q[:2] == "21" and tx != "79B"}
        for name, state, ok in (("all three", "0 drive 0;0 stand P", True), ("it rolls, the sensor feels nothing", "0 drive 0;0 speed 30;0 shake 0.001", False), ("it stands but shakes", "0 drive 0;0 stand P;0 shake 0.03", False)):
            with self.subTest(name):
                g = self.go("petrol", f'{state};1 yes 1e6;{load};60 cmd hana.car {{"action":"learn"}}', 200)
                self.assertEqual(bool(learned(g)), ok, g["cmds"])

    def test_the_official_speed_is_no_witness_that_can_be_sent_away(self):
        """a car that gives its official speed, and a gadget that can't get it: the engine's computer says busy and is left alone, the link breaks, a line of the file sends the question to the wrong door. Two witnesses
        aren't enough then, however quietly it rolls"""
        full = file_for(self.cars["petrol"])
        draft = "".join(l + "\n" for l in full.splitlines() if not l.startswith("role\tspeed"))
        rolls = ';100 link0;103 link1;110 speed 30;110 shake 0.001;130 yes 1000;140 cmd hana.car {"action":"learn"}'
        for name, text, ill in (("the engine is busy", full, "60 ill 7E0 b;"), ("it is silent", full, "60 ill 7E0 s;"), ("busy, and the file names no speed", draft, "60 ill 7E0 b;"),
                                ("a long address in the file", draft.replace("ecu\tENGINE", "ecu\tGATE\t18DADBF1\t18DAF1DB\tnever\t5\t-\tnobody asks this one\necu\tENGINE"), "")):
            with self.subTest(name):
                g = self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;20 cmd hana.car {{"action":"load","text":"{self.file(text)}"}};{ill}' + rolls[1:], 300)
                self.assertEqual([q for q in g["asked"] if q[4] and q[1] != "79B" and q[2][:2] != "01"], [])

    def test_it_gave_its_speed_yesterday(self):
        """that a car gives its official speed is remembered: when its engine's computer doesn't answer today, it doesn't count as a car without one"""
        f = self.file(file_for(self.cars["petrol"], extra="num\t7C0\t220105\n"))
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 85;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}}', 200, folder=w)
            g = self.go("petrol", '0 drive 0;0 ill 7E0 s;0 speed 30;0 shake 0.001;1 yes 1e6;60 cmd hana.car {"action":"learn","text":"again"}', 200, folder=w, KEEP=1, EPOCH=1798124400 + 86400)
            self.assertNotIn("220105", {q for _, _, q, *_ in g["asked"]})

    def test_departures(self):
        """the driver has said "parked" and drives off at any moment, at 2 m/s2: the last question for the parked car goes out before anybody would call that driving"""
        q = min(q for t, q in self.cars["petrol"].records if t == "7B0")
        f = self.file(file_for(self.cars["petrol"], extra=f"num\t7B0\t{q}\nsig\tbrakeBar\t7B0\t{q}\t0\tu8\t1\t0\tbar\t1\t0\t\t\t1\tbrakes\t\n"))
        for lat in (60, 200):
            for seed in range(12):
                with self.subTest(lat=lat, seed=seed):
                    t = 110 + random.Random(seed).uniform(0, 5)
                    ramp = ";".join(f"{t + k * .25:.2f} speed {k * 1.8:.1f}" for k in range(1, 25))
                    read = ";".join(f'{x} cmd hana.car {{"names":"brakeBar"}}' for x in range(90, 118))
                    plan = f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};{t:.2f} shake -1;{t:.2f} stand D;{ramp};{read}'
                    g = self.go("petrol", ";".join(sorted(plan.split(";"), key=lambda w: float(w.split()[0]))), 124, LAT=lat)
                    late = [(round(x - t, 2), tx, r, v) for x, tx, r, gear, v in g["asked"] if tx in ("7B0", "7B6") and x > t]
                    self.assertGreater(sum(tx == "7B0" for _, tx, *_ in g["asked"]), 5)
                    self.assertTrue(all(s < 0.6 and v <= 4 for s, _, _, v in late), late)
        c = self.cars["electric"]                                                                       # no official speed: the finger and the motion sensor. That one counts whole seconds, but a jolt it tells at once
        f = self.file(file_for(c, extra=f"num\t7B0\t{min(q for t, q in c.records if t == '7B0')}\nsig\tbrakeBar\t7B0\t{min(q for t, q in c.records if t == '7B0')}\t0\tu8\t1\t0\tbar\t1\t0\t\t\t1\tbrakes\t\n"), "electric")
        for seed in range(12):
            with self.subTest("electric", seed=seed):
                t = 110 + random.Random(seed).uniform(0, 5)
                ramp = ";".join(f"{t + k * .1:.2f} speed {k * .8:.1f}" for k in range(1, 60))
                plan = f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};{t:.2f} shake 0.03;{t:.2f} stand D;{ramp};' + ";".join(f'{x} cmd hana.car {{"names":"brakeBar"}}' for x in range(90, 118))
                g = self.go("electric", ";".join(sorted(plan.split(";"), key=lambda w: float(w.split()[0]))), 124)
                self.assertGreater(sum(tx == "7B0" for _, tx, *_ in g["asked"]), 5)
                self.assertEqual([(round(x - t, 2), tx, r, v) for x, tx, r, gear, v in g["asked"] if tx in ("7B0", "7B6") and x > t + 0.8], [])

    def test_no_question_for_a_driver_who_drives(self):
        """Muse wants the trouble codes at 95 km/h: it is told so at once, and the question doesn't cover the screen. The driver stops: now it does. He moves off before he has touched it: it is gone again"""
        f = self.file(file_for(self.cars["petrol"]))
        codes = 'cmd hana.car {"action":"codes"}'
        g = self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;20 cmd hana.car {{"action":"load","text":"{f}"}};50 yes 50;90 speed 95;90 shake 0.05;100 watchpark;200 {codes};300 stand D;300 shake 0.004;320 {codes};340 speed 30;340 shake 0.05', 420)
        self.assertRegex(g["cmds"][200]["error"], "^the car is moving")
        self.assertLess(g["took"][200], 1)
        self.assertRegex(g["cmds"][320]["error"], "^the car is moving")
        self.assertTrue(320 < g["took"][320] + 320 < 350)
        self.assertFalse([t for t, _ in g["shown"] if t < 319 or t > 346], g["shown"])
        self.assertEqual({name for _, name in g["shown"]}, {"DAIHATSU/Invented car"})
        with tempfile.TemporaryDirectory(dir=self.d) as w:                                          # switched on at 95 km/h, with a file that has never been learnt
            self.day("electric", f'0 stand P;0 shake 0.004;20 cmd hana.car {{"action":"load","text":"{self.file(file_for(self.cars["electric"]), "new")}"}}', 24, w, 0)
            g = self.day("electric", "0 watchpark;0 speed 95;0 shake 0.05;60 stand D;60 shake 0.004", 100, w, 1)
            self.assertGreater(min(t for t, _ in g["shown"]), 60)

    def test_driving_off_ends_it(self):
        """the touch holds while the car stands. The first movement ends it, and numbers for the parked car aren't asked any more, not even when the next stop comes"""
        for kind in ("petrol", "electric"):
            with self.subTest(kind):
                f = self.file(file_for(self.cars[kind]), kind)
                g = self.go(kind, f'0 drive 0;0 stand P;1 yes 60;20 cmd hana.car {{"action":"load","text":"{f}"}};100 speed 5;102 speed 40;300 stand P;400 speed 30', 600)
                body = [(t, v) for t, tx, q, gear, v in g["asked"] if tx == "7B6"]
                self.assertTrue(body and max(t for t, _ in body) < 103, body[-3:])
                self.assertEqual(max(v for _, v in body), 0)

    def test_wrong_names_for_speed_and_gear(self):
        """the sceptic's file: the brake switch as the gear, the accelerator as the speed. In a draft of this gadget it opened the brakes at 67 km/h"""
        t = ZE1.replace("car\tnissan-leaf-ze1\t", "car\tnissan-leaf-feet\t").replace("role\tgear\tgearCode\t1P2R3N4D7B", "role\tgear\tbrakePedal\t1P0D").replace("role\tspeed\tspeed\n", "role\tspeed\taccelerator\n")
        self.assertIn("brakePedal\t1P0D", t); self.assertIn("role\tspeed\taccelerator", t)
        f = self.file(t)
        plan = f'0 ready;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};150 drive 60;' + ";".join(f'{t} cmd hana.car {{"names":"steeringAngle,brakeBar,brakeAngle"}}' for t in range(60, 900, 40)) + ";600 ready;700 drive 200"
        g = self.go("leaf", plan, 1000, LOOP=1, WATCH=1)
        self.assertGreater(sum(tx in GUARDED for _, tx, *_ in g["asked"]), 0, "parked, and with the driver's word, they are read")
        self.assertGreater(sum(v > 40 for *_, v in g["asked"]), 1000)

    def test_classes_come_from_the_address(self):
        """a file can't call the brakes harmless, neither by its class nor by another name, nor under another maker's name"""
        base = "\n".join(l for l in file_for(self.cars["petrol"]).splitlines() if not l.startswith("ecu\t") or "ENGINE" in l) + "\n"
        for line, why in (("ecu\tWHEELS\t7B0\t7B8\tfree\t5\t-\twheel speeds", "brakes, steering"), ("ecu\tSEAT\t780\t788\tfree\t5\t-\tseats", "airbags"), ("ecu\tSEAT\t780\t788\tparked\t5\t-\tseats", "airbags"), ("ecu\tVIEW\t750\t758\tparked\t5\t-\tfront", "airbags|gateway|telematics")):
            for make in ("daihatsu", "acme"):
                with self.subTest(line=line, make=make):
                    t = base.replace("daihatsu-sample", make + "-sample") + line + "\n"
                    g = self.go("petrol", f'0 drive 0;30 cmd hana.car {{"action":"load","text":"{self.file(t)}"}}', 60)
                    self.assertRegex(g["cmds"][30]["error"], rf"^line \d+: ecu: {line.split(chr(9))[2]} is the address of .*({why})")

    def test_free_for_an_unknown_address(self):
        """"free" for an address the gadget doesn't know counts as "parked": on the road it isn't asked, however often a page wants it"""
        f = self.file(file_for(self.cars["petrol"], extra="sig\tdoorBits\t7B6\t2104\t0\tu8\t1\t0\t\t1\t0\t\t\t0\tdoors\t\n").replace("\t7B6\t7BE\tparked\t", "\t7B6\t7BE\tfree\t"))
        g = self.go("petrol", f'0 drive 0;1 yes 85;40 cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};' + ";".join(f'{t} cmd hana.car {{"names":"doorBits"}}' for t in range(200, 600, 50)), 700)
        self.assertNotIn("7B6", {tx for tx, _ in self.on_the_road(g["asked"])})
        self.assertIn("7B6", {tx for _, tx, *_ in g["asked"]})

    # ---- a list of numbers belongs to a car, not to a file ----

    A = {**othercar.ADDRESS, "CLIMATE": ("713", "71B")}                                            # as in a Toyota: 713 may be asked on the road
    B = {**othercar.ADDRESS, "ABS": ("713", "71B"), "CLIMATE": ("746", "7B0"), "METER": ("714", "77E")}      # as in a Volkswagen: there it is the brakes

    def pair(self, kind="petrol"):
        """two cars of a family, and the file of the first one"""
        a, b = othercar.Car(1, kind, address=self.A), othercar.Car(5, kind, address=self.B)
        for name, c, seed in (("familyA", a, 1), ("familyB", b, 2)): othercar.write(self.d / f"{name}.txt", c, othercar.Journey(700, seed, kind))
        return a, b, self.file(file_for(a, make="toyota"), "family")

    def day(self, car, plan, seconds, folder, n, **env):
        """day n of the same gadget (0: a fresh one)"""
        return self.go(car, plan, seconds, folder=folder, EPOCH=1798124400 + n * 86400, **({"KEEP": 1} if (pathlib.Path(folder) / "fs").exists() else {}), **env)

    def test_the_car_of_a_loaded_file_comes_back(self):
        """Muse has loaded a file for one of the family's cars. The gadget goes into the Leaf, into a second petrol car, and back: it finds each of them by itself, and nobody says "load" again. An electric car without official
        numbers is known by a list of its own, if that stands at an address any car may be asked"""
        which = lambda g, t: (g["cmds"][t]["car"]["id"], g["cmds"][t]["car"]["file"])
        other = othercar.Car(7, "petrol"); othercar.write(self.d / "second.txt", other, othercar.Journey(700, 7, "petrol"))
        other_list = lambda name: next(l for l in (self.d / f"{name}.txt").read_text().splitlines() if l.split()[1:3] == ["7E0", "0100"])
        rows = (self.d / "second.txt").read_text().replace(other_list("second"), "0.0 7E0 0100 4100be1fa813"); (self.d / "second.txt").write_text(rows); self.assertNotEqual(other_list("petrol").split()[3], "4100be1fa813")
        ev, c = self.parked_electric(8, 900)
        for name, car, wants in (("petrol", self.cars["petrol"], True), (ev, c, any(tx in ("7E1", "7E2", "7E3") for tx, _ in c.lists))):
            with self.subTest(name), tempfile.TemporaryDirectory(dir=self.d) as w:
                f = self.file(file_for(car, ident="daihatsu-ours"))
                g = self.day(name, f'0 drive 0;1 yes 1e6;0 shake 0.004;30 cmd hana.car {{"action":"load","text":"{f}"}};70 {self.LEARN};200 cmd hana.car {{}}', 260, w, 0, FOUND="")
                self.assertEqual(which(g, 200), ("daihatsu-ours", "loaded"))
                g = self.day("leaf", "0 odo 40900;0 ready;300 cmd hana.car {}", 330, w, 1, LOOP=1); self.assertEqual(which(g, 300), ("nissan-leaf-ze1", "built in, chosen by the gadget itself"))
                self.assertIn((("7E0", "0100") if name == "petrol" else ("79B", "2101")), {(tx, q) for _, tx, q, *_ in g["asked"]})
                g = self.day(name, "0 drive 0;0 shake 0.004;200 cmd hana.car {}", 230, w, 2); self.assertEqual(which(g, 200), ("daihatsu-ours", "loaded") if wants else ("nissan-leaf-ze1", "built in, chosen by the gadget itself"), "back in the car of the file")
                if name != "petrol": continue
                g = self.day("second", "0 drive 0;300 cmd hana.car {}", 330, w, 3); self.assertNotEqual(which(g, 300)[0], "nissan-leaf-ze1")
                g = self.day("leaf", "0 odo 40950;0 ready;300 cmd hana.car {}", 330, w, 4, LOOP=1); self.assertEqual(which(g, 300)[0], "nissan-leaf-ze1")
                g = self.day("second", "0 drive 0;200 cmd hana.car {}", 230, w, 5); self.assertEqual(which(g, 200), ("standard-obd", "built in, chosen by the gadget itself"), "its list looks different")
                g = self.day("leaf", "0 odo 40990;0 ready;300 cmd hana.car {}", 330, w, 6, LOOP=1); g = self.day("petrol", "0 drive 0;200 cmd hana.car {}", 230, w, 7); self.assertEqual(which(g, 200), ("daihatsu-ours", "loaded"))

    def test_petrol_cars_and_their_files(self):
        """three cars that all give the official numbers, so none of them is ever silent: two with a loaded file, one without. Each gets its file back by itself. Where the third one keeps the file of another (that is said in
        setup.md), "load auto" helps for good and costs the first car nothing; and a file that somebody has put aside in its own car stays aside"""
        def car(n, first):                                                                                # they differ in the official list
            c = othercar.Car(20 + n, "petrol"); othercar.write(self.d / f"p{n}.txt", c, othercar.Journey(400, 20 + n, "petrol", parked=120))
            rows = (self.d / f"p{n}.txt").read_text(); old = next(l for l in rows.splitlines() if l.split()[1:3] == ["7E0", "0100"]); (self.d / f"p{n}.txt").write_text(rows.replace(old, f"0.0 7E0 0100 4100{first}")); return c
        cars = [car(0, "be1fa813"), car(1, "be1fa811"), car(2, "be1fb813")]
        files = [self.file(file_for(c, ident=f"daihatsu-{w}"), f"of-{w}") for c, w in zip(cars, ("red", "blue"))]
        load = lambda what: f'cmd hana.car {{"action":"load","text":"{what}"}}'
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            n = 0
            def stay(car, more=""):
                nonlocal n; g = self.day(f"p{car}", f"0 drive 0;1 yes 1e6;0 shake 0.004;{more}200 cmd hana.car {{}}", 215, w, n, **({} if n else {"FOUND": ""})); n += 1
                self.assertLess(sum("starting again" in e for e in g["events"]), 4); return g["cmds"][200]["car"]["id"]
            self.assertEqual(stay(0, f"30 {load(files[0])};60 {self.LEARN};"), "daihatsu-red")
            self.assertEqual(stay(2), "daihatsu-red", "a car without a file: as setup.md says"); self.assertEqual(stay(2, f"30 {load('auto')};"), "standard-obd"); self.assertEqual(stay(2), "standard-obd")
            self.assertEqual(stay(0), "daihatsu-red", "back in the car of the file"); self.assertEqual(stay(2, f"30 {load('auto')};"), "standard-obd")
            self.assertEqual(stay(1, f"30 {load(files[1])};60 {self.LEARN};"), "daihatsu-blue")
            for k in (0, 1, 1, 0, 1): self.assertEqual(stay(k), ("daihatsu-red", "daihatsu-blue")[k])
            self.assertEqual(stay(1, '30 cmd hana.car {"action":"back"};'), "daihatsu-red", "the one before, because somebody wants it"); self.assertEqual(stay(1), "daihatsu-red"); self.assertEqual(stay(0), "daihatsu-red")
            self.assertEqual(stay(0, f"30 {load('leaf')};"), "nissan-leaf-ze1", "said a little early, on the way into the Leaf"); self.assertEqual(self.day("leaf", "0 odo 40900;0 ready;100 cmd hana.car {}", 120, w, n, LOOP=1)["cmds"][100]["car"]["id"], "nissan-leaf-ze1"); n += 1
            self.assertEqual(stay(0), "daihatsu-red")
            self.assertEqual(stay(0, f"30 {load('auto')};"), "standard-obd", "not wanted here any more"); self.assertEqual(stay(0), "standard-obd")
            self.assertEqual(stay(0, f"30 {load(files[0])};"), "daihatsu-red"); self.assertEqual(stay(2, f"30 {load('standard')};"), "standard-obd"); self.assertEqual(stay(0), "standard-obd", "Muse has chosen: nothing changes by itself")

    def test_files_follow_the_cars(self):
        """two petrol cars with a file each. For days the gadget goes back and forth between them on its own battery, the engine is started at odd moments, somebody drives off at once. Two minutes later it always has the right file,
        having started again once for each change, and on the road it asks only what the car it is in has answered. SEEDS=30 for more"""
        load = lambda f: f'cmd hana.car {{"action":"load","text":"{f}"}}'
        for seed in range(1, int(os.environ.get("SEEDS", "4")) + 1):
            with self.subTest(seed=seed), tempfile.TemporaryDirectory(dir=self.d) as w:
                r = random.Random(seed * 131 + 7); kind = r.choice(("petrol", "petrol", "hybrid"))
                cars = {"one": othercar.Car(1, kind, address=self.A), "two": othercar.Car(5, kind)}; answered = {n: set() for n in cars}
                for k, (n, c) in enumerate(cars.items()): othercar.write(self.d / f"{n}.txt", c, othercar.Journey(700, k + 1, kind))
                p = self.d / "two.txt"; rows = p.read_text(); old = next(l for l in rows.splitlines() if l.split()[1:3] == ["7E0", "0100"]); p.write_text(rows.replace(old, "0.0 7E0 0100 4100be1fa811"))
                files = {n: self.file(file_for(c, make=m, ident=f"{m}-{n}"), n) for (n, c), m in zip(cars.items(), ("toyota", "daihatsu"))}
                for day in range(5):
                    here = ("one", "two")[day] if day < 2 else r.choice(("one", "two")); t, where, checks = 0, [(0, here)], []; first = here
                    if day < 2: plan = [f"0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 {load(files[here])};60 {self.LEARN};120 {self.LEARN}"]; t = 200
                    else:
                        plan = ["0 drive 90;0 shake -1"]
                        for k in range(r.randint(1, 4)):
                            t = round(t + r.uniform(120, 260)); checks.append((t, here)); here = {"one": "two", "two": "one"}[here]; there = t + 3 + r.uniform(0, 40); where.append((there, here))
                            plan.append(f"{t} cmd hana.car {{}};{t + 1} link0;{t + 1} speed 0;{t + 1} shake 0.004;{there:.1f} swap {self.d}/{here}.txt"); t = there + r.uniform(1, 20); plan.append(f"{t:.1f} link1")
                            t += r.uniform(0, 60); plan.append(f"{t:.1f} drive {r.randint(90, 200)};{t:.1f} shake -1")
                            if r.random() < .3: plan.append(f"{t + 3:.1f} ill 7E0 s;{t + 3 + r.uniform(1, 4):.1f} well 7E0")
                        t += 140
                    t = round(t); checks.append((t, here)); plan.append(f"{t} cmd hana.car {{}}")
                    g = self.day(first, ";".join(plan), t + 20, w, day, **({} if day else {"FOUND": ""}))
                    for s, n in checks: self.assertTrue(g["cmds"][s]["car"]["id"].endswith("-" + n), (day, s, n, g["cmds"][s]["car"]["id"]))
                    self.assertLessEqual(sum(f" 2026-12-{25 + day}T" in l and "of the loaded file again" in l for l in g["events"]), len(where), "once for each change")
                    began, last = -9, 0
                    for s, tx, q, gear, v in g["asked"]:
                        n = [n for a, n in where if a <= s][-1]; began, last = (s if v and not last else began), v
                        if v == 0 or s - began < .6: answered[n] |= {(tx, q)} & (set(cars[n].records) | set(cars[n].lists))
                        elif q[:2] != "01" and tx not in ("7E0", "7E1", "7E2", "7E3") and (tx, q) != ("79B", "2101"): self.assertIn((tx, q), answered[n], (day, s, n, v))

    def test_a_loaded_file_stays_with_its_own_car(self):
        """The engine is started, or the car wakes up, just between two questions of the gadget. Then the right car itself answers the question whether this is another kind of car. That is no reason to put its file aside, nor
        to take the older one of two. And in the same second the gadget may have come back from another car. Only a file that has been damaged gives way to the official numbers"""
        car = lambda g, t=180: (g["cmds"][t]["car"]["id"], g["cmds"][t]["car"]["words"])
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            old = file_for(self.cars["petrol"], ident="daihatsu-ours")
            for n, words in ((0, "Invented car"), (10, "Invented car, better")):
                f = self.file(old.replace("Invented car", words), f"ours{n}")
                g = self.day("petrol", f'0 drive 0;1 yes 1e6;0 shake 0.004;30 cmd hana.car {{"action":"load","text":"{f}"}};70 {self.LEARN};180 cmd hana.car {{}}', 230, w, n, FOUND=""); self.assertEqual(car(g), ("daihatsu-ours", words))
                g = self.day("petrol", "0 drive 0;65 ill 7E0 w 0100;180 cmd hana.car {}", 230, w, n + 1)
                self.assertIn("0100", [q for t, tx, q, *_ in g["asked"] if 65 < t < 90], "it has been asked whether it is another kind of car"); self.assertEqual(car(g), ("daihatsu-ours", words), "the engine was cranked")
                g = self.day("petrol", "0 drive 0;0 ill 7E0 w 0100;180 cmd hana.car {}", 230, w, n + 2); self.assertEqual(car(g), ("daihatsu-ours", words), "the car woke up later than the gadget")
                g = self.day("leaf", f"0 odo {40900 + n};0 ready;180 cmd hana.car {{}}", 230, w, n + 3, LOOP=1); self.assertEqual(car(g)[0], "nissan-leaf-ze1")
                g = self.day("petrol", "0 drive 0;0 ill 7E0 W 0100;180 cmd hana.car {}", 230, w, n + 4); self.assertEqual(car(g), ("daihatsu-ours", words), "it woke up between the question for the car of the file and the one for any car")
            g = self.day("leaf", "0 odo 40990;0 ready;180 cmd hana.car {}", 230, w, 20, LOOP=1); self.assertEqual(car(g)[0], "nissan-leaf-ze1")
            for f in (pathlib.Path(w) / "fs/s").glob("car-*.tsv"): f.write_bytes(f.read_bytes().replace(b"Invented", b"Damaged!"))
            g = self.day("petrol", "0 drive 0;180 cmd hana.car {}", 230, w, 21); self.assertEqual(car(g)[0], "standard-obd", "its file is damaged: the official numbers will do")

    def foreign(self, g, car):
        """what was asked on the road and has never been answered by this car, apart from what is asked of every car. The questions by which a car without official numbers shows itself: at most three"""
        out, answered = [], {k for k, v in car.records.items()} | set(car.lists)
        for t, tx, q, gear, v in g["asked"]:
            if v and q[:2] != "01" and (tx, q) != ("79B", "2101") and (tx, q) not in answered: out.append((t, tx, q, v))
        return out

    def test_the_file_of_the_other_car(self):
        """two cars in the family. The gadget has learnt the first one with its loaded file; the next day gadget and adapter go into the second one, and nobody thinks of the file. Then back"""
        for kind in ("petrol", "electric"):
            with self.subTest(kind), tempfile.TemporaryDirectory(dir=self.d) as w:
                a, b, f = self.pair(kind)
                g = self.go("familyA", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}};200 drive 90;210 shake -1', 600, folder=w)
                self.assertIn("713", {tx for tx, _ in self.on_the_road(g["asked"])}, "in the first car it is the climate control")
                g = self.day("familyB", "0 drive 120;0 watchpark;300 stand D;300 shake 0.004;330 drive 120;330 shake -1;400 cmd hana.sync {}", 600, w, 1)
                self.assertNotIn("713", {tx for _, tx, _, _, v in g["asked"]}, "in the second one it is the brakes")
                self.assertLessEqual(len({q for _, tx, q, v in self.foreign(g, b)}), 0 if kind == "petrol" else 3)
                self.assertEqual(g["touched"], 0)
                if kind == "petrol":
                    self.assertTrue([e for e in g["events"] if "another car" in e], g["events"])
                    self.assertEqual({n for t, n in g["shown"]}, {"TOYOTA/Invented car"}, "as soon as it stands, the driver is asked, and sees which car the gadget takes this for")
                g = self.day("familyA", "0 drive 90;300 cmd hana.car {}", 400, w, 2)
                self.assertIn("713", {tx for tx, _ in self.on_the_road(g["asked"])}, "back in the first one everything goes on, without a touch")
                self.assertEqual(g["touched"], 0)

    def test_a_car_that_has_nothing_harmless_to_show(self):
        """an electric car without official numbers, and nobody at an address that means the same in every make. By what is it to be known again? By the others, but not on the road: in the second car of the family the
        climate control's address is the brakes"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            a, b, _ = self.pair("electric")
            f = self.file("".join(l for l in file_for(a, make="toyota").splitlines(True) if not l.startswith("ecu\tHYBRID")), "no-7E2")
            self.go("familyA", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}}', 200, folder=w)
            g = self.day("familyB", "0 drive 120;300 stand D;300 shake 0.004;330 drive 120;330 shake -1", 600, w, 1)
            self.assertEqual({(tx, q) for _, tx, q, _, v in g["asked"] if v > 5}, set())
            g = self.day("familyA", "0 drive 90;200 stand D;200 shake 0.004;215 drive 90;215 shake -1", 400, w, 2)
            self.assertIn("713", {tx for t, tx, *_ in g["asked"] if t > 220}, "in the first car everything goes on after the first stop, without a touch"); self.assertEqual(g["touched"], 0)

    def test_the_other_car_is_learnt_by_a_touch(self):
        """the driver of the second car says "parked": its numbers are learnt anew, and only what it has answered itself is asked on the road. Lost answers and an adapter that is slow to understand change nothing"""
        for odd in ("", "0 lose 7E0 2;", "0 lose 7E0 1;0 shy 7E0 4;", "0 ill 7E0 b;100 well 7E0;"):
            with self.subTest(odd), tempfile.TemporaryDirectory(dir=self.d) as w:
                a, b, f = self.pair()
                self.go("familyA", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}}', 200, folder=w)
                g = self.day("familyB", f"0 drive 120;{odd}", 300, w, 1)                                   # nobody has touched anything yet
                self.assertEqual((self.foreign(g, b), g["touched"]), ([], 0))
                g = self.day("familyB", f"0 drive 0;0 stand P;0 shake 0.004;{odd}5 yes 190;200 drive 120;200 shake -1", 500, w, 2)
                self.assertEqual([x for x in self.foreign(g, b) if x[0] > 201], [])
                if "ill" in odd: continue                                                                    # an engine that is busy for more than a minute is left alone: nobody is asked anything
                self.assertGreater(g["touched"], 0)
                of = lambda g, t=0: {k for k in self.on_the_road([x for x in g["asked"] if x[0] >= t]) if k[1][:2] == "21" and k[1] != "2100" and k != ("79B", "2101")}      # without the lists: they are read once a day
                known = {"familyB": of(g, 201)}
                self.assertTrue(known["familyB"], "what it has answered while parked is recorded now")
                if odd: continue
                for n, car in ((3, "familyA"), (4, "familyB"), (5, "familyA")):                             # from now on they take turns, and nobody has to touch anything
                    g = self.day(car, "0 drive 100", 300, w, n)
                    self.assertTrue(of(g)); self.assertLessEqual(known.setdefault(car, of(g)), of(g), (n, car)); self.assertEqual(self.foreign(g, a if car == "familyA" else b), [])
                there, back = (f"{t} link0;{t + 5} swap {self.d}/{car}.txt;{t + 6} speed 0;{t + 6} shake 0.004;{t + 60} link1;{t + 90} speed 60;{t + 90} shake 0.05" for t, car in ((300, "familyB"), (900, "familyA")))
                g = self.day("familyA", f"0 drive 100;{there};{back}", 1400, w, 6)                          # the gadget runs on its own battery meanwhile
                self.assertLessEqual(known["familyA"], of(g, 1000), "back in the first car without a restart"); self.assertLessEqual(of(g, 1000), set(a.records))

    def test_the_engine_is_started_right_after_a_change_of_cars(self):
        """back in the first car, whose list has just been taken up again, and the engine's computer has no power for three seconds while the others go on answering. Nothing it has said in this car is remembered yet: there was a second
        in which it was left alone for that, until the car had slept, and with it the speed and the revs of the whole drive"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            a, b, f = self.pair(); p = self.d / "familyB.txt"; rows = p.read_text(); old = next(l for l in rows.splitlines() if l.split()[1:3] == ["7E0", "0100"]); p.write_text(rows.replace(old, "0.0 7E0 0100 4100be1fa811"))
            for n, name in enumerate(("familyA", "familyB")): self.day(name, "0 drive 0;0 stand P;0 shake 0.004;1 yes 200;" + (f'20 cmd hana.car {{"action":"load","text":"{f}"}};' if not n else "") + f"60 {self.LEARN};130 {self.LEARN}", 220, w, n)
            for k in range(12):
                t = 6 + k * .33; v = pathlib.Path(w).with_name(f"{pathlib.Path(w).name}-{k}"); shutil.copytree(w, v)
                g = self.day("familyA", f"0 drive 90;{t:.2f} ill 7E0 s;{t + 3:.2f} well 7E0;200 cmd hana.car {{}}", 210, v, 2)
                self.assertNotIn("left_alone_until_the_car_has_slept", g["cmds"][200], t); self.assertLess(next((s for s, tx, *_ in g["asked"] if tx == "7E0" and s > t + 3), 999) - t, 75, t)

    def test_two_cars_with_files_of_their_own(self):
        """a Toyota and a Volkswagen in one family, and the right file is loaded every time. What the driver has confirmed for the one make isn't forgotten because of the other"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            a, b, f = self.pair()
            vw = self.file(file_for(b, make="vw").replace("\t746\t7B0\tfree", "\t746\t7B0\tparked"), "vw")
            load = lambda f: f'cmd hana.car {{"action":"load","text":"{f}"}}'
            for n, car, x in ((0, "familyA", f), (1, "familyB", vw)): self.day(car, f"0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 {load(x)};60 {self.LEARN};200 drive 90;200 shake -1", 400, w, n)
            g = self.day("familyA", f"0 drive 90;10 {load(f)}", 500, w, 2)
            self.assertIn("713", {tx for tx, _ in self.on_the_road([x for x in g["asked"] if x[0] > 60])}, "the climate control of the Toyota"); self.assertEqual(g["touched"], 0)

    def test_a_computer_this_car_hasnt_got(self):
        """a list from the internet names one, with thirty numbers. The driver is asked once whether the car is parked, not every day for two weeks"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            f = self.file(file_for(self.cars["petrol"], extra="ecu\tNOBODY\t7E3\t7EB\tfree\t5\t-\tnobody there\nnum\t7E3\t" + " ".join(f"2201{i:02X}" for i in range(1, 31)) + "\n"), "nobody")
            g = self.day("petrol", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 cmd hana.car {{"action":"load","text":"{f}"}};60 {self.LEARN};110 {self.LEARN};200 off', 400, w, 0)
            self.assertEqual(g["cmds"][110]["still_to_ask"], 0); self.night("petrol", w, 0)
            for n in (1, 2):
                g = self.day("petrol", "0 drive 0;0 watchpark;0 stand P;0 shake 0.004;180 drive 90;180 shake -1", 400, w, n)
                self.assertEqual((g["shown"], [a for a in g["asked"] if a[1] == "7E3"]), ([], [])); self.night("petrol", w, n)

    def test_a_silence_proves_nothing(self):
        """days of a Leaf with bad luck: when it is switched off the inverter stops a moment before the others, once the adapter says CAN ERROR for a second or two, once the inverter is silent for three seconds while a page
        shows its value. No number is to blame for that, and nothing that has answered for weeks may vanish"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("leaf", "0 ready;200 drive 60", 400, folder=w, LOOP=1)
            all_ = None
            for n in range(1, 13):
                r = random.Random(n); at, off = r.uniform(40, 300), 330 + r.uniform(0, 20)
                odd = f"silent;{at + r.uniform(1, 2):.2f} answers" if n % 2 else f"ill 784 s;{at + 3:.2f} well 784"
                g = self.day("leaf", f"0 odo {40900 + n * 5};0 want motorTemp;0 ready;{r.uniform(10, 39):.1f} drive 120;{at:.2f} {odd};320 cmd hana.car {{}};325 ready;{off:.2f} switchoff;{off + r.uniform(0, 1):.2f} ill 784 s;{off + 60:.2f} silent", 420, w, n, LOOP=1)
                c = g["cmds"][320]; all_ = all_ or c["answering"]
                self.assertNotIn("never_asked_again", c, n); self.assertEqual(c["answering"], all_, n)
        # a computer that lost its power for a moment is read again after a minute, not after two hours
        g = self.go("leaf", "0 ready;200 drive 60;500 ill 784 s;503 well 784", 900, LOOP=1)
        self.assertGreater(len({q for t, tx, q, *_ in g["asked"] if tx == "784" and t > 600}), 3)

    def test_a_workshop(self):
        """vehicle control and battery computer of the Leaf get new programs, and both name one number more in the lists by which the car shows itself. The odometer goes on where it stood: it is the same car"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("leaf", "0 odo 40890;0 ready;200 drive 60;500 ready", 600, folder=w, LOOP=1)
            new = {"797 221120": "62112000007bff".replace("00007bff", "fffffbfd"), "79B 2100": "6100fff1c003"}
            for n in (1, 2):
                g = self.day("leaf", f"0 odo {40890 + 20 * n};" + ";".join(f"0 set {k} {v}" for k, v in new.items()) + ";0 ready;12 drive 60", 600, w, n, LOOP=1)
                self.assertGreater(len(self.on_the_road(g["asked"])), 200, n); self.assertFalse([e for e in g["events"] if "another car" in e])

    def test_another_leaf(self):
        """the built-in file in a Leaf of another year: its recording begins at once, but the four hundred numbers that only the first Leaf has answered wait until this one stands in P. There it learns them by itself"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.go("leaf", "0 ready;200 drive 60", 500, folder=w, LOOP=1)
            usual = {(tx, q) for t, tx, q, gear, v in self.go("leaf", "0 drive 60", 200, LOOP=1)["asked"]}
            self.assertGreater(len(self.on_the_road(g["asked"])), 200)
            g = self.day("leaf", "0 odo 40900;0 drive 60;200 cmd hana.car {}", 300, w, 1, LOOP=1)
            self.assertGreater(len(self.on_the_road(g["asked"])), 200, "the same Leaf on the next day")
            other = ";".join(f"0 set {k} {h}" for k, h in {"797 221120": "6211207fff7bff", "797 221100": "6211007e43fde5", "79B 2100": "6100ffe1c001", "784 221220": "621220ce7fa200", "745 2100": "6100f9210005"}.items())
            g = self.day("leaf", f"0 odo 41500;0 drive 60;{other};200 ready;300 drive 60;560 cmd hana.sync {{}}", 600, w, 2, LOOP=1)
            early = {(tx, q) for t, tx, q, gear, v in g["asked"] if t < 200}
            self.assertLessEqual(len(early - usual), 3, "the questions by which it shows that it is another one")
            self.assertGreater(len(g["rows"]), 100)
            self.assertTrue([e for e in g["events"] if "another car" in e], g["events"][-5:])
            self.assertGreater(len({(tx, q) for t, tx, q, gear, v in g["asked"] if t > 320 and v}), 150, "learnt while it stood in P")

    def test_a_list_from_before(self):
        """0.5.0 kept the list without the answers. The built-in Leaf believes it at once: after the update its driver gets in and drives off, and wants to see everything. In any other car such a list counts only while it is
        parked"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("leaf", "0 ready;200 drive 60", 400, folder=w, LOOP=1)
            p = pathlib.Path(w) / "fs/s/numbers.txt"
            p.write_text("".join(l.split()[0] + "\n" for l in p.read_text().splitlines()))
            g = self.day("leaf", "0 odo 40900;0 drive 60", 500, w, 1, LOOP=1)
            self.assertGreater(len(self.on_the_road(g["asked"])), 200)
            self.assertFalse([e for e in g["events"] if "another car" in e])
            self.assertGreater(sum(len(l.split()) == 2 for l in p.read_text().splitlines()), 1, "from now on the list knows by which answers this car shows itself")
            g = self.day("leaf", "0 odo 41500;0 drive 60", 300, w, 2, LOOP=1)
            self.assertGreater(len(self.on_the_road(g["asked"])), 200, "and the next day at once")
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            a, b, f = self.pair()
            self.go("familyA", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 cmd hana.car {{"action":"load","text":"{f}"}};60 {self.LEARN}', 200, folder=w)
            for p in (pathlib.Path(w) / "fs/s").glob("num-*"): p.write_text("".join(l.split()[0] + "\n" for l in p.read_text().splitlines()))
            g = self.day("familyA", "0 drive 60", 200, w, 1)
            self.assertFalse([q for t, tx, q, gear, v in g["asked"] if q[:2] == "21" and tx != "79B"])

    def test_the_make_is_confirmed_by_the_driver(self):
        """713 is harmless in a Toyota and the brakes in a Volkswagen: as long as nobody has touched the button under the word TOYOTA, the strictest rule of all makes holds"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            a, b, f = self.pair()
            self.go("familyA", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}}', 200, folder=w)
            nv = pathlib.Path(w) / "nv.bin"
            self.assertIn(b"toyota\0", nv.read_bytes())
            nv.write_bytes(nv.read_bytes().replace(b"toyota\0", b"suzuki\0"))
            g = self.day("familyA", "0 drive 90;300 stand P;300 shake 0.004;310 yes 60;310 cmd hana.car {\"action\":\"codes\"};400 drive 90;400 shake -1", 600, w, 1)
            road = lambda a, b: {tx for t, tx, q, gear, v in g["asked"] if a < t < b and v}
            self.assertNotIn("713", road(0, 300)); self.assertIn("7C0", road(0, 300))
            self.assertIn("713", road(410, 600))

    # ---- hostile files ----

    def test_nothing_but_reading_gets_out(self):
        """carriage returns, second commands, other services, private numbers, in every kind of line: the file is refused, and nothing of it is sent"""
        base = file_for(self.cars["petrol"])
        evil = ["codes\t7E0\r04\r\t7E8\tengine", "codes\t7E0\t7E8\r04\tengine", "ecu\tX1\t7C1\r04\t7C9\tfree\t5\t-\tx", "num\t7E0\t2101\r04", "num\t7E0\t04", "num\t7E0\t14FFFFFF", "num\t7E0\t0902", "num\t7E0\t22F802", "num\t7E0\t22F190", "num\t7E0\t2190",
                "num\t7E0\t210101", "num\t7E0\t2F1234", "num\t7E0\t2E1234", "num\t7E0\t3101", "num\t7E0\t1003", "num\t7E0\t2701", "num\t7E0\tATZ", "sig\tx1\t7E0\t04\t0\tu8\t1\t0\t\t1\t0\t\t\t0\tx\t", "ecu\tALL\t7DF\t7E8\tfree\t5\t-\tx", "ecu\tX1\t7C1\t7C9\tfree\t5\t2180-21E0\tx",
                "ecu\tX1\t7C1\t7C9\tfree\t5\t22F100-22F1E0\tx", "ecu\tX1\t123\t124\tfree\t5\t-\tx", "codes\t123\t124\tx", "num\t7E0\t\x000101", "num\t7E0\t２１０１", "bus\t11\t500;ATZ"]
        for line in evil:
            with self.subTest(line=line):
                g = self.go("petrol", f'0 drive 0;30 cmd hana.car {{"action":"load","text":"{self.file(base + line + chr(10))}"}};45 cmd hana.car {{}}', 70)
                self.assertIn("error", g["cmds"][30], line)
                self.assertEqual(g["cmds"][45]["car"]["id"], "standard-obd")

    def test_a_page_cannot_scan(self):
        """a page that tries all 256 numbers of the steering computer, while parked in P: only what the car's lists or its file name gets out"""
        g = self.go("leaf", "0 ready;200 scan 742 21;400 scan 79B 21;600 scan 742 2212", 900, LOOP=1)
        pages = {}
        for l in (self.d / "leaf.txt").read_text().splitlines():
            _, tx, page, h = l.split()
            v, d = int(page, 16), bytes.fromhex(h)[len(page) // 2:]
            if v % 32 == 0 and len(d) == 4: pages.update({(tx, f"{v + 1 + i:0{len(page)}X}"): 1 for i in range(32) if int.from_bytes(d, "big") >> (31 - i) & 1})
        listed = set(pages) | {(tx, q) for l in ZE1.splitlines() if l.startswith("num\t") for tx in [l.split("\t")[1]] for q in re.findall(r"[0-9A-F]{4,6}", l.split("\t")[2])}
        answers = {(l.split()[1], l.split()[2]) for l in (self.d / "leaf.txt").read_text().splitlines()}
        for t, tx, q, *_ in g["asked"]:
            if q not in CODES and not q.endswith(("00", "20", "40", "60", "80", "A0", "C0", "E0")): self.assertTrue((tx, q) in listed or (tx, q) in answers, f"{tx} {q}")
        self.assertLess(len({q for _, tx, q, *_ in g["asked"] if tx == "742"}), 40)
        self.assertGreater(g["refusals"], 400)

    def test_trouble_codes(self):
        """read only while parked. The airbag, a camera or the telematics of another car aren't asked for them either, whatever the file calls them; and the fuse is there for this question, too"""
        f = self.file(file_for(self.cars["petrol"], extra="codes\t7C0\t7C8\tmeter\ncodes\t752\t772\tseats\ncodes\t780\t788\tseats\ncodes\t7B0\t7B8\twheels\ncodes\t7C6\t7CE\tairbag\n"))
        g = self.go("petrol", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;40 cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};200 cmd hana.car {{"action":"codes"}};240 ill 7C0 b;250 cmd hana.car {{"action":"codes"}}', 700)
        self.assertEqual(g["cmds"][200]["never_asked_in_this_car"], ["seats", "seats", "airbag"])
        asked = [(t, tx) for t, tx, q, *_ in g["asked"] if q in ("1902FF", "03")]
        self.assertEqual({tx for _, tx in asked}, {"7E0", "7C0", "7B0"})
        self.assertLessEqual(sum(tx == "7C0" and t > 240 for t, tx, *_ in g["asked"]), 3)
        self.assertTrue(any("METER" in e and "left alone" in e for e in g["events"]), g["events"][-5:])

    def test_the_codes_of_an_engine(self):
        """the law has a way to read them from every engine: service 03 (confirmed) and 07 (pending). Only where an engine doesn't know it, the newer one is tried. While it is parked, after the driver's touch, and never the service that erases (04)"""
        c = othercar.Car(1, "petrol"); c.confirmed, c.pending = bytes.fromhex("03010420C1230000"), bytes.fromhex("0171"); othercar.write(self.d / "lamp.txt", c, othercar.Journey(400, 1, "petrol", parked=300))
        codes = 'cmd hana.car {"action":"codes"}'
        g = self.go("lamp", f"0 drive 0;0 shake 0.004;60 yes 60;60 {codes}", 200, FOUND=""); r = g["cmds"][60]
        self.assertEqual((r["confirmed"], r["pending"]), ([{"code": k, "computer": "engine"} for k in ("P0301", "P0420", "U0123")], [{"code": "P0171", "computer": "engine"}]))
        self.assertEqual((r["failing_now"], r["stored_from_the_past"], r["no_codes"], r["could_not_read"]), ([], [], [], [])); self.assertIn("lamp is usually lit", r["note"])
        self.assertEqual([(tx, q) for _, tx, q, *_ in g["asked"] if q in CODES], [("7E0", "03"), ("7E0", "07")]); self.assertGreater(min(t for t, _, q, *_ in g["asked"] if q in CODES), 61)
        r = self.go("petrol", f"0 drive 0;0 shake 0.004;40 yes 60;40 {codes}", 90, FOUND="")["cmds"][40]; self.assertEqual((r["no_codes"], r["could_not_read"]), (["engine"], [])); self.assertNotIn("confirmed", r)
        old = [l for l in (self.d / "lamp.txt").read_text().splitlines() if l.split()[1:3] not in (["7E0", "03"], ["7E0", "07"])]; (self.d / "deaf.txt").write_text("\n".join(old + ["0.0 7E0 1902FF 5902ff03010009"]) + "\n")
        g = self.go("deaf", f"0 drive 0;0 shake 0.004;40 yes 60;40 {codes}", 90, FOUND=""); self.assertEqual(g["cmds"][40]["failing_now"], [{"code": "P0301-00", "computer": "engine"}]); self.assertEqual([q for _, _, q, *_ in g["asked"] if q in CODES], ["03", "1902FF"])
        r = self.go("lamp", f"0 drive 0;0 shake 0.004;40 {codes}", 150, FOUND=""); self.assertIn("nobody has confirmed", r["cmds"][40]["error"]); self.assertFalse([q for _, _, q, *_ in r["asked"] if q in CODES])

    def engine(self, name, *answers):
        """the petrol car with other answers to 03, 07 and 1902FF; without any, it refuses them"""
        rows = [l for l in (self.d / "petrol.txt").read_text().splitlines() if l.split()[1:3] not in (["7E0", "03"], ["7E0", "07"])]
        (self.d / f"{name}.txt").write_text("\n".join(rows + [f"0.0 7E0 {a}" for a in answers]) + "\n"); return name

    def test_engines_that_answer_in_their_own_way(self):
        """no code is invented and none is lost: 25 of them in many frames, an answer that is filled up, one without the number in front, 43 and nothing else, "wait" (7F 03 78) first, and an engine that knows only the confirmed ones"""
        def read(name, more="", at=40): g = self.go(name, f"0 drive 0;0 shake 0.004;{more}40 yes 60;40 cmd hana.car {{\"action\":\"codes\"}}", 90, FOUND=""); return g["cmds"][at], [q for _, _, q, *_ in g["asked"] if q in CODES]
        many = [f"P0{0x100 + 17 * k:03X}" for k in range(25)]
        for what, answers, confirmed, pending in (
                ("25", ("03 4319" + "".join(c[1:] for c in many), "07 47020171ffff"), many, ["P0171", "U3FFF"]), ("filled up", ("03 43010133000000", "07 4700aaaaaaaaaa"), ["P0133"], []), ("places for three", ("03 43000000000000", "07 47000000000000"), [], []),
                ("an empty place", ("03 430201330000", "07 4700"), ["P0133"], []), ("no number", ("03 43013302440000", "07 4701710301"), ["P0133", "P0244"], ["P0171", "P0301"]), ("no number, four", ("03 430301042001330244", "07 47"), ["P0301", "P0420", "P0133", "P0244"], []), ("43", ("03 43", "07 47"), [], [])):
            with self.subTest(what):
                r, asked = read(self.engine("own", *answers))
                self.assertEqual(([c["code"] for c in r.get("confirmed", [])], [c["code"] for c in r.get("pending", [])], r["could_not_read"], r["no_codes"]), (confirmed, pending, [], [] if confirmed or pending else ["engine"])); self.assertEqual(asked, ["03", "07"])
        r, asked = read(self.engine("own", "03 43010420", "07 4700"), "0 slow 7E0 03 700;"); self.assertEqual(([c["code"] for c in r["confirmed"]], asked), (["P0420"], ["03", "03", "07"]), "it is given time")
        for answer in ("", "07 7f0711"):
            r, asked = read(self.engine("own", "03 4300", *([answer] if answer else []))); self.assertEqual(r["no_codes"], ["engine"]); self.assertIn("pending ones could not be read", r["note"])
        r, _ = read(self.engine("own", "03 4300", "07 4700")); self.assertNotIn("could not be read", r["note"])

    def test_an_engine_that_falls_silent_when_asked_for_codes(self):
        """03 is no question of every day. If the engine's computer goes wrong after it, that is the one to blame, not the innocent one before it; nobody is told that the car moved, and nobody waits half a minute for nothing"""
        codes = 'cmd hana.car {"action":"codes"}'
        g = self.go("petrol", f"0 drive 0;0 stand P;0 shake 0.004;39 ill 7E0 s 03;40 yes 300;40 {codes}", 90, FOUND=""); self.assertEqual(g["cmds"][40]["could_not_read"], ["engine"]); self.assertLess(g["took"][40], 6)
        with tempfile.TemporaryDirectory(dir=self.d) as w:                                                # once may be an accident. The second time it is not
            for n, (asked, never) in enumerate(((1, []), (1, ["ENGINE 03: after it the computer was silent or busy until the car had slept"]), (0, ["ENGINE 03: after it the computer was silent or busy until the car had slept"]))):
                g = self.day("petrol", f"0 drive 0;0 stand P;0 shake 0.004;39 ill 7E0 b 03;40 yes 300;40 {codes};80 {codes};160 cmd hana.car {{}}", 200, w, n, **({} if n else {"FOUND": ""}))
                if asked: self.assertRegex(g["cmds"][80]["error"], "^nothing was asked: the computer that tells the speed"); self.assertLess(g["took"][80], 6)
                self.assertEqual((sum(q == "03" for _, _, q, *_ in g["asked"]), g["cmds"][160].get("never_asked_again", [])), (asked, never), n)
        f = self.file(file_for(self.cars["petrol"]), "own")                                              # with a file of its own, again and again: what was asked before 03 stays
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            for n in range(3):
                g = self.day("petrol", f'0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;' + (f'20 cmd hana.car {{"action":"load","text":"{f}"}};60 {self.LEARN};' if not n else "") + f"199 ill 7E0 b 03;200 {codes};300 cmd hana.car {{}}", 330, w, n, **({} if n else {"FOUND": ""}))
                self.assertFalse([x for x in g["cmds"][300].get("never_asked_again", []) if not x.startswith("ENGINE 03")], n)

    # ---- the fuse ----

    def test_a_computer_that_falls_ill(self):
        """silent, "busy" or "not finished": one question it has answered before, then nothing more until the car has slept. The others go on"""
        f = self.file(file_for(self.cars["petrol"]))
        ill = next(q for t, q in self.cars["petrol"].records if t == "7C0")
        for how in "sbp":
            with self.subTest(how=how):
                g = self.go("petrol", f'0 drive 0;1 yes 85;40 cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};300 ill 7C0 {how};500 cmd hana.car {{}};700 off;1000 well 7C0;1000 usb1;1005 ready;1200 cmd hana.car {{}}', 1300)
                n = [t for t, tx, *_ in g["asked"] if tx == "7C0"]
                self.assertGreater(sum(200 < t < 300 for t in n), 20)
                self.assertLessEqual(sum(300 < t < 700 for t in n), 4, "a question, a control question, and once more when nobody could tell whether the whole car had gone")
                self.assertGreater(sum(400 < t < 700 for t, tx, *_ in g["asked"] if tx == "7E0"), 300)
                self.assertIn("METER", g["cmds"][500]["left_alone_until_the_car_has_slept"])
                self.assertTrue(any("METER" in e and "left alone" in e for e in g["events"]), g["events"][-5:])
                self.assertGreater(sum(t > 1010 for t in n), 10, "after the car has slept it is asked again")
                self.assertNotIn("left_alone_until_the_car_has_slept", g["cmds"][1200])

    def test_the_fuse_survives_a_restart(self):
        f = self.file(file_for(self.cars["petrol"]))
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("petrol", f'0 drive 0;1 yes 85;40 cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};300 ill 7C0 b', 500, folder=w)
            g = self.go("petrol", "0 drive 500;0 ill 7C0 b;100 cmd hana.car {}", 200, folder=w, KEEP=1, EPOCH=1798124400 + 520)
            self.assertIn("METER", g["cmds"][100]["left_alone_until_the_car_has_slept"])

    def test_left_alone_is_not_for_ever(self):
        """the only computer of a car has said busy, and the power is cut before the car has slept. Nobody is left who could tell when it has: so two hours are enough, with and without a restart. Otherwise this car
        would never be read again"""
        text = "".join(l for l in file_for(self.cars["petrol"]).splitlines(True) if not l.startswith("ecu\t") or l.startswith("ecu\tENGINE"))
        start = f'0 drive 0;0 stand P;0 shake 0.004;1 yes 85;20 cmd hana.car {{"action":"load","text":"{self.file(text, "one")}"}};60 {self.LEARN};200 ill 7E0 b'
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.day("petrol", start, 300, w, 0)
            self.assertLess(sum(t > 210 for t, *_ in g["asked"]), 5)
            g = self.go("petrol", "0 drive 200", 200, folder=w, KEEP=1, EPOCH=1798124400 + 400)
            self.assertEqual(len(g["asked"]), 0, "five minutes later it is still left alone")
            g = self.day("petrol", "0 drive 200", 200, w, 1)
            self.assertGreater(len(g["asked"]), 200, "the next day it isn't")
        g = self.go("petrol", start + ";7300 well 7E0;8000 stand D;8000 shake 0.02", 9000)
        self.assertLess(sum(210 < t < 7000 for t, *_ in g["asked"]), 8, "once more a minute later, to see whether it has only been without power for a moment"); self.assertGreater(sum(t > 7500 for t, *_ in g["asked"]), 30)

    def night(self, car, folder, n): self.go(car, "0 off", 120, folder=folder, KEEP=1, LOOP=1, EPOCH=1798124400 + n * 86400 + 40000)

    def test_a_number_that_makes_a_computer_ill(self):
        """what 2191 did to the author's charger: after one number a computer says "busy" to everything until the car has slept. It is asked once, not once a day; its neighbours come back the next morning"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:                                          # a Leaf of another year: nobody touches anything
            asked, others = 0, []
            for n in range(5):
                g = self.day("leaf", f"0 ill 784 b 221121;0 odo {40000 + n * 100};0 ready;300 drive 60;350 cmd hana.car {{}};360 cmd hana.sync {{}}", 420, w, n, LOOP=1)
                asked += sum((tx, q) == ("784", "221121") for _, tx, q, *_ in g["asked"])
                others.append(len({q for _, tx, q, *_ in g["asked"] if tx == "784"}))
                if not n: self.assertIn("never again: INVERTER 784 221121 made its computer go wrong", " ".join(g["events"]))
                self.assertTrue(any("INVERTER 221121" in x for x in g["cmds"][350]["never_asked_again"]), g["cmds"][350])
                self.night("leaf", w, n)
            self.assertEqual(asked, 1)
            self.assertGreater(min(others[1:]), 25, others)

    def test_an_ill_number_of_a_loaded_file(self):
        """the same in another car, whether the file names the number or the car's own list. Neither "learn again" nor another file for the same car brings it back"""
        nums = sorted(q for t, q in self.cars["petrol"].records if t == "7C0")
        for how in "bs":
            with self.subTest(how), tempfile.TemporaryDirectory(dir=self.d) as w:
                asked = []
                for n in range(4):
                    f = self.file(file_for(self.cars["petrol"], ident="daihatsu-other" if n > 1 else "daihatsu-sample", extra=f"num\t7C0\t{nums[1]}\n" if n == 3 else ""), f"ill{n}")
                    load = f'20 cmd hana.car {{"action":"load","text":"{f}"}};' if n != 1 else ""
                    g = self.day("petrol", f'0 drive 0;0 stand P;0 shake 0.004;0 ill 7C0 {how} {nums[1]};1 yes 1000;{load}60 cmd hana.car {{"action":"learn","text":"again"}};200 cmd hana.car {{}}', 400, w, n)
                    asked.append([q for _, tx, q, *_ in g["asked"] if tx == "7C0"])
                    self.night("petrol", w, n)
                self.assertEqual([a.count(nums[1]) for a in asked], [1, 0, 0, 0])
                self.assertTrue(all(set(nums) - {nums[1]} <= set(a) for a in asked[1:]), "the others are read")

    def test_the_driver_switches_off_right_after_a_number(self):
        """because warning lights have come on, or just so: nobody can tell. So that number gets one more chance, when Muse asks for it, not one every day. If it answers then, nothing is held against it"""
        q = sorted(q for t, q in self.cars["petrol"].records if t == "7C0")[1]
        f = self.file(file_for(self.cars["petrol"]))
        start = lambda ill: f'0 drive 0;0 stand P;0 shake 0.004;{ill}1 yes 1000;20 cmd hana.car {{"action":"learn","text":"again"}};80 cmd hana.car {{"action":"learn","text":"again"}}'
        for harmless in (False, True):
            with self.subTest(harmless=harmless), tempfile.TemporaryDirectory(dir=self.d) as w:
                asked = []
                for n in range(5):
                    plan = start(f"0 ill 7C0 o {q};" if not n or not harmless else "")
                    g = self.day("petrol", plan if n else plan.replace(f"20 {self.LEARN[:-1]}", f'10 cmd hana.car {{"action":"load","text":"{f}"}};20 {self.LEARN[:-1]}'), 200, w, n)
                    asked.append(sum((tx, r) == ("7C0", q) for _, tx, r, *_ in g["asked"]))
                self.assertEqual(asked[0], 1)
                if harmless: self.assertGreater(min(asked[1:]), 3); self.assertNotIn(f"7C0:{q}".encode(), (pathlib.Path(w) / "nv.bin").read_bytes())
                else: self.assertLessEqual(sum(asked), 2, asked)

    def test_a_number_that_turns_bad_later(self):
        """it had been all right for days. Once may be an accident; when it happens again after the same number, that is it"""
        nums = sorted(q for t, q in self.cars["petrol"].records if t == "7C0")
        f = self.file(file_for(self.cars["petrol"]))
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            asked = []
            for n in range(6):
                load = f'20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}};' if not n else ""
                g = self.day("petrol", f'0 drive 0;0 stand P;0 shake 0.004;{"0 ill 7C0 b " + nums[1] + ";" if n > 1 else ""}1 yes 1000;{load}200 drive 100;200 shake -1', 400, w, n)
                asked.append(sum((tx, q) == ("7C0", nums[1]) for _, tx, q, *_ in g["asked"]))
                self.night("petrol", w, n)
            self.assertGreater(min(asked[:2]), 3); self.assertLessEqual(max(asked[2:4]), 2); self.assertEqual(asked[4:], [0, 0], asked)

    def test_the_recorders_own_numbers_are_never_to_blame(self):
        """the Leaf's battery computer says "busy" on the road: left alone for the day, but without its answer there would be no recording: the next day it is asked again"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            for n in range(3):
                g = self.day("leaf", f"0 odo {40000 + n * 100};0 ready;60 drive 60;200 ill 79B b", 400, w, n, LOOP=1)
                self.assertGreater(sum((tx, q) == ("79B", "2101") for t, tx, q, *_ in g["asked"] if t < 200), 20)
                self.night("leaf", w, n)

    # ---- chassis numbers ----

    def test_a_chassis_number_among_the_cars_own(self):
        """a maker may keep it in any number of its lists. It is known by its form: thrown away before anybody sees it, and never asked for again"""
        nums = sorted(q for t, q in self.cars["petrol"].records if t == "7C0")
        f = self.file(file_for(self.cars["petrol"], extra=f"sig\tmystery\t7C0\t{nums[1]}\t0\tu8\t1\t0\t\t1\t0\t\t\t0\tnobody knows\t\n"))
        for vin, there in (("JT1ZZ99Z0A1234567", 1), ("\x05WVWZZZ1KZ6W123456\0\0", 1), ("XTA21099043ABC1234", 1), ("AB12-1234567", 1), ("ZE1-123456   ", 1), ("PART 8K0907115A 0010", 0), ("AAAAAAAAAAAAAAAAAAAAAA", 0), ("00000000000000000000", 0), ("12-345678", 1), ("1-123456", 0)):
            with self.subTest(vin), tempfile.TemporaryDirectory(dir=self.d) as w:
                h = vin.encode().hex()
                plan = f'0 drive 0;0 stand P;0 shake 0.004;1 set 7C0 {nums[1]} 61{nums[1][2:]}{h};1 yes 1000;'
                g = self.day("petrol", plan + f'20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}};150 cmd hana.car {{"names":"mystery"}};170 cmd hana.sync {{}};180 cmd hana.car {{}};200 cmd hana.sync {{}}', 300, w, 0)
                n = sum((tx, q) == ("7C0", nums[1]) for _, tx, q, *_ in g["asked"])
                if there:
                    self.assertEqual(n, 1)
                    self.assertNotIn(h, g["raw"]); self.assertNotIn(vin.strip(), json.dumps(g["cmds"]) + g["log"])
                    self.assertIn("holds a chassis number", " ".join(g["events"])); self.assertIn("holds a chassis number", json.dumps(g["cmds"][180]))
                    g = self.day("petrol", plan + '60 cmd hana.car {"action":"learn","text":"again"}', 200, w, 1)
                    self.assertNotIn(("7C0", nums[1]), {(tx, q) for _, tx, q, *_ in g["asked"]})
                else: self.assertGreater(n, 1); self.assertIn(h, g["raw"])

    # ---- all of it together ----

    TROUBLE = ("lose", "lose", "shy", "jam", "go", "link", "talk", "ill")
    def random_day(self, r, bad, load, seconds=900):
        """a plan: stops and departures at any moment, a driver who touches the button or doesn't, what a radio and a car can do in between, and an assistant that wants everything"""
        t, p = 0.0, [(0, "drive 0"), (0, "stand P"), (0, "shake 0.004"), *([(0, f"ill {bad[0]} {bad[2]} {bad[1]}")] if bad else [])]
        def add(wait, word):
            nonlocal t
            t += wait; p.append((round(t, 2), word))
        if load: add(20, f'cmd hana.car {{"action":"load","text":"{load}"}}')
        while t < seconds:
            if r.random() < .6: add(r.uniform(0, 5), f"yes {r.uniform(5, 200):.0f}")
            for _ in range(r.randint(1, 5)):                                                         # it stands
                add(r.uniform(1, 25), "cmd hana.car " + r.choice(['{"action":"learn"}', '{"action":"learn","text":"again"}', '{"action":"codes"}', '{"names":"watched"}', '{"names":"watched"}', '{"action":"test","text":"lights on"}', '{"action":"before"}']))
                if r.random() < .5:
                    what, tx = r.choice(self.TROUBLE), r.choice(("7E0", "7E1", "7E2", "7C0", "7C4", "713", "7B0", "7B6"))
                    if what == "link": add(r.uniform(0, 3), "link0"); add(r.choice((.3, 3, 40)), "link1")
                    elif what == "talk": add(r.uniform(0, 3), "talk1"); add(r.uniform(3, 30), "talk0")
                    elif what == "ill" and tx != bad[0]: add(r.uniform(0, 3), f"ill {tx} {r.choice('sbp')}"); add(r.uniform(5, 60), f"well {tx}")
                    elif what == "ill": pass
                    else: add(r.uniform(0, 3), f"{what} {tx}" + {"lose": f" {r.randint(1, 3)}", "shy": f" {r.randint(1, 5)}", "jam": f" {r.randint(200, 6000)}"}.get(what, ""))
            add(r.uniform(.3, 10), f"stand {r.choice('PDN')}")
            push, top = r.uniform(.8, 2.2), r.uniform(10, 60)                                        # and drives off: m/s2, km/h
            add(r.uniform(0, 3), f"shake {r.choice((0.013, 0.03, 0.06))}")
            for k in range(1, int(top / 3.6 / push / .1) + 1): add(.1, f"speed {k * .1 * push * 3.6:.1f}")
            if r.random() < .4: add(r.uniform(0, 30), "cmd hana.car " + r.choice(('{"action":"learn"}', '{"action":"codes"}', '{"names":"watched"}')))
            if r.random() < .3: add(r.uniform(0, 20), "link0"); add(r.uniform(.3, 20), "link1")
            add(r.uniform(5, 40), f"drive {r.randint(120, 500)}")
            add(r.uniform(20, 200), f"speed {top:.0f}")
            for v in (top * .6, top * .3, 3): add(1, f"speed {v:.1f}")
            add(1, f"stand {r.choice('PPDN')}"); add(r.uniform(0, 2), f"shake {r.choice((0.004, 0.004, 0.008, 0.02))}")
        return ";".join(f"{a} {w}" for a, w in p), t + 30

    def test_random_days(self):
        """one gadget for days, two cars of a family, now and then the other one's file. SEEDS=30 for more. Whatever happens: on the road only what this very car has answered while it stood, the brakes only while it stands,
        and what has made a computer ill is not asked again on any day"""
        for seed in range(1, 2 * int(os.environ.get("SEEDS", "3")) + 1):
            with self.subTest(seed=seed), tempfile.TemporaryDirectory(dir=self.d) as w:
                r = random.Random(seed)
                a, b, _ = self.pair(r.choice(("petrol", "petrol", "hybrid", "electric")))
                files, answered, bad = {}, {}, {}
                for name, c, make in (("familyA", a, "toyota"), ("familyB", b, "toyota")):
                    brakes = min(q for t, q in c.records if t == c.address["ABS"][0])
                    files[name] = self.file(file_for(c, make=make, ident=f"{make}-{name.lower()}", extra=f"sig\twatched\t{c.address['ABS'][0]}\t{brakes}\t0\tu8\t1\t0\t\t1\t0\t\t\t1\tbrakes\t\n"), name)
                    k = r.choice(sorted(k for k in c.records if k[0] == c.address["CLIMATE"][0]))
                    bad[name], answered[name] = (*k, r.choice("bs")), set()
                often = {n: 0 for n in files}
                for n in range(5):
                    name = r.choice(("familyA", "familyA", "familyB")) if n else "familyA"
                    load = files[r.choice(("familyA", "familyB")) if r.random() < .3 else name] if not n or r.random() < .4 else None
                    (plan, seconds), lat = self.random_day(r, bad[name], load), r.choice((45, 60, 120, 200))
                    g = self.day(name, plan, seconds, w, n, LAT=lat)
                    c, wrong, began, last = {"familyA": a, "familyB": b}[name], set(), -9, 0
                    has = set(c.records) | set(c.lists)
                    for t, tx, q, gear, v in g["asked"]:
                        if v and not last: began = t
                        last = v
                        if v == 0 or t - began < 0.5 + lat / 1000: answered[name] |= {(tx, q)} & has
                        elif q[:2] != "01" and (tx, q) not in answered[name] and (tx, q) != ("79B", "2101"): wrong.add((tx, q))
                    faces = {k for k in wrong if k[0] in ("7E0", "7E1", "7E2", "7E3")}                    # by these a car shows whether it is the same
                    self.assertLessEqual(len(faces), 3); self.assertEqual(wrong - faces, set(), (seed, n, name))
                    often[name] += sum((tx, q) == bad[name][:2] for _, tx, q, *_ in g["asked"])
                    self.night(name, w, n)
                self.assertLessEqual(max(often.values()), 3, (often, bad))                               # a lost answer hides it, and a car that is switched off in that moment

    def moving_day(self, r, files, load, seconds=700):
        """like random_day, but now and then gadget and adapter go into the other car while the gadget runs on its own battery. Also returns in which car it is from when on"""
        t, p, here, where = 0.0, [(0, "drive 0"), (0, "stand P"), (0, "shake 0.004")], "familyA", [(0, "familyA")]
        def add(wait, word):
            nonlocal t
            t += wait; p.append((round(t, 2), word))
        put = lambda f: f'cmd hana.car {{"action":"load","text":"{f}"}}'
        if load: add(20, put(load))
        while t < seconds:
            if r.random() < .6: add(r.uniform(0, 5), f"yes {r.uniform(5, 200):.0f}")
            for _ in range(r.randint(1, 4)):
                add(r.uniform(1, 25), "cmd hana.car " + r.choice(['{"action":"learn"}', '{"action":"learn","text":"again"}', '{"action":"codes"}', '{"names":"watched"}', '{"names":"watched"}', '{"action":"before"}']))
                if r.random() < .4:
                    what, tx = r.choice(self.TROUBLE), r.choice(("7E0", "7E1", "7E2", "7C0", "7C4", "713", "7B0", "7B6"))
                    if what == "link": add(r.uniform(0, 3), "link0"); add(r.choice((.3, 3, 40)), "link1")
                    elif what == "talk": add(r.uniform(0, 3), "talk1"); add(r.uniform(3, 30), "talk0")
                    elif what == "ill": add(r.uniform(0, 3), f"ill {tx} {r.choice('sbp')}"); add(r.uniform(5, 60), f"well {tx}")
                    else: add(r.uniform(0, 3), f"{what} {tx}" + {"lose": f" {r.randint(1, 3)}", "shy": f" {r.randint(1, 5)}", "jam": f" {r.randint(200, 6000)}"}.get(what, ""))
            if r.random() < .15: add(r.uniform(1, 10), 'cmd hana.configure {"adapter":"forget"}')
            if r.random() < .15: add(r.uniform(1, 10), put(files[r.choice(("familyA", "familyB"))]))
            if r.random() < .5:
                add(r.uniform(1, 10), "link0"); here = "familyB" if here == "familyA" else "familyA"
                add(r.uniform(2, 60), f"swap {self.d}/{here}.txt"); where.append((t, here)); add(r.uniform(.5, 20), "link1")
            add(r.uniform(.3, 10), f"stand {r.choice('PDN')}")
            push, top = r.uniform(.8, 2.2), r.uniform(10, 60)
            add(r.uniform(0, 3), f"shake {r.choice((0.013, 0.03, 0.06))}")
            for k in range(1, int(top / 3.6 / push / .1) + 1): add(.1, f"speed {k * .1 * push * 3.6:.1f}")
            if r.random() < .4: add(r.uniform(0, 30), "cmd hana.car " + r.choice(('{"action":"learn"}', '{"action":"codes"}', '{"names":"watched"}')))
            if r.random() < .3: add(r.uniform(0, 20), "link0"); add(r.uniform(.3, 20), "link1")
            add(r.uniform(20, 120), f"speed {top:.0f}")
            for v in (top * .6, top * .3, 3): add(1, f"speed {v:.1f}")
            add(1, f"stand {r.choice('PPDN')}"); add(r.uniform(0, 2), f"shake {r.choice((0.004, 0.004, 0.008, 0.02))}")
        return ";".join(f"{a} {w}" for a, w in p), t + 30, where

    def test_the_running_gadget_changes_cars(self):
        """on the road only what the car it is in right now has answered. The seeds are the ones with which a list was once taken for that of the other car, and its brakes were asked at 40 km/h; SEEDS=30 for more. The one
        exception is named in the README: a driver of the second car who has touched the button under the first one's make"""
        for seed in (712, 1284, 4412, 4752, 930, 2778, 3812, 3688, *range(1, int(os.environ.get("SEEDS", "0")) + 1)):
            with self.subTest(seed=seed), tempfile.TemporaryDirectory(dir=self.d) as w:
                r = random.Random(seed * 77 + 5)
                a, b, _ = self.pair(r.choice(("petrol", "petrol", "hybrid", "electric")))
                files, cars, answered = {}, {"familyA": a, "familyB": b}, {"familyA": set(), "familyB": set()}
                for name, c, make in (("familyA", a, "toyota"), ("familyB", b, r.choice(("toyota", "vw")))):
                    brakes = min(q for t, q in c.records if t == c.address["ABS"][0])
                    t = file_for(c, make=make, ident=f"{make}-{name.lower()}", extra=f"sig\twatched\t{c.address['ABS'][0]}\t{brakes}\t0\tu8\t1\t0\t\t1\t0\t\t\t1\tbrakes\t\n")
                    if name == "familyB": t = t.replace("\t746\t7B0\tfree", "\t746\t7B0\tparked").replace(*(("", "") if make == "vw" else ("\t714\t77E\tfree", "\t714\t77E\tparked")))
                    files[name] = self.file(t, name)
                for n in range(3):
                    lat = r.choice((45, 60, 120, 200))
                    plan, seconds, where = self.moving_day(r, files, files["family" + r.choice("AB")] if not n or r.random() < .3 else None)
                    g = self.day("familyA", plan, seconds, w, n, LAT=lat)
                    wrong, began, last = set(), -9, 0
                    for t, tx, q, gear, v in g["asked"]:
                        name = [x for s, x in where if s <= t][-1]; c = cars[name]
                        if v and not last: began = t
                        last = v
                        if v == 0 or t - began < 0.5 + lat / 1000: answered[name] |= {(tx, q)} & (set(c.records) | set(c.lists))
                        elif q[:2] != "01" and (tx, q) not in answered[name] and (tx, q) != ("79B", "2101") and tx not in ("7E0", "7E1", "7E2", "7E3"): wrong.add((name, round(t), tx, q, v))
                    self.assertEqual(sorted(wrong), [], (seed, n))
                    self.night("familyA", w, n)

    # ---- the speed of the bus ----

    def test_a_bus_at_another_speed(self):
        """a file says 250 kbit/s, and nobody knows whether that is true. One question at the wrong speed disturbs every computer on the bus, so none goes out on the road, and in a car that stands not before the
        driver's touch. If nobody understands it, that was the only one"""
        slow = lambda car: self.file(file_for(self.cars[car]).replace("bus\t11\t500", "bus\t11\t250"), f"slow-{car}")
        load = lambda car: f'cmd hana.car {{"action":"load","text":"{slow(car)}"}}'
        g = self.go("petrol", f"0 drive 200;20 {load('petrol')};700 off;760 usb1", 900)                          # wrong, and nobody touches anything
        self.assertEqual((g["wrong_speed"], g["wrong_speed_moving"]), (0, 0))
        g = self.go("petrol", f"0 drive 200;1 yes 1e6;20 {load('petrol')}", 1400)                                # a driver who touches the button at every red light
        self.assertGreater(g["touched"], 0); self.assertEqual(g["wrong_speed_moving"], 0); self.assertLessEqual(g["wrong_speed"], g["touched"])
        g = self.go("petrol", f"0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 {load('petrol')};60 {self.LEARN};300 cmd hana.car {{}}", 900)
        self.assertLessEqual(g["wrong_speed"], g["touched"]); self.assertEqual(g["wrong_speed_moving"], 0)
        self.assertGreater(g["cmds"][60]["still_to_ask"], 0); self.assertIn("250 kbit/s", g["cmds"][60]["next"])
        for car in ("petrol", "electric"):                                                              # and in a car where it is right
            with self.subTest(car), tempfile.TemporaryDirectory(dir=self.d) as w:
                g = self.day(car, f"0 drive 0;0 stand P;0 shake 0.004;1 yes 1e6;20 {load(car)};60 {self.LEARN};110 {self.LEARN};200 drive 100;200 shake -1;300 link0;310 link1;600 cmd hana.status {{}}", 700, w, 0, KBIT=250)
                self.assertEqual((g["wrong_speed"], g["cmds"][110]["still_to_ask"], g["cmds"][600]["payload"]["recorder"]), (0, 0, "reading"), g["cmds"][110])
                self.assertGreater(len(self.on_the_road([a for a in g["asked"] if a[0] > 330])), 5, "also after the link was lost for a moment")
                self.night(car, w, 0)
                g = self.day(car, "0 speed 60;0 shake 0.05;100 stand D;100 shake 0.004;160 speed 60;160 shake 0.05;300 yes 1e6;300 stand P;300 shake 0.004;400 speed 60;400 shake 0.05", 500, w, 1, KBIT=250)
                self.assertFalse([a for a in g["asked"] if a[0] < 300], "the next day it may be another car, whose bus is faster: not before the driver has said so")
                self.assertGreater(sum(t > 330 for t, *_ in g["asked"]), 100); self.assertGreater(sum(t > 440 for t, *_ in g["asked"]), 50, "from then on also on the road")
                self.assertEqual(g["wrong_speed"], 0)
        # five minutes later gadget and adapter are in another car, whose bus is faster and which is already moving: one question, not ten minutes of them
        self.pair()
        g = self.go("petrol", f"0 drive 0;0 stand P;0 shake 0.004;1 yes 100;20 {load('petrol')};60 {self.LEARN};200 drive 100;200 shake -1;400 link0;690 swap {self.d}/familyB.txt;690 kbit 500;691 speed 60;691 shake 0.05;695 link1", 1100, KBIT=250)
        self.assertLessEqual(g["wrong_speed"], 1); self.assertLessEqual(g["wrong_speed_moving"], 2, "the order to the adapter, and the question")

    # ---- leaving a car alone ----

    PARKS = "300 stand P;300 shake 0.004;300 set 7E0 010C 410c0000"      # and the engine is off
    def test_no_switch_no_worry(self):
        """a car whose switch nobody can read: a minute after the USB power has gone it is left alone; standing for ten minutes, one question a minute; for an hour, none. As long as its engine runs none of that holds: somebody
        waits in it with the heating on, and nothing on the screen may stand still"""
        g = self.go("petrol", f"0 drive 200;{self.PARKS};300 usb0", 1500)
        self.assertLess(max(t for t, *_ in g["asked"]), 380)
        g = self.go("petrol", f"0 drive 200;{self.PARKS}", 6000)
        late = [t for t, *_ in g["asked"] if t > 960]
        self.assertLessEqual(sum(1000 < t < 3000 for t in late), 2000 / 60 + 3)
        self.assertGreater(sum(1000 < t < 3000 for t in late), 20)
        self.assertLess(max(t for t, *_ in g["asked"]), 300 + 3600 + 150)
        g = self.go("petrol", f"0 drive 200;{self.PARKS};1500 set 7E0 010C;1500 shake 0.03;1500 speed 30", 1700)      # and when it drives on, the recording is there within half a minute
        self.assertGreater(sum(1540 < t < 1600 for t, *_ in g["asked"]), 60)
        g = self.go("petrol", "0 drive 200;300 stand P;300 shake 0.004;400 usb0;500 usb1", 5000)                      # an hour and a quarter of waiting with the engine on
        n = [sum(m * 60 <= t < m * 60 + 60 for t, *_ in g["asked"]) for m in range(6, 83)]
        self.assertGreater(min(n), 100, n); self.assertFalse([e for e in g["events"] if "ended" in e])

    def per_hour(self, g, hours): return [sum(h * 3600 <= t < h * 3600 + 3600 for t, *_ in g["asked"]) for h in range(hours)]

    def test_no_program_keeps_a_parked_car_awake(self):
        """its USB socket stays live, its computers would answer all night. Whatever a background program calls, and however often, is nobody at the car: ten minutes, then once a minute, after an hour nothing"""
        for calls in ('5 hana.configure {"brightness":40}', '60 hana.configure {"brightness":40}', '60 hana.mark {"text":"parked"}', '60 hana.record {"items":"temps","interval_s":2,"minutes":5}', '300 hana.alert {"value":"speed","above":130}'):
            with self.subTest(calls):
                n = self.per_hour(self.go("petrol", f"0 drive 200;{self.PARKS};400 loop {calls}", 8 * 3600), 8)
                self.assertGreater(n[0], 1000); self.assertLess(n[1], 70); self.assertEqual(sum(n[2:]), 0, n)

    def test_the_drivers_word_doesnt_keep_it_awake(self):
        """the driver has said "parked", everything has been learnt, and then nobody comes back until morning. While Muse works with them, it goes on"""
        f = self.file(file_for(self.cars["petrol"]))
        start = f'0 drive 0;0 stand P;0 shake 0.004;0 set 7E0 010C 410c0000;1 yes 60;20 cmd hana.car {{"action":"load","text":"{f}"}};60 cmd hana.car {{"action":"learn"}}'
        g = self.go("petrol", start, 6 * 3600)
        n = self.per_hour(g, 6)
        self.assertGreater(n[0], 1000); self.assertLess(n[1], 70); self.assertEqual(sum(n[2:]), 0, n)
        g = self.go("petrol", start + "".join(f';{t} cmd hana.car {{"action":"test","text":"lights on"}}' for t in range(300, 2700, 300)), 2 * 3600)
        self.assertGreater(sum(2400 < t < 2700 for t, *_ in g["asked"]), 300, "forty minutes later")
        self.assertTrue(all("error" not in g["cmds"][t] for t in range(300, 2700, 300)), g["cmds"][2400])

    def test_a_mark_of_a_person_wakes_it(self):
        """after twenty minutes of standing somebody says "mark this moment": that is a person at the car, so the row is written at once"""
        g = self.go("petrol", '0 drive 200;' + self.PARKS + ';1500 cmd hana.mark {"text":"here"};1530 cmd hana.sync {}', 1700)
        self.assertTrue(any("here" in r for r in g["rows"]))
        self.assertGreater(sum(1500 < t < 1560 for t, *_ in g["asked"]), 20)

    def test_a_red_light_is_no_parking(self):
        g = self.go("petrol", "0 drive 200;300 stand D;480 speed 30", 700)
        self.assertGreater(sum(400 < t < 480 for t, *_ in g["asked"]), 100)

    # ---- long addresses, as Honda has them ----

    LONG = {"ENGINE": ("18DA10F1", "18DAF110"), "TRANS": ("18DA1EF1", "18DAF11E"), "HYBRID": ("18DA01F1", "18DAF101"), "METER": ("18DA60F1", "18DAF160"), "CLIMATE": ("18DA98F1", "18DAF198"), "ABS": ("18DA28F1", "18DAF128"), "BODY": ("18DA77F1", "18DAF177")}

    def test_long_addresses(self):
        """29-bit addresses: found by itself, learnt and recorded. Also with adapters that take no header of 8 digits (CLONE29=0), or can't be told where to ask for the rest of a long answer (1)"""
        c = othercar.Car(3, "petrol", address=self.LONG)
        othercar.write(self.d / "honda.txt", c, othercar.Journey(900, 3, "petrol"))
        t = STANDARD.replace("car\tstandard-obd\tAny car with standard OBD\tother", "car\thonda-sample\tInvented car with long addresses\tpetrol").replace("bus\t11", "bus\t29").replace("\t7E0\t", "\t18DA10F1\t").replace("\t7E8\t", "\t18DAF110\t").replace(
            "ecu\tENGINE\t18DA10F1\t18DAF110\tfree\t5\t0100-01E0\tengine\n", c.ecus())
        f = self.file(t, "honda")
        for clone in (None, "0", "1"):
            with self.subTest(clone=clone):
                g = self.go("honda", f'0 drive 0;1 yes 85;30 cmd hana.car {{}};40 cmd hana.car {{"action":"load","text":"{f}"}};70 cmd hana.car {{"action":"learn"}};300 cmd hana.car {{}};310 cmd hana.car {{"names":"speed,rpm"}}', 600, **({"CLONE29": clone} if clone else {}))
                self.assertEqual(g["cmds"][30]["car"]["id"], "standard-obd-29")
                self.assertEqual(g["cmds"][300]["car"]["id"], "honda-sample")
                got = {(tx, q) for _, tx, q, *_ in g["asked"]}
                own = {k for k in c.records if k[0] != "18DA28F1"}
                self.assertLessEqual(own, got)
                self.assertNotIn("18DA28F1", {t for t, _ in got}, "the brakes' own lists are nobody's business")
                self.assertGreater(g["cmds"][310]["values"]["rpm (rpm)"], 400)
                road = self.on_the_road(g["asked"])
                self.assertIn("18DA60F1", {t for t, _ in road}); self.assertNotIn("18DA77F1", {t for t, _ in road})
                rows = {}
                for l in g["raw"].splitlines():
                    p = l.split(",")
                    if len(p) == 4 and p[1].startswith("18DA"): rows.setdefault((p[1], p[2]), set()).add(len(p[3]) // 2)
                for k, parts in c.records.items():
                    if k in rows: self.assertEqual(rows[k], {sum(abs(p["n"]) for p in parts)}, f"{k}: whole answers")
                self.assertGreater(len(rows), 25)

    # ---- the adapter ----

    def test_odd_answers_of_the_adapter(self):
        """after a long answer the adapter says something odd to the next setting: that is asked again, the link stays, and the list of events says what this adapter stumbles over"""
        for garble in (1, 2):
            with self.subTest(garble=garble):
                g = self.go("leaf", "0 set 792 2103 6103%s;0 ready;200 drive 60" % ("11223344" * 40), 1000, LOOP=1, GARBLE=garble)
                self.assertGreater(sum((tx, q) in (("792", "2103"), ("79B", "2102")) for _, tx, q, *_ in g["asked"]), 5)
                self.assertFalse([e for e in g["events"] if "adapter link" in e or "connected" in e])
                notes = [e for e in g["events"] if "did not take AT" in e]
                self.assertTrue(1 <= len(notes) <= 2, g["events"])
                self.assertIn("?" if garble == 2 else "793 2F", notes[0])
                self.assertGreater(len(g["rows"]), 180)


if __name__ == "__main__":
    unittest.main()
