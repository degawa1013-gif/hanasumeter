#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""An evening with two cars: three minutes in the Leaf, then gadget and adapter go into a Toyota RAV4 with a petrol engine (rav4.py: three model years, one of them stingy with its numbers), first with the ignition on
and the engine off, then a drive of eighteen minutes, and back into the Leaf.
  Evening  the reading code (test/car/): what each car is asked, how soon it is known which one it is, what is recorded, and what may go wrong on the way: the start button pressed once only, the engine started in the
           middle of the first look, a driver who leaves at once, an adapter that comes later than the gadget
  Glass    the whole gadget with its real screen (prog/glass.c): what stands on the glass meanwhile
Needs what test_car.py and test_prog.py need."""
import collections, datetime, gzip, os, pathlib, re, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import othercar, rav4, test_car, test_othercars, test_prog

EPOCH = 1798124400
MOVE = 320                                      # from this second on the gadget is in the RAV4
LEAF = "0 zone 540;0 odo 40890;0 ready;170 cmd hana.car {};180 switchoff;186 silent;200 link0;200 usb0"      # three minutes, switched off, and both are taken out


def second(iso): return datetime.datetime.fromisoformat(re.sub(r"([+-]\d\d)(\d\d)$", r"\1:\2", iso)).timestamp() - EPOCH


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Evening(test_othercars.OtherCars):
    def rav4(self, year="2019", name=None, **how):
        """a recording of one stay in a RAV4; its name and the evening behind it"""
        name, e = name or f"rav4-{year}", rav4.Evening(**how)
        rav4.Rav4(year).write(self.d / f"{name}.txt", e)
        return name, e

    def stay(self, name, plug=5): return f";{MOVE} swap {self.d}/{name}.txt;{MOVE} drive 0;{MOVE + plug} link1"
    def back(self, e): t = MOVE + int(e.off_at); return f";{t + 30} link0;{t + 30} usb0;{t + 150} swap {self.d}/leaf.txt;{t + 150} odo 40890;{t + 150} ready;{t + 155} link1", t + 150

    def play(self, plan, seconds, **env): return self.go("leaf", plan, seconds, LOOP=0, **{"FOUND": "leaf", **env})

    def first_value(self, g, since=MOVE):
        """seconds from the moment the gadget came into this car until there was a speed"""
        return next((second(r.split(",")[0]) - since for r in g["rows"] if second(r.split(",")[0]) >= since and r.split(",")[8]), None)

    def found(self, g): return [(round(second(l.split()[2])), l.split(": ", 1)[1]) for l in g["events"] if "another kind of car: " in l and "starting" not in l]

    # ---- the evening as it is planned ----

    def whole(self, year, folder=None, **how):
        """Leaf, RAV4, Leaf (four minutes, standing). The run, the evening in the RAV4, and the second in which the gadget is back in the Leaf. test_check_drive.py reads what this leaves behind"""
        name, e = self.rav4(year, **how)
        back, t = self.back(e)
        return self.play(LEAF + self.stay(name) + f";{MOVE + 280} cmd hana.car {{}}" + back + f";{t + 200} cmd hana.car {{}};{t + 230} cmd hana.sync {{}}", t + 260, **({"folder": folder} if folder else {})), e, t

    def test_the_whole_evening(self):
        """the gadget runs all the time. It finds both cars by itself, starts again once in each, asks the RAV4 for nothing but official numbers its own list names, and knows the Leaf again afterwards"""
        for year in rav4.MODELS:
            with self.subTest(year):
                g, e, t = self.whole(year)
                self.assertEqual([x for _, x in self.found(g)], ["standard", "leaf"], "once in each car")
                self.assertLess(self.first_value(g), 45); self.assertLess(self.first_value(g, t), 45)
                there = [(tx, q) for s, tx, q, *_ in g["asked"] if MOVE <= s < t]
                self.assertLessEqual({x for x in there if x[0] != "7E0"}, {("79B", "2101"), ("18DA10F1", "0100")}, "the two questions by which other cars are known")
                self.assertLessEqual(collections.Counter(there)["79B", "2101"], 3)
                self.assertLessEqual({q for tx, q in there if tx == "7E0"}, rav4.Rav4(year).listed(), "only what its own list names")
                self.assertGreater(len({q for tx, q in there if tx == "7E0"}), 10)
                self.assertEqual((g["cmds"][MOVE + 280]["car"]["id"], g["touched"]), ("standard-obd", 0))
                self.assertNotIn("waiting_until_the_car_is_parked", g["cmds"][MOVE + 280])
                self.assertNotRegex(" ".join(g["events"]), "left alone|never again|another car:|did not take")
                self.assertEqual(g["cmds"][t + 200]["car"]["id"], "nissan-leaf-ze1")
                self.assertEqual(g["cmds"][t + 200]["answering"], g["cmds"][170]["answering"], "the Leaf's list is as it was")

    def test_what_is_recorded_is_what_the_car_did(self):
        """speed, revs and coolant in the raw record against the drive itself; and how long there is nothing"""
        name, e = self.rav4("2019")
        g = self.play(LEAF + self.stay(name) + f";{MOVE + int(e.seconds) - 10} cmd hana.sync {{}}", MOVE + int(e.seconds))
        begin, seen = None, {"010D": [], "010C": [], "0105": []}
        for l in g["raw"].splitlines():
            if m := re.match(r"# hana-raw 1, start (\S+),", l): begin = second(m[1]); continue
            c = l.split(",")
            if len(c) == 4 and c[1] == "7E0" and c[2] in seen and float(c[0]) > 0: seen[c[2]].append((begin + float(c[0]) - MOVE, int(c[3], 16)))
        for q, name_, value, off in (("010D", "speed", lambda x: x, 1.6), ("010C", "rpm", lambda x: x / 4, 260), ("0105", "coolant", lambda x: x - 40, 1.6)):
            self.assertGreater(len(seen[q]), 30, q)
            wrong = [(round(t, 1), value(x)) for t, x in seen[q] if not min(e.at(name_, t + d) for d in (-2, -1.5, -1, -.5, 0, .5)) - off <= value(x) <= max(e.at(name_, t + d) for d in (-2, -1.5, -1, -.5, 0, .5)) + off]
            self.assertLessEqual(len(wrong), len(seen[q]) // 50, f"{name_}: {wrong[:5]}")
        road = [second(r.split(",")[0]) for r in g["rows"] if MOVE + e.leave_at + 10 < second(r.split(",")[0]) < MOVE + e.stop_at]
        self.assertLess(max(b - a for a, b in zip(road, road[1:])), 8, "on the road there is a row every four or five seconds")

    def test_the_socket_starts_the_gadget(self):
        """it had switched itself off on the way (ten minutes without power). The RAV4's socket starts it, and the Leaf's later"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            g = self.play(LEAF, 1200, folder=w)
            self.assertLess(g["off_at_s"], 900)
            name, e = self.rav4("2019")
            g = self.go(name, "0 drive 0;200 cmd hana.car {}", int(e.seconds), folder=w, KEEP=1, LOOP=0, EPOCH=EPOCH + 1500)
            self.assertEqual(g["cmds"][200]["car"]["id"], "standard-obd"); self.assertLess(self.first_value(g, 1500), 45)
            g = self.go("leaf", "0 odo 40890;0 ready;100 cmd hana.car {};120 drive 60;300 cmd hana.status {}", 400, folder=w, KEEP=1, EPOCH=EPOCH + 5000)
            self.assertEqual(g["cmds"][100]["car"]["id"], "nissan-leaf-ze1"); self.assertGreater(g["cmds"][100]["answering"], 350)
            self.assertIn("soc_pct", g["cmds"][300]["payload"]["last_values"])

    # ---- what may go otherwise ----

    def test_a_socket_that_has_power_before_the_computers_wake_up(self):
        """the start button pressed once: the accessory position. The gadget looks, and nobody is there. Then the ignition: it used to go on taking the RAV4 for a Leaf that is switched off, for the rest of the evening"""
        for wait in (10, 30, 60, 200, 400):
            with self.subTest(wait):
                name, e = self.rav4("2019", "accessory", acc=wait, on=240, drive=240)
                g = self.play(LEAF + self.stay(name), MOVE + int(e.seconds))
                self.assertIsNotNone(self.first_value(g)); self.assertLess(self.first_value(g) - wait, 110, "without anybody touching it")

    def test_a_touch_after_the_accessory_position(self):
        """two minutes after the power came it looks every minute and a half only: with the ignition on and the engine still off that can be the longest wait of the evening. A touch of the screen ends it, and so does the engine"""
        for how, extra, most in ((dict(acc=118, on=300), "", 145), (dict(acc=130, on=300), f";{MOVE + 135} touch", 45), (dict(acc=130, on=20), "", 60)):
            with self.subTest(how):
                name, e = self.rav4("2019", "touch", drive=60, **how)
                g = self.play(LEAF + self.stay(name) + extra, MOVE + int(e.seconds)); self.assertLess(self.first_value(g) - how["acc"], most)

    def test_the_engine_is_started_while_it_looks(self):
        """the sockets lose their power and the computers answer nothing for a second or two, in the very moment of the look, or while the gadget starts again"""
        for on in (0, 5, *range(18, 40, 3)):
            with self.subTest(on):
                name, e = self.rav4("2012", "start", on=on, crank=1.0, deaf=1.6, drive=240)
                g = self.play(LEAF + self.stay(name), MOVE + int(e.seconds))
                self.assertLess(self.first_value(g), 75)
                self.assertNotRegex(" ".join(g["events"]), "left alone|never again")

    def test_a_driver_who_leaves_at_once(self):
        name, e = self.rav4("2006", "leaves", on=2, idle=15, drive=300)
        g = self.play(LEAF + self.stay(name), MOVE + int(e.seconds))
        self.assertLess(self.first_value(g), 45, "found out while it drives")
        self.assertGreater(sum("driving" in r for r in g["rows"]), 40)

    def test_the_adapter_comes_later(self):
        """the gadget has power in the RAV4 for two minutes before the adapter is plugged in; and the other way round"""
        name, e = self.rav4("2019", "later", on=300, drive=240)
        for plan, wait in ((self.stay(name, 120), 120), (f";{MOVE} swap {self.d}/{name}.txt;{MOVE} drive 0;{MOVE} usb0;{MOVE + 5} link1;{MOVE + 120} usb1", 120)):
            self.assertLess(self.first_value(self.play(LEAF + plan, MOVE + int(e.seconds))) - wait, 45)

    def test_the_engine_is_started_after_a_quarter_of_an_hour(self):
        """the ignition on and the engine off: after ten minutes one question a minute is enough. Then the engine starts, so smoothly that nothing shakes, and the socket never loses its power: its revs are read again within seconds,
        because the 12 V line has risen. And when it stops after twenty minutes of idling, the ten minutes begin then, not twenty minutes ago"""
        name, e = self.rav4("2019", "smooth", on=900, idle=240, drive=60)
        rows = [l.split() for l in (self.d / f"{name}.txt").read_text().splitlines()]
        calm = [f"{t} {tx} {q} {h[:-4] + '001c' if q == 'motion' and float(t) < e.leave_at else h}\n" for t, tx, q, h in rows if not (q == "usb" and 1 < float(t) < e.off_at)]
        (self.d / "smooth.txt").write_text("".join(calm))
        g = self.go("smooth", "0 drive 0", int(e.leave_at) + 60, FOUND="standard")
        per_minute = lambda a, b: sum(a <= t < b for t, *_ in g["asked"]) * 60 / (b - a)
        self.assertLess(per_minute(720, e.start_at), 3); self.assertGreater(per_minute(e.start_at + 15, e.leave_at), 100)
        self.assertLess(next(t for t, _, q, *_ in g["asked"] if q == "010C" and t > e.start_at) - e.start_at, 12)
        e = rav4.Evening(on=30, idle=1200, drive=60); rav4.Rav4("2019").write(self.d / "idle.txt", e); stop = e.start_at + 1100
        rows = [l for l in (self.d / "idle.txt").read_text().splitlines() if float(l.split()[0]) < stop]
        (self.d / "idle.txt").write_text("\n".join(rows + [f"{stop} 7E0 010C 410c0000", f"{stop} TRUE volts 04c4", f"{stop} GADGET motion 00080d701d060019000cffed001c"]) + "\n")
        g = self.go("idle", "0 drive 0", int(stop) + 900, FOUND="standard")
        self.assertGreater(per_minute(stop + 60, stop + 560), 100, "not at once"); self.assertLess(per_minute(stop + 660, stop + 880), 3, "but after ten minutes")

    def test_a_car_that_leaves_without_an_engine(self):
        """a hybrid in READY, or an electric car: nothing runs, so it is read every ten seconds only. When it moves off, the first speed is there as soon as on the road all the same: the motion sensor feels it"""
        for parked in (71.7, 73.4, 75.1, 78.5):
            c = othercar.Car(1, "hybrid"); othercar.write(self.d / "ready.txt", c, othercar.Journey(200, 1, "hybrid", parked=parked))
            rows = [l.split() for l in (self.d / "ready.txt").read_text().splitlines()]
            (self.d / "ready.txt").write_text("".join(f"{t} {tx} {q} {'410c0000' if q == '010C' else h}\n" for t, tx, q, h in rows))
            left = next(float(t) for t, tx, q, h in rows if (tx, q) == ("TRUE", "speed") and int(h, 16) > 20)
            g = self.go("ready", "0 drive 0", 160, FOUND="standard")
            self.assertLess(next(second(r.split(",")[0]) for r in g["rows"] if float(r.split(",")[8] or 0) > 0) - left, 5.5, parked)
            self.assertLess(sum("stopped" in r for r in g["rows"] if 30 < second(r.split(",")[0]) < 60), 5, "but as long as it stands it is spared")

    def test_a_silent_car_is_not_asked_for_ever(self):
        """a car without a file and without official numbers, as most electric ones are: switched on, its converter lifts the 12 V line by two volts. That was a reason to ask again, twice a second, as long as it was on"""
        c = othercar.Car(6, "electric")
        rows = [l for l in c.rows(othercar.Journey(900, 6, "electric", parked=600))] + ["0.0 TRUE volts 04d8\n", "60.0 TRUE volts 0596\n", "0.0 TRUE awake 00\n", "55.0 TRUE awake 01\n"]
        (self.d / "silent.txt").write_text("".join(sorted(rows, key=lambda l: float(l.split()[0]))))
        for found in ("", "leaf"):
            g = self.go("silent", "0 drive 0;0 stand P;0 shake 0.004", 1500, LOOP=0, FOUND=found)
            self.assertLess(len(g["asked"]), 70, found); self.assertEqual([t for t, *_ in g["asked"] if t > 620], [], "ten minutes after the power came it is quiet")


# a page somebody has made for an electric car: the charge and the power, nothing else
CHARGE = "function draw() { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = '#fff'; ctx.font = 'bold 60px sans-serif'; ctx.fillText((isNaN(car.soc) ? '--' : car.soc.toFixed(1)) + ' %', 10, 100); ctx.fillText((isNaN(car.power) ? '--' : car.power.toFixed(1)) + ' kW', 10, 200); }"
SPEED = "function draw() { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = '#fff'; ctx.font = 'bold 60px sans-serif'; ctx.fillText(Math.round(car.speed) + ' km/h', 10, 100); }"


@test_prog.ready
class Glass(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        d = cls.d = pathlib.Path(cls.dir.name)
        P = test_prog
        subprocess.run(["gcc", *P.FLAGS, "-DCONFIG_MUSE_GADGET_BLE_STANDALONE=1", "-DRTC_NOINIT_ATTR=", "-DC2D_BIG=1", "-Wl,--allow-multiple-definition", "-Wl,--wrap=time", "-Wl,--wrap=settimeofday", "-Wl,--wrap=fsync",
                        *[f"-I{p}" for p in (HERE / "prog/screen", P.CANVAS / "include", P.CANVAS, P.CANVAS / "third_party/quickjs", HERE / "car", HERE / "car/stub", P.HANA, P.HANA / "include", P.JSON, HERE / "prog/stubs", HERE / "boards/stubs", HERE / "prog")],
                        HERE / "prog/glass.c", *[P.HANA / f"hana_{n}.c" for n in "board motion guard prog car main collect garage pack all hill nmea gps elm raw decode csv rules trend store".split()], *P.ENGINE, HERE / "car/sim.c", *P.QUICKJS, "-lz", "-lm", "-o", d / "glass"], check=True)
        test_car.car(d / "leaf.txt")
        (d / "charge.js").write_text(CHARGE); (d / "speed.js").write_text(SPEED)

    def rav4(self, year="2019", **how):
        e = rav4.Evening(**how)
        rav4.Rav4(year).write(self.d / "rav4.txt", e)
        return e

    def go(self, car, plan, seconds, **env):
        """what stands on the glass: [(second, words)]"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            r = subprocess.run([self.d / "glass", self.d / f"{car}.txt"], cwd=w, capture_output=True, text=True, errors="replace", timeout=300, env=dict(os.environ, HANASIM_FONTS=test_prog.FONTS, TZ="JST-9", PLAN=plan, SECONDS=str(seconds), ZONE="540", **env))
            self.assertEqual((r.returncode, r.stdout), (0, "ok\n"), r.stderr[-2000:])
            self.muse = (pathlib.Path(w) / "muse.txt").read_text() if (pathlib.Path(w) / "muse.txt").exists() else ""
            return [(int(l.split(" ", 1)[0]) / 1000, l.split(" ", 1)[1]) for l in (pathlib.Path(w) / "glass.txt").read_text().splitlines()]

    def between(self, seen, a, b):
        """what was there between two seconds, also what had been there before"""
        return [s for i, (t, s) in enumerate(seen) if t < b and (i + 1 == len(seen) or seen[i + 1][0] > a)]

    MOVED = f"0 ready;180 switchoff;186 silent;200 link0;{MOVE} swap %s/rav4.txt;{MOVE} drive 0;{MOVE + 5} link1"

    def test_first_screen_only_while_parked(self):
        seen = self.go("leaf", "0 ready;35 drive 60;85 ready;115 tap 160 206", 150, FOUND="leaf", PHONE="1")
        self.assertTrue(any("OBDを探しています" in text for _, text in seen))
        self.assertTrue(any("車種を確認中" in text for _, text in seen))
        for start, end in ((25, 35), (105, 115)):
            parked = self.between(seen, start, end)
            self.assertTrue(parked and all("車とつながりました" in s and " / 話す / 標準で始める" in s for s in parked), parked)
        for start, end, state in ((55, 80, "走行中"), (120, 150, "停車中")):
            gauge = self.between(seen, start, end)
            self.assertTrue(gauge and all(s.startswith("[gauge: " + state) and "残量" in s for s in gauge), gauge[:3])

    def test_the_evening_on_the_glass(self):
        """the gadget has been dark on the way. As soon as the RAV4's socket has power it shows what it is doing, and within a minute the car's values; that it stands while it stands, and nothing an engine car can't have"""
        for year in ("2006", "2019"):
            with self.subTest(year):
                e = self.rav4(year)
                plan = self.MOVED.replace("0 ready;", "0 ready;30 tap 160 206;") % self.d
                seen = self.go("leaf", plan, MOVE + int(e.seconds) + 60, FOUND="leaf")
                self.assertTrue(any("標準で始める" in s for s in self.between(seen, 25, 30)))
                self.assertTrue(all(s.startswith("[gauge: 停車中") for s in self.between(seen, 31, 40)))
                self.assertIn("[dark]", self.between(seen, MOVE - 2, MOVE), "nobody has touched it for two minutes")
                self.assertNotIn("[dark]", self.between(seen, MOVE + 2.5, MOVE + e.off_at), "it lights up with the power")
                first = next(t for t, s in seen if t > MOVE and "車速 0 " in s and "(dim)" not in s)
                self.assertLess(first - MOVE, 45)
                quiet = self.between(seen, first, MOVE + e.leave_at)
                self.assertTrue(all(s.startswith("[gauge: 停車中") for s in quiet), [s for s in quiet if "停車中" not in s][:3])
                road = self.between(seen, first, MOVE + e.off_at)
                self.assertFalse([s for s in road if re.search("電池温度|残量|出力", s)][:3])
                self.assertGreater(sum("走行中" in s for s in road), 100)
                self.assertRegex(seen[-1][1], "^\\[(gauge: 車は OFF|dark)")
                self.assertNotIn("alert", " ".join(s for _, s in seen))

    def test_a_long_stand(self):
        """a car that stands is read every ten seconds only: then the speed stood at 0 for up to twelve seconds after it had left, so did the revs when somebody stepped on it, and after ten minutes everything stood still. Not so while
        the engine runs"""
        for idle in (61.7, 63.4, 70.2):
            e = self.rav4("2019", on=150 + idle % 10, idle=idle, drive=60, seed=2)
            seen = self.go("rav4", "0 drive 0", int(e.leave_at) + 40, FOUND="standard")
            left = next(t for t in e.t if e.at("speed", t) > 1)
            self.assertLess(next(t for t, s in seen if re.search("車速 [1-9]", s)) - left, 7.5)
        e = self.rav4("2012", on=30, idle=1200, drive=60)
        seen = self.go("rav4", "0 drive 0", int(e.leave_at), FOUND="standard")
        self.assertFalse([s for s in self.between(seen, 60, e.leave_at - 5) if "(dim)" in s], "twenty minutes with the engine on")
        self.assertGreater(len([1 for t, s in seen if 700 < t < e.leave_at]), 60, "the revs go on moving")

    def test_an_older_battery(self):
        """the ignition is on without the engine, and the 12 V battery shows 11.9 V, or the starter turns: that is no alert. A generator that doesn't charge is one"""
        e = self.rav4("2019", battery=11.95, on=200, drive=120)
        show = '0 drive 0;1 cmd hana.configure {"show":"speed,rpm,v12"}'
        seen = self.go("rav4", show, int(e.seconds))
        self.assertTrue([s for _, s in seen if "12V 11.9" in s]); self.assertFalse([s for _, s in seen if "alert" in s])
        flat = "".join(re.sub(r"(7E0 0142 4142)....", r"\g<1>2cec", l) + "\n" for l in (self.d / "rav4.txt").read_text().splitlines())      # 11.5 V all the time
        (self.d / "rav4.txt").write_text(flat)
        seen = self.go("rav4", "0 drive 0", int(e.seconds))
        told = [t for t, s in seen if "alert: 12V 11.5V" in s]
        self.assertEqual(len(told), 1); self.assertGreater(told[0], e.start_at)

    def test_a_page_from_the_electric_car(self):
        """it stays on the screen, empty. For a few seconds a label says why. In the Leaf, and over a page that finds everything it wants, there is none"""
        for what in ("car.temp", "car.temps.length", "car.speed + car.rpm + car.torque + car.range + car.dash + car.v12 + car.a12 + car.cells + car.aux + car.ac + car.heater + car.outside + car.soh + car.odo + car.chargeKw"):      # in the Leaf, all by itself. It has three battery sensors, not four
            (self.d / "own.js").write_text(f"function draw() {{ ctx.fillText(String({what}), 10, 100); }}")
            seen = self.go("leaf", f"0 ready;20 page own {self.d}/own.js", 60, FOUND="leaf"); self.assertIn('"ok":true', self.muse); self.assertFalse([s for _, s in seen if "label" in s], what)
        e = self.rav4("2019", on=60, drive=200)
        for page, wanted in (("charge", True), ("speed", False)):
            with self.subTest(page):
                seen = self.go("leaf", self.MOVED.replace("180 switchoff", f"20 page {page} {self.d}/{page}.js;180 switchoff") % self.d, MOVE + int(e.off_at), FOUND="leaf")
                self.assertIn('"ok":true', self.muse)
                labels = [t for t, s in seen if "label: この車にない値は、空のまま" in s]
                self.assertEqual(bool(labels), wanted); self.assertFalse([t for t in labels if t < MOVE])
                if wanted: self.assertEqual(self.between(seen, labels[-1] + 14, labels[-1] + 15), ["[a program's page]"], "not for ever: it lies over the page")


for name_ in [n for n in dir(test_othercars.OtherCars) if n.startswith("test_") and n not in vars(Evening)]: setattr(Evening, name_, None)      # those have run in their own file


if __name__ == "__main__":
    unittest.main()
