#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""An update must never lose what is on somebody's gadget. fixtures/storage-0.5.0.tar.gz is what version 0.5.0 left in flash and NVS: written by its own sources in the simulated car and in the program
harness (settings, alerts, the numbers of the car, recordings nobody has fetched yet; two pages, one with two versions, a program, their localStorage, hana.data). This version starts on it."""
import os, pathlib, shutil, subprocess, sys, tarfile, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import test_car, test_othercars, test_prog

OLD = HERE / "fixtures" / "storage-0.5.0.tar.gz"


def fnv(*parts):
    """the gadget's hash: of the text of a manual, to know whether it has been sent, and of a path, to file the copy of a fetched file"""
    h = 2166136261
    for b in b"".join(parts): h = (h ^ b) * 16777619 & 0xffffffff
    return f"{h:08x}"


def note(folder, **values):
    """writes texts into the simulated settings (nv.bin of test/car/sim.c), as an older version left them there"""
    f = folder / "nv.bin"
    d = bytearray(f.read_bytes())
    n, size = int.from_bytes(d[:4], "little"), 24 + 1200 + 8
    for k, v in values.items():
        at, v = 4 + n * size, v.encode() + b"\0"
        d[at:at + size] = k.encode().ljust(24, b"\0") + v.ljust(1200, b"\0") + len(v).to_bytes(8, "little")
        n += 1
    d[:4] = n.to_bytes(4, "little")
    f.write_bytes(d)


def unpack(which, to):
    with tarfile.open(OLD) as t:
        for m in t.getmembers():
            if m.name.startswith(which + "/") and ".." not in m.name and (m.isfile() or m.isdir()):
                m.name = m.name[len(which) + 1:]
                t.extract(m, to)


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Reader(test_othercars.OtherCars):
    """settings, alerts, recordings, what is known about the car"""
    def test_first_start(self):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            unpack("car", w)
            before = {f.name: f.read_bytes() for f in (w / "fs/q").iterdir()}
            numbers = set((w / "fs/s/numbers.txt").read_text().split())
            self.assertGreater(len(before), 8)
            g = self.go("leaf", "0 odo 40900;0 ready;8 drive 60;100 cmd hana.status {};110 cmd hana.car {}", 200, folder=w, KEEP=1, EPOCH=1798124400 + 20000, LOOP=1)
            s = g["cmds"][100]["payload"]
            want = {"interval_s": 7, "brightness": 55, "volume": 35, "battery_min": 45, "refresh_s": 1.5, "screen_off_min": 9}
            self.assertEqual({k: s["settings"][k] for k in want}, want)
            self.assertTrue(s["settings"]["show"].startswith("speed,range,temp,soc"))
            self.assertEqual((s["settings"]["language"], s["settings"]["units"]), ("ja (auto)", "km,C"), "it has spoken Japanese so far")
            alerts = {a["value"]: a for a in s["alerts"]}
            self.assertEqual((alerts["speed"]["above"], alerts["speed"]["say"], alerts["soc"]["below"], alerts["temp"]["say"]), (118, "はやい", 33, "電池が熱い"))
            car = g["cmds"][110]
            self.assertEqual((car["car"]["id"], car["car"]["file"]), ("nissan-leaf-ze1", "built in, chosen by the gadget itself"))
            self.assertGreater(car["answering"], 350)
            self.assertLess(car.get("waiting_until_the_car_is_parked", 0), 10, "nothing that was known has to be learnt again")
            for n, b in before.items(): self.assertEqual((w / "fs/q" / n).read_bytes(), b, f"{n} still waits to be fetched, as it was")
            self.assertLessEqual({x for x in numbers if x.endswith("=1")}, set((w / "fs/s/numbers.txt").read_text().split()))
            self.assertTrue(all("+09:00" in r for r in g["rows"]), "the clock goes by Japan's time as before")
            learned = [(tx, q) for t, tx, q, gear, v in g["asked"] if v > 0]
            self.assertGreater(len(set(learned)), 100, "everything known is read on the road from the first minute")

    def test_it_knows_its_car(self):
        """0.5.0 knew no other car than the Leaf, so it never said which one it was in. A gadget that comes from there isn't new: from the first moment it is in its Leaf, with nothing asked of an unknown car and without
        the restart after that. In another car it finds that out as every gadget does, and the list of the Leaf stays for the way back"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            unpack("car", w)
            before = (w / "fs/s/numbers.txt").read_text()
            g = self.go("leaf", "0 odo 40900;0 silent;0 watchsaid;5 cmd hana.car {};60 answers;60 ready;70 drive 60;100 cmd hana.status {}", 160, folder=w, KEEP=1, EPOCH=1798124400 + 20000, LOOP=1)
            self.assertEqual((g["cmds"][5]["car"]["id"], g["cmds"][5]["car"]["fits"].split()[0] > "3"), ("nissan-leaf-ze1", True), "before anything has answered")
            self.assertEqual(g["asked"][0][1], "79B", "it looks for its own car first")
            self.assertEqual(g["said"], [], "nobody is told that this may be a car it doesn't know")
            self.assertNotIn("starting again", g["raw"])
            self.assertEqual(g["cmds"][100]["payload"]["car_state"], "driving")
            g = self.go("petrol", "0 drive 200;150 cmd hana.car {}", 200, folder=w, KEEP=1, EPOCH=1798124400 + 90000, LOOP=1)
            self.assertEqual(g["cmds"][150]["car"]["id"], "standard-obd")
            self.assertLessEqual({x for x in before.split() if x.endswith("=1")}, {x.split()[0] for x in (w / "fs/s/numbers.txt").read_text().splitlines()})

    def test_old_days_and_new_ones_in_one_table(self):
        """what 0.5.0 has recorded and what this version adds, side by side in one folder on Muse's computer: hanadata.py makes one table of it"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            unpack("car", w)
            self.go("leaf", "0 odo 40900;0 ready;8 drive 60", 400, folder=w, KEEP=1, EPOCH=1798124400 + 86400, LOOP=1)
            log = w / "workspace/hana-log"
            for f in (w / "fs/q").glob("log-raw@*"):
                n = f.name.removeprefix("log-raw@")
                to = log / "logs/raw" / f"{n[:4]}-{n[4:6]}-{n[6:8]}" / n
                to.parent.mkdir(parents=True, exist_ok=True); shutil.copy(f, to)
            (log / "cars").mkdir()
            shutil.copy(test_car.HANA / "hanadata.py", log); shutil.copy(test_car.HANA / "cars/nissan-leaf-ze1.car.tsv", log / "cars")

            def ask(*a):
                r = subprocess.run([sys.executable, "-B", log / "hanadata.py", *a], capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                return [l for l in r.stdout.splitlines() if not l.startswith("#")], r.stdout
            rows, all_ = ask("trips")
            self.assertEqual([r.split(",")[0][:8] for r in rows[1:]], ["20261225", "20261226"], all_)
            self.assertTrue(rows[1].startswith("20261225-000007,"), all_)
            self.assertNotIn("two cars", all_)
            self.assertEqual({r.split(",")[-1] for r in ask("health", "--date", "all")[0][1:]}, {"0.5.0", "0.6.0"})
            days = {r[:10] for r in ask("get", "speed,soc,motorTemp", "--date", "all", "--every", "10")[0][1:]}
            self.assertEqual(days, {"2026-12-25", "2026-12-26"})
            self.assertRegex("\n".join(ask("last", "odo")[0]), r"odo,409\d\d,km,2026-12-2")

    def test_a_loaded_car_file_stays(self):
        """the same from this version on: a loaded file, language and units outlive a restart and a battery that ran empty"""
        f = self.file(test_othercars.file_for(self.cars["petrol"]))
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            self.go("petrol", f'0 drive 0;30 cmd hana.configure {{"language":"en","units":"mi,F"}};40 cmd hana.car {{"action":"load","text":"{f}"}}', 100, folder=w)
            g = self.go("petrol", "0 drive 200;30 cmd hana.status {};40 cmd hana.car {}", 100, folder=w, KEEP=1, EPOCH=1798124400 + 20000)
            self.assertEqual((g["cmds"][30]["payload"]["settings"]["language"], g["cmds"][30]["payload"]["settings"]["units"]), ("en", "mi,F"))
            self.assertEqual([a["say"] for a in g["cmds"][30]["payload"]["alerts"]], ["Less than 20% charge left", "The battery is hot", "The 12 V battery is low", "The engine is too hot", "Less than 10% fuel left"])
            self.assertEqual(g["cmds"][40]["car"]["id"], "daihatsu-sample")


for name in [n for n in dir(test_othercars.OtherCars) if n.startswith("test_")]: setattr(Reader, name, None)      # those have run in their own file


@unittest.skipUnless((test_car.JSON / "cJSON.c").exists(), "no cJSON: build the firmware once")
class Sender(test_car.Muse):
    """what goes to Muse's computer. 0.5.0 used workspace/leaf-log there, and had noted in the flash what of its manuals had been sent"""
    def test_the_new_folder_gets_everything(self):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            w = pathlib.Path(w)
            unpack("car", w)
            waiting = {f.name: f.read_bytes() for f in (w / "fs/q").iterdir()}
            have = {k: (test_car.HANA / f).read_bytes() for k, f in (("readme", "README_vm.md"), ("programs", "PROGRAMS.md"), ("hardware", "HARDWARE.md"), ("icons", "ICONS.md"), ("standard", "standard.js"), ("car", "CAR.md"))}
            note(w, **{k: fnv(t) for k, t in have.items()}, leafdata="0a1b2c3d")      # as if none of these texts had changed since: the mark says "sent", but that was another folder
            self.plan("0 ready;20 drive", 240, folder=w, KEEP=1, LOOP=1, EPOCH=1798124400 + 20000)
            log = w / "workspace/hana-log"
            self.assertEqual((log / "ICONS.md").read_bytes(), have["icons"])
            self.assertLessEqual({"README.md", "PROGRAMS.md", "HARDWARE.md", "CAR.md", "NEWCAR.md", "ICONS.md", "hanadata.py", "hanacar.py", "latest.json"}, {f.name for f in log.iterdir()})
            self.assertTrue((log / "screens/standard.js").exists())
            self.assertFalse((w / "workspace/leaf-log").exists(), "nothing is written into the old folder any more")
            for n, b in waiting.items():
                day = "2026-12-25"
                to = log / ("logs/raw" if n.startswith("log-raw@") else "data") / day / n.removeprefix("log-raw@")
                self.assertEqual(to.read_bytes(), b, n)
                self.assertFalse((w / "fs/q" / n).exists(), f"{n} is sent once")
            up = [l.split() for l in (w / "uploads.txt").read_text().splitlines()]
            self.assertEqual([u for u in up if len(u) > 2 and "latest.json" not in u[1] and "CAR.md" not in u[1]], [], "nothing is written over")


for name in [n for n in dir(test_car.Muse) if n.startswith("test_") and n != "test_the_new_folder_gets_everything"]: setattr(Sender, name, None)


class Programs(test_prog.Prog):
    """pages, their older versions, programs, localStorage, hana.data, logs nobody has fetched"""
    def test_first_start(self):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            unpack("prog", pathlib.Path(w))
            self.go("update", folder=w)


    def test_files_beside_a_page(self):
        """pictures and tables that a page had fetched lie in the flash, filed under the folder Muse used then"""
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            s = pathlib.Path(w) / "fs/s"
            s.mkdir(parents=True); (s.parent / "q").mkdir()
            (s / "index.json").write_text('{"cards":[{"name":"files","v":1,"last":1}],"home":"files"}')
            (s / "files@1.js").write_text("const a = await (await fetch('table.json')).json(), b = await (await fetch('workspace/leaf-log/notes.json')).json();\n"
                                          "function draw() { ctx.fillStyle = a.n === 33 && b.n === 44 ? '#0f0' : '#f00'; ctx.fillRect(0, 0, 320, 240); }")
            (s / ("f-" + fnv(b"workspace/leaf-log/screens/table.json"))).write_text('{"n":33}')
            (s / ("f-" + fnv(b"workspace/leaf-log/notes.json"))).write_text('{"n":44}')
            os.environ["NO_FILES"] = "1"
            try: self.go("moved", folder=w)
            finally: del os.environ["NO_FILES"]


for name in [n for n in dir(test_prog.Prog) if n.startswith("test_") and n not in ("test_first_start", "test_files_beside_a_page")]: setattr(Programs, name, None)

if __name__ == "__main__":
    unittest.main()
