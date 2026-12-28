#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A public list of a car's numbers becomes part of a car file: hanadata.py car add. The list is invented, in the form that OBDb's schema describes (signalsets/v3), with every kind of field, right ones and
wrong ones; nothing of OBDb's own data is in here. What becomes of such a list in a simulated car: test_othercars.py."""
import json, pathlib, re, shutil, subprocess, sys, tempfile, unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
sys.path.insert(0, str(HANA))
import hanacar as H, hanadata as D


def sig(ident, bix=0, len=8, unit="scalar", name=None, metric=None, path="Engine", **fmt):
    s = {"id": "DOT_" + ident, "path": path, "fmt": {"bix": bix, "len": len, "max": 255, "unit": unit, **fmt}, "name": name or ident.replace("_", " ").lower()}
    if "map" in fmt: s["fmt"].pop("unit"); s["fmt"].pop("max")
    return s | ({"suggestedMetric": metric} if metric else {})


def ask(hdr, rax, cmd, *signals, **more): return {"hdr": hdr, "rax": rax, "cmd": {cmd[:2]: cmd[2:]}, "freq": 1, "signals": list(signals), **more}


GEARS = {"1": {"description": "Park", "value": "PARK"}, "2": {"description": "Reverse", "value": "REVERSE"}, "4": {"description": "Drive", "value": "DRIVE"}}
LIST = {"notice": "Shipping a product? Get in touch.", "ecu": [{"hdr": "7C0", "type": "cluster"}, {"hdr": "7E1", "type": "transmission"}, {"hdr": "7B0", "type": "abs"}, {"hdr": "7A6", "type": "airbag"}], "commands": [
    ask("7C0", "7C8", "220E01", sig("ODO", 0, 24, "kilometers", metric="odometer")),
    ask("7C0", "7C8", "221002", sig("12V_V", 0, 16, "volts", metric="starterBatteryVoltage", mul=5, div=1000), sig("OUT_T", 16, 8, "fahrenheit", "Outside air temperature", add=-40),
        sig("TP_FL", 24, 8, "psi", div=5, nullmax=51), sig("TRIP_A", 32, 16, "miles", blsb=True, div=10), sig("LAMP", 55, 1, "offon"), sig("BELT_ON", 48, 1, "yesno"), sig("BLOWER", 57, 7, "volts")),
    ask("7E1", "7E9", "2101", sig("GEAR", 0, 8, metric="gearSelector", map=GEARS), sig("ATF_T", 8, 8, "celsius", "Oil of the gearbox", add=-40, sign=False), sig("TORQUE", 16, 16, "newtonMeters", sign=True, div=4, nullmin=-8192),
        sig("NARROW", 32, 4), sig("CROOKED", 37, 8), sig("NAME", 40, 32, "ascii"), sig("ODD_UNIT", 72, 8, "furlongs")),
    ask("7E4", "7EC", "220201", sig("SOC", 0, 8, "percent", metric="stateOfCharge", div=2), sig("AMPS", 8, 16, "amps", metric="tractionBatteryCurrent", sign=True, div=10), sig("SOC_RAW", 0, 16)),
    ask("7E4", "7EC", "220202", *(sig(f"CELL_{i + 1}_V", i * 16, 16, "millivolts", f"Cell {i + 1} voltage") for i in range(24))),
    ask("7E0", "7E8", "222001", sig("NEW_ONE", 0, 8), filter={"from": 2020}), ask("7E0", "7E8", "222001", sig("OLD_ONE", 0, 8), filter={"to": 2018, "years": [2019]}),
    ask("7C6", "7CE", "2101", sig("FAR", 99999 * 8, 8, metric="speed"), sig("NEAR", 0, 8)), ask("7E0", "7E8", "222002", sig("NOBODY_SAW", 0, 8), dbg=True), ask("7E0", "7E8", "222003", sig("SEEN_LATER", 0, 8), dbgfilter={"to": 2020}), ask("7E0", "7E8", "222004", sig("SEEN", 0, 8), dbgfilter={"from": 2022, "to": 2016}),
    ask("DA60", "60", "223001", sig("LONG", 0, 32, sign=True)), ask("DA61", "DAF161", "223001", sig("LONG2", 0, 8)), ask("DA62", "DAF163", "223001", sig("LONG3", 0, 8)), ask("DA63", "63", "223001", sig("LONG4", 0, 8), tst="17"),
    ask("7B0", "7B8", "2103", sig("WHEEL", 0, 8, "kilometersPerHour", metric="speed")), ask("7A6", "7AE", "2101", sig("BAG", 0, 8)), ask("780", "788", "2101", sig("BAG2", 0, 8)), ask("7A9", "7B9", "2101", sig("CRASH", 0, 8, path="Airbags")),
    ask("750", "758", "2101", sig("TYRE", 0, 8), eax="2A"), ask("6F1", "607", "220101", sig("LOW", 0, 8)), ask("7E0", "7E8", "223344", sig("DEEP", 0, 8), din="03"), ask("7E0", "7E8", "22F190", sig("VIN", 0, 8)), ask("7E0", "7E8", "1902", sig("CODES", 0, 8)),
    ask("7E0", "7E8", "010D", sig("VSS", 0, 8, "kilometersPerHour", metric="speed")), ask("7E0", "7E8", "222005", {"id": "DOT_BROKEN"}, sig("HOSTILE", 8, 8, name="see https://example.com <b>now</b>\tand\nJTDKN3DU5A0123456")),
], "synthetics": [{"id": "DOT_X", "formula": {"op": "ratio", "a": "DOT_LONG", "b": "DOT_LOW"}}]}


class CarList(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup)
        self.w = pathlib.Path(t.name); (self.w / "cars").mkdir()
        for f in ("hanadata.py", "hanacar.py", "cars/standard-obd.car.tsv", "cars/nissan-leaf-ze1.car.tsv"): shutil.copy(HANA / f, self.w / f)
        (self.w / "Daihatsu-Dot.json").write_text(json.dumps(LIST))

    def car(self, *args, fails=False):
        r = subprocess.run([sys.executable, "-B", self.w / "hanadata.py", "car", *map(str, args)], capture_output=True, text=True)
        self.assertEqual(r.returncode != 0, fails, r.stdout + r.stderr); self.assertNotIn("Traceback", r.stderr)
        return r.stdout + r.stderr

    def add(self, kind="petrol", ident="daihatsu-dot-2019", *more):
        self.path = self.w / f"cars/{ident}.car.tsv"
        if not self.path.exists(): self.car("new", ident, "Daihatsu Dot", kind)
        self.said = self.car("add", ident, self.w / "Daihatsu-Dot.json", *more)
        c = D.read_car(self.path.read_bytes()); self.assertEqual(c.error, "")
        return c

    def test_every_kind_of_field(self):
        c = self.add()
        s = lambda n: tuple(c.by[n][1:8]) + (c.by[n][8], c.by[n][10], c.by[n][11])
        for name, want in {"v12C7C0": None, "outside": None, "odoC7C0": ("7C0", "220E01", 0, "u24", 1, 0, "km", 1, (), 1), "outsideC7C0": ("7C0", "221002", 2, "u8", 5 / 9, -40, "°C", 1, (), 1), "tripA": ("7C0", "221002", 4, "u16l", 0.1609344, 0, "km", 1, (), 1),
                           "tpFl": ("7C0", "221002", 3, "u8", 0.01378951458, 0, "bar", 1, (255,), 1), "lamp": ("7C0", "221002", 6, "bit0", 1, 0, "", 1, (), 1), "beltOn": ("7C0", "221002", 6, "not7", 1, 0, "", 1, (), 1), "blower": ("7C0", "221002", 7, "u7", 1, 0, "V", 1, (), 1),
                           "gear": ("7E1", "2101", 0, "u8", 1, 0, "", 1, (), 1), "atfT": ("7E1", "2101", 1, "u8", 1, -40, "°C", 1, (), 1), "torque2": ("7E1", "2101", 2, "s16", 0.25, 0, "Nm", 1, (32768,), 1), "oddUnit": ("7E1", "2101", 9, "u8", 1, 0, "", 1, (), 1),
                           "cellVolts": ("7E4", "220202", 0, "u16", 0.001, 0, "V", 24, (), 1), "battAmps": ("7E4", "220201", 1, "s16", 0.1, 0, "A", 1, (), 1), "speedAbs7B0": ("7B0", "2103", 0, "u8", 1, 0, "km/h", 1, (), 1),
                           "oldOne": ("7E0", "222001", 0, "u8", 1, 0, "", 1, (), 1), "nobodySaw": ("7E0", "222002", 0, "u8", 1, 0, "", 1, (), 0), "seenLater": ("7E0", "222003", 0, "u8", 1, 0, "", 1, (), 0), "seen": ("7E0", "222004", 0, "u8", 1, 0, "", 1, (), 1),
                           "long": ("18DA60F1", "223001", 0, "s32", 1, 0, "", 1, (), 1), "near": ("7C6", "2101", 0, "u8", 1, 0, "", 1, (), 1), "long2": ("18DA61F1", "223001", 0, "u8", 1, 0, "", 1, (), 1)}.items():
            with self.subTest(name):
                if not want: self.assertIn(name, c.by); continue
                got = s(name); self.assertEqual(got[:4] + got[6:], want[:4] + want[6:]); self.assertAlmostEqual(got[4], want[4], 9); self.assertAlmostEqual(got[5], want[5], 9)
        self.assertEqual(c.by["odo"][1:3], ["7E0", "01A6"], "the file's own stays"); self.assertIn("odo (now odoC7C0)", self.said); self.assertIn("speed (now speedAbs7B0)", self.said)
        self.assertEqual(c.roles["cells"], "cellVolts"); self.assertEqual((c.roles["gear"], c.gears), ("gear", "1P2R4D")); self.assertIn("1 Park, 2 Reverse, 4 Drive", c.by["gear"][12])
        self.assertNotIn("amps", c.roles); self.assertIn("battAmps has no role", self.said)      # the list doesn't say which sign is which
        self.assertIn("(unit: furlongs)", c.by["oddUnit"][12]); self.assertEqual(c.by["hostile"][12], "hostile")
        for n in ("newOne", "narrow", "crooked", "name", "long3", "long4", "bag", "bag2", "crash", "tyre", "low", "deep", "vin", "codes", "vss", "broken", "socRaw"): self.assertNotIn(n, c.by)
        rule = {e["tx"]: (D.RULES[e["asked"]], D.RULES[e["rule"]]) for e in c.ecus}
        self.assertEqual({t: rule[t] for t in ("7E1", "7C0", "7B0", "7E4", "18DA60F1")}, {"7E1": ("free",) * 2, "7C0": ("free",) * 2, "7B0": ("parked",) * 2, "7E4": ("parked",) * 2, "18DA60F1": ("parked",) * 2})
        self.assertFalse({"7A6", "780", "7A9", "750", "6F1"} & set(rule)); self.assertNotIn("22F190", self.path.read_text())
        for why in ("1 left out: not for a car of 2019", "3 left out: airbag, cameras", "1 left out: extended", "1 left out: only in a diagnostic session", "2 left out: fields that are neither", "1 left out: text", "1 left out: another tester", "1 left out: requests other than",
                    "1 left out: serial", "1 left out: the answer comes from", "1 left out: addresses outside", "left out: not in the form"): self.assertIn(why, self.said)

    def test_source_and_licence(self):
        text = self.add() and self.path.read_text()
        self.assertRegex(text, r"\n# From here on adapted from the OBDb \(github.com/OBDb/Daihatsu-Dot\), by OBDb contributors, licensed under CC BY-SA 4\.0 .*model year 2019")
        self.assertIn("whoever shares this car file shares it under that licence", self.said); self.assertIn("has a notice", self.said)
        self.car("take", self.path); self.assertIn("CC BY-SA 4.0", (self.w / "cars/daihatsu-dot-2019-b.car.tsv").read_text(), "and it stays in it")

    def test_twice_changes_nothing(self):
        self.add(); a = self.path.read_bytes()
        self.add(); self.assertEqual(self.path.read_bytes(), a); self.assertIn("Nothing new", self.said)

    def test_what_the_file_knows_stays(self):
        self.add(); lines = [l for l in self.path.read_text().splitlines(True) if "\t7C0\t220E01" not in l and "\t2201" not in l and "\t2202" not in l and "\tcells\t" not in l]
        mine = "num\t7C0\t220E01/60!\nsig\tmyOdo\t7C0\t220E01\t0\tu24\t0.1\t0\tkm\t1\t0\t\t\t2\tseen on this car\t\n"
        self.path.write_text("".join(lines) + mine)
        c = self.add()
        self.assertEqual([x[0] for x in c.sigs if x[2] == "220E01"], ["myOdo"]); self.assertEqual(c.by["myOdo"][11], 2); self.assertEqual([n for n in c.nums if n[1] == "220E01"], [("7C0", "220E01", 60, "!")]); self.assertIn(mine, self.path.read_text())

    def test_the_year(self):
        self.path = self.w / "cars/daihatsu-dot.car.tsv"; self.car("new", "daihatsu-dot", "Daihatsu Dot", "petrol")
        self.assertRegex(self.car("add", "daihatsu-dot", self.w / "Daihatsu-Dot.json", fails=True), "which model year.*2016 to 2022.*--year all")
        c = self.add("petrol", "daihatsu-dot", "--year", "2021"); self.assertIn("newOne", c.by); self.assertNotIn("oldOne", c.by); self.assertEqual(c.by["seenLater"][11], 1)
        c = self.add("petrol", "daihatsu-dot-b", "--year", "all"); self.assertTrue(("newOne" in c.by) != ("oldOne" in c.by), "the same byte twice: one of them")

    def test_an_electric_car(self):
        """no official numbers in its file: they stay out, or the gadget would wait for them. What the car has takes the common names and their roles"""
        c = self.add("electric", "daihatsu-dot-2019"); self.assertFalse([n for n in c.nums if n[1][:2] == "01"]); self.assertIn("official numbers (01)", self.said)
        self.assertEqual({r: c.roles.get(r) for r in ("odo", "v12", "outside", "gear")}, {"odo": "odo", "v12": "v12", "outside": "outside", "gear": "gear"})
        self.assertEqual(c.by["speed"][1], "7B0"); self.assertNotIn("speed", c.roles, "read only while parked, that would be a speed of 0 for ever")

    def test_more_than_fits(self):
        """the most useful first, and room is left for what the car teaches"""
        big = [ask("7E0", "7E8", f"22{0x3000 + i:04X}", *(sig(f"BIT_{i}_{k}", k, 1, "offon") for k in range(2))) for i in range(500)] + [ask("7C0", "7C8", "220E01", sig("ODO", 0, 24, "kilometers", metric="odometer"))]
        (self.w / "Daihatsu-Dot.json").write_text(json.dumps({"commands": big}))
        c = self.add("electric"); self.assertIn("odo", c.by); self.assertLessEqual(c.named, 640); self.assertLessEqual(len(self.path.read_bytes()), 90 * 1024); self.assertRegex(self.said, r"3\d\d left out: no more room")
        a = self.path.read_bytes(); self.add("electric"); self.assertEqual(self.path.read_bytes(), a)

    def test_what_is_no_list_or_not_for_this_car(self):
        self.car("new", "daihatsu-dot-2019", "Daihatsu Dot", "petrol"); f = self.w / "Daihatsu-Dot.json"; before = (self.w / "cars/daihatsu-dot-2019.car.tsv").read_bytes()
        for name, body, why in (("Honda-Civic.json", json.dumps(LIST), "for a honda"), ("default.json", json.dumps(LIST), "name of its repository"), ("Daihatsu-A.json", "<html>", "no list of OBDb"), ("Daihatsu-B.json", "[1]", "no list of OBDb"), ("Daihatsu-C.json", "[" * 100000, "no list of OBDb")):
            with self.subTest(name): (self.w / name).write_text(body); self.assertIn(why, self.car("add", "daihatsu-dot-2019", self.w / name, fails=True))
        self.assertIn("built in", self.car("add", "nissan-leaf-ze1", f, "--year", "2019", fails=True)); self.assertEqual((self.w / "cars/daihatsu-dot-2019.car.tsv").read_bytes(), before)
        for hostile in ({"commands": [1, {}, {"hdr": 5}, {"hdr": "7E0", "signals": 3}, {"hdr": "7E0", "rax": "7E8", "cmd": {"22": 5}, "signals": [{}]}, {"hdr": "7E0", "rax": "7E8", "cmd": {"22": "3001"}, "freq": "x", "signals": [sig("A")]}]}, {"commands": {}}, {"commands": [], "ecu": 5}):
            (self.w / "Daihatsu-D.json").write_text(json.dumps(hostile)); self.car("add", "daihatsu-dot-2019", self.w / "Daihatsu-D.json")
        self.assertEqual((self.w / "cars/daihatsu-dot-2019.car.tsv").read_bytes(), before)

    def test_bits_are_counted_as_the_standard_does(self):
        """bix 0 is the highest bit of the first byte behind the echo: official numbers, written in the way of such a list, come out as in the standard's own file"""
        c = D.read_car((HANA / "cars/standard-obd.car.tsv").read_bytes())
        for name, d, fmt in (("rpm", "1af8", dict(len=16, div=4, unit="rpm")), ("coolantTemp", "7b", dict(len=8, add=-40, unit="celsius")), ("odo", "0007a120", dict(len=32, div=10, unit="kilometers")), ("hybridAmps", "00000000ff38", dict(bix=32, len=16, sign=True, div=10, unit="amps")), ("fuelLevel", "80", dict(len=8, mul=100, div=255, unit="percent"))):
            at, kind, factor, off, unit, none, _ = H.field({"id": "X", "name": name, "fmt": fmt}); own = c.by[name]
            self.assertEqual((at, kind, unit), (own[3], own[4], own[7])); self.assertAlmostEqual(D.value([name, "", "", at, kind, factor, off, unit, 1, 0, none], bytes.fromhex(d)), D.value(own, bytes.fromhex(d)), 4)

    def test_nothing_values(self):
        """the list says from where on a number means nothing; ours names single raw values, four at most"""
        for fmt, want in ((dict(len=8, nullmax=255), (255,)), (dict(len=8, nullmin=0), (0,)), (dict(len=8, add=-40, nullmin=-40), (0,)), (dict(len=8, nullmax=252), (252, 253, 254, 255)), (dict(len=16, div=1000, nullmax=4.5), (4500, 65535)), (dict(len=16, div=100, sign=True, nullmin=-327.68), (32768,)),
                          (dict(len=8, nullmin=0, nullmax=200), (0, 200, 255)), (dict(len=8, div=-1, nullmax=0), (0,)), (dict(len=8, nullmax=400), ())):
            with self.subTest(fmt): self.assertEqual(H.field({"id": "X", "name": "x", "fmt": fmt})[5], want)


if __name__ == "__main__": unittest.main()
