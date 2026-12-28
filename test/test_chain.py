#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The way of NEWCAR.md, from end to end, on invented cars that nobody has told the analysis about (othercar.py: other addresses, scales, offsets and byte orders for every seed, among constants,
counters and noise): hanadata.py car new writes the first file, the gadget learns the car while it is parked, the driver works five switches and reads three numbers aloud, 40 minutes of driving,
car study, write, load, prove. What it says is compared with what the car really did, the values, too: a name is right only if its number is. CARS=12 python3 test/test_chain.py -v  prints the numbers
that stand in NEWCAR.md and README.md for 36 cars, rounded, CARS=220 (half an hour) those for 660."""
import collections, gzip, importlib.util, json, os, pathlib, re, shutil, subprocess, sys, unittest
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import othercar, test_car, test_othercars

HANA, CARS, KINDS, BEGIN = test_car.HANA, int(os.environ.get("CARS", "3")), ("petrol", "hybrid", "electric"), 1798124400      # the simulated gadget starts at this moment, and the journey with it
spec = importlib.util.spec_from_file_location("hanadata", HANA / "hanadata.py")
D = importlib.util.module_from_spec(spec)
spec.loader.exec_module(D)
SWITCHES = {"lights": "lights", "brake": "brake pedal", "door": "driver's door", "left": "left indicator", "ac": "air conditioner"}      # the car's word: the driver's
KIND = {"speed": "speed", "rpm": "rpm", "coolant": "coolant", "oil": "oil", "intake": "intake", "accelerator": "pedal", "throttle": "pedal", "torque": "load", "load": "load", "boost": "load", "volts": "v12", "fuel": "fuel", "odo": "distance",
        "trip": "distance", "outside": "outside", "ratio": "ratio", "turbine": "turns", "wheelTurns": "turns", "motorRpm": "turns", "soc": "soc", "packVolts": "volts", "current": "power", "motorTorque": "force", "runtime": "time", "gear": "gear"}
SAID = {"accelerator": "pedal", "throttle": "pedal", "engineLoad": "load", "intakePressure": "load", "engineSeconds": "time", "gearRatio": "ratio", "coolantTemp": "coolant", "intakeTemp": "intake", "fuelLevel": "fuel", "odo": "distance", "trip": "distance", "amps": "power"}
SWITCH = {"brake": "brakePedal", "lights": "headlights", "left": "blinkerLeft", "door": "doorDriver", "ac": "acSwitch", "clutch": "acSwitch"}
# what a name says in this moment of the journey, and how far it may be off. The official pedal and tank have scales of their own (othercar.standards)
VALUE = {"speed": ("speed", 1, 0, 1.2), "rpm": ("rpm", 1, 0, 60), "coolantTemp": ("coolant", 1, 0, 1.6), "intakeTemp": ("intake", 1, 0, 1.6), "engineLoad": ("load", 1, 0, 3), "throttle": ("throttle", 1, 0, 2), "accelerator": ("accelerator", 160 / 255, 30 / 2.55, 2), "v12": ("volts", 1, 0, 0.2),
         "intakePressure": ("boost", 1, 0, 3), "fuelLevel": ("fuel", 100 / 30, 0, 2), "odo": ("odo", 1, 0, 1.3), "trip": ("trip", 1, 0, 1.3), "outside": ("outside", 1, 0, 1.2), "soc": ("soc", 1, 0, 1.3), "dash": ("soc", 1, 0, 1.3), "volts": ("packVolts", 1, 0, 5), "battAmps": ("current", 1, 0, 8),
         "engineSeconds": ("runtime", 1, 0, 3), "runSeconds": ("runtime", 1, 0, 3), "clearedKm": ("trip", 1, 812, 1.3)}


def tool(w, *a, code=0):
    r = subprocess.run([sys.executable, w / "hanadata.py", *a], capture_output=True, text=True, env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
    if r.returncode != code: raise AssertionError(f"{a}: {r.stderr[-1500:]}{r.stdout[-300:]}")
    return r.stdout


def make(d, sim, kind, seed, seconds=2400, empty=False):
    """the gadget in one invented car, as NEWCAR.md has it: its raw record, as it arrives in the workspace. empty: the engine's computer answers the question for its list, and nothing is in it"""
    w = d / f"{kind}-{seed}{'-empty' * empty}"
    (w / "cars").mkdir(parents=True)
    for x in ("hanadata.py", "hanacar.py"): shutil.copy(HANA / x, w)
    shutil.copy(HANA / "cars/standard-obd.car.tsv", w / "cars")
    if empty:                                              # so the gadget has taken it for a car with official numbers, and has recorded something
        (w / "logs/raw/2026-12-24").mkdir(parents=True)
        (w / "logs/raw/2026-12-24/20261224-230000-000.csv").write_text('# hana-raw 1, start 2026-12-24T23:00:00+0900, trip 20261224-230000, part 0. x\n# gadget {"version":"0.6.0","car":"standard-obd","uptime_s":60}\ns,ecu,request,hex\n1.0,7E0,0100,00000000\n')
    tool(w, "car", "new", "daihatsu-sample", "Invented car", kind, *["official"] * (empty and kind == "electric"))
    c, t, steps, said = othercar.Car(seed, kind), 130, [], []
    for what, word in SWITCHES.items():
        for k in range(6): steps.append((t, what, k % 2 == 0)); said.append((t + 2, f"{word} {'off' if k % 2 else 'on'}")); t += 14
    parked = t + 20
    j = othercar.Journey(parked + seconds, seed, kind, parked=parked, steps=steps)
    othercar.write(w / "rec.txt", c, j)
    if empty: (w / "rec.txt").write_text("0.0 7E0 0100 410000000000\n" + (w / "rec.txt").read_text())
    at, end = lambda q, s: j.q[q][int(s / othercar.STEP)], parked + seconds - 20      # back in P: once more the odometer and the charge, then the car is switched off, and the last part of the record is closed
    said += [(100, f"odometer={int(at('odo', 100))} km"), (end, f"odometer={int(at('odo', end))} km"), (116, f"outside={round(at('outside', 116))} C")]
    if kind != "petrol": said += [(108, f"charge={round(at('soc', 108))} %"), (end + 8, f"charge={round(at('soc', end + 8))} %")]
    plan = f'0 drive 0;1 yes 1e6;{60 if c.standard else 20} cmd hana.car {{"action":"load","text":"{w}/cars/daihatsu-sample.car.tsv"}};' + "".join(f'{x} cmd hana.car {{"action":"learn"}};' for x in (80, 92)) + ";".join(f'{t} cmd hana.car {{"action":"test","text":"{x}"}}' for t, x in sorted(said)) + f";{end + 18} off"
    r = subprocess.run([sim, w / "rec.txt", "plan"], cwd=w, capture_output=True, text=True, timeout=600, env={**os.environ, "TZ": "JST-9", "PLAN": plan, "HOURS": str((parked + seconds + 60) / 3600), "LOOP": "0"})
    if r.returncode: raise RuntimeError(r.stderr[-800:])
    learnt = [json.loads(l.split(" => ", 1)[1]) for l in (w / "cmds.txt").read_text().splitlines() if '"action":"learn"' in l]
    raw = w / "logs/raw/2026-12-25"
    raw.mkdir(parents=True)
    for x in (w / "fs/q").glob("log-raw@*"): shutil.copy(x, raw / x.name.split("@")[1])
    return w, c, j, learnt


def second_day(d, sim, w0, c, j):
    """what NEWCAR.md asks for in step 7.3, in a copy of the workspace: study, write, load, a drive on another day with the odometer read aloud before and after, prove. Returns every name that is called sure then:
    [(name, what it was found to be, since when, right or wrong)]"""
    w = d / (w0.name + "-second"); two = w / "two"
    shutil.copytree(w0, w, ignore=shutil.ignore_patterns("fs", "two", "rec.txt")); shutil.rmtree(w / "logs/raw/2026-12-26", ignore_errors=True); two.mkdir()
    f = w / "cars/daihatsu-sample.car.tsv"
    sure = lambda: {x[1] for x in (l.split("\t") for l in f.read_text().splitlines()) if x[0] == "sig" and x[13] == "2" and x[3][:2] != "01"}
    tool(w, "car", "study"); tool(w, "car", "write")
    ratio = [l.split("\t")[8] for l in f.read_text().splitlines() if l.startswith("sig\tgearRatio\t")]
    if any(ratio): raise AssertionError(f"{w.name}: the name of an official number was given to something else: gearRatio in {ratio}")      # screens rely on it
    found = {x["name"]: x for x in json.loads((w / "cars/daihatsu-sample.study.json").read_text())["found"]}
    first, last = sure(), othercar.Journey(1500, 77 + c.seed, c.kind, parked=120)
    by = j.q["odo"][-1] + 800 - last.q["odo"][0]
    last.q["odo"] = [x + by for x in last.q["odo"]]
    othercar.write(two / "next.txt", c, last)
    said = lambda t: f'{t} cmd hana.car {{"action":"test","text":"odometer={int(last.q["odo"][t * 2])} km"}};'
    plan = f'0 drive 0;1 yes 85;20 cmd hana.car {{"action":"load","text":"{f}"}};65 cmd hana.car {{"action":"learn"}};{said(100)}{said(1482)}1492 off'
    r = subprocess.run([sim, two / "next.txt", "plan"], cwd=two, capture_output=True, text=True, timeout=600, env={**os.environ, "TZ": "JST-9", "PLAN": plan, "HOURS": str((1620 - 60) / 3600), "LOOP": "0", "EPOCH": str(BEGIN + 90000)})
    if r.returncode: raise RuntimeError(r.stderr[-800:])
    raw = w / "logs/raw/2026-12-26"
    raw.mkdir(parents=True)
    for x in (two / "fs/q").glob("log-raw@*"): shutil.copy(x, raw / x.name.split("@")[1])
    tool(w, "car", "prove")
    out = []
    for n in sorted(sure()):
        x, bad = found[n], []
        for day, begin, k in (("2026-12-25", BEGIN, j), ("2026-12-26", BEGIN + 90000, last)):
            rows = {}
            for t, _, key, h in D.rows([str(p) for p in sorted(w.glob(f"logs/raw/{day}/*")) if D.car_id_of(str(p)) == "daihatsu-sample"]): rows.setdefault(key, []).append((t - begin, h))
            if x["at"] in rows and (v := judge(x, c, rows, k))[0] == "wrong": bad.append(f"{day}: {v[1]}")
        out.append((n, f"{x['at']} byte {x['byte']} {x['type']} x{x['factor']:g}: {x['why'][:120]}", "the first evening" if n in first else "the second day", bad))
    shutil.rmtree(w)
    return out


def answers(w, day="*"):
    """what the gadget has recorded with the file for this car: {request: [(second of the journey, answer)]}"""
    out = {}
    for t, _, k, d in D.rows([str(f) for f in sorted(w.glob(f"logs/raw/{day}/*")) if D.car_id_of(str(f)) == "daihatsu-sample"]): out.setdefault(k, []).append((t - BEGIN, d))
    return out


def off(f, rows, j):
    """in which share of these answers the finding gives a number that the car didn't have in that moment (a second before, two after: the gadget writes whole seconds); None: it names no quantity with a unit"""
    if f["what"] not in VALUE or not f["unit"]: return None
    q, k, b, most = VALUE[f["what"]]
    sig, q, bad = ["", "", "", f["byte"], f["type"], f["factor"], f["offset"], f["unit"], 1, 0, ()], j.q[q], 0
    for t, d in rows:
        n, v = int(t / othercar.STEP), D.value(sig, d)
        near = [x * k + b for x in q[max(0, n - 2):n + 6]]
        bad += v is None or not min(near) - most <= v <= max(near) + most
    return bad / len(rows)


def judge(f, car, rows, j):
    """what is really at this place: ("right" | "like" | "wrong", its name)"""
    tx, req = f["at"].split(":")
    bit = f["type"][:3] in ("bit", "not")
    wide = 1 if bit or f["type"] in ("u8", "u7") else int(f["type"][1:].rstrip("l")) // 8
    said, value = SAID.get(f["family"], f["family"]), off(f, rows[f["at"]], j)
    for name, (t, q, at, n, little, factor, _) in car.truth.items():
        if (t, q) != (tx, req): continue
        base = name.split("_")[0]
        if n == "bit":
            if at == f["byte"] and bit and int(f["type"][3]) == little: return ("right" if f["what"] == SWITCH.get(base) and f["type"][0] == "b" else "wrong"), name
            continue
        if f["byte"] < at + abs(n) and at < f["byte"] + wide:
            ok = said == KIND.get(base) or (said in ("force", "power", "load") and KIND.get(base) in ("force", "load"))
            if base == "gear": ok = ok and all(f"{code}{letter}" in f["gears"] for code, letter in zip(factor, "PR D") if letter != " ")
            return ("wrong" if not ok or value is not None and value > 0.03 else "right"), name + (f", but its number is wrong in {value:.0%} of the answers" if ok and value and value > 0.03 else "")
    for (t, q, at), what in car.shadows.items():
        if (t, q) == (tx, req) and f["byte"] <= at < f["byte"] + wide: return ("wrong" if value is not None and value > 0.03 else "like"), "something like " + what
    return "wrong", "nothing"


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Chain(test_othercars.OtherCars):
    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        with ThreadPoolExecutor(8) as e: made = list(e.map(lambda x: make(cls.d, cls.d / "car", *x), [(k, s) for k in KINDS for s in range(1, CARS + 1)]))
        cls.made = {m[0].name: m for m in made}

    def test_the_first_file_is_enough_to_learn_a_car(self):
        """car new for every kind of car: the gadget asks this file's computers and records the car. An electric car that gives no official numbers was taken for asleep, for ever"""
        for name, (w, c, j, learnt) in self.made.items():
            with self.subTest(name):
                self.assertEqual(learnt[-1].get("still_to_ask"), 0, learnt)
                self.assertGreater(len(answers(w)), 8)
                self.assertGreater(len(list((w / "logs/raw/2026-12-25").iterdir())), 7, "40 minutes in parts of five")

    def test_what_it_finds(self):
        total, sure = collections.Counter(), []
        for kind in KINDS:
            n = collections.Counter()
            for name, (w, c, j, _) in self.made.items():
                if not name.startswith(kind): continue
                table, rows = tool(w, "car", "study", "--all"), answers(w)
                self.assertIn("grade 2: sure", table)
                found = json.loads((w / "cars/daihatsu-sample.study.json").read_text())["found"]
                got = {}
                for f in found:
                    v, what = judge(f, c, rows, j)
                    n[f"{v}{'' if f['sure'] else ' as a guess'}"] += 1
                    if v == "right": got[what] = max(got.get(what, 0), f["sure"])
                    if v == "wrong" and f["sure"]: print(f"\nwrong: {name}: {f['name']} (grade {f['sure']}) at {f['at']} byte {f['byte']} {f['type']} x{f['factor']:g} is {what}: {f['why'][:140]}")
                    if f["sure"] == 2: sure.append((name, f["name"], v))
                seen = [k for k, t in c.truth.items() if f"{t[0]}:{t[1]}" in rows]
                n["quantities it could see"] += len(seen)
                n["of them named with grade 1 or 2"] += sum(v > 0 for v in got.values())
                n["with grade 2"] += sum(v == 2 for v in got.values())
                self.assertIn("speed", {k.split("_")[0] for k in got}, name)
                if not any(j.q["speed"][-40:-24]): self.assertEqual(got.get("odo"), 2, f"{name}: the odometer that was read aloud")      # one journey in some hundreds isn't over when it is read for the second time
                self.assertGreaterEqual(sum(v == 2 for k, v in got.items() if c.truth[k][3] == "bit"), 4, f"{name}: the switches the driver worked")
                self.assertIn("driver's door: nothing followed it", table, "its computer isn't in the file: no name is made up for it")
            print(f"\n{kind}, {CARS} cars: {dict(n)}")
            total += n
        print(f"\nall: {dict(total)}")
        self.assertLessEqual(len(bad := [x for x in sure if x[2] != "right"]), len(sure) / 2000, f"what is called sure has to be right: {bad}")      # CARS=220 has one: a filtered twin of the charge, 1 % beside it
        self.assertGreater(total["of them named with grade 1 or 2"], total["quantities it could see"] * 0.42)
        self.assertLessEqual(total["wrong"], total["right"] * 0.02)

    def test_sure_since_the_second_day(self):
        """an official number that agrees on a second day makes a name sure, too. A number that only looks much the same must not"""
        with ThreadPoolExecutor(8) as e: days = list(e.map(lambda m: second_day(self.d, self.d / "car", *m[:3]), self.made.values()))
        n, wrong = collections.Counter(), []
        for car, names in zip(self.made, days):
            for name, what, since, bad in names:
                n[since] += 1
                if bad: wrong.append((car, name, what, since, bad))
        for x in wrong: print("\nwrong:", *x, sep=" | ")
        print(f"\nsure in {len(days)} cars after a second day: {sum(n.values())}, of them since then: {n['the second day']}, wrong: {len(wrong)}")
        self.assertGreater(n["the second day"], len(days)); self.assertLessEqual(len(wrong), sum(n.values()) / 1500)

    def test_written_loaded_and_proven(self):
        """car write, load, the next drive, car prove: every name holds. A wrong scale put in by hand is found out, and taken down once, not once for every run"""
        for name in ("petrol-1", "hybrid-1", "electric-1"):
            with self.subTest(name):
                w, c, j, _ = self.made[name]
                f = w / "cars/daihatsu-sample.car.tsv"
                first = f.read_text()
                tool(w, "car", "study"); tool(w, "car", "write")
                text = f.read_text()
                self.assertGreater(text.count("\nsig\t"), first.count("\nsig\t") + 6)
                for r, n in (("speed", "speed"), ("odo", "odo"), *((("soc", "soc"), ("dash", "soc")) if name[0] != "p" else ())): self.assertIn(f"\nrole\t{r}\t{n}\n", text, "the official one was refused: what was found has its name and its role")
                self.assertAlmostEqual(float(re.search(r"\nodo,([\d.]+),km", tool(w, "last", "odo", "--date", "all"))[1]), j.q["odo"][-10], delta=1)
                km = [x["seen"] for x in json.loads((w / "cars/daihatsu-sample.study.json").read_text())["found"] if x["family"] in ("distance", "odo")]
                private = re.findall(r"\d{5,6}", " ".join(km))
                self.assertTrue(private, km)
                for x in private: self.assertNotIn(x, text, "no odometer value in a file that may be shared")
                t = c.truth["speed"]
                f.write_text(text.rstrip("\n") + f"\nsig\tspeed9\t{t[0]}\t{t[1]}\t{t[2]}\tu{abs(t[3]) * 8}\t3\t0\tkm/h\t1\t0\t\t\t2\ta wrong scale\t\n")
                tool(w, "car", "check", str(f))
                g, last = self.go_in(w, c, j)
                self.assertEqual(g["cmds"][60]["car"]["id"], "daihatsu-sample")
                v = g["cmds"][400]["values"]
                self.assertIsNotNone(v["speed (km/h)"]); self.assertAlmostEqual(v["odo (km)"], last.q["odo"][800], delta=2)
                self.assertIn("no mark: checked on a car, perhaps not on this one", g["cmds"][410]["marks"], "the file may be a stranger's")
                rows = [l.split(",") for l in g["rows"][-60:]]
                self.assertTrue(all(r[8] for r in rows), f"speed_kmh: {rows[:3]}"); self.assertAlmostEqual(max(int(r[19]) for r in rows if r[19]), last.q["odo"][-1], delta=1.5, msg="odo_km")
                raw = w / "logs/raw/2026-12-26"
                raw.mkdir(parents=True, exist_ok=True)
                for x in (w / "two/fs/q").glob("log-raw@*"): shutil.copy(x, raw / x.name.split("@")[1])
                for run in (1, 2):
                    said = tool(w, "car", "prove")
                    self.assertRegex(said, r"# \d+ names: \d+ hold")
                    self.assertGreater(len([l for l in said.splitlines() if re.search(',"?holds', l)]), 4, said[:1500])
                    bad = [l for l in said.splitlines() if "doesn't hold" in l]
                    self.assertEqual([l.split(",")[0] for l in bad], ["speed9"], bad)
                    self.assertIn("\t0\ta wrong scale", f.read_text(), "nobody had proven it here, so it began at 1. One grade down for this day, also in the second run")
                    if name[0] != "e" and run == 1: self.assertIn(",1,2,", said, "compared with an official number on a second day: sure")
                trips = tool(w, "trips", "--date", "all").splitlines()
                self.assertAlmostEqual(float(re.search(r"together: ([\d.]+) km", trips[0])[1]), j.q["trip"][-1] + last.q["trip"][-150], delta=1.5)
                self.assertRegex(trips[0], r"NOT all of it: (799|80[01]) km were driven between 20261225-\d+ and 20261226-\d+ that nobody recorded")
                if name[0] == "e":                          # charged overnight with the car off. The charge has its role now, but nobody knows how much fits into this battery: no "0.00 kWh"
                    more = othercar.Journey(200, 78, c.kind, parked=60)
                    more.q["soc"], more.q["odo"] = [min(99, last.q["soc"][-1] + 30)] * more.n, [last.q["odo"][-1]] * more.n
                    othercar.write(self.d / "next.txt", c, more)
                    self.go("next", "0 drive 0;1 yes 1e6", 260, folder=w / "two", KEEP=1, EPOCH=1798124400 + 140000)
                    (charge,) = [json.loads(x.read_text()) for x in (w / "two/fs/q").glob("charge-*")]
                    self.assertAlmostEqual(charge["soc_to_pct"] - charge["soc_from_pct"], 30, delta=1.5); self.assertIsNone(charge["kwh_into_battery_estimate"])
                f.write_text(first)                         # and from the beginning, with both days at once: the 800 km aren't taken for a drive
                tool(w, "car", "study")
                found = {x["name"]: x for x in json.loads((w / "cars/daihatsu-sample.study.json").read_text())["found"]}
                self.assertEqual(found["odo"]["sure"], 2)
                if name[0] == "e": self.assertEqual(judge(found["speed"], c, answers(w, "2026-12-25"), j)[0], "right")

    def test_official_numbers_that_are_refused(self):
        """an electric car whose engine computer gives a list with nothing in it: the first file has the official speed, the car doesn't. What is found takes its name and its role, or trips says 0.0 km for 34"""
        w, c, j, learnt = make(self.d, self.d / "car", "electric", 2, empty=True)
        f = w / "cars/daihatsu-sample.car.tsv"
        self.assertIn("\nrole\tspeed\tspeed\n", f.read_text()); self.assertEqual(learnt[-1]["still_to_ask"], 0)
        self.assertRegex(tool(w, "trips"), r"^# together: no km, because nobody read the speed")
        tool(w, "car", "study"); said = tool(w, "car", "write")
        self.assertRegex(said, "in place of .*odo.*, soc, speed")
        text = f.read_text()
        for name in ("speed", "odo", "soc"): self.assertEqual((text.count(f"\nsig\t{name}\t"), text.count(f"\nrole\t{name}\t{name}\n")), (1, 1), name); self.assertNotIn(f"\nsig\t{name}\t7E0\t01", text)
        self.assertAlmostEqual(float(re.search(r"together: ([\d.]+) km", tool(w, "trips"))[1]), j.q["trip"][-1], delta=1)

    def test_a_strangers_file(self):
        """places and scales are right, and everything is called sure, as it was on the stranger's car. Here nothing is, until it has held: with an official number on two days, or with what the driver read. A wrong
        name on a right place never is, and a right name whose scale these recordings can't tell stays what it was"""
        w0, c, j, _ = self.made["petrol-1"]
        w = self.d / "stranger"
        shutil.copytree(w0 / "logs/raw/2026-12-25", w / "logs/raw/2026-12-25")
        (w / "cars").mkdir()
        for x in ("hanadata.py", "hanacar.py", "cars/standard-obd.car.tsv"): shutil.copy(HANA / x, w / x)
        def sig(name, q, unit):
            tx, req, at, n, little, k, off = c.truth[q]
            kind = f"bit{little}" if n == "bit" else {1: "u8", 2: "u16", 4: "u32"}[n] + "l" * little
            return f"sig\t{name}\t{tx}\t{req}\t{at}\t{kind}\t{k:.9g}\t{off:g}\t{unit}\t1\t0\t\t\t2\t{name}\t\n"
        right = (("coolantTemp", "coolant", "°C"), ("rpmEngine", "rpm", "rpm"), ("speedC7C0", "speed", "km/h"), ("odo", "odo", "km"), ("headlights", "lights_METER", ""), ("gearRatio", "ratio", ""), ("oilTemp", "oil", "°C"))
        wrong = (("engineOilTemp", "coolant_METER", "°C"), ("turboRpm", "rpm", "rpm"), ("cruiseSpeedSet", "speed", "km/h"), ("frontDoor", "brake_ENGINE", ""))
        first = "".join(l for l in (w0 / "cars/daihatsu-sample.car.tsv").read_text().splitlines(True) if l.split("\t")[0] in ("# car file 1\n", "car", "ecu", "num"))
        text = first + "sig\trpm\t7E0\t010C\t0\tu16\t0.5\t0\trpm\t1\t0\t\t\t1\ttwice the revs\t\n" + "".join(sig(*x) for x in right + wrong)
        (w / "gallery-17.tsv").write_text(text)
        self.assertIn("taken as daihatsu-sample;", tool(w, "car", "take", str(w / "gallery-17.tsv")))
        f = w / "cars/daihatsu-sample.car.tsv"
        grades = lambda f: {x[1]: x[13] for x in (l.split("\t") for l in f.read_text().splitlines()) if x[0] == "sig"}
        self.assertEqual(set(grades(f).values()), {"1"}, "checked on another car")
        self.assertIn("taken as daihatsu-sample-b (there is a daihatsu-sample already, and it stays as it is)", tool(w, "car", "take", str(w / "gallery-17.tsv")))
        self.assertIn("\ncar\tdaihatsu-sample-b\t", (w / "cars/daihatsu-sample-b.car.tsv").read_text())
        f.write_text(text)                                  # loaded as it came: the program doesn't rely on somebody having taken it
        for day in ("2026-12-25", "2026-12-26"):
            if day[-1] == "6":
                (w / "logs/raw" / day).mkdir()              # the same drive once more, a day later
                for x in (w / "logs/raw/2026-12-25").glob("*"):
                    with gzip.open(x, "rt") as z: (w / "logs/raw" / day / x.name.replace("20261225", "20261226")[:-3]).write_text(z.read().replace("2026-12-25T", "2026-12-26T").replace("trip 20261225", "trip 20261226"))
            said = tool(w, "car", "prove")
            is_ = grades(f)
            for name, _, _ in wrong: self.assertEqual(is_[name], "1", said); self.assertRegex(said, rf"\n{name},.*is the name right\?")
            self.assertEqual((is_["odo"], is_["headlights"], is_["gearRatio"], is_["oilTemp"]), ("2", "2", "1", "1"), said)
            self.assertRegex(said, r"\ngearRatio,.*can't be told"); self.assertRegex(said, r"\nrpm,7E0:010C,[01],0,.*by the standard it is rpm, u16 x0.25")
            self.assertEqual({is_[n] for n in ("coolantTemp", "rpmEngine", "speedC7C0")}, {"1" if day[-1] == "5" else "2"}, "compared with an official number: sure on the second day")
            self.assertIn(f"# on this car now: {sum(g == '2' for g in is_.values())} sure, {sum(g == '1' for g in is_.values())} probably, 1 a guess", said)
            self.assertEqual("oilTemp,7E0:2104,2,1,can't be told from these recordings; it was sure on another car but not yet on this one" in said.splitlines(), day[-1] == "5", said)

    def test_the_weight_of_the_car(self):
        """it tells what the current of an electric car counts, together with its voltage: both or none, also with 200 kg more or less than there really were. In a hybrid the engine does most of the work, and the
        weight tells nothing. Without current and voltage trips says nothing about electricity, not 0.0 kWh"""
        used = {}
        for name, kg in (("hybrid-1", 1250), ("hybrid-2", 1250), ("hybrid-3", 1250), ("electric-1", 1600), ("electric-1", 1800), ("electric-2", 1600), ("electric-3", 1400)):
            with self.subTest(name, kg=kg):
                w0, c, j, _ = self.made[name]
                w = self.d / f"weight-{name}-{kg}"
                shutil.copytree(w0, w, ignore=shutil.ignore_patterns("fs", "two", "2026-12-26", "*.json", "*.txt"))
                f = w / "cars/daihatsu-sample.car.tsv"
                f.write_text("".join(l for l in f.read_text().splitlines(True) if l.split("\t")[0] in ("# car file 1\n", "car", "ecu", "num")))
                said = tool(w, "car", "study", "--all", "--mass", str(kg))
                found = json.loads((w / "cars/daihatsu-sample.study.json").read_text())["found"]
                amps = [f for f in found if f["what"] == "battAmps"]
                self.assertEqual("--mass is unused for cars with engines" in said, name[0] == "h")
                if name[0] == "h": self.assertEqual(amps, [])
                for f in [f for f in found if f["sure"] and f["what"] in ("battAmps", "volts")]: self.assertEqual(judge(f, c, answers(w), j)[0], "right", f)
                self.assertEqual(bool(amps), any(f["what"] == "volts" and f["sure"] for f in found))
                tool(w, "car", "write")
                first = tool(w, "trips").splitlines()[0]
                if amps: used[kg] = first; self.assertIn("(~: probably;", first); self.assertAlmostEqual(float(re.search(r"([\d.]+) kWh used", first)[1]), sum(a * u for a, u in zip(j.q["current"], j.q["packVolts"])) * othercar.STEP / 3.6e6, delta=0.2)
                else: self.assertNotIn("kWh", first)
        self.assertEqual(sorted(used), [1600, 1800])

    def go_in(self, w, c, j):
        """the next day, with the file that has names now"""
        two = w / "two"
        two.mkdir()
        last = othercar.Journey(1500, 77, c.kind, parked=120)
        by = j.q["odo"][-1] + 800 - last.q["odo"][0]        # meanwhile the car was driven without the gadget
        last.q["odo"] = [x + by for x in last.q["odo"]]
        othercar.write(self.d / "next.txt", c, last)
        said = lambda t: f'{t} cmd hana.car {{"action":"test","text":"odometer={int(last.q["odo"][t * 2])} km"}};'
        return self.go("next", f'0 drive 0;1 yes 85;20 cmd hana.car {{"action":"load","text":"{w}/cars/daihatsu-sample.car.tsv"}};60 cmd hana.car {{}};65 cmd hana.car {{"action":"learn"}};{said(100)}400 cmd hana.car {{"names":"speed,odo"}};410 cmd hana.car {{"text":"odo"}};{said(1482)}1492 off', 1620, folder=two, EPOCH=1798124400 + 90000), last


for name in [n for n in dir(test_othercars.OtherCars) if n.startswith("test_")]: setattr(Chain, name, None)

if __name__ == "__main__":
    unittest.main()
