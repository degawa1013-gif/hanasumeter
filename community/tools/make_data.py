#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes src/play/data.js: what the web player has to know about the gadget, taken from the gadget's own sources so that both agree.

  names of the values with units and typical numbers         <- the two car files the gadget has built in, components/hana/cars/nissan-leaf-ze1.car.tsv and standard-obd.car.tsv, and gadget.tsv
  which of them a car gives, for the lists and the pages     <- the same files (server/cars.mjs, public/values.json)
  the manual for car files                                    <- docs/CARFILE.md (public/carfile.md)
  sample answers of the car                                  <- components/hana/hana_raw_samples.inc
  which typeface a CSS font name turns into, how high it stands, which characters, icons and coloured emoji there are
                                                              <- components/canvas/fonts/fonts.bin, the very pack of the gadget, fontpack.c, canvas_font.c
  the web's names of those typefaces                          <- components/canvas/fonts/faces.py
  how often a program may beep, notify, ask ...               <- components/hana/hana_car.c
"""
import ast, base64, json, pathlib, re, struct, sys
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent

# Whatever tells the history of a car (its health, charges, hours, records) must not be the history of a real one: here is one that never existed.
MADE_UP = dict(hx=84, capacityAh=101.6, kwhFull=34.9, soh=88, capacityBars=12, weakCellAh=98, weakCellSoh=85, sohModel=94.2, sohCorrection=-6.2, sohCheckedDays=2100, battAgeDays=2190, battAwakeHours=5200, lifeAhOut=21500, cycleWear=1.6, calendarWear=5.1, fullCharges=52,
  startsByTemp=30, chargesByTemp=12, drivePeakTemps=24, chargePeakTemps=10, startsBySoc=500, chargesBySoc=40, histDriveKw=5.2, histQuickKw=25, histKm=8000, histMotorKwh=1150, histRegenKwh=260, histAuxKwh=60, histClimateKwh=70, histDriveMin=15000, histQuickMin=600, histNormalMin=18000, histMinutes=525600,
  minutesByTempSoc=17500, awakeMinutesByTemp=4000, sohByYear=92, hxByYear=88, kmByYear=8000, starts=5400, readyHours=1310, quickHours=12, normalHours=1500, pumpHours=2800, fanHours=210, odoExact=48000, motorTempMax=68, motorTempMin=2, coolantMax=55, coolantMin=1, chipTempMax=96, inverterTempMax=57, motorRpmMax=9800, quickCharges=22, normalCharges=640,
  heatWearDays=1250, wearClockDays=820, histNetAh=2900)
history = set()
signals = {}
CARS = ROOT / "components/hana/cars"
def sigs(name): return [(l.split("\t")[1:] + [""])[:15] for l in (CARS / name).read_text(encoding="utf-8").splitlines() if l.startswith("sig\t")]
LEAF, OFFICIAL = sigs("nissan-leaf-ze1.car.tsv") + sigs("gadget.tsv"), sigs("standard-obd.car.tsv")
# What a screen finds in a car with this file: its names, what every car has, and what the gadget works out from the roles. The same as readCarFile() in public/carfile.js says (test/cars.test.mjs compares them)
ALWAYS = ["state", "driving", "charging", "live", "demo", "age", "refresh"] + [r[0] for r in sigs("gadget.tsv") if not r[0].startswith(("slope", "climb"))]
def gives(name):
    lines = [l.split("\t") for l in (CARS / name).read_text(encoding="utf-8").splitlines()]; role = {f[1] for f in lines if f[0] == "role"}; const = {f[1] for f in lines if f[0] == "const" and float(f[2]) > 0}
    l = [f[1] for f in lines if f[0] == "sig"] + ALWAYS + [r for r in role if not re.match(r"temp\d|cells|wheel|on|brake|chargeKind", r)]
    if "speed" in role: l += ["trip"] + (["slope", "climb", "climbError"] if "torque" in role and {"mass", "air", "tyres", "motor"} <= const else [])
    if {"volts", "amps"} <= role: l += ["power"]
    if role & {"temp1", "temp2", "temp3", "temp4"}: l += ["temp", "temps"]
    if "cells" in role: l += ["cells", "cellMv", "cellMin", "cellMax"]
    return sorted(set(l))
# Of the official numbers these are the drive battery of a hybrid: a petrol or diesel car has none
HYBRID = ["soc", "hybridVolts", "hybridAmps"]
HAS = dict(petrol=[n for n in gives("standard-obd.car.tsv") if n not in HYBRID], hybrid=gives("standard-obd.car.tsv"), electric=sorted(ALWAYS)); HAS["nissan-leaf-ze1"] = gives("nissan-leaf-ze1.car.tsv")
for row in LEAF:
    name, ecu, req, at, kind, mul, add, unit, count, step, none, typ = row[:12]
    if name in MADE_UP: typ = MADE_UP[name]; history.add(ecu + " " + req)
    signals[name] = [ecu, req, float(typ) if typ != "" else 0, unit, int(count or 1), float(mul or 1), float(add or 0)]

named, raw = {s[0] + " " + s[1] for s in signals.values()}, {}
for m in re.finditer(r'\{"(\w+)", "(\w+)", (\d+), "((?:[^"\\]|\\.)*)"\}', (ROOT / "components/hana/hana_raw_samples.inc").read_text(encoding="utf-8")):
    data = ast.literal_eval('b"' + m[4] + '"')
    if m[1] + " " + m[2] in named and m[1] + " " + m[2] not in history: raw[m[1] + " " + m[2]] = data[: int(m[3])].hex()      # answers with a history or without a known meaning stay out

sys.path.insert(0, str(ROOT / "components/canvas/fonts"))
import faces                                            # noqa: E402
FAMILY = {"notosansjp": "Noto Sans JP", "zenmarugothic": "Zen Maru Gothic", "bizudpmincho": "BIZ UDPMincho", "kleeone": "Klee One", "jetbrainsmono": "JetBrains Mono", "exo2": "Exo 2", "pressstart2p": "Press Start 2P"}
def family(f):
    kind, path = f.src
    if kind != "gf": return {"seg7": "DSEG7Classic", "seg7-bold": "DSEG7Classic", "seg14": "DSEG14Classic", "seg7-smile": "DSEG7Classic"}.get(f.id)
    d = path.split("/")[1]
    return FAMILY.get(d) or re.sub(r"(?<=[a-z0-9])(?=[A-Z])", " ", re.split(r"[-\[]", path.split("/")[-1])[0])
fonts = {f.id: family(f) for f in faces.FACES if family(f)} | {"jp-pixel16": "DotGothic16", "jp-pixel12": "PixelMplus12"}

# the pack (canvas/include/fontpack.h): a head, 64 bytes for each face, the CSS names, then the faces
PACK, FLAG = (ROOT / "components/canvas/fonts/fonts.bin").read_bytes(), dict(jp=1, mono=2, pixel=8, own=2 | 8 | 1024)      # own: digits of one width already
magic, _, count, _, faces_at, names_at, names = struct.unpack_from("<4sHHIIII", PACK); assert magic == b"LFP1"
u16 = lambda at: PACK[at] | PACK[at + 1] << 8
text = lambda at: PACK[at:PACK.index(0, at)].decode()
type_, ids, letters, icons, tints, called = {}, [], set(), [], {}, {}
for i in range(count):
    id, at, _, kind, companion, bold, flags, _, em, up, down, cap, _, digit, grid, *_, extra = struct.unpack_from("<16sIIBBBxHHHhhhhHBBHHHI", PACK, faces_at + 64 * i)
    id = id.rstrip(b"\0").decode(); ids.append(id)
    codes = [u16(at + 12 + 2 * k) for k in range(u16(at))]
    if id == "icons":                                   # they have names instead of characters
        n = u16(extra); icons = [text(extra + 4 + 4 * n + u16(extra + 4 + 4 * k)) for k in range(n)]
    else: letters |= {c + 0x10000 if kind == 2 and PACK[at + 8] and c >= 0xF000 else c for c in codes}
    if id == "emoji":                                   # a table of colours, then for each emoji the one it is drawn in. 0: in that of the text
        n, colours = u16(extra), u16(extra + 2); palette = ["#" + PACK[extra + 4 + 4 * k:][:3].hex() for k in range(colours)]
        for e in range(extra + 4 + 4 * colours, extra + 4 + 4 * colours + 4 * n, 4):
            if PACK[e + 3]: tints.setdefault(palette[PACK[e + 3]], []).append(chr(int.from_bytes(PACK[e:e + 3], "little")))
    if id in fonts:                                     # in heights of the type: where the top of its square is, how high a capital letter stands, its box, a digit where all shall have one width; and the grid of a dot font
        top = .88 if flags & FLAG["jp"] and not flags & FLAG["pixel"] else up / (up - down); t = type_[id] = dict(jp=companion, top=top, cap=cap / em, up=up / em, down=-down / em)
        if not flags & FLAG["own"]: t["digit"] = digit / em
        if grid: t["grid"] = grid
for t in type_.values(): t.update({k: round(v, 4) for k, v in t.items() if k != "jp"}, jp=ids[t["jp"]])
for i in range(names):
    at, face, weight = struct.unpack_from("<HBB", PACK, names_at + 4 * i); called.setdefault(ids[face], []).append(text(names_at + 4 * names + at) + (f"={weight}" if weight else ""))
def spans(l):                                          # code points as gaps and lengths in base 36: "w-2m,y-c" is U+0020 to U+007E, then 34 further on 13 more
    b36, out, last = lambda n: ("" if n < 36 else b36(n // 36)) + "0123456789abcdefghijklmnopqrstuvwxyz"[n % 36], [], 0
    for c in sorted(l):
        if out and c == last + 1: out[-1][1] += 1
        else: out.append([c - last, 0])
        last = c
    return ",".join(b36(a) + (f"-{b36(n)}" if n else "") for a, n in out)
table = lambda file, name: re.search(rf"\b{name}(?:\[\d*\])+ = \{{(.*?)\}};", (ROOT / file).read_text(encoding="utf-8"), re.S)[1]      # what stands between the braces of a table in C
hints = re.findall(r'\{"([^"]+)", "([^"]+)"\}', table("components/canvas/fontpack.c", "hint"))
tails = [(a, int(b)) for a, b in re.findall(r'\{"([^"]+)", (\d+)\}', table("components/canvas/fontpack.c", "suf"))]
same = dict(re.findall(r'\{"([^"]+)", "([^"]+)"\}', table("components/canvas/canvas_font.c", "SAME")))
limits = {a: [int(b), int(c)] for a, b, c in re.findall(r'\{"(\w+)", (\d+), (\d+)\}', table("components/hana/hana_car.c", "HANA_ACT_LIMITS"))}
assert len(hints) > 80 and len(tails) > 20 and len(same) > 30 and len(limits) > 5 and len(letters) > 5000 and len(icons) > 300
# digits of one width, as the pack takes them from the same typefaces
digits = {fonts[f.id]: ",".join(f'"{d}"' for d in f.digits) for f in faces.FACES if f.digits}
# how heavy the pack's ordinary letters are, where that isn't 400: a small screen in the sun needs a little more
heavy = {fonts[f.id]: w for f in faces.FACES if f.id in fonts and f.src[0] == "gf" for w in [(f.axes or {}).get("wght") or dict(Medium=500, SemiBold=600, Bold=700).get(f.src[1].rsplit("-", 1)[-1][:-4], 400)] if w != 400}
# the segment fonts are not on Google Fonts: whole and unchanged (OFL, src/play/fonts/DSEG-LICENSE.txt), only packed as WOFF2
FONT = lambda n: base64.b64encode((HERE.parent / f"src/play/fonts/{n}.woff2").read_bytes()).decode()
embedded = {"DSEG7Classic": [[400, FONT("DSEG7Classic-Regular")], [700, FONT("DSEG7Classic-Bold")]], "DSEG14Classic": [[400, FONT("DSEG14Classic-Regular")]]}
out = HERE.parent / "src/play/data.js"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text("// made by tools/make_data.py from the gadget's own tables. Don't edit.\nconst GADGET = " + json.dumps(dict(signals=signals, other={r[0]: [float(r[11] or 0), r[7], int(r[8] or 1)] for r in OFFICIAL if r[0] not in signals}, raw=raw, limits=limits, fonts=fonts, type=type_, names={k: " ".join(v) for k, v in called.items()}, hints=hints, tails=tails, digits=digits, heavy=heavy, letters=spans(letters), icons=" ".join(icons), same=same, tints={k: "".join(v) for k, v in tints.items()}, embedded=embedded), ensure_ascii=False, separators=(",", ":")) + ";\n", encoding="utf-8")
# for the pages: the words for every value a screen can use, whichever car it comes from, and what the cars give that the gadget knows by itself
BASE = {"dash": "メーターの残量", "soc": "残量", "power": "出力", "speed": "車速", "gear": "シフト", "volts": "電圧", "amps": "電流", "temp": "電池の温度", "temps": "電池の温度（場所ごと）", "range": "航続距離", "odo": "走行距離", "cells": "セルの差", "cellMin": "いちばん低いセル", "cellMax": "いちばん高いセル", "cellMv": "セルごとの電圧", "soh": "電池の健康度", "ahr": "電池の容量", "hx": "Hx", "rpm": "回転数", "torque": "トルク", "ac": "空調の電力", "heater": "暖房の電力", "aux": "電子機器の電力", "outside": "外の気温", "v12": "12V の電圧", "a12": "12V の電流", "plug": "充電プラグ", "chargeKw": "普通充電の電力", "quickCharges": "急速充電の回数", "normalCharges": "普通充電の回数", "coolant": "水温", "oil": "油温", "fuel": "燃料の残り", "trip": "この走行の記録", "coolantTemp": "冷却水の温度", "accelerator": "アクセルの踏み量"}
BASE_EN = {"dash": "charge on the meter", "soc": "charge", "power": "power", "speed": "speed", "gear": "gear", "volts": "voltage", "amps": "current", "temp": "battery temperature", "temps": "battery temperatures", "range": "range", "odo": "odometer", "cells": "cell spread", "cellMin": "lowest cell", "cellMax": "highest cell", "cellMv": "cell voltages", "soh": "battery health", "ahr": "battery capacity", "hx": "Hx", "rpm": "revs", "torque": "torque", "ac": "climate power", "heater": "heater power", "aux": "electronics power", "outside": "outside temperature", "v12": "12 V voltage", "a12": "12 V current", "plug": "charge plug", "chargeKw": "charger power", "quickCharges": "quick charges", "normalCharges": "normal charges", "coolant": "coolant", "oil": "oil temperature", "fuel": "fuel", "trip": "this drive", "coolantTemp": "coolant temperature", "accelerator": "accelerator pedal"}
# what the gadget calls by the same name in every car file, but no car gives by itself
NAMED = ["range", "gear", "torque", "a12"]
# what only a car that drives on a battery can give, under the names every screen uses
BATTERY = ["soc", "dash", "power", "volts", "amps", "temp", "temps", "cells", "cellMin", "cellMax", "cellMv", "soh", "ahr", "hx", "plug", "chargeKw", "quickCharges", "normalCharges", "ac", "heater", "aux", "hybridVolts", "hybridAmps"]
words = {r[0]: [r[14], re.split("[:;]", r[13])[0][:60]] for r in OFFICIAL + LEAF} | {k: [BASE[k], BASE_EN[k]] for k in BASE}
(HERE.parent / "public/values.json").write_text(json.dumps(dict(words=words, battery=BATTERY, named=NAMED, has=HAS), ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
# what the lines of a car file mean, for whoever writes one: the gadget's own manual, without its links into the sources
manual = re.sub(r"\[([^\]]*)\]\(\.\./[^)]*\)", r"\1", (ROOT / "docs/CARFILE.md").read_text(encoding="utf-8"))
(HERE.parent / "public/carfile.md").write_text(manual, encoding="utf-8")
# the server knows the file for the official numbers, too: a screen made in a car without a file here is shown with what every such car has
plain = "\n".join(l for i, l in enumerate((CARS / "standard-obd.car.tsv").read_text(encoding="utf-8").splitlines()) if i == 0 or not l.startswith("#")) + "\n"
(HERE.parent / "server/cars.mjs").write_text("// SPDX-License-Identifier: MIT\n// made by tools/make_data.py from the gadget's own files. Don't edit.\nexport const BUILT_IN = { 'standard-obd': " + json.dumps(plain, ensure_ascii=False) + " };\n// every name a value can have in one of the cars this gadget knows\nexport const NAMES = new Set(" + json.dumps(sorted(set(signals) | {r[0] for r in OFFICIAL} | set(BASE) - {'trip'}), separators=(",", ":"))
    + ");\n// what a screen finds in a car without anybody loading a file: petrol and diesel, hybrid, electric without a file, and the car whose file is built in\nexport const HAS = " + json.dumps(HAS, separators=(",", ":")) + ";\n", encoding="utf-8")
print(len(signals), "names,", len(raw), "sample answers,", len(fonts), "fonts,", names, "font names,", len(letters), "characters,", len(icons), "icons,", out.stat().st_size // 1024, "KB")
print(json.dumps(fonts, ensure_ascii=False))
