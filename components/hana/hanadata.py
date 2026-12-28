#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turns the gadget's raw record of the car (logs/raw/<date>/*.csv.gz) into tables. Python 3 only, no packages.

python3 hanadata.py COMMAND [options]. In every car:
  trips                       every drive and charge: start, end, km, and the sum. With a drive battery also its charge, kWh used and charged
  last [name,name...]         newest value of each name, and when it last changed
  names [words]               names, units and meanings (also in CAR.md)
  get speed,rpm,coolantTemp   CSV: time, trip, one column per name
  raw [797:221254]            every request this car answered; or every answer to one of them, in hex
  moved 12:03:10 12:03:40     what differs between two moments, known or not (--date D)
  route [--every 10]          CSV: shape of the road of every drive, worked out without GPS. Height and slope, too, if the car file knows the motor's torque and the car's weight, or with a satellite receiver
  gpx [--every 5]             the drive as a track for maps (needs a satellite receiver or --places)
  health                      did the gadget itself run through? restarts, gaps, memory, lost links
  car ...                     car files, and finding out what the numbers of a car mean (NEWCAR.md)
Only with a drive battery, as far as the car file knows it:
  charges [curve]             every charge the gadget saw: kWh, power, temperature; curve: power against charge, every 30 s
  cells                       CSV: every cell of the battery, with the last current read before them (up to a few seconds old)
  weak                        weak cells: how much more each cell sags under load than the others
  energy                      where the electricity of every drive went: climate, tyres, air, height, brakes, losses
Only a Nissan Leaf:
  leafspy                     CSV with LeafSpy's column names and scales

Options: --date 2026-12-24 or 2026-12-26,2026-12-27 (default: the newest day, trips and charges: every day; 'all' for everything), --trip 20261224-225438, --every SECONDS (default 1; 0: a row
for every change; charges curve: 30), --out FILE (default: the screen; gpx: drive.gpx in the current folder), --dir FOLDER (default: logs/raw beside this file), --car ID (default: the car of the
newest recording; its file is in cars/ beside this one). Times are the gadget's, in the time zone in which each trip was recorded.

A row shows the last value known at that second, not a mean or a peak: with --every 30 the highest power of a drive is easily missed. The
record holds a value only when it changed since the last look, and while driving a look at a quiet value can be 2 to 4 minutes apart. Each
file starts with every value known at that moment. Route: heights count from the start and drift by about 3 m per km (winter motorway); known heights hold them, three or more rather than two: --heights "09:05=120,12:40=310"
(clock time = metres above the sea). A rest ends a drive: tell its height twice, for the arrival and for the departure. With more than one day the date goes in front: "2026-12-26 09:05=120". The shape has
no north and no place of its own; with two or more known places it is laid on the map, columns lat and lon: --places "09:05=35.6812,139.7671;12:40=35.1709,136.8815". Requests without a name work too: get "speed,797:221130 0 s16 0.015625"  (computer:request,
first byte, type, factor, added)."""
import argparse, bisect, csv, datetime, glob, gzip, itertools, json, math, os, re, sys, zlib

# ---- the car file: where a car keeps its numbers and what they mean (docs/CARFILE.md) ----

# <who>
WHO = [
    "*\tfree\t7E0 7E1 7E2 7E3 18DA10F1\twhere the standard puts engine, transmission control and hybrid control",
    "*\tparked\t18DA1DF1\tshifter or gearbox",
    "*\tnever\t788 7A8\tairbag and other safety units",
    "nissan infiniti\tfree\t79B 797 743 744 745 792 784 74D\tbattery, vehicle control, meter, climate, body, charger, inverter, underhood relays",
    "nissan infiniti\tparked\t740 742 70E 79D\tbrakes, steering, brake booster, shifter",
    "nissan infiniti\tnever\t752 707 70C 746 18DAD0F1\tairbag, driver assistance, telematics, gateway",
    "renault dacia\tparked\t740 742\tbrakes, steering",
    "renault dacia\tnever\t752\tairbag",
    "toyota lexus daihatsu\tfree\t700 701 7D2 7C0 7C4 713 747 716 724\tengine, transmission control, hybrid control, meter, climate, battery, motor generator",
    "toyota lexus daihatsu\tparked\t7B0 7D1 730 7A0 7A1 7A2 7B3\tbrakes, steering, the assistant that parks by itself, steering angle",
    "toyota lexus daihatsu\tnever\t780 784 790 791 750\tairbags, radar, driver assistance, gateway with cameras, keys and telematics behind it",
    "toyota lexus daihatsu\there\t781\tbelt tensioners",
    "honda acura\tfree\t18DA1EF1 18DA60F1 18DA01F1\ttransmission control, meter, battery",
    "honda acura\tparked\t18DA28F1 18DA2BF1 18DA30F1 18DA0BF1\tbrakes, brake booster, steering, shifter",
    "honda acura\tnever\t18DA53F1 18DAB0F1 18DAB3F1 18DAB5F1 18DAEFF1\tairbag, radar, cameras, gateway",
    "mazda\tparked\t730 760\tsteering, brakes",
    "mazda\tnever\t737 706 764\tairbag, camera, radar",
    "subaru\tfree\t7A2 7A3\tengine, transmission control",
    "subaru\tparked\t746 7B0 717\tsteering, brakes, brake booster",
    "subaru\tnever\t780 787 776 7B4 7C1\tairbag, camera, telematics, keys",
    "subaru\there\t742 743\tradars",
    "hyundai kia genesis\tfree\t7E4 7E5 7C6 7B3 7A0\tbattery, charger, meter, climate, body",
    "hyundai kia genesis\tparked\t7D1 7D4 770\tbrakes, steering, power distribution",
    "hyundai kia genesis\tnever\t7D2 7D0 7C4 7B7 7B1 730 7A5\tairbag, radars, cameras, driver assistance, keys",
    "ford lincoln\tparked\t730 797 7C5 760 721 791 732\tsteering, steering angle, brakes, stability, trailer brakes, shifter",
    "ford lincoln\tnever\t737 706 764 716 754\tairbag, camera, radar, gateway, telematics",
    "ford lincoln\there\t765 7B1 7C1 7C4 7C6 731\tseat sensors of the airbag, cameras, radars, keys",
    "volkswagen vw audi skoda seat cupra\tparked\t712 716 751 713 752 762 71F 720 753 70F 71D 71E\tsteering, steering angle, brakes, shifter, drive to the axles",
    "volkswagen vw audi skoda seat cupra\tparked\t746\tclimate",
    "volkswagen vw audi skoda seat cupra\tnever\t715 75E 75F 74F 757 710 767 76B\tairbag, belt tensioners, camera, radar, gateway, telematics",
    "volkswagen vw audi skoda seat cupra\there\t726 727 748 758 769 756 74E 711 732\tcameras, radars, keys",
    "chrysler jeep dodge ram fiat alfa\tfree\t742 18DA18F1 18DA60F1\tmeter, transmission control",
    "chrysler jeep dodge ram fiat alfa\tparked\t747 75A 761 7E4 749 18DA28F1 18DA30F1\tbrakes, steering, shifter",
    "chrysler jeep dodge ram fiat alfa\tnever\t744 753 18DAC0F1\tairbag, radar",
    "suzuki\tnever\t793 778 799\tairbag, brake assistant, emergency call",
    "suzuki\there\t751\tgateway",
]
# </who>
# <gadget>
GADGET = [
    "sig\tslope\tGADGET\troad\t0\ts16\t0.01\t0\t%\t1\t0\t\t2.1\t1\tslope of the road right now, + uphill; worked out by the gadget from the motor's work and its own motion sensor, about 3 seconds behind\tいまの坂の勾配（上りが +）",
    "sig\tclimb\tGADGET\troad\t2\ts16\t0.1\t0\tm\t1\t0\t\t34\t1\theight above the start of this drive; worked out, not measured: it drifts by about 3 m per km (motorway in winter), so good for a town drive or a pass, not for a whole day\t出発してからの高低差",
    "sig\tclimbError\tGADGET\troad\t4\tu16\t0.1\t0\tm\t1\t0\t\t9\t1\thow far climb may be off by now\t高低差の誤差の見込み",
    "sig\tlat\tGADGET\tgps\t0\ts32\t0.0000001\t0\t°\t1\t0\t2147483647\t35.6812\t1\twhere the gadget is: latitude, + north; only with a satellite receiver on port A or C\t緯度（GPS を挿したときだけ）",
    "sig\tlon\tGADGET\tgps\t4\ts32\t0.0000001\t0\t°\t1\t0\t2147483647\t139.7671\t1\tlongitude, + east; only with a satellite receiver\t経度（GPS を挿したときだけ）",
    "sig\taltitude\tGADGET\tgps\t8\tu16\t0.1\t-1000\tm\t1\t0\t65535\t41\t1\theight above the sea, measured by the satellite receiver: single values wander by 5 to 10 m, over minutes; for a smooth line hanadata.py route\t標高（GPS を挿したときだけ）",
    "sig\tgpsSpeed\tGADGET\tgps\t10\tu16\t0.1\t0\tkm/h\t1\t0\t65535\t62.4\t1\tspeed over ground by the satellite receiver\tGPS の速さ",
    "sig\theading\tGADGET\tgps\t12\tu16\t0.1\t0\t°\t1\t0\t65535\t48\t1\tdirection of travel, clockwise from north; many receivers leave it out while standing\t進む向き（北から右回り）",
    "sig\tsatellites\tGADGET\tgps\t14\tu8\t1\t0\t\t1\t0\t\t12\t1\tsatellites used for the position; 6 or more are good\t位置に使えている衛星の数",
    "sig\thdop\tGADGET\tgps\t15\tu8\t0.1\t0\t\t1\t0\t255\t0.9\t1\thow well the satellites are spread: about 1 is good, over 3 the position is rough\t衛星の散らばり（1 前後がよい）",
]
# </gadget>
ROLES = ("soc hx ahr amps volts gear speed temp1 temp2 temp3 temp4 cells v12 a12 odo range dash soh quickCharges normalCharges plug chargeKind chargeKw aux ac heater outside torque rpm on brake wheelLeft wheelRight coolant oil fuel").split()
KINDS = ("electric", "plugin", "hybrid", "petrol", "diesel", "other")
RULES = ("free", "parked", "never")
CONSTS = {"mass": (300, 5000), "air": (.05, 3), "tyres": (.001, .1), "motor": (.2, 500), "rpm_kmh": (.5, 500), "full_volts": (5, 1200), "ohms": (.001, 10), "idle": (1, 20000), "road": (.8, 1.25), "odo": (.8, 1.25)}
GUARDED = ((2, re.compile("airbag|air bag|srs|camera|radar|immobili|key|gateway|telemat|ecall|restraint|occupant|rcm|エアバッグ|乗員|カメラ|レーダー|キー|イモビ", re.I | re.A)), (1, re.compile("brake|abs|steer|eps|shift|gearbox|gear box|ブレーキ|ステアリング|操舵|変速|シフト", re.I | re.A)))
READS = re.compile(r"01[0-9A-F]{2}|21[0-9A-F]{2}|22[0-9A-F]{4}")
NUMBER = re.compile(r"[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?", re.A)
BLANKS = " \u00a0\u3000\ufeff"


class Refused(Exception): pass


class Car:
    """what a car file says. sigs: [name, computer, request, byte, type, factor, added, unit, count, step, raw values that mean nothing, sure, meaning, Japanese, typical]"""
    def __init__(self):
        self.error, self.id, self.words, self.kind, self.kbit, self.gears, self.text = "", "", "", "other", 500, "", ""
        self.ecus, self.nums, self.sigs, self.codes, self.roles, self.consts, self.by = [], [], [], [], {}, {}, {}

    def ecu(self, tx): return next((e for e in self.ecus if e["tx"] == tx), None)
    def role(self, r): return self.by.get(self.roles.get(r))


def who(car, tx):
    """what the gadget knows about an address: (rule, words or ''). The same as hana_who() in the gadget. Nobody knows it: only while parked"""
    make, mine, every, other = car.split("-")[0], None, None, None
    for makes, rule, addresses, words in (l.split("\t") for l in WHO):
        if tx not in addresses.split(): continue
        r = (2 if rule == "here" else RULES.index(rule), words)      # here: never, but only in these makes
        if makes == "*": every = r
        elif make in makes.split(): mine = r
        elif rule != "here" and (other is None or r[0] > other[0]): other = r
    return mine or every or (other if other and other[0] else None) or (1, "")


def other_make(ident, words):
    """the words of a file name another make than its id does, one with other rules: that make, or None. The same as hana_other_make()"""
    for makes in dict.fromkeys(l.split("\t")[0] for l in WHO):
        for m in makes.split() if makes != "*" and ident.split("-")[0] not in makes.split() else ():
            if re.search(f"(?<![A-Za-z0-9]){m[0].upper() if m in ('seat', 'ram') else '(?i:' + m[0] + ')'}(?i:{m[1:]})(?![A-Za-z0-9])", words, re.A): return m      # "7 seat" is no make


def address(tx, rx):
    if re.fullmatch("[0-9A-F]{3}", tx) and re.fullmatch("[0-9A-F]{3}", rx): return tx[0] == rx[0] == "7" and "7DF" not in (tx, rx) and tx != rx and not "7E8" <= tx <= "7EF"
    return bool(re.fullmatch("18DA[0-9A-F]{2}F1", tx)) and rx == "18DAF1" + tx[4:6]


def closed(tx, req):
    """why nobody may ask for this number, or None"""
    serial, own = "serial numbers, also the car's own (VIN), are private: this gadget doesn't read them", "keys, theft protection and the log of doors and starts are private: this gadget doesn't read them"
    v = int(req[2:], 16)
    if req[:2] == "21":
        if v in (0x81, 0x83, 0x84, 0x90): return serial
        if tx == "745" and v in (0x21, 0x03, 0x04, 0x0B): return own
        if tx == "792" and v >> 4 == 9: return "this range leaves the charger's diagnosis busy until the car has slept: never ask for it"
    elif req[:2] == "22":
        if v == 0xF802 or 0xF80C <= v <= 0xF80F or 0xF100 <= v <= 0xF3FF: return serial
        if 0xF500 <= v <= 0xF7FF or v >= 0xF900: return "this range belongs to the makers and to airbags: this gadget doesn't read it"
        if tx == "797" and v == 0x125C: return own
    return None


def pages(text):
    """'2100-2160 221100-2213E0' -> the lists a computer may be asked for"""
    out = []
    for x in text.split(" ") if text not in ("", "-") else ():
        if not x: continue
        m = re.fullmatch("([0-9A-F]{4}|[0-9A-F]{6})-([0-9A-F]{4}|[0-9A-F]{6})", x)
        if not m or len(m[1]) != len(m[2]): raise Refused("ecu: lists look like 2100-2160 221100-2213E0, or - for none")
        a, b = int(m[1], 16), int(m[2], 16)
        if not READS.fullmatch(m[1]) or not READS.fullmatch(m[2]) or a % 32 or b % 32 or b < a: raise Refused("ecu: a list stands every 20 (hex) numbers: 2100, 2120 ... 2160")
        if (a >> 8 == 0x21 and b > 0x2160) or (len(m[1]) == 6 and (b > 0x22EFE0 or b - a > 0x3E0)): raise Refused("ecu: lists only from 2100 to 2160 (01: to 01E0), and at most 32 of them in service 22")
        out += [f"{v:0{len(m[1])}X}" for v in range(a, b + 1, 32) if len(m[1]) == 6 or v >> 8 == a >> 8]
    return out


def whole(s, lo, hi):
    if not re.fullmatch(r"\d{1,9}", s, re.A) or not lo <= int(s) <= hi: raise Refused("")
    return int(s)


def one_line(c, f):
    k, n = f[0], len(f)

    def number_ok(what, tx, req):
        e = c.ecu(tx)
        if not e: raise Refused(f"{what}: an address that has an ecu line above, then requests")
        if e["asked"] == 2: raise Refused(f'{what}: this computer is marked "never"')
        if not READS.fullmatch(req): raise Refused(f'{what}: "{req[:20]}" is not a read request (01xx, 21xx or 22xxxx)')
        why = closed(tx, req)
        if why: raise Refused(f"{req}: {why}")
    if k == "car":
        if n < 3 or not re.fullmatch("[a-z0-9][a-z0-9-]{1,38}[a-z0-9]", f[1]): raise Refused("car: an id of small letters, digits and hyphens, a tab, then words")
        if c.id: raise Refused("car: only once")
        c.id, c.words, c.kind = f[1], f[2][:120], f[3] if n > 3 and f[3] in KINDS else "other"
        m = other_make(c.id, c.words)
        if m: raise Refused(f'car: the words name "{m}", the id begins with "{c.id.split("-")[0]}". Who may be asked goes by the make: make them agree')
    elif k == "bus":
        if n < 2 or f[1] not in ("11", "29") or (n > 2 and f[2] not in ("", "250", "500")): raise Refused("bus: 11 or 29, then 500 or 250")
        c.kbit = 250 if n > 2 and f[2] == "250" else 500
    elif k == "ecu":
        if n < 8: raise Refused("ecu: name, address, answer address, free/parked/never, gap, lists, words")
        if not re.fullmatch("[A-Z][A-Z0-9]{1,11}", f[1]): raise Refused("ecu: a name of capital letters and digits")
        if not address(f[2], f[3]): raise Refused("ecu: addresses like 79B and 7BB (700 to 7FF, never 7DF, which is all computers at once) or 18DA10F1 and 18DAF110")
        if f[4] not in RULES: raise Refused("ecu: free, parked or never")
        if c.ecu(f[2]): raise Refused("ecu: this address is there twice")
        if len(c.ecus) >= 48: raise Refused("too many computers")
        guarded = max((level for level, words in GUARDED if words.search(f[1]) or words.search(f[7])), default=0)
        if guarded and f[4] == "free": raise Refused('brakes, steering, shifter, airbags, cameras and keys may be "parked" or "never", not "free"')
        c.ecus.append(dict(name=f[1], tx=f[2], rx=f[3], asked=RULES.index(f[4]), rule=2 if guarded == 2 else RULES.index(f[4]), lists=pages(f[6]), words=f[7], guarded=guarded > 0, line=c.line))
    elif k == "num":
        if n < 3 or not f[2]: raise Refused("num: an address that has an ecu line above, then requests")
        for w in f[2].split(" "):
            if not w: continue
            m = re.fullmatch(r"([0-9A-F]*)(/\d{1,5})?([!~]*)", w, re.A)
            if not m: raise Refused(f'num: "{w[:20]}" is not a read request (01xx, 21xx or 22xxxx)' + (" with a pause in seconds" if re.match(r"[0-9A-F]*/", w) and not re.match(r"[0-9A-F]*/\d{1,5}(?!\d)", w, re.A) else ""))
            number_ok("num", f[1], m[1])
            if len(c.nums) >= 640: raise Refused("too many requests: at most 640")
            c.nums.append((f[1], m[1], int(m[2][1:]) if m[2] else 0, m[3]))
    elif k == "sig":
        if n < 15: raise Refused("sig: 15 columns after the word sig (the last is the meaning in Japanese)")
        name, tx, req = f[1:4]
        if not re.fullmatch("[a-z][A-Za-z0-9]{1,23}", name): raise Refused("sig: a name of 2 to 24 letters and digits that begins with a small letter")
        if name in c.by: raise Refused(f"sig: the name {name} is there twice")
        if not c.own:
            if tx == "GADGET" or name in OWN: raise Refused(f"sig: {name} is one of the gadget's own values, which every car has: leave it out")
            number_ok("sig", tx, req)
        try:
            if not re.fullmatch("[us](8|(16|24|32)l?)|u7|(bit|not)[0-7]|turns|therm", f[5]): raise Refused("")
            at, count, step = whole(f[4], 0, 1200), whole(f[9], 1, 160), whole(f[10], 0, 400)
        except Refused: raise Refused("sig: byte, type, count or step can't be right") from None
        nones = f[11].split(",") if f[11] else []
        if not NUMBER.fullmatch(f[6]) or not 0 < abs(float(f[6])) < math.inf or (f[7] and (not NUMBER.fullmatch(f[7]) or not abs(float(f[7])) < math.inf)) \
                or len(nones) > 4 or not all(re.fullmatch(r"\d{1,10}", x, re.A) and int(x) < 1 << 32 for x in nones): raise Refused('sig: factor, offset or "none" can\'t be right')
        if f[13] not in ("0", "1", "2"): raise Refused("sig: sure is 2, 1 or 0")
        if len(c.sigs) >= 700 and not c.own: raise Refused("too many names")
        typical = float(f[12]) if NUMBER.fullmatch(f[12]) and abs(float(f[12])) < 1e9 else 0.0
        c.by[name] = [name, tx, req, at, f[5], float(f[6]), float(f[7] or 0), f[8][:12], count, step, tuple(map(int, nones)), int(f[13]), f[14][:500], f[15][:160] if n > 15 else "", typical]
        c.sigs.append(c.by[name])
    elif k == "role":
        if n < 2 or f[1] not in ROLES: raise Refused(f'role: there is no role "{f[1][:24] if n > 1 else ""}"')
        if n < 3 or f[2] not in c.by: raise Refused(f'role: no name "{f[2][:24] if n > 2 else ""}" above this line')
        c.roles[f[1]] = f[2]
        if f[1] == "gear": c.gears = f[3] if n > 3 else ""
    elif k == "codes":
        if n < 4 or not address(f[1], f[2]) or len(c.codes) >= 48: raise Refused("codes: address, answer address, words")
        c.codes.append((f[1], f[2], f[3][:60]))
    elif k == "const":
        if n < 3 or f[1] not in CONSTS or not NUMBER.fullmatch(f[2]) or not abs(float(f[2])) < math.inf: raise Refused("const: mass, air, tyres, motor, rpm_kmh, full_volts, ohms, idle, road or odo, and a number")
        lo, hi = CONSTS[f[1]]
        c.consts[f[1]] = float(f[2]) if lo <= float(f[2]) <= hi else 0.0
    else: raise Refused(f'"{k[:20]}": a line begins with car, bus, ecu, num, sig, role, codes or const, and columns are separated by tabs')


OWN = {l.split("\t")[1] for l in GADGET}


def read_car(data):
    """a car file (bytes) -> Car. Strict: it may come from a stranger, so every field of every line is checked, exactly as the gadget does it (hana_pack.c). error: the first thing that can't be right"""
    c = Car()
    c.own, c.line = False, 0
    try:
        if len(data) > 96 * 1024: raise Refused("a car file has at most 96 KB")
        data = (data[3:] if data[:3] == b"\xef\xbb\xbf" else data).replace(b"\r\n", b"\n").replace(b"\r", b"\n")      # also a lone carriage return ends a line: nothing can hide behind one
        if b"\0" in data: c.line = 1 + data[:data.index(b"\0")].count(b"\n"); raise Refused("a control character")
        for raw_ in data.split(b"\n"):
            c.line += 1
            try: l = raw_.decode("utf-8")
            except UnicodeDecodeError as e:                # a control character before the broken place is found first
                if re.search(rb"[\x01-\x08\x0b-\x1f\x7f]", raw_[:e.start]): raise Refused("a control character") from None
                raise Refused("this is not text (UTF-8)") from None
            if re.search("[\x01-\x08\x0b-\x1f\x7f]", l): raise Refused("a control character")
            if not l.strip(" \t") or l[0] == "#":
                if len(l.encode("utf-16-le")) // 2 > 400: raise Refused("a line of remarks is too long")
                v = l[11:].strip(BLANKS) if l.startswith("# car file ") else ""
                if re.fullmatch(r"\d{1,9}", v, re.A) and int(v) < 1000000 and int(v) != 1: raise Refused(f"this is car file format {int(v)}; this gadget knows format 1")
                continue
            f = [x.strip(BLANKS) for x in l.split("\t")]
            for i, x in enumerate(f):
                if re.search(r"https?:|www\.|<\w|&#|javascript:", x, re.I | re.A): raise Refused("no links and no markup in a car file")
                if not (i == 6 and f[0] == "ecu") and (re.search("(?<![A-Z0-9])(?=[0-9]*[A-Z])[A-HJ-NPR-Z0-9]{17}(?![A-Z0-9])", x) or re.search(r"(?<![A-Z0-9])[A-Z0-9]{2,6}-\d{6,7}(?!\d)", x, re.A)): raise Refused("this looks like a chassis number: take it out")
            one_line(c, f)
        c.line = 0
        if not c.id: raise Refused('the line "car" is missing')
        if not c.ecus: raise Refused("no computer (ecu) in it")
        for e in c.ecus:                                   # the gadget's own table has the last word
            rule, words = who(c.id, e["tx"])
            c.line = e["line"]
            if rule == 2 and e["asked"] != 2: raise Refused(f'ecu: {e["tx"]} is the address of {words}: "never"')
            if rule == 1 and words and not e["asked"]: raise Refused(f'ecu: {e["tx"]} is the address of {words}: "parked" or "never"')
            e["guarded"] |= bool(words) and rule > 0
            e["rule"] = max(rule, e["rule"])
    except Refused as e: c.error = (f"line {c.line}: " if c.line else "") + str(e)
    if not c.error:
        c.own, c.named = True, len(c.sigs)
        for l in GADGET: one_line(c, l.split("\t"))
        c.sigs.sort(key=lambda s: s[0])
    c.text = data.decode("utf-8", "replace")
    return c


ZONES = [(0.0, datetime.timezone(datetime.timedelta(hours=9)))]      # [(since when, the gadget's time zone)]: the first line of every file says it. Every trip has the one of its last file, whatever came after it
HERE = os.path.dirname(os.path.abspath(__file__))
FIRST = "nissan-leaf-ze1"                                  # the only car the gadget could read before recordings said which one it was
CAR = Car()


def use(c):
    """from now on the names, computers and roles of this car file"""
    global CAR, SIGNALS, SIG, COMPUTERS, CELLS, KEEP, TURNS, SPEED, POWER, BEAT, KWH
    place = lambda s: key(s) if s else None
    CAR, SIGNALS, SIG, COMPUTERS = c, c.sigs, c.by, {e["name"]: e["tx"] for e in c.ecus}
    CELLS, SPEED, POWER = (place(c.role(r)) for r in ("cells", "speed", "amps"))
    TURNS = place(next((s for s in c.sigs if s[4] == "turns"), None))
    KEEP = {f"{n[0]}:{n[1]}": [s for s in c.sigs if s[1:3] == [n[0], n[1]]] for n in c.nums if "~" in n[3]}
    BEAT, KWH = POWER or place(c.role("rpm")), bool(POWER and c.role("volts"))      # what is new at every look; can this car tell its electricity?


def meaning(s):
    e = CAR.ecu(s[1])
    return s[12] + (" / " + s[13] if s[13] else "") + ("", " (~)", " (a guess)")[2 - s[11]] + (" (read only while parked; the last value stands still on the road)" if e and e["rule"] == 1 else "")


def car_file(name):
    """a car file by its path, or by its id from cars/"""
    for p in (os.path.join(HERE, "cars", name + ".car.tsv"), name):
        if os.path.isfile(p):
            with open(p, "rb") as f: c = read_car(f.read())
            if c.error: sys.exit(f"{p}: {c.error}")
            c.path = p
            return c
    sys.exit(f"there is no car file {name}. Either nothing has been recorded yet, or the gadget hasn't put the file it uses into {os.path.join(HERE, 'cars')}: let it sync (hana.sync), or name a file: --car FILE")


def const(name): return CAR.consts.get(name) or 0.0




def files(a):
    d = a.dir or os.path.join(HERE, "logs", "raw")
    days = [x for x in os.listdir(d) if os.path.isdir(os.path.join(d, x))] if os.path.isdir(d) else []
    days.sort(key=lambda x: (x[:1].isdigit(), x))          # "no-date" (recorded before the gadget knew the time) is never the newest
    if not days: sys.exit(f"no recordings in {d}")
    if a.date != "all" and (a.date or not a.trip): days = a.date.replace(" ", "").split(",") if a.date else days[-2:]
    out = [f for x in days for f in sorted(glob.glob(os.path.join(d, x, "*.csv*"))) if not a.trip or os.path.basename(f).startswith(a.trip)]
    if not out: sys.exit(f"nothing for {a.trip or a.date}. 'trips' lists what there is. A trip belongs to the day it began, also after midnight")
    heads = {f: head_of(f) for f in out}
    last = {h[1]: h[0].timestamp() for h in heads.values() if h}      # when the last part of a trip began: by then the clock is right
    out.sort(key=lambda f: (last[heads[f][1]] if heads[f] else 0.0, f))      # not by the names, which hold local time: west over a border a later trip has an earlier one
    if not a.date and not a.trip: out = [f for f in out if os.path.dirname(f) == os.path.dirname(out[-1])]
    if not CAR.id: return out
    whose = {f: car_id_of(f) for f in out}
    mine = [f for f in out if whose[f] == CAR.id]
    others = ", ".join(sorted(set(whose.values()) - {CAR.id}))
    if not mine: sys.exit(f"these recordings were made with the car file {others}, not with {CAR.id}: --car {others.split(',')[0]}")
    if others and not a.told: print(f"# left out: {len(out) - len(mine)} files recorded with {others} (--car)", file=sys.stderr); a.told = True
    return mine


def car_id_of(p):
    """the car file the gadget had when it recorded this"""
    m = re.match(r'# gadget \{.*?"car":"([a-z0-9-]+)"', next(itertools.islice(lines(p), 1, 2), ""))
    return m[1] if m else FIRST


def lines(p):
    """the lines of one file. A damaged file is used as far as it goes"""
    try:
        with (gzip.open if p.endswith(".gz") else open)(p, "rt", errors="replace") as f:
            for l in f: yield l.rstrip("\r\n")
    except (EOFError, OSError, zlib.error) as e: print(f"{os.path.basename(p)} is damaged and was used only as far as it goes: {e}", file=sys.stderr)


def head_of(p):
    m = re.search(r"start (\S+), trip (\S+), part", next(lines(p), ""))
    return (datetime.datetime.strptime(m[1], "%Y-%m-%dT%H:%M:%S%z"), m[2]) if m else None


def begins(paths):
    """{file: when it began}. When the gadget's clock was set or corrected on the way, all files of that trip are put right, by the time since the gadget started"""
    out, run, zones, whose = {}, [], {}, {}

    def settle():
        good = [t - up for _, t, _, up in run if t > 1.7e9]
        for p, t, _, up in run: out[p] = good[-1] + up if good and abs(good[-1] + up - t) > 3 else t
        run.clear()
    for p in paths:
        h = head_of(p)
        if not h: continue
        up = re.match(r'# gadget \{.*?"uptime_s":(\d+)', next(itertools.islice(lines(p), 1, 2), ""))
        out[p], zones[h[1]], whose[p], up = h[0].timestamp(), h[0].tzinfo, h[1], int(up[1]) if up else None
        if run and (up is None or run[-1][2] != h[1] or up < run[-1][3]): settle()
        if up is not None: run.append((p, out[p], h[1], up))
    settle()
    if out: ZONES[:] = sorted(((out[p], zones[whose[p]]) for p in out), key=lambda x: x[0])
    return out


def read(p):
    """(second, 'computer:request', hex) for every whole line of one file"""
    for l in lines(p):
        c = l.split(",")
        if len(c) != 4 or c[0] == "s" or l[:1] == "#": continue
        try: t = float(c[0])
        except ValueError: continue
        if t < 1e5: yield t, c[1] + ":" + c[2], c[3]       # a damaged time can read as infinity


def rows(paths, want=None, again=False):
    """(time, trip, 'computer:request', bytes), oldest first. What a file only repeats at its start (it begins with all that is known) is left out: that is no new reading"""
    began, last, trip = begins(paths), {}, None
    for p in paths:
        h = head_of(p)
        if not h: continue
        if h[1] != trip: last, trip = {}, h[1]
        for t, k, x in read(p):
            if want is None or k in want:
                if not t and last.get(k) == x and not again: continue
                last[k] = x
                if (d := unhex(x)) is not None: yield began[p] + t, trip, k, d


def unhex(x):
    try: return bytes.fromhex(x)
    except ValueError: return None                         # a line cut off by a power loss


def known(p, *sig):
    """the first value of each of these in one file. It begins with everything known, so this is quick"""
    out = {}
    for _, k, x in read(p):
        for s in sig:
            if s and s[0] not in out and k == key(s) and (v := value(s, unhex(x) or b"")) is not None: out[s[0]] = v
        if len(out) == sum(map(bool, sig)): break
    return [out.get(s[0]) if s else None for s in sig]


def cars(a):
    """Whose trips are these? The number of a car is never read. But an odometer only rises, and no faster than anybody drives, and a battery keeps its size: [{km, ah, trips}], the car of the newest trip last"""
    odo, size, last, out = CAR.role("odo"), CAR.role("ahr"), {}, []
    for p in files(argparse.Namespace(**{**vars(a), "date": "all", "trip": None, "told": True})) if odo else ():
        if h := head_of(p): last[h[1]] = p, h[0].timestamp()
    for tr, (p, t) in sorted(last.items(), key=lambda x: x[1][1] < 1.7e9):      # a trip that never got a clock comes last: nobody knows when it was, so it only has to fit in between
        km, ah = known(p, odo, size)
        fits = lambda c: km is None or (c["from"] - 1000 < km < c["km"] + 1000 if t < 1.7e9 else -2 < km - c["km"] < max(1000, 500 * (t - c["t"]) / 86400))
        same = [c for c in out if fits(c) and not (ah and c["ah"] and abs(ah / c["ah"] - 1) > 0.05)]
        c = (same[-1] if km is None else min(same, key=lambda c: abs(km - c["km"]))) if same else dict(trips=[])      # without an odometer: most likely the one that was driven last
        if t < 1.7e9 and same: c["trips"].append(tr); continue
        c.update(km=km or c.get("km", 0), t=t, ah=ah or c.get("ah"), trips=c["trips"] + [tr])
        c.setdefault("from", c["km"])
        out = [x for x in out if x is not c] + [c]
    return out


def two_cars(a, all_, judged=""):
    """a word about it when what is asked for isn't all from the car that most recordings are from. Returns the trips of the newest one"""
    trips = {h[1] for h in map(head_of, files(a)) if h}
    mine = [c for c in all_ if trips & set(c["trips"])]
    if len(mine) > 1 or mine and mine[0] is not max(all_, key=lambda c: len(c["trips"])):
        say = lambda c: f"{c['km']:.0f} km" + (f", battery {c['ah']:.0f} Ah" if c["ah"] else "") + f" ({', '.join(c['trips'][-3:])}{' and others' * (len(c['trips']) > 3)})"
        print(f"# these recordings seem to come from {'two' if len(all_) == 2 else 'several'} cars: {'; '.join(map(say, all_))}. --trip or --date takes one of them alone{judged}")
    return set(mine[-1]["trips"]) if mine else trips


def lacks(paths, all_):
    """what these recordings don't hold, in words. The last part of a drive is closed a minute after the car was switched off, when the phone has often gone; a full storage drops the oldest ones; and while the adapter
    is away for long, nobody records"""
    odo, speed, by, out, before = CAR.role("odo"), CAR.role("speed"), {}, [], {}
    for p in paths:
        if h := head_of(p): by.setdefault(h[1], []).append((p, h[0].timestamp()))
    at, now = {}, 0                                        # a trip that never got a clock stands first, whenever it was: its odometer tells where it belongs
    for tr, l in by.items(): at[tr] = now = (known(l[0][0], odo)[0] if odo else None) or now
    for tr, l in sorted(by.items(), key=lambda x: at[x[0]]) if any(l[-1][1] < 1.7e9 for l in by.values()) else by.items():
        car, gone = next((i for i, c in enumerate(all_) if tr in c["trips"]), None), min(int((re.findall(r"-(\d+)\.csv", p) or ["0"])[0]) for p, _ in l)
        (km,), v, t = known(l[0][0], odo), (0, 0.0), 0.0
        if car in before:
            last, end, there = before[car]
            if 1.7e9 < l[0][1] < end - 60: out.append(f"{last} and {tr} went on at the same time: two gadgets, in one car (then this drive is counted twice) or in two")
            elif None not in (km, there) and km - there > 2: out.append(f"{km - there:.0f} km were driven between {last} and {tr} that nobody recorded")
        if gone: out.append(f"{tr}: about {5 * gone} minutes are missing at its beginning")
        heard = 0.0
        for t, k, x in read(l[-1][0]):
            if k[:7] != "GADGET:": heard = t                  # the gadget's own rows go on for three minutes when the adapter is gone
            for s in (odo, speed):
                if s and k == key(s) and (y := value(s, unhex(x) or b"")) is not None:
                    if s is speed: v = y, t
                    else: km = y
        if v[0] and heard - v[1] < 30 or tr == [*by][-1] and 298 <= t < 310:      # it was still driving; or cut off after five minutes, so there was another part (of an older trip it would have come by now)
            out.append(f"{tr}: its end is missing. It may still be on the gadget (files_waiting in hana.status; the next drive brings it), or nobody could read the car")
        before[car] = tr, l[-1][1] + t, km
    return out


class Now(dict):
    """the newest answer to every request"""
    turns = None                                           # the car gives its 16 charging times one by one

    def put(self, k, d):
        if k in KEEP and k in self and all(value(s, d) in (None, []) for s in KEEP[k]): return      # ~ in the car file: "nothing", said in between, keeps the last one, as in the gadget
        self[k] = d
        if k == TURNS and len(d) >= 18 and 1 <= d[15] <= 16:
            self.turns = list(self.turns or [None] * 16)
            self.turns[d[15] - 1] = None if d[16:18] == b"\xff\xff" else d[16] << 8 | d[17]

    def copy(self):
        x = Now(self)
        x.turns = self.turns
        return x


THERM = (670, 620, 569, 517, 467, 419, 374, 332, 294, 260)   # resistance of the Leaf's battery sensors at 5, 10 ... 50 degrees


def therm(r, whole):
    """degrees with tenths from the resistance; the car's own whole degrees (cut off, not rounded) have the last word. The same as in hana_all.c"""
    i = 0
    while i < 8 and r < THERM[i + 1]: i += 1
    return min(max(500 + 500 * i + 500 * (THERM[i] - r) // (THERM[i] - THERM[i + 1]), whole * 100), whole * 100 + 90) / 100


def value(s, d):
    """one number, or a list (empty when there is nothing in it); None when it isn't there"""
    _, _, _, at, kind, mul, add, _, count, step, none = s[:11]
    out = []
    for i in range(count):
        p, x = at + i * step, None
        if kind[:3] in ("bit", "not"):
            if p < len(d): x = (d[p] >> int(kind[3]) & 1) ^ (kind[0] == "n")
        elif kind == "therm":
            if p + 2 < len(d) and (r := int.from_bytes(d[p:p + 2], "big")) not in none: x = therm(r, int.from_bytes(d[p + 2:p + 3], "big", signed=True))
        else:
            n = max(1, int(kind[1:].rstrip("l")) // 8)
            b = d[p:p + n]
            if kind[-1] == "l": b = b[::-1]
            if len(b) == n and int.from_bytes(b, "big") & (127 if kind == "u7" else -1) not in none:
                x = int.from_bytes(b, "big", signed=kind[0] == "s") & (127 if kind == "u7" else -1)
                x = round(x * mul + add, 6)
                if mul == int(mul) and add == int(add): x = int(x)
        out.append(x)
    return out[0] if count == 1 else out if any(x is not None for x in out) else []


def pick(names):
    out = []
    for n in names.split(","):
        n = n.strip()
        m = re.fullmatch(r"(?:req )?([0-9A-Z]{2,12}):((?:01|2[12])[0-9A-F]+) (\d+) (u7|[us](?:8|(?:16|24|32)l?)|bit[0-7]|not[0-7])(?: ([-\d.e]+))?(?: ([-\d.e]+))?", n)
        if m: out.append([n.replace("req ", ""), COMPUTERS.get(m[1], m[1]), m[2], int(m[3]), m[4], float(m[5] or 1), float(m[6] or 0), "", 1, 0, ()])
        elif n in SIG: out.append(SIG[n])
        elif n == "power" and POWER and CAR.role("volts"): out.append(["power", *CAR.role("amps")[1:3], 0, "power", 0, 0, "kW", 1, 0, ()])
        else: sys.exit(f"{n}: this car's file has no such name. Names are separated by commas: get speed,rpm. To search: names {n.split()[0][:5] if n else 'temperature'}")
    return out


def key(s): return s[1] + ":" + s[2]


def get(s, now):
    d = now.get(key(s))
    if s[4] == "turns": return now.turns or []
    if d is None: return [] if s[8] > 1 else None
    if s[4] != "power": return value(s, d)
    w = watts(now)
    return None if w is None else round(w / 1000, 3)


def watts(now):
    """out of the drive battery, + using. None: not known"""
    i, u = CAR.role("amps"), CAR.role("volts")
    if not i or not u: return None
    i, u = get(i, now), get(u, now)
    return None if i is None or u is None else i * u


GAP = 300.0                                                # s without an answer: more than this can't be made up from what was read before and after
STANDING = 800                                             # W into the battery of a standing car: more than this is a charger


def battery(now):
    """what the drive battery says: W out of it, charge (%), what it holds when full (Ah), volts without current. The last three only for a car that counts its charge to a thousandth of a percent and tells
    all of it in one answer (after a gap a charge of its own would still be the old one), and whose file knows the battery's resistance (const ohms)"""
    w, soc, full, ohms = watts(now), CAR.role("soc"), CAR.role("ahr"), const("ohms")
    if w is None: return None
    if not (ohms and soc and full and abs(soc[5]) <= 0.001 and {key(soc), key(full), key(CAR.role("volts"))} == {POWER}): return w, None, None, None
    q, ah = get(soc, now), get(full, now)
    return (w, q, ah, get(CAR.role("volts"), now) + get(CAR.role("amps"), now) * ohms) if q is not None and ah else (w, None, None, None)


def rolls(bat, t, v):
    """a look at the speed. The first answer of the battery after a gap comes a moment before it, and what was known of the speed is as old as the gap"""
    if bat and t - bat[-1][0] < 5 and (len(bat) < 2 or bat[-1][0] - bat[-2][0] > 10): bat[-1][2] = v


class Beat:
    """Was the car being read while it stood? An unchanged 0 isn't in the record. But the battery's current is new at every look, and so are the revs of a running engine: silent for more than 12 s, nobody asked"""
    def __init__(self): self.t, self.hole = None, (-1e9, -1e9)

    def hears(self, t, runs):
        if self.t is not None and t - self.t > 12: self.hole = self.t, t
        self.t = t if runs else None

    def left(self, at, t):
        """it stood at `at` and drives at t: since when had nobody read it? None: it was seen standing until a moment ago"""
        a, b = (self.t, t) if self.t is not None and t - self.t > 12 else self.hole
        return max(at, a) if a > at - 12 and t - b < 12 else None


def flows(bat):
    """[(J out of the battery or None: nobody knows, was there a charger?)] from each of its answers, [time, battery(), speed], to the next. While nobody asks (somebody talks, the link is gone) the battery goes
    on counting: over more than 10 s the charge it lost counts, times a voltage made from both ends and the mean current.
    What comes in is a charge only if the car stood at a charger at one end: a gap that ends while the car brakes, or that holds a descent, gives back what was used. Or if it is more than a descent gives back for
    minutes (10 W for each kg of the car): then a whole charge hides in the gap.
    A car may correct its count by a point or two. In a short gap that would mean a power no car has: 25 W for each kg more than at both ends (a hill of 12 % at 80 km/h), or more coming back than from
    a descent and from the speed it had. Then the mean of the two ends has to do"""
    kg, ohms, out = const("mass") or 1500.0, const("ohms"), []
    for (t, (w, q, _, u), v), (t2, (w2, q2, ah, u2), v2) in zip(bat, bat[1:]):
        dt, charger = max(0.0, t2 - t), w < -STANDING and v == 0 or w2 < -STANDING and v2 == 0      # None: nobody has read the speed yet
        e = (w + w2) / 2 * dt if dt < GAP else None
        if dt > 10 and q is not None and q2 is not None:
            amps = (q - q2) * ah * 36 / dt
            mean = amps * ((u + u2) / 2 - amps * ohms)
            if dt >= 120: e, charger = mean * dt, charger or mean < min(0, w, w2) - 10 * kg
            elif min(0, w, w2) - (25 if charger else 10 + (v or 0) ** 2 / 2 / dt) * kg < mean < max(0, w, w2) + 25 * kg: e = mean * dt
        out.append((e, charger))
    return out


def zone(t): return ZONES[max(0, bisect.bisect_right(ZONES, (t + 0.001,)) - 1)][1]      # the one the gadget had at this moment
def stamp(t): return datetime.datetime.fromtimestamp(t, zone(t)).strftime("%Y-%m-%d %H:%M:%S.%f")[:-5]


def table(a, sig, every=None):
    """(time, trip, newest answers) every so many seconds (0: at every change)"""
    every = a.every if every is None else every
    want = {key(s) for s in sig} | {key(CAR.role("volts")) for s in sig if s[4] == "power"} | ({POWER or SPEED} - {None} if every else set())     # this one is new at every look: it shows how long the gadget was reading
    now, trip, due, end = Now(), None, None, 0
    for t, tr, k, d in rows(files(a), want):
        if tr != trip:
            if every and due is not None: yield min(due, end), trip, now
            now, trip, due = Now(), tr, None
        while every and due is not None and t > due:       # the first row only after the whole first block has been read
            yield due, trip, now
            late = (t - due) // every
            due += every * (late if late * every > 120 else 1)       # nothing for two minutes (the car slept): no rows for the gap
        now.put(k, d)
        end = t
        if due is None: due = t
        if not every: yield t, trip, now
    if every and due is not None: yield min(due, end), trip, now


def write(a, head, body):
    f = open(a.out, "w", newline="") if a.out else sys.stdout
    w = csv.writer(f, lineterminator="\n")
    w.writerow(head)
    n = 0
    for r in body: w.writerow(["" if x is None else json.dumps(x) if isinstance(x, list) else x for x in r]); n += 1
    if a.out: f.close(); print(f"{n} rows in {a.out}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what"); p.add_argument("args", nargs="*")
    p.add_argument("--date"); p.add_argument("--trip"); p.add_argument("--every", type=float); p.add_argument("--out"); p.add_argument("--dir")
    p.add_argument("--heights"); p.add_argument("--places"); p.add_argument("--car")
    if sys.argv[1:2] == ["car"]:                            # options of its own: hanacar.py
        import hanacar
        return hanacar.main(sys.modules[__name__], sys.argv[2:])
    a = p.parse_args()
    a.told = False
    if a.every is None: a.every = 30 if a.what == "charges" else 1
    try: run(a)
    except BrokenPipeError: sys.stderr.close()


def newest(a):
    """the car of the newest recording that is asked for. Nothing recorded yet: the file the gadget has put here, a new one begins with the official numbers"""
    try: return car_id_of(files(a)[-1])
    except SystemExit:
        there = {os.path.basename(p)[:-8]: os.path.getmtime(p) for p in glob.glob(os.path.join(HERE, "cars", "*.car.tsv"))}
        return FIRST if FIRST in there or not there else "standard-obd" if "standard-obd" in there else max(there, key=there.get)


def run(a):
    use(car_file(a.car or newest(a)))
    if a.what == "names":
        words = " ".join(a.args).lower().split()
        found = [s for s in SIGNALS if all(w in (s[0] + " " + s[7] + " " + meaning(s)).lower() for w in words)]
        for s in found: print(f"{s[0]:22} {s[7]:8} {meaning(s)}")
        if not found: print("nothing. Try one word, in English or Japanese")
    elif a.what == "trips": trips(a)
    elif a.what == "charges": charges(a)
    elif a.what == "get":
        if not a.args: sys.exit("get what? For example: get speed,rpm,coolantTemp")
        sig = pick(" ".join(a.args))
        write(a, ["time", "trip"] + [s[0] + (f" ({s[7]})" if s[7] else "") for s in sig], ([stamp(t), tr] + [get(s, now) for s in sig] for t, tr, now in table(a, sig)))
    elif a.what == "last":
        two_cars(a, cars(a))
        sig, now, by, seen = pick(" ".join(a.args)) if a.args else SIGNALS, Now(), {}, {}
        for s in sig: by.setdefault(key(s), []).append(s)
        for t, tr, k, d in rows(files(a), set(by)):
            if now.get(k) == d and k != TURNS: continue    # every file repeats what is known: that is no change
            now.put(k, d)
            for s in by[k]:
                v = get(s, now)
                if s[0] not in seen or (v not in (None, []) and v != seen[s[0]][1]): seen[s[0]] = (t, v)
        write(a, ["name", "value", "unit", "changed"], ([s[0], seen[s[0]][1], s[7], stamp(seen[s[0]][0])] for s in sig if s[0] in seen))
    elif a.what == "cells": cells(a)
    elif a.what == "leafspy": leafspy(a)
    elif a.what == "weak": weak(a)
    elif a.what == "raw": raw(a)
    elif a.what == "health": health(a)
    elif a.what in ("route", "gpx"): route(a)
    elif a.what == "energy": energy(a)
    elif a.what == "moved":
        if len(a.args) != 2: sys.exit("moved needs two times: moved 12:03:10 12:03:40")
        moved(a)
    else: sys.exit("what? One of: trips charges names last get cells weak leafspy raw moved health route gpx energy car")


def trips(a):
    """one line per drive or charge, and the sum of them all"""
    a.date, seen = a.date or "all", {}
    odo, soc, speed, now, last = CAR.role("odo"), CAR.role("soc"), CAR.role("speed"), Now(), None
    whose = cars(a)
    two_cars(a, whose)
    missing = lacks(files(a), whose)

    def settle(x):                                         # once all of a trip has been read
        lost, bat = [], x["bat"]
        whole = x["end"] - x["start"]
        if "dark" not in x: x["dark"] = sum(t for t in (bat[0][0] - x["start"], x["end"] - bat[-1][0]) if t > GAP) if bat else math.inf      # s at its beginning and end in which the battery wasn't read. In between it goes on counting by itself
        x["mute"] = sum(t for t in (x["first"] - x["start"], (x["end"] - x["v"][0]) * (x["v"][1] > 0)) if t > GAP) if x["v"] else whole      # the same for the speed. At a standstill it isn't written down again
        for p, q, (e, charger) in zip(bat, bat[1:], flows(bat)):
            gap, v, kwh, charge = q[0] - p[0], ((p[2] or 0) + (q[2] or 0)) / 2, (e or 0.0) / 3.6e6, charger and (e or 0) < 0
            if gap >= GAP: x["away"] += gap; x["blank"] |= e is None or charger; x["over"] += 0 if charge else kwh; x["gain"] -= 0 if charger else min(kwh, 0)
            elif gap < 120 and v and charge: x["m"] -= v * gap; x["moving"] -= gap               # somewhere in it the car stood at the charger
            if charge: x["charged"] -= kwh
            else: x["used"] += kwh
            if gap >= GAP or charge: lost.append((p[0], q[0]))
        for s, t, v in x["holes"]:                         # as far as the speed before and after says. Not where only the battery wasn't read: there the speed has been counted
            if not any(s < b and a < t for a, b in lost): x["guess"] += v * (t - s); x["moving"] += t - s; x["blind"] += (t - s) * (t - s > GAP and KWH)
        x["bat"], x["holes"] = [], []
    for t, tr, k, d in rows(files(a), {key(s) for s in (odo, soc, speed, *(CAR.role(r) for r in ("ahr", "amps", "volts", "rpm"))) if s}):
        if tr != last:
            if last: settle(seen[last])
            now, last = Now(), tr
        now.put(k, d)
        x = seen.setdefault(tr, dict(start=t, end=t, odo=[], soc=[], used=0.0, charged=0.0, m=0.0, guess=0.0, moving=0.0, bat=[], holes=[], v=None, away=0.0, over=0.0, gain=0.0, blank=False, beat=Beat(), first=None, blind=0.0))
        if x["start"] < 1.7e9 <= t: x["start"] = t         # the clock was set on the way
        x["end"] = t
        if odo and k == key(odo) and value(odo, d) is not None: x["odo"].append(value(odo, d))
        if soc and k == key(soc) and value(soc, d) is not None: x["soc"].append(value(soc, d))
        if k == BEAT: x["beat"].hears(t, POWER or value(CAR.role("rpm"), d))
        if k == SPEED and value(speed, d) is not None:
            v, (at, before) = value(speed, d) / 3.6, x["v"] or (t, 0.0)
            if not before: at = max(at, t - v / 1.2) if (left := x["beat"].left(at, t)) is None else left      # it has just started, or drove off while nobody read it
            gap = t - at
            if abs(gap) < 120: x["m"] += (before + v) / 2 * gap; x["moving"] += gap * (before + v > 0)      # also backwards: a damaged time that jumps ahead is taken back by the next
            elif gap > 0 and before + v > 0 and (KWH or gap < GAP): x["holes"].append((at, t, (before + v) / 2))
            if not KWH and gap > 12 and before + v > 0: x["away"] += gap; x["blank"] |= gap >= GAP      # nothing else counts on meanwhile
            x["v"], x["first"] = (t, v), x["first"] or t
            rolls(x["bat"], t, v)
        w = battery(now) if k == POWER else None
        if w is not None: x["bat"].append([t, w, x["v"] and x["v"][1]])
    body, notes, km, used, charged, moving, way, spent, dark = [], [], 0, 0, 0, 0, 0, 0, []
    for tr, x in seen.items():
        settle(x)
        sure, m = (q / 1000 * (const("road") or 1) for q in (x["m"], x["m"] + x["guess"]))
        shown = (x["odo"][-1] - x["odo"][0]) / (const("odo") or 1) if x["odo"] else 0
        far = m if shown - 1 <= m and (not shown or m <= max(sure, shown + 3)) else max(sure, shown)      # by speed. By the odometer (whole km, looked at once a minute) when part of the way was missed or guessed wrong
        if x["away"] and x["odo"] and abs(odo[5]) < 0.5: far = shown      # one that counts in tenths is better than any guess
        read_ = (m, x["used"] - x["over"]) if x["blank"] or x["away"] and not x["odo"] else (far, x["used"])      # km and kWh of the same stretches
        minutes, kwh_, km_ = (x["end"] - x["start"]) / 60, KWH and x["dark"] <= GAP, bool(x["odo"]) or bool(x["v"]) and x["mute"] <= GAP      # a number that covers only a part would be taken for the whole
        if km_: km += far; moving += x["moving"]
        if SPEED and x["mute"] > GAP: notes.append(f" | {tr}: " + (f"for {x['mute'] / 60:.0f} of its {minutes:.0f} minutes " if x["v"] else "") + "nobody read the speed, so " + ("its km are the odometer's and its hours of driving aren't complete" if x["odo"] else f"its km are left empty ({far:.1f} km in the rest)" if x["v"] else "nothing is known about its km"))
        if kwh_: used += x["used"]; charged += x["charged"]
        elif KWH and minutes > 2: dark.append(f" | {tr}: " + (f"for {x['dark'] / 60:.0f} of its {minutes:.0f} minutes nobody read the battery, so its kWh are left empty ({x['used']:.1f} kWh in the rest)" if x["dark"] < math.inf else "nobody read the battery, so nothing is known about its electricity"))
        if kwh_ and km_: way += read_[0]; spent += read_[1]
        if x["blind"] and not x["odo"]: notes.append(f" | {tr}: for {x['blind'] / 60:.0f} minutes nobody read the speed. km has a guess for them, by the speed before and after")
        if x["away"] and KWH:
            has = ("km" if x["odo"] else "") + ("kWh" if not x["blank"] else "")
            notes.append(f" | {tr}: {x['away'] / 60:.0f} minutes of it weren't read. " + {"kmkWh": "km and kwh_used have them all the same, by the odometer and by the battery's own count", "km": "km has them, by the odometer, kwh_used doesn't",
                         "kWh": "kwh_used has them, by the battery's own count, km doesn't", "": "km and kwh_used lack them"}[has] + ("; km_per_kwh is for the rest" if has != "kmkWh" else "")
                         + (f"; the battery gained {x['gain']:.1f} kWh in them: a long way down, or a charger that nobody saw" if x["gain"] > 0.2 else ""))
        elif x["away"] >= 60: notes.append(f" | {tr}: {x['away'] / 60:.0f} minutes of it weren't read. " + ("km has them, by the odometer" if x["odo"] else "km lacks them" if x["blank"] else "km has a guess for them, by the speed before and after"))
        body.append([tr, stamp(x["start"]), stamp(x["end"]), round(minutes, 1), round(far, 1) if km_ else None, *([round(x["soc"][0], 1), round(x["soc"][-1], 1)] if x["soc"] else [None, None]),
                     *([round(x["used"], 2), round(x["charged"], 2)] if kwh_ else [None, None]), round(read_[0] / read_[1], 2) if kwh_ and km_ and read_[0] > 0.5 and read_[1] > 0.05 else None])
    fits = "" if not KWH or min(CAR.role(r)[11] for r in ("amps", "volts")) == 2 else " (~: probably; nobody has checked the scale of this car's current and voltage)"
    way_ = f"{km:.1f} km in {moving / 3600:.1f} hours of driving" if any(b[4] is not None for b in body) else "no km, because " + ("nobody read the speed" if SPEED else "this car's file doesn't say where its speed is")
    print(f"# together: {way_}" + (f", {used:.1f} kWh used" + (f" ({way / spent:.2f} km/kWh)" if way > 0.5 and spent > 0.05 else "") + f", {charged:.1f} kWh charged while the gadget was reading{fits}. kWh used: out of the battery, less what braking gave back"
          if any(b[7] is not None for b in body) else "") + "".join(dark + notes) + (" | NOT all of it: " + "; ".join(missing) if missing else ""))
    write(a, ["trip", "start", "end", "minutes", "km", "soc_start", "soc_end", "kwh_used", "kwh_charged", "km_per_kwh"], body)


def charges(a):
    """one line per charge the gadget saw. 'charges curve': its course, a row every 30 seconds (--every)"""
    curve = "curve" in a.args
    a.date, every = a.date or "all", a.every
    if not KWH or not SPEED: sys.exit("this car has no drive battery, or its file doesn't say where current and voltage of it are, or the speed: without it a way down looks like a charge")
    speed, volts, charge = CAR.role("speed"), CAR.role("volts"), CAR.role("soc")
    kind, hot, high, low, limit = CAR.role("chargeKind"), SIG.get("battTemp1") or CAR.role("temp1"), SIG.get("cellHighMv"), SIG.get("cellLowMv"), SIG.get("chargerLimitKw")
    see = lambda s, now: get(s, now) if s else None
    out, now, trip, v, c, no = [], Now(), None, 0, None, 0

    def close():
        nonlocal c
        if c and c["end"] - c["start"] >= 30: out.append(c)      # a door that was opened shows a charge for about a minute, less the seconds until the speed has been read
        c = None
    for t, tr, k, d in rows(files(a), {key(s) for s in (CAR.role("amps"), volts, charge, speed, hot, kind, high, low, limit) if s}):
        if tr != trip: close(); now, trip, v = Now(), tr, None
        if c and t - c["end"] > 180: close()               # the power went away, or nothing was heard for three minutes
        now.put(k, d)
        if k == SPEED:
            v = value(speed, d)
            if v: close()
        p = watts(now) if k == POWER else None
        if p is not None and p > -STANDING and c: c["last"] = (t, 0.0)      # a pause
        if p is None or v != 0 or p > -STANDING: continue      # coming down a hill, or nobody knows whether it stands
        w, soc = -p, see(charge, now) or 0
        if not c: c = dict(trip=tr, start=t, end=t, soc=[soc, soc], kwh=0.0, most=(0, soc), temp=[see(hot, now)] * 2, kind=None, last=(t, w), points=[], due=t)
        if t - c["last"][0] <= 180: c["kwh"] += (w + c["last"][1]) / 2 * (t - c["last"][0]) / 3.6e6
        c["last"], c["end"], c["soc"][1], c["temp"][1], c["kind"] = (t, w), t, soc, see(hot, now), see(kind, now)
        if w > c["most"][0]: c["most"] = (w, soc)
        if t >= c["due"]:
            hi, lo = see(high, now), see(low, now)
            c["points"].append([stamp(t), tr, round((t - c["start"]) / 60, 1), round(soc, 1), round(w / 1000, 2), get(volts, now), round(w / (get(volts, now) or 350), 1), see(limit, now), see(hot, now), hi, hi - lo if hi and lo else None])
            c["due"] = t + every
    close()
    if curve: return write(a, ["time", "trip", "minutes", "soc", "kw", "volts", "amps", "limit_kw", "battery_temp", "highest_cell_mv", "spread_mv"], (p for c in out for p in c["points"]))
    two_cars(a, cars(a))
    print(f"# {len(out)} charges, {sum(c['kwh'] for c in out):.1f} kWh into the battery. The car answers only while it is switched on (and for a minute after a door was opened): the rest of a charge is missing here. Charges that nobody watched are in charges/, worked out from before and after")
    write(a, ["trip", "start", "end", "minutes", "kind", "soc_start", "soc_end", "kwh", "mean_kw", "most_kw", "soc_at_most", "battery_temp_start", "battery_temp_end"],
          ([c["trip"], stamp(c["start"]), stamp(c["end"]), round((c["end"] - c["start"]) / 60, 1), "fast" if c["most"][0] > 8000 else "normal", round(c["soc"][0], 1), round(c["soc"][1], 1), round(c["kwh"], 2),
            round(c["kwh"] / (c["end"] - c["start"]) * 3600, 1), round(c["most"][0] / 1000, 1), round(c["most"][1], 1), *c["temp"]] for c in out))


def health(a):
    """one line per recorded file, and in front of them what went wrong"""
    out, bad, before, run, events, paths = [], [], None, 0.0, [], files(a)
    began = begins(paths)
    for p in paths:
        h = head_of(p)
        if not h: continue
        t0 = end = began[p]
        g, n, heard, holes = {}, 0, t0, []
        for l in lines(p):
            if l.startswith("# gadget "):
                try: g = json.loads(l[9:])
                except ValueError: pass
            elif l.startswith("# event "): events.append(l[8:])
            elif l[:1].isdigit():
                c = l.split(",", 2)
                if len(c) < 3: continue                    # cut off
                try:
                    if float(c[0]) < 1e5: end = max(end, t0 + float(c[0])); n += 1
                except ValueError: continue
                if c[1] == "GADGET": continue
                if end - heard > 60: holes.append((heard, end))
                heard = end
        if end - heard > 60: holes.append((heard, end))    # only the gadget's own rows after that
        up = g.get("uptime_s")
        gap = round(t0 - before["end"]) if before and before["trip"] == h[1] else None
        again = before and up is not None and before["up"] is not None and up < before["up"]
        if again and (gap is not None or g.get("started_by") in ("crash", "stuck", "low voltage")): bad.append(f"restarted before {stamp(t0)} ({g.get('started_by')})")      # between two trips it is switched on with the car
        if gap is not None and gap > 30: bad.append(f"{gap} s missing before {stamp(t0)}")
        bad += [f"nothing new from the car for {round(y - x)} s from {stamp(x)}" for x, y in holes]
        run += end - t0
        before = dict(end=end, trip=h[1], up=up)
        out.append([h[1], os.path.basename(p).split(".")[0][-3:], stamp(t0), round((end - t0) / 60, 1), n, gap, None if up is None else round(up / 60), g.get("started_by"), g.get("internal_min") and g["internal_min"] // 1024, g.get("psram") and g["psram"] // 1024]
                   + [g.get(k) for k in ("battery", "usb", "phone", "queued", "adapter_links", "link_ms", "reads_per_s", "version")])
    bad += lacks(paths, cars(a))
    low = [r[8] for r in out if r[8]]
    print(f"# {len(out)} files, {run / 3600:.1f} hours recorded" + (f", least free memory {min(low)} KB" if low else "") + ". " + (f"{len(bad)} thing{'s' * (len(bad) > 1)} to look at: " + "; ".join(bad[:20]) if bad else "No restart and no gap inside a trip"))
    write(a, ["trip", "part", "start", "minutes", "rows", "gap_s", "uptime_min", "started_by", "free_memory_kb", "free_psram_kb", "battery", "usb", "phone", "waiting_to_send", "adapter_links", "link_ms", "reads_per_s", "version"], out)
    if events and not a.out: print("# what happened, by the gadget's own notes:\n" + "\n".join("#   " + e for e in events[-200:]))


def cells(a):
    cell, volts, temp = CAR.role("cells"), CAR.role("volts"), SIG.get("battTemp2") or CAR.role("temp2") or CAR.role("temp1")
    if not cell: sys.exit("this car has no drive battery, or its file doesn't say where the voltages of the single cells are")
    n, cur = cell[8], [pick("power")[0] if POWER and volts else None, CAR.role("amps"), CAR.role("soc"), temp]
    def body():
        now, last = Now(), None
        for t, tr, k, d in rows(files(a), {key(s) for s in (cell, volts, *cur) if s}):
            now.put(k, d)
            if k != CELLS or d == last: continue           # every file begins with the last known answer: not a new reading
            c = value(cell, d)
            if len(c) < n or None in c: continue
            last, c = d, [round(x * 1000) for x in c]
            yield [stamp(t), tr] + [get(s, now) if s else None for s in cur] + [max(c) - min(c), c.index(min(c)) + 1] + c
    write(a, ["time", "trip", "power_kw", "current_a", "soc", "temp_c", "spread_mv", "lowest_cell"] + [f"mv{i}" for i in range(1, n + 1)], body())


def request(x):
    m = re.fullmatch(r"([0-9A-Z]{2,12}):((?:01|21)[0-9A-F]{2}|22[0-9A-F]{4})", x.upper())
    if not m: sys.exit(f"{x}: a request looks like 797:221254 or VCM:221254")
    return COMPUTERS.get(m[1], m[1]) + ":" + m[2]


def raw(a):
    if a.args: return write(a, ["time", "trip", "hex"], ([stamp(t), tr, d.hex()] for t, tr, k, d in rows(files(a), {request(a.args[0])}, again=True)))
    n, last, by, name = {}, {}, {}, {v: k for k, v in COMPUTERS.items()}
    for s in SIGNALS: by.setdefault(key(s), []).append(s[0])
    for t, tr, k, d in rows(files(a)):
        if last.get(k) != d: n[k] = n.get(k, -1) + 1; last[k] = d
    write(a, ["request", "computer", "changes", "names", "newest answer"], ([k, name.get(k.split(":")[0], ""), n[k], " ".join(by.get(k, [])), last[k].hex()[:160]] for k in sorted(n)))


def moved(a):
    paths = files(a)
    head, began = next((h for h in map(head_of, paths) if h), None) or sys.exit("these files are damaged: none of them says when it began"), begins(paths)
    first = datetime.datetime.fromtimestamp(min(began.values()), head[0].tzinfo)
    when = []
    for x in a.args:
        try: c = datetime.datetime.strptime(x, "%H:%M:%S" if x.count(":") == 2 else "%H:%M")
        except ValueError: sys.exit(f"{x}: a time looks like 12:03:10")
        t = first.replace(hour=c.hour, minute=c.minute, second=c.second)
        when.append((t if t >= first - datetime.timedelta(minutes=1) else t + datetime.timedelta(days=1)).timestamp())      # after midnight
    now, at, n, end = Now(), [None, None], {}, 0
    for t, tr, k, d in rows(paths):
        for i in (0, 1):
            if at[i] is None and t > when[i]: at[i] = now.copy()
        if now.get(k) != d and k in now: n[k] = n.get(k, 0) + 1
        now.put(k, d)
        end = t
    if max(when) > end + 60: sys.exit(f"the recordings of that day go from {stamp(first.timestamp())[11:19]} to {stamp(end)[11:19]}. Other days: --date")
    at = [x if x is not None else now for x in at]
    by = {}
    for s in SIGNALS: by.setdefault(key(s), []).append(s)
    out = []
    for k in sorted(at[1]):
        x, y = at[0].get(k), at[1][k]
        if x is None or x == y: continue
        b = " ".join(f"[{i}] {p:02x}>{q:02x}" for i, (p, q) in enumerate(zip(x, y)) if p != q)
        known = "; ".join(f"{s[0]} {get(s, at[0])} > {get(s, at[1])}" for s in by.get(k, []) if s[8] == 1 and get(s, at[0]) != get(s, at[1]))
        out.append([k, n.get(k, 0), known, b[:200]])
    out.sort(key=lambda r: r[1])                           # those that rarely move first: they are the interesting ones
    write(a, ["request", "changes that day", "known names", "bytes"], out)


def slope(x, y, free):
    """y = m * x: m and its standard error"""
    q = sum(p * p for p in x)
    m = sum(p * r for p, r in zip(x, y)) / q
    return m, (sum((r - m * p) ** 2 for p, r in zip(x, y)) / max(1, free) / q) ** 0.5


EVEN = 3.0                                                 # K between the battery's sensors


def weak(a):
    """A tired cell sags more under load. For every reading of the 96 cells: how far each is from the mean, against the current at that moment. Only readings
    of the same ten minutes are compared with each other, because the voltage also depends on the charge. The slope is the cell's extra resistance; what is
    left at zero current is only a difference in charge. A warm cell has less resistance: while one end of the battery is warmer than the other (16 K
    after quick charges), the cells at the cold end look 25 % worse and nothing is wrong with them. Such readings are left out."""
    cell, temp, amps, read, temps, last = CAR.role("cells"), SIG.get("battTemp4") or CAR.role("temp1"), [], [], [], None
    warm, sensors = {}, [s for s in (CAR.role(f"temp{i}") for i in (1, 2, 3, 4)) if s]
    apart = lambda: max(warm.values()) - min(warm.values()) if warm else 0.0
    if not cell or not POWER: sys.exit("this car has no drive battery, or its file doesn't say where its current and the voltages of the single cells are")
    N, current = cell[8], [CAR.role("amps")] + ([SIG["battAmpsFast"]] if "battAmpsFast" in SIG else [])
    own = two_cars(a, cars(a), ". Judged here is only the last of them, which was driven last")
    for t, tr, k, d in rows([p for p in files(a) if (h := head_of(p)) and h[1] in own], {key(s) for s in (cell, temp, *current, *sensors) if s}):
        for s in sensors:
            if k == key(s) and value(s, d) is not None: warm[s[0]] = value(s, d)
        if k == CELLS and d != last and None not in (c := value(cell, d)) and len(c) == N: read.append((t, [round(x * 1000) for x in c], apart())); last = d
        for s in current:
            if k == key(s) and value(s, d) is not None: amps.append((t, value(s, d)))
        if temp and k == key(temp) and value(temp, d) is not None: temps.append(value(temp, d))
    amps.sort()
    uneven = [r[2] for r in read if r[2] > EVEN]
    read = [r for r in read if r[2] <= EVEN][-150:]        # the newest: a cell that went bad lately must not disappear among months of good days
    left = f" {len(uneven)} more are left out: the battery's sensors were up to {max(uneven):.0f} K apart, and then the colder cells only look weak. Best in the morning, before any quick charge." if uneven else ""
    x, dev, mean, when, i = [], [], [], [], 0
    for t, c, _ in read:
        while i + 1 < len(amps) and amps[i + 1][0] <= t - 0.9: i += 1
        if not amps or amps[i][0] > t or t - amps[i][0] > 60 or max(c) > 4500 or min(c) < 2000: continue
        s, at, now, j = 0.0, t - 0.9, amps[i][1], i        # mean current from 0.9 s before to 0.5 s after: the gadget reads one thing after the other
        while j + 1 < len(amps) and amps[j + 1][0] < t + 0.5:
            j += 1
            s, at, now = s + now * max(0, amps[j][0] - at), max(at, amps[j][0]), amps[j][1]
        x.append((s + now * (t + 0.5 - at)) / 1.4)
        m = sum(c) / N
        mean.append(m); dev.append([v - m for v in c]); when.append(int(t // 600))
    group = {}
    for n, w in enumerate(when): group.setdefault(w, []).append(n)
    group = [g for g in group.values() if len(g) > 2]
    def level(y):                                          # each group's own average taken off
        out = []
        for g in group:
            m = sum(y[n] for n in g) / len(g)
            out += [y[n] - m for n in g]
        return out
    lx = level(x)
    use = [n for g in group for n in g]
    if len(use) < 20 or max(x[n] for n in use) - min(x[n] for n in use) < 60 or sum(v * v for v in lx) / len(lx) < 100:
        sys.exit(f"not enough yet: {len(use)} readings of the cells, current from {min(x or [0]):.0f} to {max(x or [0]):.0f} A.{left} It takes 20 readings and a range of 60 A. Ask for "
                 'hana.record {"items":"cells","interval_s":5,"minutes":30} before a drive of ten minutes with one or two firm accelerations. More days: --date all')
    free = len(use) - len(group) - 1
    whole = -slope(lx, level(mean), free)[0]               # mOhm of a mean cell
    if whole < 0.2: sys.exit(f"these readings can't tell: the mean cell comes out at {whole:.2f} mOhm. Look at one drive alone: --trip")
    r = [slope(lx, level([d[k] for d in dev]), free) for k in range(N)]
    extra = [-m / whole * 100 for m, _ in r]
    rest = [sum(dev[n][k] - r[k][0] * x[n] for n in use) / len(use) for k in range(N)]
    sd = (sum(e * e for e in extra) / N) ** 0.5
    order = sorted(range(N), key=lambda k: -extra[k])
    bad = [k for k in order if extra[k] > 20 and extra[k] > 4 * r[k][1] / whole * 100 and extra[k] > 3 * sd]
    first, cold = order[0], " The battery was cold: cells at the ends of the pack, a little colder still, read higher then. Look again on a warmer day." if min(temps or [20]) < 10 else ""
    print(f"# {len(use)} readings, {min(x[n] for n in use):.0f} to {max(x[n] for n in use):.0f} A, battery {min(temps or [0])}-{max(temps or [0])} C. A mean cell has {whole:.2f} mOhm (cold makes it larger); the cells differ by {sd:.1f} % (standard deviation).{left}")
    if bad: print("# suspicious: cell " + ", ".join(f"{k + 1} (+{extra[k]:.0f} %)" for k in bad) + ". It can also be the connection beside it. Look again after other drives before saying anything alarming." + cold)
    elif extra[first] > 20: print(f"# not clear: cell {first + 1} shows +{extra[first]:.0f} % (give or take {2 * r[first][1] / whole * 100:.0f}), or several cells are high. More drives are needed." + cold)
    else: print(f"# no weak cell: the highest is cell {first + 1} with +{extra[first]:.0f} %. Up to about +15 % is normal, often at the ends of the pack")
    write(a, ["cell", "extra_resistance_%", "error_%", "offset_at_rest_mv"], ([k + 1, round(extra[k], 1), round(r[k][1] / whole * 100, 1), round(rest[k], 1)] for k in order))


def leafspy(a):
    """LeafSpy Pro's columns and scales (SOC and AHr times 10,000, motor temperature plus 40, RegenWh negative; a minus before a cell: it is being balanced).
    Speed is the car's; position and height came from the phone there and are missing here"""
    if CAR.id != FIRST: sys.exit("LeafSpy's columns are those of a Nissan Leaf. For this car: get, last")
    N = "speed gids soc capacityAh volts battAmps battTemp1 battTemp2 battTemp4 a12 hx v12 odo quickCharges normalCharges outside soh motorKw aux ac refrigerantMpa compressorKw heater plug chargeKind chargeKw gearCode powerSwitch motorTemp torqueWanted rpm".split()
    sig = [SIG[n] for n in N] + [[None, "79B", "2102", 0, "u16", 1, 0, "", 96, 2, ()], [None, "79B", "2106", 0, "u8", 1, 0, "", 12, 1, ()]]
    head = ["Date/Time", "Speed", "Gids", "SOC", "AHr", "Pack Volts", "Pack Amps", "Max CP mV", "Min CP mV", "Avg CP mV", "CP mV Diff", "Judgment Value", "Pack T1 C", "Pack T2 C", "Pack T4 C"] + [f"CP{i}" for i in range(1, 97)]
    head += ["12v Bat Amps", "Hx", "12v Bat Volts", "Odo(km)", "QC", "L1/L2", "Ambient C", "SOH", "RegenWh", "epoch time", "Motor Pwr(w)", "Aux Pwr(100w)", "A/C Pwr(250w)", "A/C Comp(0.1MPa)", "Est Pwr A/C(50w)", "Est Pwr Htr(250w)", "Plug State", "Charge Mode",
             "OBC Out Pwr", "Gear", "Power SW", "Motor Temp", "Torque Nm", "RPM"]
    def body():
        regen, last, trip, due = 0.0, None, None, 0
        for t, tr, now in table(a, sig, 1):                # added up second by second, whatever --every says
            v = {s[0]: get(s, now) for s in sig if s[0]}
            if tr != trip: regen, last, trip, due = 0.0, None, tr, 0
            if last and v["battAmps"] and v["battAmps"] < 0 and v["volts"] and t - last < 60 and not v["chargeKind"] and v["plug"] != 2: regen += v["battAmps"] * v["volts"] * (t - last) / 3600
            last = t
            if t < due: continue
            due = t + max(1, a.every) - 0.01
            c, on = value(sig[-2], now[CELLS]) if CELLS in now else [None] * 96, value(sig[-1], now["79B:2106"]) if "79B:2106" in now else [0] * 12
            ok = len(c) == 96 and all(c)
            hi, lo, av = (max(c), min(c), sum(c) / 96) if ok else (None, None, None)
            judge = round(av - 1.5 * (hi - av)) if ok and lo <= 3712 else 0
            m = lambda k, f, plus=0: None if v.get(k) is None else round(v[k] * f + plus, 3)
            yield [stamp(t), v["speed"], v["gids"], m("soc", 10000), m("capacityAh", 10000), v["volts"], v["battAmps"], hi, lo, round(av, 1) if ok else None, hi - lo if ok else None, judge, v["battTemp1"], v["battTemp2"], v["battTemp4"]] \
                + [(-x if (on[i // 8] or 0) >> (i % 8) & 1 else x) if x else None for i, x in enumerate(c)] \
                + [v["a12"], v["hx"], v["v12"], v["odo"], v["quickCharges"], v["normalCharges"], v["outside"], v["soh"], round(regen), int(t), m("motorKw", 1000), m("aux", 10), m("ac", 4), m("refrigerantMpa", 10), m("compressorKw", 20), m("heater", 4),
                   v["plug"], v["chargeKind"], m("chargeKw", 1000), v["gearCode"], v["powerSwitch"], m("motorTemp", 1, 40), v["torqueWanted"], v["rpm"]]
    write(a, head, body())


# ---- the road: turns and height without GPS ----

INERTIA, G = 1.05, 9.80665                                 # turning parts; m/s2. The rest is the car's own and stands in its file (const): mass with the driver, kg; air: half rho cW A; tyres; motor: turns (rad) per metre
MOTION, PLACE = "GADGET:motion", "GADGET:gps"


def series(points, at):
    """straight lines between (time, value) points, read at the times in at (both rising)"""
    out, i = [], 0
    for t in at:
        while i + 1 < len(points) and points[i + 1][0] <= t: i += 1
        t0, v0 = points[i]
        if t <= t0 or i + 1 == len(points): out.append(v0); continue
        t1, v1 = points[i + 1]
        out.append(v0 + (v1 - v0) * (t - t0) / (t1 - t0))
    return out


def held(points, at):
    """the last value known at the times in at: for what is in the record only when it changed"""
    when = [t for t, _ in points]
    return [points[max(0, bisect.bisect_right(when, t) - 1)][1] for t in at]


def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def unit(a):
    n = math.sqrt(dot(a, a)) or 1
    return (a[0] / n, a[1] / n, a[2] / n)


def drives(a):
    """for every stretch without a gap: seconds, speed (m/s), motor torque, brake force, battery and other power, and the gadget's own motion"""
    if not SPEED: sys.exit("this car's file doesn't say where the speed is")
    roles = dict(v="speed", rpm="rpm" if const("rpm_kmh") else None, nm="torque" if const("motor") else None, brake="brake", kw="amps", aux="aux", ac="ac")      # an engine also turns when the car stands: no use for the speed
    by = {}
    for w, r in roles.items():
        if CAR.role(r): by.setdefault(key(CAR.role(r)), []).append((w, CAR.role(r)))
    got, trip, last, still, rest, now, beat = None, None, 0, None, False, Now(), Beat()
    for t, tr, k, d in rows(files(a), {*by, MOTION, PLACE} | {key(CAR.role(r)) for r in ("volts", "soc", "ahr", "rpm") if CAR.role(r)}):
        if tr != trip or t - last > GAP:                   # the gadget's own rows go on while nobody reads the car
            beat = Beat()
            if got and len(got["v"]) > 20: yield trip, got
            if tr != trip: got, now = None, Now()
            rest = bool(got) and (not got["v"][-1][1] if got["v"] else rest)      # it stood when the last stretch ended: so it does still, as long as no look at the speed says something else
            got, trip, still = {x: [(t, got[x][-1][1])] if got and x in ("aux", "ac") and got[x] else [] for x in (*roles, "m", "gps", "bat")}, tr, None
        last = t
        now.put(k, d)
        if k == BEAT: beat.hears(t, POWER or value(CAR.role("rpm"), d))
        if k == MOTION and len(d) >= 14: got["m"].append((t - 1, [int.from_bytes(d[i:i + 2], "big", signed=True) for i in range(0, 14, 2)]))
        if k == PLACE and len(d) >= 16:                    # latitude, longitude, height (None: unknown or poor)
            h, good = int.from_bytes(d[8:10], "big"), d[14] >= 6 and d[15] < 30
            got["gps"].append((t, int.from_bytes(d[:4], "big", signed=True) / 1e7, int.from_bytes(d[4:8], "big", signed=True) / 1e7, h / 10 - 1000 if h != 65535 and good else None))
        for w, s in by.get(k, ()):
            x = battery(now) if w == "kw" else value(s, d)
            if x is None: continue
            if w == "kw":
                got["bat"].append([t, x, got["v"][-1][1] if got["v"] else 0.0 if rest else None]); x = x[0]
                quiet = (not got["v"][-1][1] if got["v"] else rest) and not (got["rpm"] and got["rpm"][-1][1])      # an unchanged 0 is not in the record: still standing at the look before this one
                if quiet and still and (not got["v"] or still > got["v"][-1][0]): got["v"].append((still, 0.0))
                still = t if quiet else None
            elif w == "v":
                x /= 3.6                                   # it has started: the last "still standing" zeros were guessed too late
                while x and got[w] and not got[w][-1][1] and (rest or len(got[w]) > 1 and not got[w][-2][1]) and got[w][-1][0] > t - x / 1.2 - 0.5: got[w].pop()
                if x and got[w] and not got[w][-1][1] and got[w][-1][0] < t - x / 1.2 - 4 and beat.left(got[w][-1][0], t) is None: got[w].append((t - x / 1.2, 0.0))      # nobody shows that it stood: no battery, or a silent one
                rest = False
                rolls(got["bat"], t, x)
            elif w in ("aux", "ac"): x *= 1000
            got[w].append((t, x))
    if got and len(got["v"]) > 20: yield trip, got


SHARE = 1.06                                               # battery less climate and accessories = const idle + SHARE x what the motor gives, W (measured over 262 minutes of motorway: to 3 %)


def bridge(got, speed, flow):
    """the readings of the motor's torque, and in every gap of more than 12 s the mean torque that fits the charge the battery lost meanwhile; the stretches that stay unknown; and those of which only this
    mean is known"""
    bat, idle, nm, out, dark, mean = got["bat"], const("idle"), got["nm"][:], [], [], []
    if nm and nm[0][0] - speed[0][0] > 12: nm.insert(0, (speed[0][0], nm[0][1]))      # somebody talked before the torque had been read for the first time, or until the end: gaps, too
    if nm and speed[-1][0] - nm[-1][0] > 12: nm.append((speed[-1][0], nm[-1][1]))
    when = [x[0] for x in bat]
    for (a, x), (b, _) in zip(nm, nm[1:]):
        out.append((a, x))
        if b - a <= 12: continue
        p, q = bisect.bisect_right(when, a + 1.5) - 1, bisect.bisect_left(when, b - 1.5)
        v = sum(series(speed, [a + (b - a) * k / 20 for k in range(21)])) / 21
        if not idle or p < 0 or q >= len(bat) or when[q] - when[p] < (b - a) / 2 or v < 3 or bat[p][1][1] is None or bat[q][1][1] is None or any(e is None or charger for e, charger in flow[p:q]): dark.append((a, b)); continue
        w = sum(e for e, _ in flow[p:q]) / (when[q] - when[p]) - idle - sum(held(got[k], [a])[0] for k in ("aux", "ac") if got[k])
        w = (w / SHARE if w > 0 else w * SHARE) / v / const("motor")
        out += [(a + 1, w), (b - 1, w)]
        mean.append((a, b))
    return out + nm[-1:], dark, mean


def road(got):
    """second by second: speed, forward force and turning from the gadget's motion sensor (None without one), motor torque, brake"""
    v = sorted(got["v"] + [(t, r / const("rpm_kmh") / 3.6) for t, r in got["rpm"]])
    t0, n = int(v[0][0]), int(v[-1][0] - v[0][0])
    at = [t0 + i for i in range(n + 1)]
    flow = flows(got["bat"])
    nm, dark, mean = bridge(got, v, flow)
    r = dict(t=at, v=series(v, at), nm=series(nm or [(t0, 0)], at), brake=series(got["brake"] or [(t0, 0)], at), seen=[[] for _ in at], f=None, yaw=None, moved=set(), gps=got["gps"], flow=flow,
             mean={i for a, b in mean for i in range(int(a - t0) + 1, int(b - t0) + 1)}, stood=True)
    for t, x in v:
        i = round(t - t0)
        if 0 <= i <= n: r["seen"][i].append(x)
    r["blind"] = [not got["nm"] and abs(x) > 0.1 for x in r["v"]]          # seconds for which nobody knows what the motor did
    for a, b in dark:
        for i in range(max(0, int(a - t0) + 1), min(n + 1, int(b - t0) + 1)): r["blind"][i] = abs(r["v"][i]) > 0.1
    m = {math.floor(t - t0 + 0.5): x for t, x in got["m"]}                 # index i: the mean from second i to i + 1
    if len(m) > n * 0.6 and n > 60: motion(r, m, n)
    return r


def motion(r, m, n):
    """which way is up and which way is forward in the gadget's own axes: up from standing still, forward from braking and bends. Somebody may move the gadget on the way, or it may fall over"""
    acc = [tuple(x / 8192 for x in m[i][:3]) if i in m else None for i in range(n + 1)]
    turn = [tuple(x / 64 for x in m[i][3:6]) if i in m else None for i in range(n + 1)]
    v = r["v"]
    still_ = [turn[i] is not None and i < n and max(abs(v[i]), abs(v[i + 1])) < 0.1 for i in range(n + 1)]
    whole = lambda x: sum(x) / len(x)
    def calm(x): m = sorted(x)[len(x) // 2]; return whole([v for v in x if abs(v - m) < 0.3])      # a hand on the gadget while the car stands doesn't count
    zero_by = lambda which, mean: [(i, tuple(mean([x[k] for x in use]) for k in range(3))) for i in range(0, n + 1, 30) if len(use := [turn[j] for j in range(max(0, i - 300), min(n, i + 300) + 1) if which[j]]) > 4]
    zeros = zero_by(still_, calm)                          # the sensor's zero, every 30 s: from standing still within five minutes. Farther from a stop it goes over from one to the next
    r["stood"] = bool(zeros)
    zeros = zeros or zero_by(turn, whole)                  # never stood still: the mean of ten minutes has to do, as if the road went straight on, on the whole. The reader is told
    if zeros:
        zero = list(zip(*(series([(i, z[k]) for i, z in zeros], range(n + 1)) for k in range(3))))
        turn = [tuple(x[k] - z[k] for k in range(3)) if x else None for x, z in zip(turn, zero)]
    mean = lambda rows_: tuple(sum(x[k] for x in rows_) / len(rows_) for k in range(3))
    slow = [None] * (n + 1)                                # mean of nine seconds: the direction of gravity, roughly
    for i in range(n + 1):
        near = [acc[j] for j in range(max(0, i - 4), min(n, i + 4) + 1) if acc[j]]
        if len(near) > 4: slow[i] = unit(mean(near))
    # pieces during which the gadget kept its place: gravity stays within 12 degrees of the piece's own mean
    pieces, first, s, k = [], None, (0, 0, 0), 0
    for i in range(n + 1):
        ok = slow[i] and (k < 20 or dot(slow[i], unit(s)) > math.cos(math.radians(12)))
        if ok:
            if first is None: first = i
            s = tuple(s[q] + slow[i][q] for q in range(3)); k += 1
        elif first is not None: pieces.append((first, i)); first, s, k = None, (0, 0, 0), 0
    if first is not None: pieces.append((first, n + 1))
    f, yaw, good = [None] * (n + 1), [None] * (n + 1), False
    for a, b in pieces:
        if b - a < 30: continue
        r["moved"].add(a)
        still = [i for i in range(a, b) if acc[i] and i < n and max(abs(v[i]), abs(v[i + 1])) < 0.1]
        g = mean([acc[i] for i in still]) if len(still) > 4 else mean([acc[i] for i in range(a, b) if acc[i]])
        size, up = math.sqrt(dot(g, g)), unit(g)
        e1 = unit(cross(up, (1, 0, 0) if abs(up[0]) < 0.9 else (0, 1, 0))); e2 = cross(up, e1)
        pts = []
        for i in range(a, min(b, n)):
            if not acc[i]: continue
            yaw[i] = w = math.radians(dot(turn[i], up))
            pts.append(((v[i + 1] - v[i]) / G, (v[i] + v[i + 1]) / 2 * w / G, dot(acc[i], e1) / size, dot(acc[i], e2) / size))
        co = si = 0.0
        for turn_ in range(3):                             # forward: the direction in which speeding up is felt; bends are felt at right angles to it
            use = [p for p in pts if not turn_ or math.hypot(p[2] - co * p[0] + si * p[1], p[3] - si * p[0] - co * p[1]) < 0.12]
            c, s_, q = sum(p[2] * p[0] + p[3] * p[1] for p in use), sum(p[3] * p[0] - p[2] * p[1] for p in use), sum(p[0] ** 2 + p[1] ** 2 for p in use)
            size2 = math.hypot(c, s_)
            if q < 0.05 or size2 / q < 0.6: break          # too little happened to tell
            co, si = c / size2, s_ / size2
        else:
            ahead, good = tuple(co * e1[k_] + si * e2[k_] for k_ in range(3)), True
            for i in range(a, b):
                if acc[i]: f[i] = dot(acc[i], ahead) / size * G
    r["yaw"] = [y or 0.0 for y in yaw]
    if good: r["f"] = f


def levels(r, known=()):
    """heights above the sea to hold on to: told ones (good to a metre), and the satellite receiver's, every ten seconds and trusted little: its error stays on one side for minutes.
    Returns the first of them, and all as (seconds, metres above the first, variance)"""
    sat, due = [], 0
    for t, _, _, h in r["gps"]:
        if h is not None and t >= due: sat.append((t, h, 225.0 if len(sat) > 11 else 2500.0)); due = t + 10      # one that has just woken up can be far off
    out = [(t, h, 1.0) for t, h in known] + sat
    return (out[0][1], [(t, h - out[0][1], v) for t, h, v in out]) if out else (0.0, [])


ELSE, FAR = 0.003, 40000.0                                 # what wind, cold, a wet road and lorries ahead add to the tyres' share (sd), and over how many metres that changes. From 511 km with the true heights beside them


def climb(r, heights=()):
    """height (m, from the start or from the first of the given heights) with its error, and slope. Two witnesses: what the motor pushes and how the car speeds up; what the motion sensor feels along the car and how the car
    speeds up. A Kalman filter forwards and back (modified Bryson-Frazier). State: speed, slope, sensor offset, height, tyre resistance. r["climb"]: the error of the difference between end and start, which a
    height known at the end alone doesn't make smaller"""
    n, N = len(r["t"]), 5
    v, f, nm, brake, mass = r["v"], r["f"], r["nm"], r["brake"], const("mass") or 1500.0
    x = [v[0], 0.0, 0.0, 0.0, 0.0]
    P = [[0.0] * N for _ in range(N)]
    for i, p in enumerate((0.25, 0.03 ** 2, 1.0, 1e8 if heights else 0.0, ELSE ** 2)): P[i][i] = p      # with known heights that of the start is anybody's guess: the first of them may lie anywhere on the way
    c, start = [p[3] for p in P], P[3][3]                  # how far everything goes with the height at the start, and the variance of that
    k = 1 / INERTIA
    steps, odd = [], 0                                     # odd: so many looks of both witnesses in a row could not be right
    marks = {}
    for t, h, var in heights: marks.setdefault(max(0, min(n - 1, round(t - r["t"][0]))), []).append((h, var))
    def push(i):                                           # what the motor does to the car, m/s2, without slope
        fwd = nm[i] * const("motor") * (0.965 if nm[i] > 0 else 1 / 0.965)
        return (fwd - const("air") * v[i] * abs(v[i]) - (const("tyres") * mass * G if v[i] > 0.3 else 0)) / (mass * INERTIA)
    for i in range(n):
        obs = []
        braking = r["blind"][i] or brake[i] > 60 or (brake[max(i - 1, 0)] > 60 or brake[min(i + 1, n - 1)] > 60)
        a = (v[min(i + 1, n - 1)] - v[max(i - 1, 0)]) / 2
        jump = abs(nm[min(i + 1, n - 1)] - nm[max(i - 1, 0)]) * const("motor") / mass
        for z in r["seen"][i]: obs.append(((1, 0, 0, 0, 0), z, (0.05 + 0.15 * abs(a)) ** 2))
        if f and i and f[i] is not None and f[i - 1] is not None and abs(v[i]) > 3 and not braking and i not in r["mean"]:       # both witnesses at once: the sensor's offset. The mean of a whole gap says nothing about this second
            obs.append(((0, G * (1 - k), 1, 0, -G * k), (f[i - 1] + f[i]) / 2 - push(i), (0.12 + 0.3 * jump) ** 2))
        for h, var in marks.get(i, ()): obs.append(((0, 0, 0, 1, 0), h, var))
        done = []
        for H, z, R in obs:
            PH = [sum(P[p][q] * H[q] for q in range(N)) for p in range(N)]
            S = sum(H[p] * PH[p] for p in range(N)) + R
            y = z - sum(H[p] * x[p] for p in range(N))
            if R != 1 and H[0] != 1 and y * y > 16 * S: odd += H[2]; continue         # a reading that can't be right (the car's own speed always is)
            if H[2]: odd = 0
            K = [p / S for p in PH]
            x = [x[p] + K[p] * y for p in range(N)]
            P = [[P[p][q] - K[p] * PH[q] for q in range(N)] for p in range(N)]
            g = sum(H[p] * c[p] for p in range(N))
            c, start = [c[p] - K[p] * g for p in range(N)], start - g * g / S
            done.append((H, y, S, K))
        steps.append((done, x, P))
        if i == n - 1: break
        by_sensor = f and f[i] is not None
        push_ = f[i] if by_sensor else (push(i) + push(i + 1)) / 2
        d = max(abs((v[i] + v[i + 1]) / 2), 0.0)
        F = [[1.0 if p == q else 0.0 for q in range(N)] for p in range(N)]
        if d > 0.1:
            F[0][1] = -G if by_sensor else -G * k
            if by_sensor: F[0][2] = -1.0
            elif braking: F[0][1] = 0.0                    # nobody knows how hard the brakes work: slowing down must not look like a climb
            else: F[0][4] = -G * k
        F[3][1], F[4][4] = (v[i] + v[i + 1]) / 2, math.exp(-d / FAR)
        q0 = 0.06 ** 2 if by_sensor else (1.5 ** 2 if braking else (0.10 + 0.5 * jump) ** 2)
        x = [sum(F[p][q] * x[q] for q in range(N)) for p in range(N)]
        x[0] += push_ if d > 0.1 else 0
        c = [sum(F[p][q] * c[q] for q in range(N)) for p in range(N)]
        FP = [[sum(F[p][m_] * P[m_][q] for m_ in range(N) if F[p][m_]) for q in range(N)] for p in range(N)]
        P = [[sum(FP[p][m_] * F[q][m_] for m_ in range(N) if F[q][m_]) for q in range(N)] for p in range(N)]
        P[0][0] += q0; P[1][1] += 1.0e-6 * d + 1e-9; P[4][4] += 2 * ELSE ** 2 * d / FAR; P[2][2] += 1.0 if (i + 1) in r["moved"] or odd > 9 else 4e-6
        if odd > 9: odd = 0                                # ten in a row: they are right and the offset is not. Somebody has nudged the gadget
        steps[-1] += (F,)
    lam, L = [0.0] * N, [[0.0] * N for _ in range(N)]
    height, slope_, err, more = [0.0] * n, [0.0] * n, [0.0] * n, [0.0] * n
    for i in range(n - 1, -1, -1):
        done, x, P = steps[i][:3]
        if i < n - 1:
            F = steps[i][3]
            lam = [sum(F[m_][p] * lam[m_] for m_ in range(N) if F[m_][p]) for p in range(N)]
            LF = [[sum(L[p][m_] * F[m_][q] for m_ in range(N) if F[m_][q]) for q in range(N)] for p in range(N)]
            L = [[sum(F[m_][p] * LF[m_][q] for m_ in range(N) if F[m_][p]) for q in range(N)] for p in range(N)]
        Pl = [sum(P[p][q] * lam[q] for q in range(N)) for p in range(N)]
        height[i], slope_[i], more[i] = x[3] - Pl[3], x[1] - Pl[1], x[4] - Pl[4]
        PL = [sum(P[3][m_] * L[m_][q] for m_ in range(N)) for q in range(N)]
        err[i] = math.sqrt(max(0.0, P[3][3] - sum(PL[q] * P[q][3] for q in range(N))))
        for H, y, S, K in reversed(done):                  # back through the readings of this second
            a = sum(K[p] * lam[p] for p in range(N))
            LK = [sum(L[p][q] * K[q] for q in range(N)) for p in range(N)]
            kLk = sum(K[p] * LK[p] for p in range(N))
            lam = [lam[p] - H[p] * (a + y / S) for p in range(N)]
            L = [[L[p][q] - H[p] * LK[q] - LK[p] * H[q] + H[p] * H[q] * (kLk + 1 / S) for q in range(N)] for p in range(N)]
    r["more"], r["climb"] = more, math.sqrt(max(0.0, steps[-1][2][3][3] + start - 2 * c[3]))      # more: what the known heights say about the tyres' share (wind, wet, lorries ahead)
    return height, slope_, err


def told(a, text, read):
    """what somebody knows, '16:05=120,2026-12-27 19:40=310' -> [dict(words, day or None, time, value, used: did it fit a drive?), ...]"""
    out, days = [], sorted({os.path.basename(os.path.dirname(p)) for p in files(a)}) if text else []
    for x in re.split(r"[;,]\s*(?=(?:\d{4}-\d\d-\d\d[ T]+)?\d{1,2}:\d\d)", text or ""):
        m = re.fullmatch(r"\s*(?:(\d{4}-\d\d-\d\d)[ T]+)?(\d{1,2}:\d\d(?::\d\d)?)\s*=\s*(.+?)\s*", x)
        try: out.append(dict(words=x.strip(), day=m[1] and datetime.date.fromisoformat(m[1]), time=datetime.time.fromisoformat(m[2].zfill(5 + 3 * (m[2].count(":") > 1))), value=read(m[3]), used=False, drives=[]))
        except (TypeError, ValueError):
            if x.strip(): sys.exit(f"{x.strip()}: write time=metres or time=latitude,longitude, for example 16:05=120, 2026-12-26 16:05=120 or 16:05=35.6812,139.7671")
        if out and not out[-1]["day"] and len(days) > 1: sys.exit(f"{x.strip()}: on which day? The recordings are from {', '.join(days[:5])}{' ...' if len(days) > 5 else ''}: write {days[0]} {x.strip()}")
    return out


def within(marks, first, last):
    """those of them that belong to the drive from first to last: [(seconds since 1970, value)]"""
    out = []
    for m in marks:
        t = datetime.datetime.combine(m["day"] or datetime.datetime.fromtimestamp(first, zone(first)).date(), m["time"], zone(first)).timestamp()
        while not m["day"] and t < first - 60: t += 86400      # a minute's grace for a time without seconds; more would take the end of the last trip for the start of this one
        if first - 60 <= t <= last + 60: out.append((t, m["value"])); m["used"] = True
        m["drives"].append(f"{stamp(first)[5:16]} to {stamp(last)[11:16]}")
    return out


def unused(marks):
    """a word about those that fit no drive: they must not vanish in silence"""
    left = [m for m in marks if not m["used"]]
    return [f"NOT USED, because it fits no drive ({', '.join(left[0]['drives']) or 'there is none'}): {', '.join(m['words'] for m in left)}. A rest ends a drive: give the time of arrival, and once more the time of departure"] if left else []


def trace(r):
    """the shape of the road in metres. The first direction of travel points up; nothing here knows where north is"""
    way, x, y, d, out, metre = 0.0, 0.0, 0.0, 0.0, [(0.0, 0.0, 0.0)], const("road") or 1
    for i in range(len(r["t"]) - 1):
        go, turn = (r["v"][i] + r["v"][i + 1]) / 2 * metre, (r["yaw"][i] if r["yaw"] else 0.0)
        x -= go * math.sin(way + turn / 2); y += go * math.cos(way + turn / 2); way += turn; d += abs(go)
        out.append((x, y, d))
    return out


def on_map(r, xy, places):
    """turn, stretch and shift the shape so that it passes through the known places; what is left over is spread along the way between them. (places second by second or None, stretch, why not)"""
    if len(places) < 2: return None, 0, "one known place doesn't lay it on the map: it takes two or more" if places else ""
    lat0, lon0 = places[0][1]
    east, north = 111320 * math.cos(math.radians(lat0)), 110574 + 1120 * math.sin(math.radians(lat0)) ** 2
    p = [(min(range(len(xy)), key=lambda i: abs(r["t"][i] - t)), complex((lon - lon0) * east, (lat - lat0) * north)) for t, (lat, lon) in places]
    z = [complex(x, y) for x, y, _ in xy]
    mz, mw = sum(z[i] for i, _ in p) / len(p), sum(w for _, w in p) / len(p)
    q = sum(abs(z[i] - mz) ** 2 for i, _ in p)
    if q < 1e4: return None, 0, "the known places lie too close together to lay it on the map: add one far from them"
    k = sum((w - mw) * (z[i] - mz).conjugate() for i, w in p) / q
    if not 0.9 < abs(k) < 1.1: return None, 0, f"the shape does not fit the places (it would have to be stretched {abs(k):.2f} times): not laid on the map, do not trust x_m and y_m"
    left = [(xy[i][2], w - (mw + k * (z[i] - mz))) for i, w in p]
    out = []
    for c, (_, _, d) in zip(z, xy):
        fix = complex(series([(a, b.real) for a, b in left], [d])[0], series([(a, b.imag) for a, b in left], [d])[0])
        w = mw + k * (c - mz) + fix
        out.append((lat0 + w.imag / north, lon0 + w.real / east))
    return out, abs(k), ""


def route(a):
    """height, slope and shape of the road for every drive"""
    def place(v): lat, lon = v.split(","); return float(lat), float(lon)
    body, notes, pts, heights, places = [], [], [], told(a, a.heights, float), told(a, a.places, place)
    for tr, got in drives(a):
        r = road(got)
        first, last, high = r["t"][0], r["t"][-1], bool(got["nm"]) or len(got["gps"]) > 5      # without the motor's work and without satellites nobody knows the height
        here = within(heights, first, last)
        base, known = levels(r, here)
        height, slope_, err = climb(r, known)
        xy = trace(r)
        near = within(places, first, last)
        spot, stretch, why = on_map(r, xy, near) if r["yaw"] else (None, 0, "")
        if len(r["gps"]) > 5:                              # a satellite receiver: no need to work it out. Now x_m points east and y_m north
            lat, lon = (series([(g[0], g[k]) for g in r["gps"]], r["t"]) for k in (1, 2))
            spot, stretch, why, wide = list(zip(lat, lon)), 0, "", 111320 * math.cos(math.radians(lat[0]))
            xy = [((lo - lon[0]) * wide, (la - lat[0]) * 111000, d) for la, lo, (_, _, d) in zip(lat, lon, xy)]
            g, j, way = r["gps"], 0, [p[2] for p in xy]
            begin, end = (way[max(0, min(len(way) - 1, round(g[k][0] - first)))] for k in (0, -1))
            for i, t in enumerate(r["t"]):                 # no place where the receiver had none: on the road before its first and after its last, and in a long gap
                while j + 1 < len(g) and g[j + 1][0] <= t: j += 1
                if way[i] < begin - 100 or way[i] > end + 100 or (g[j][0] <= t and j + 1 < len(g) and g[j + 1][0] - g[j][0] > 130): spot[i] = None
        far = xy[-1][2]
        if far < 200: continue
        steep = max(sum(slope_[i:i + 8]) / 8 for i in range(max(1, len(slope_) - 8)))
        notes.append(f"{tr}: {far / 1000:.1f} km" + (f", from start to end {height[-1] - height[0]:+.0f} m (give or take {r['climb']:.0f}{', held by ' + ', '.join(f'{stamp(t)[11:19]}={v:g}' for t, v in here) if here else ''}), steepest climb {steep * 100:.0f} %" if high else ". No height: this car's file has no motor torque and weight")
                     + ("" if r["f"] or not high else "; height only from the motor's work: no usable motion record") + ("" if r["yaw"] or spot else "; no shape")
                     + ("; nowhere did it stand still for five seconds, so the turn sensor's zero comes from the drive itself: long bends are missing from the shape" if r["yaw"] and not r["stood"] and (stretch or not spot) else "") + (f"; {why}" if why else "")
                     + ("" if not spot else f"; laid on the map with a stretch of {stretch:.3f}" if stretch else "; place and height with the satellite receiver, x_m to the east, y_m to the north"))
        kw, due = series(got["kw"] or [(first, 0)], r["t"]), 0
        for i, t in enumerate(r["t"]):
            if t < due and i + 1 < len(r["t"]): continue
            due = t + a.every
            body.append([stamp(t), tr, round(xy[i][2] / 1000, 3)] + ([round(xy[i][0]), round(xy[i][1])] if (spot[i] if spot else r["yaw"]) else [None, None]) + ([round(spot[i][0], 6), round(spot[i][1], 6)] if spot and spot[i] else [None, None])
                        + ([round(height[i] + base, 1), round(err[i], 1), round(slope_[i] * 100, 1)] if high else [None] * 3) + [round(r["v"][i] * 3.6, 1), round(kw[i] / 1000, 2) if got["kw"] else None])
            if spot and spot[i]: pts.append((tr, t, *body[-1][5:8]))
    notes = (notes or ["no drive in these recordings"]) + lacks(files(a), cars(a)) + unused(heights + places)
    if a.what == "gpx":                                    # for maps and other programs
        if not pts: sys.exit(("the places given can't be used" if a.places else "no place is known: that needs a satellite receiver on the gadget, or --places with two or more") + ". # " + " | ".join(notes))
        f = open(a.out or "drive.gpx", "w")
        f.write('<?xml version="1.0" encoding="UTF-8"?>\n<gpx version="1.1" creator="hanadata.py" xmlns="http://www.topografix.com/GPX/1/1">\n')
        for tr in dict.fromkeys(p[0] for p in pts):
            f.write(f"<trk><name>{tr}</name><trkseg>\n")
            for _, t, la, lo, h in (p for p in pts if p[0] == tr):
                u = datetime.datetime.fromtimestamp(t, datetime.timezone.utc)
                f.write(f'<trkpt lat="{la}" lon="{lo}">' + ("" if h is None else f"<ele>{h}</ele>") + f"<time>{u:%Y-%m-%dT%H:%M:%SZ}</time></trkpt>\n")
            f.write("</trkseg></trk>\n")
        f.write("</gpx>\n"); f.close()
        return print(f"{len(pts)} points in {a.out or 'drive.gpx'}. # " + " | ".join(notes))
    print("# " + " | ".join(notes))
    write(a, ["time", "trip", "km", "x_m", "y_m", "lat", "lon", "height_m", "height_error_m", "slope_%", "speed_kmh", "battery_kw"], body)


def energy(a):
    """where the electricity of every drive went, kWh"""
    MASS, GEAR, ROLL, DRAG = (const(x) for x in ("mass", "motor", "tyres", "air"))
    if not (MASS and GEAR and ROLL and DRAG and KWH and CAR.role("torque")): sys.exit("this car's file doesn't know enough for that: motor torque, battery current and voltage, and the lines const mass, air, tyres, motor")
    body, notes, heights, J, before = [], [], told(a, a.heights, float), 3.6e6, (None, 0)
    missing = lacks(files(a), cars(a))
    for tr, got in drives(a):
        r = road(got)
        t, v, n = r["t"], r["v"], len(r["t"])
        height, _, _ = climb(r, levels(r, within(heights, t[0], t[-1]))[1])
        aux, ac = (held(got[k] or [(t[0], 0)], t) for k in ("aux", "ac"))
        bat, drain, out = got["bat"], 0.0, set()           # out: seconds that are in no column, because the car was being charged or nobody knows what the battery gave
        dark = sum(s for s in (bat[0][0] - t[0], t[-1] - bat[-1][0]) if s > GAP) if bat else t[-1] - t[0]      # as in trips: what covers only a part would be taken for the whole
        if dark > GAP or not bat: notes.append(f"{tr}: for {dark / 60:.0f} of {(t[-1] - t[0]) / 60:.0f} minutes nobody read the battery, so what it gave is left empty")
        blind = sum(q[0] - p[0] for p, q in zip(got["v"], got["v"][1:]) if q[0] - p[0] > GAP and p[1] + q[1])
        if blind: notes.append(f"{tr}: for {blind / 60:.0f} minutes nobody read the speed. Its line has a guess for them, by the speed before and after")
        if bat and bat[-1][0] - t[-1] > GAP: notes.append(f"{tr}: nobody read the speed in the last {(bat[-1][0] - t[-1]) / 60:.0f} minutes. They are in no line")
        for p, q, (e, charger) in zip(bat, bat[1:], r["flow"]):
            if p[0] > t[-1]: break
            if e is None or charger: out.update(range(round(p[0] - t[0]), round(q[0] - t[0])))
            else: drain += e / J
        use = [i for i in range(n - 1) if i not in out]
        far = sum(abs(v[i]) for i in use)
        if tr == before[0]: notes.append(f"{tr}: {(t[0] - before[1]) / 60:.0f} minutes of it weren't read and are in no line")
        before = (tr, t[-1])
        if far < 500: continue
        km = far / 1000 * (const("road") or 1)
        shaft = sum(r["nm"][i] * GEAR * v[i] for i in use) / J
        parts = dict(battery=drain, climate=sum(ac[i] for i in use) / J, accessories=sum(aux[i] for i in use) / J)
        tyres, air = ROLL * MASS * G * far / J, sum(DRAG * abs(v[i]) ** 3 for i in use) / J
        wind = sum(r["more"][i] * abs(v[i]) for i in use) * MASS * G / J
        up = MASS * G * (height[-1] - height[0]) / J
        rest = shaft - tyres - air - wind - up - MASS * INERTIA * (v[-1] ** 2 - v[0] ** 2) / 2 / J
        line = [round(x, 3) for x in (parts["battery"], parts["climate"], parts["accessories"], parts["battery"] - parts["climate"] - parts["accessories"] - shaft, tyres, air, wind, up, rest)]
        if dark > GAP or not bat: line[0] = line[3] = None; drain = 0
        body.append([tr, stamp(t[0]), round(km, 1)] + line + [round(height[-1] - height[0]), round(r["climb"]), round(km / drain, 2) if drain > 0.02 else None])
    print(f"# kWh. The split between tyres and height is uncertain by the height error (10 m are {MASS * G * 10 / J:.3f} kWh); tyres, air and weight are those of the car file, for one person in it. wind_wet_lorries: only with --heights, what the known heights leave over" + "".join(" | " + x for x in notes + missing + unused(heights)))
    write(a, ["trip", "start", "km", "battery", "climate", "accessories", "motor_and_inverter_loss", "tyres", "air", "wind_wet_lorries", "height", "brakes_gears_other", "height_m", "height_error_m", "km_per_kwh"], body)


if __name__ == "__main__":
    main()
