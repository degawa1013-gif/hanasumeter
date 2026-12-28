#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Did the drive go well? Reads recordings of the gadget and says so in plain Japanese and English, as far as recordings can tell.

  python3 tools/check_drive.py FOLDER [--date 2026-12-28] [--evening] [--lang ja|en]

FOLDER     Muse's workspace/hana-log, or any folder with logs/raw (.csv.gz) and data (.csv) somewhere in it, also the files as they lie in the gadget's own queue
--date     only what began on this day (or these days: 2026-12-28,2026-12-29)
--evening  the test with two cars: first and last the Leaf, in between a car that gives the official numbers
--lang     only this language (default: first Japanese, then English)

For every stay in a car: which one the gadget took it for and how long that took, which official values came and how often, the longest gap on the road, restarts and crashes, computers left alone, whether speed, revs,
gear, coolant, odometer, 12 V and the gadget's own motion sensor tell the same story, the engine lamp, and whether anything answered that should never have been asked.
A recording can't tell what the dashboard showed, nor what was asked and not answered. What has to be seen by eye is listed at the end.
Exit code 0: nothing speaks against the drive. 1: something does, or there is no drive to judge. Python 3 only."""
import argparse, bisect, collections, csv, datetime, gzip, io, itertools, json, pathlib, re, statistics, sys, zlib

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "components" / "hana"))
sys.dont_write_bytecode = True
import hanadata                                 # the table of who may be asked, the private numbers, and how a car file is read

OK, BAD, SEE, NOTE = "ok", "bad", "see", "note"
MARK = {"ja": {OK: "よい　", BAD: "だめ　", SEE: "要確認", NOTE: "　　　"}, "en": {OK: "ok   ", BAD: "BAD  ", SEE: "look ", NOTE: "     "}}
NAMES = {"010D": ("車速", "speed"), "010C": ("回転数", "revs"), "0105": ("水温", "coolant"), "0142": ("12V", "12 V"), "015C": ("油温", "oil temperature"), "012F": ("燃料の残り", "fuel level"), "0146": ("外気温", "outside"),
         "01A6": ("走行距離計", "odometer"), "0111": ("スロットル", "throttle"), "0104": ("エンジンの負荷", "engine load"), "0110": ("吸入空気量", "air flow"), "010F": ("吸気温", "intake air")}
OFFICIAL = ("standard-obd", "standard-obd-29")
COLUMNS = ("time trip t_s state soc_pct power_kw pack_v current_a speed_kmh gear bat_t1_c bat_t2_c bat_t4_c v12 a12 cell_min_mv cell_max_mv soh_pct ahr odo_km range_km soc_dash_pct plug charge_mode obc_kw lat lon motor_rpm motor_nm "
           "aux_kw ac_kw heater_kw outside_c note height_m coolant_c oil_c fuel_pct").split()


def when(iso): return datetime.datetime.strptime(re.sub(r"([+-]\d\d):(\d\d)$", r"\1\2", iso), "%Y-%m-%dT%H:%M:%S%z")
def u16(d): return int.from_bytes(d[:2], "big")
def number(x):
    try: return float(x)
    except (TypeError, ValueError): return None


class Stay:
    """one trip of the recordings: from the first answer of a car to the last. seen: {(computer, request): [(time, bytes)]}; begun: what each file repeats at its beginning, [(time, (computer, request), bytes)]"""
    def __init__(self, name): self.name, self.heads, self.seen, self.begun, self.rows, self.car, self.parts, self.broken = name, [], collections.defaultdict(list), [], [], "", set(), []

    def times(self): return [t for l in self.seen.values() for t, _ in l] + [r["at"] for r in self.rows]
    def finish(self):
        t = self.times()
        self.begin, self.end = (min(t), max(t)) if t else (min(h[0] for h in self.heads), max(h[0] for h in self.heads))
        for l in self.seen.values(): l.sort(key=lambda x: x[0])
        for at_, k, d in sorted(self.begun):                   # of these only what nothing has told before: it was read shortly before that file began
            if k not in self.seen or self.seen[k][0][0] > at_: self.seen[k].insert(0, (at_, d))
        self.rows.sort(key=lambda r: r["at"])
        self.official = self.car in OFFICIAL
        self.engine = next((tx for tx in ("7E0", "18DA10F1") if any(k[0] == tx for k in self.seen)), "7E0")

    def values(self, req, f, tx=None):
        """[(time, value)] of an official number"""
        out = []
        for t, d in self.seen.get((tx or self.engine, req), ()):
            try: out.append((t, f(d)))
            except IndexError: pass
        return out

    def row_values(self, column): return [(r["at"], number(r.get(column))) for r in self.rows if number(r.get(column)) is not None]


def text_of(p):
    """the whole text of a file, or as much of it as is left. (text, damaged)"""
    data = p.read_bytes()
    if data[:2] != b"\x1f\x8b": return data.decode("utf-8", "replace"), False
    z, out = zlib.decompressobj(31), b""
    try:
        for i in range(0, len(data), 4096): out += z.decompress(data[i:i + 4096])
        return out.decode("utf-8", "replace"), not z.eof
    except zlib.error: return out.decode("utf-8", "replace"), True


def read(folder, days):
    """the stays in a folder, in the order in which they happened, and everything the gadget has noted: [(time or None, words)]"""
    stays, events, strange = {}, [], 0
    for p in sorted(x for x in pathlib.Path(folder).rglob("*") if x.is_file() and re.search(r"\.csv(\.gz)?$", x.name)):
        text, broken = text_of(p)
        first = text[:300].split("\n", 1)[0]
        if m := re.match(r"# (?:hana|leaf)-raw 1, start (\S+), trip (\S+), part (\d+)", first):
            begin = when(m[1])
            if days and begin.strftime("%Y-%m-%d") not in days: continue
            s = stays.setdefault(m[2], Stay(m[2]))
            s.parts.add(int(m[3]))
            if broken: s.broken.append(p.name)
            begin, head = begin.timestamp(), {}
            for l in text.split("\n")[1:]:
                if l.startswith("# gadget {"):
                    try: head = json.loads(l[9:])
                    except ValueError: pass
                elif g := re.match(r"# event (\S+) (.*)", l): events.append((when(g[1]).timestamp() if g[1][:2] == "20" else None, g[2]))
                else:
                    c = l.split(",")
                    if len(c) != 4 or c[0] == "s": continue
                    try: t, d = float(c[0]), bytes.fromhex(c[3])
                    except ValueError: continue
                    if t: s.seen[c[1], c[2]].append((begin + t, d))
                    else: s.begun.append((begin, (c[1], c[2]), d))
            s.heads.append((begin, head))
            s.car = head.get("car") or hanadata.FIRST          # 0.5.0 knew one car only, and didn't say so
        elif first.startswith("time,trip") or re.match(r"20\d\d-[^,]*T[^,]*,[^,]+,\d+,", first):
            rows = csv.DictReader(io.StringIO(text)) if first.startswith("time,") else csv.DictReader(io.StringIO(text), COLUMNS)
            for r in rows:
                if not r.get("trip"): continue
                if not r["time"]: strange += 1; continue
                if days and r["time"][:10] not in days: continue
                r["at"] = when(r["time"]).timestamp()
                stays.setdefault(r["trip"], Stay(r["trip"])).rows.append(r)
    out = [s for s in stays.values() if s.heads or s.rows]
    for s in out: s.finish()
    known = sorted({(t, w) for t, w in events if t}) + [(None, w) for t, w in dict.fromkeys(events) if not t]
    return sorted(out, key=lambda s: s.begin), known, strange


def at(series, t, most=3.0):
    """the value at a moment, between two readings that aren't far apart. None: nobody knows. A 0 (the car stands, the engine is off) is written down once and holds until something else comes"""
    i = bisect.bisect_left(series, (t,))
    a, b = series[i - 1] if i else None, series[i] if i < len(series) else None
    if b and b[0] == t: return b[1]
    if a and not a[1] and (not b or b[0] - t > most): return a[1]
    if not a or not b: return next((x[1] for x in (a, b) if x and abs(x[0] - t) <= most), None)
    if b[0] - a[0] > 2 * most: return None
    return a[1] + (b[1] - a[1]) * (t - a[0]) / (b[0] - a[0])


def km(speed):
    """the way from the speed. Where nobody read for a while (a talk with Muse), a straight line from one speed to the next comes nearest. After a 0 a long pause is a stop: it is written down once"""
    return sum((a[1] + b[1]) / 2 * (b[0] - a[0]) for a, b in zip(speed, speed[1:]) if b[0] - a[0] < (300 if a[1] else 30)) / 3600


def clock(t): return datetime.datetime.fromtimestamp(t, ZONE).strftime("%H:%M")
ZONE = None


def names_of(car):
    f = next((p for p in (HERE.parent / "components/hana/cars" / f"{car}.car.tsv",) if p.exists()), None)
    if car in OFFICIAL: return "公式の番号で読む車", "a car read by its official numbers"
    if car == hanadata.FIRST: return "日産リーフ ZE1", "Nissan Leaf ZE1"
    return (car, car) if not f else (hanadata.read_car(f.read_bytes()).words,) * 2


# ================ one stay ================

def official_values(s, say):
    """which of the numbers on its own list came, and how often the moving ones"""
    lists = {k: l[-1][1] for k, l in s.seen.items() if re.fullmatch("01[02468ACE]0", k[1])}
    named = {(tx, f"01{int(q[2:], 16) + 1 + i:02X}") for (tx, q), d in lists.items() if len(d) == 4 for i in range(32) if int.from_bytes(d, "big") >> (31 - i) & 1}
    named = {k for k in named if int(k[1][2:], 16) % 32}
    came = {k for k in s.seen if k[1][:2] == "01" and int(k[1][2:], 16) % 32}
    minutes = (s.end - s.begin) / 60
    if not came: return say(BAD, "公式の値が 1 つも来ていない", "no official value has come at all")
    if named:
        missing = sorted(q for tx, q in named - came)
        say(OK if len(missing) <= len(named) * 0.1 or minutes < 2 else SEE, f"車が自分で挙げた公式の番号 {len(named)} 個のうち、{len(named & came)} 個が答えた" + (f"（答えない: {' '.join(missing[:8])}{' ほか' if len(missing) > 8 else ''}）" if missing else ""),
            f"of the {len(named)} official numbers on the car's own list {len(named & came)} have answered" + (f" (no answer: {' '.join(missing[:8])}{' and more' if len(missing) > 8 else ''})" if missing else ""))
        odd = sorted(q for tx, q in came - named)
        if odd: say(BAD, f"車の一覧に無い番号にも聞いている: {' '.join(odd[:8])}", f"numbers were asked that the car's own list doesn't name: {' '.join(odd[:8])}")
    n = {q: len(s.seen.get((s.engine, q), ())) for q in NAMES}
    lacking = [NAMES[q] for q in ("010D", "010C", "0105") if (s.engine, q) not in came]
    if lacking: say(BAD, f"{'・'.join(x[0] for x in lacking)}が来ていない", f"{', '.join(x[1] for x in lacking)}: nothing has come")
    have = [q for q in NAMES if n[q]]
    say(NOTE, "変わった回数: " + "、".join(f"{NAMES[q][0]} {n[q]}" for q in have) + "（変わったときだけ残る）", "how often it changed: " + ", ".join(f"{NAMES[q][1]} {n[q]}" for q in have) + " (only changes are kept)")
    without = [NAMES[q] for q in ("0142", "0146", "012F", "015C", "01A6") if (s.engine, q) not in came]
    if without: say(NOTE, f"この車が出さない値: {'・'.join(x[0] for x in without)}", f"this car doesn't give: {', '.join(x[1] for x in without)}")
    rate = [h.get("reads_per_s", 0) for t, h in s.heads if h.get("reads_per_s")]
    if rate: say(NOTE, f"毎秒 {statistics.mean(rate):.0f} 個ほど読んでいた", f"about {statistics.mean(rate):.0f} answers a second")


def plausible(s, say):
    """do speed, revs, coolant, 12 V, odometer and the gadget's own feeling tell the same story?"""
    speed, revs = s.values("010D", lambda d: float(d[0])), s.values("010C", lambda d: u16(d) / 4)
    warm, volts = s.values("0105", lambda d: d[0] - 40.0), s.values("0142", lambda d: u16(d) / 1000)
    top, way = max((v for _, v in speed), default=0), km(speed)
    jumps = [(b[1] - a[1]) / (b[0] - a[0]) / 3.6 for a, b in zip(speed, speed[1:]) if 0.3 < b[0] - a[0] < 10]
    wild = [j for j in jumps if j > 7 or j < -12]
    if top < 5: say(NOTE, "この間は走っていない", "it hasn't moved")
    else:
        say(BAD if len(wild) > 3 or top > 200 else OK, f"車速は最高 {top:.0f} km/h、車速から計算した道のりは {way:.1f} km。" + (f"ありえない跳びが {len(wild)} 回ある" if len(wild) > 3 else "変わり方も車らしい"),
            f"speed up to {top:.0f} km/h, {way:.1f} km worked out from it. " + (f"{len(wild)} jumps no car can do" if len(wild) > 3 else "It changes as a car's speed does"))
    on = next((t for t, v in revs if v > 400), None)
    hybrid = (s.engine, "015B") in s.seen
    if not revs: pass
    elif on is None: say(BAD if top >= 5 and not hybrid else NOTE, "エンジンの回転数は 0 のまま", "the revs were 0 all the time")
    else:
        pairs = [(v, r) for t, r in revs if (v := at(speed, t)) is not None and v >= 20]
        off = sum(r < 100 for _, r in pairs)
        wrong = [(round(v), round(r)) for v, r in pairs if r >= 100 and not 12 <= r / v <= 170]
        idle = [r for t, r in revs if t > on and r > 100 and (v := at(speed, t)) is not None and v == 0]
        at_speed = [(lo, statistics.median(x)) for lo in (50, 100) if len(x := [r for v, r in pairs if abs(v - lo) <= 4 and r >= 100]) >= 5]
        words = "、".join(f"{lo} km/h で {r:.0f}" for lo, r in at_speed), ", ".join(f"{r:.0f} at {lo} km/h" for lo, r in at_speed)
        bad = len(pairs) >= 20 and len(wrong) > len(pairs) * 0.03 or max(r for _, r in revs) > 9000
        say(BAD if bad else OK, f"回転数と車速が合{'わない' if bad else 'っている'}" + (f"（例: {wrong[0][0]} km/h で {wrong[0][1]} 回転）" if bad and wrong else "") + (f"。止まっているとき {statistics.median(idle):.0f} 回転" if idle else "") + (f"、{words[0]} 回転" if at_speed else ""),
            f"revs and speed {'do not fit' if bad else 'fit'}" + (f" (for example {wrong[0][1]} rpm at {wrong[0][0]} km/h)" if bad and wrong else "") + (f". {statistics.median(idle):.0f} rpm standing" if idle else "") + (f", {words[1]}" if at_speed else ""))
        if off > len(pairs) * 0.03 and len(pairs) >= 20:
            say(NOTE if hybrid else SEE, "走っているのに回転数が 0 のときがある" + ("。ハイブリッドならふつう" if hybrid else "。ハイブリッドでなければおかしい"), "the revs are 0 at times while it moves" + (": usual in a hybrid" if hybrid else ": odd, unless this is a hybrid"))
    # coolant, from the start of the engine on
    if warm and on:
        first = next((v for t, v in reversed(warm) if t <= on), warm[0][1])
        later = [v for t, v in warm if t >= on]
        high, drop = -99.0, 0.0
        for v in later:
            if high < 75: drop = max(drop, high - v)
            high = max(high, v)
        ran = (max((t for t, r in revs if r > 400), default=on) - on) / 60
        if not later: pass
        elif high > 118: say(BAD, f"水温が {high:.0f} ℃: 熱すぎるか、読み方が違う", f"coolant {high:.0f} °C: too hot, or read wrongly")
        elif first >= 65 and min(later) < 40: say(BAD, f"水温が {first:.0f} ℃ から {min(later):.0f} ℃ へ下がった: 回っているエンジンではありえない", f"coolant went down from {first:.0f} to {min(later):.0f} °C: no running engine does that")
        elif first >= 65: say(OK if min(later) > 55 else SEE, f"水温は {first:.0f} ℃ から（はじめから温まっていた）、最高 {high:.0f} ℃", f"coolant began at {first:.0f} °C (the engine was warm already), {high:.0f} °C at most")
        elif ran < 3: say(NOTE, f"水温は {first:.0f} → {later[-1]:.0f} ℃（エンジンは {ran:.0f} 分だけ）", f"coolant {first:.0f} to {later[-1]:.0f} °C (the engine ran for {ran:.0f} minutes only)")
        else:
            rises = high - first >= min(25, ran * 2.5) and drop <= 6
            say(OK if rises else BAD, f"水温は {first:.0f} ℃ から {high:.0f} ℃ へ、{'エンジンをかけたあと順に上がった' if rises else '温まり方がおかしい'}（{ran:.0f} 分）", f"coolant from {first:.0f} to {high:.0f} °C, {'rising as an engine warms up' if rises else 'which is not how an engine warms up'} ({ran:.0f} minutes)")
    if volts and revs:
        run, rest = ([v for t, v in volts if (r := at(revs, t, 8)) is not None and (r > 500) == want and (want or r < 1)] for want in (True, False))
        if run:
            u = statistics.median(run)
            say(OK if u >= 13 else SEE, f"12V は、エンジンが回っているとき {u:.1f} V" + (f"、止まっているとき {statistics.median(rest):.1f} V" if rest else "") + ("" if u >= 13 else "。低い（充電を加減する車ならありうる）"),
                f"12 V: {u:.1f} V with the engine running" + (f", {statistics.median(rest):.1f} V with it off" if rest else "") + ("" if u >= 13 else ". That is low (some cars charge only now and then)"))
    odo = s.values("01A6", lambda d: int.from_bytes(d[:4], "big") / 10)
    since = s.values("0131", lambda d: float(u16(d)))
    if way > 1 and len(odo) > 1:
        d = odo[-1][1] - odo[0][1]
        say(OK if abs(d - way) <= 0.5 + way * 0.06 else BAD, f"走行距離計は {d:.1f} km 進み、車速からの {way:.1f} km と{'合う' if abs(d - way) <= 0.5 + way * 0.06 else '合わない'}（いま {odo[-1][1]:.0f} km）", f"the odometer went on by {d:.1f} km, the speed says {way:.1f} km: {'that fits' if abs(d - way) <= 0.5 + way * 0.06 else 'that does not fit'} (now {odo[-1][1]:.0f} km)")
    elif way > 2 and len(since) > 1:
        d = since[-1][1] - since[0][1]
        say(OK if abs(d - way) <= 1.5 + way * 0.06 else BAD, f"車が数えた道のり（故障コードを消してから）は {d:.0f} km 進み、車速からの {way:.1f} km と{'合う' if abs(d - way) <= 1.5 + way * 0.06 else '合わない'}", f"the car's own count (since its codes were cleared) went on by {d:.0f} km, the speed says {way:.1f} km: {'that fits' if abs(d - way) <= 1.5 + way * 0.06 else 'that does not fit'}")
    elif way > 1: say(NOTE, f"走行距離計は出ない車。メーターの距離と、{way:.1f} km を見比べる", f"this car doesn't give its odometer: compare the trip meter with {way:.1f} km")
    shake = [(t, int.from_bytes(d[12:14], "big", signed=True) / 8.192) for t, d in s.seen.get(("GADGET", "motion"), ()) if len(d) == 14]
    fast, still = [g for t, g in shake if (v := at(speed, t)) is not None and v > 30], [g for t, g in shake if (v := at(speed, t)) is not None and v == 0]
    if len(fast) > 20 and len(still) > 10:
        a, b = statistics.median(fast), statistics.median(still)
        say(OK if a > b * 1.3 else SEE, f"本体の揺れは、走ると {a:.0f}、止まると {b:.0f}（1000 分の 1 g）: 車速と{'合う' if a > b * 1.3 else '合わない'}", f"the gadget shakes by {a:.0f} mg on the road and {b:.0f} mg standing: that {'fits' if a > b * 1.3 else 'does not fit'} the speed")
    lamp = s.seen.get((s.engine, "0101"))
    if lamp:
        lit, codes = [d[0] >> 7 for _, d in lamp], lamp[-1][1][0] & 127
        if lit[-1] and not lit[0]: say(BAD, "エンジンの警告灯が、走っている間に点いた", "the engine lamp came on during this drive")
        elif any(lit): say(SEE, f"エンジンの警告灯が、はじめから点いている（故障コード {codes} 個）", f"the engine lamp was lit from the beginning ({codes} trouble codes)")
        else: say(OK, "エンジンの警告灯は、消えたまま（車自身の答え）", "the engine lamp stayed off, by the car's own word")


def road(s, events, say):
    """how long nobody read the car while it was driving. The rows come every four or five seconds then"""
    if not s.rows: return say(NOTE, "data の CSV が無いので、すき間は生の記録から見る", "no CSV rows here: gaps are judged by the raw record alone") if s.heads else None
    drive = [r for r in s.rows if (number(r.get("speed_kmh")) or 0) > 0]
    if len(drive) < 5: return None
    t = [r["at"] for r in s.rows if drive[0]["at"] <= r["at"] <= drive[-1]["at"]]
    gap, where = max(((b - a, a) for a, b in zip(t, t[1:])), default=(0, 0))
    talks = [(e - int(m[1]) - 5, e + 5) for e, w in events if e and (m := re.match(r"somebody talked to Muse for (\d+) s", w))]
    talked = any(a <= where + gap and b >= where for a, b in talks)
    say(OK if gap <= 20 else SEE if gap <= 60 or talked else BAD, f"走っている間、いちばん長いすき間は {gap:.0f} 秒（{clock(where)}）" + ("。Muse と話していた間" if gap > 20 and talked else ""), f"the longest gap on the road was {gap:.0f} s (at {clock(where)})" + (", while somebody talked with Muse" if gap > 20 and talked else ""))


def allowed(s, say):
    """whatever has answered must have been asked. A computer that may be asked only while the car is parked must not have answered on the road"""
    bad = sorted({f"{tx} {q}" for tx, q in s.seen if tx != "GADGET" and (not re.fullmatch("(01|21)[0-9A-F]{2}|22[0-9A-F]{4}", q) or hanadata.closed(tx, q))})
    if s.official: bad += sorted({f"{tx} {q}" for tx, q in s.seen if tx != "GADGET" and (tx not in ("7E0", "18DA10F1") or q[:2] != "01")})
    else:
        speed, gear, moving = s.row_values("speed_kmh"), [(r["at"], r["gear"]) for r in s.rows if r.get("gear")], []
        for (tx, q), l in s.seen.items():
            rule = hanadata.who(s.car, tx)[0] if tx != "GADGET" else 0
            if rule == 2: bad.append(f"{tx} {q}")
            for t, _ in l if rule == 1 else ():
                v, g = at(speed, t, 6), next((x for a, x in reversed(gear) if a <= t), "P")
                if (v or 0) > 3 and g != "P": moving.append(f"{tx} {q}")
        bad += sorted(set(moving))
    if bad: say(BAD, f"聞いてはいけないものが答えている: {', '.join(bad[:6])}", f"something answered that must not be asked: {', '.join(bad[:6])}")
    else: say(OK, "答えたのは、聞いてよい番号だけ" + ("（エンジンの、公式の番号）" if s.official else "（ブレーキなどは、P のときだけ）"), "only numbers that may be asked have answered" + (" (the engine's official ones)" if s.official else " (brakes and the like: only in P)"))


def with_a_file(s, say):
    """a car with a file of its own: the values the gadget itself needs"""
    have = {c: s.row_values(c) for c in ("soc_pct", "speed_kmh", "odo_km", "power_kw")}
    gear = [r["gear"] for r in s.rows if r.get("gear")]
    numbers = sum(k[0] != "GADGET" for k in s.seen)
    if not s.rows: return say(NOTE, f"{numbers} 個の番号が答えた（data の CSV が無い）", f"{numbers} numbers have answered (no CSV rows)")
    say(OK if have["speed_kmh"] and gear and (have["soc_pct"] or s.car != hanadata.FIRST) else BAD, f"残量 {have['soc_pct'][-1][1]:.1f}%、車速は最高 {max((v for _, v in have['speed_kmh']), default=0):.0f} km/h、シフト {''.join(dict.fromkeys(gear))}、{numbers} 個の番号が答えた" if have["soc_pct"] else f"残量が無い。{numbers} 個の番号が答えた",
        f"charge {have['soc_pct'][-1][1]:.1f} %, speed up to {max((v for _, v in have['speed_kmh']), default=0):.0f} km/h, gear {''.join(dict.fromkeys(gear))}, {numbers} numbers have answered" if have["soc_pct"] else f"no charge. {numbers} numbers have answered")
    way, odo = km(have["speed_kmh"]), have["odo_km"]
    if way > 3 and len(odo) > 1:
        d = odo[-1][1] - odo[0][1]
        say(OK if abs(d - way) <= 2 + way * 0.05 else BAD, f"走行距離計は {d:.0f} km 進み、車速からは {way:.1f} km", f"the odometer went on by {d:.0f} km, the speed says {way:.1f} km")
    f = HERE.parent / "components/hana/cars" / f"{s.car}.car.tsv"
    car = hanadata.read_car(f.read_bytes()) if f.exists() else None
    if not car or car.error: return
    rpm, k, speed = car.role("rpm"), car.consts.get("rpm_kmh"), car.role("speed")
    if rpm and k and speed:
        read_ = lambda g: [(t, v) for t, d in s.seen.get((g[1], g[2]), ()) if (v := hanadata.value(g, d)) is not None]
        v_, pairs = read_(speed), []
        for t, r in read_(rpm):
            if (v := at(v_, t)) and v > 30: pairs.append(abs(r) / v)
        if len(pairs) >= 10: say(OK if abs(statistics.median(pairs) / k - 1) < 0.05 else BAD, f"モーターの回転数と車速の比は {statistics.median(pairs):.1f}（この車種は {k:.1f}）", f"motor speed for each km/h: {statistics.median(pairs):.1f} (this model: {k:.1f})")
    lit = []
    for g in car.sigs:
        if g[0].startswith("warn") and (l := s.seen.get((g[1], g[2]))) and hanadata.value(g, l[-1][1]) and not hanadata.value(g, l[0][1]): lit.append(g[0])
    if lit: say(SEE, f"警告灯の番号が、この間に 1 になった: {'、'.join(lit)}", f"numbers of warning lamps went to 1 meanwhile: {', '.join(lit)}")


# ================ the gadget itself, and the whole evening ================

def gadget(stays, events, strange, say):
    heads = sorted((t, h) for s in stays for t, h in s.heads if h)
    starts = []                                     # when the gadget was started, and by what: [(time, by what)]
    for t, h in heads:
        begin = t - h.get("uptime_s", 0)
        if not starts or begin - starts[-1][0] > 25: starts.append((begin, h.get("started_by", "?")))
    crashed = [x for x in starts if x[1] in ("crash", "stuck", "low voltage")]
    meant = [w for t, w in events if w.startswith("starting again: ")]
    if heads:
        say(BAD if crashed else OK, f"本体の起動は {len(starts)} 回" + (f"。うち {len(crashed)} 回は、落ちたあと（{'、'.join(clock(t) for t, _ in crashed)}）" if crashed else f"（うち、車が変わったので自分で起動し直したのが {len(meant)} 回）。落ちてはいない"),
            f"the gadget was started {len(starts)} times" + (f", {len(crashed)} of them after a crash ({', '.join(clock(t) for t, _ in crashed)})" if crashed else f" ({len(meant)} times by itself, because the car had changed). It never crashed"))
        least = min((h["internal_min"] for _, h in heads if h.get("internal_min")), default=0)
        if least and least < 10000: say(SEE, f"記憶の空きが、いちばん少ないとき {least // 1000} KB", f"only {least // 1000} KB of memory were left at the worst moment")
        versions = sorted({h.get("version", "?") for _, h in heads})
        say(NOTE, f"版 {'・'.join(versions)}", f"version {', '.join(versions)}")
    lost = [s.broken for s in stays if s.broken]
    if lost: say(SEE, f"壊れているファイル: {'、'.join(itertools.chain(*lost))}", f"damaged files: {', '.join(itertools.chain(*lost))}")
    holes = [s.name for s in stays if s.parts and s.parts != set(range(max(s.parts) + 1))]
    if holes: say(SEE, f"途中の記録がまだ届いていない: {'、'.join(holes)}（本体に残っていれば、あとで届く）", f"parts in between are missing: {', '.join(holes)} (if they are still on the gadget they will come)")
    if strange: say(SEE, f"時計が合う前の行が {strange} 行", f"{strange} rows from before the gadget knew the time")
    words = [w for _, w in events]
    alone = sorted({w for w in words if "left alone" in w or w.startswith("never again")})
    if alone: say(BAD, f"そっとしておくことにしたコンピューターがある: {'; '.join(alone[:3])}", f"a computer was left alone: {'; '.join(alone[:3])}")
    else: say(OK, "黙ったコンピューターや、具合の悪くなったコンピューターは無い", "no computer went silent or had to be left alone")
    n = sum(w.startswith("adapter link lost") for w in words)
    say(OK if n <= 3 + 2 * len(stays) else SEE, f"アダプタとの線が切れたのは {n} 回（抜き差しを含む）", f"the adapter's link was lost {n} times (pulling it out counts)")
    for start, ja, en, mark in (("the adapter did not take", "アダプタが断った命令がある", "the adapter refused a setting", SEE), ("the adapter can't read the car", "アダプタが車を読めない", "the adapter can't read the car", BAD), ("screen stopped", "画面のプログラムが止まった", "a page has stopped", SEE),
                                ("storage full", "本体の記憶がいっぱいになった", "the gadget's storage was full", SEE), ("writing to the storage failed", "記録を書けなかった", "a recording couldn't be written", BAD), ("another car:", "リーフの記録と合わない車と見なした", "a car that didn't fit the list it should have", SEE)):
        hit = sorted({w for w in words if w.startswith(start)})
        if hit: say(mark, f"{ja}: {hit[0]}", f"{en}: {hit[0]}")
    alerts = [(t, w) for t, w in events if t and w.startswith("alert: ")]
    if alerts: say(NOTE, "本体のお知らせ: " + "、".join(f"{clock(t)} {w[7:]}" for t, w in alerts[:5]), "alerts of the gadget: " + ", ".join(f"{clock(t)} {w[7:]}" for t, w in alerts[:5]))


def how_soon(s, stays, events, say):
    """from the moment there was power to the first value"""
    before = max((x.end for x in stays if x.begin < s.begin), default=0)
    power = [t for t, w in events if t and w == "USB power came" and before < t <= s.begin]
    start = [x for t, h in s.heads[:1] if h and (x := t - h.get("uptime_s", 0)) > before]
    came = power[-1] if power else start[0] if start else None
    known = [t for t, w in events if t and w.startswith("this is another kind of car") and (came or 0) - 2 <= t <= s.begin + 5]
    first = next((t for t in sorted(t for k, l in s.seen.items() if k[0] != "GADGET" for t, _ in l)), s.begin)
    if came is None or not 0 <= first - came < 3600: return
    d = first - came
    say(OK if d <= 150 else SEE, f"電気が来てから {d:.0f} 秒で最初の値" + ("。車が変わったことに自分で気づき、起動し直した" if known else "") + ("" if d <= 150 else "。遅い（ACC のままだった間も入っている）"),
        f"the first value came {d:.0f} s after the power" + (". It noticed by itself that this is another car, and started again" if known else "") + ("" if d <= 150 else ". That is late (time in the accessory position counts, too)"))


def evening(stays, say):
    """Leaf, the car with the official numbers, Leaf"""
    kinds = ["leaf" if s.car == hanadata.FIRST else "official" if s.official else s.car for s in stays]
    order = [k for k, _ in itertools.groupby(kinds)]
    a, z = next((i for i, k in enumerate(kinds) if k == "official"), None), max((i for i, k in enumerate(kinds) if k == "official"), default=None)
    say(OK if order == ["leaf", "official", "leaf"] else BAD, "リーフ → 公式の番号の車 → リーフ、の順に、自分で見分けた" if order == ["leaf", "official", "leaf"] else f"車の順番が違う: {' → '.join(names_of({'leaf': hanadata.FIRST, 'official': OFFICIAL[0]}.get(k, k))[0] for k in order) or '記録が無い'}",
        "Leaf, the car with the official numbers, Leaf: it told them apart by itself" if order == ["leaf", "official", "leaf"] else f"the cars came in another order: {' → '.join(names_of({'leaf': hanadata.FIRST, 'official': OFFICIAL[0]}.get(k, k))[1] for k in order) or 'nothing recorded'}")
    if a is None: return
    before, after = [s for s in stays[:a] if s.car == hanadata.FIRST], [s for s in stays[z + 1:] if s.car == hanadata.FIRST]
    if not before or not after: return
    had, has = (set().union(*({k for k in s.seen if k[0] != "GADGET"} for s in x)) for x in (before, after))
    long = lambda x: sum(s.end - s.begin for s in x)
    lost = had - has
    if long(after) < 90: say(NOTE, "戻ったリーフにいた時間が短く、番号がそろったかは分からない", "too short a time in the Leaf afterwards to tell whether all its numbers are back")
    else: say(OK if len(lost) <= len(had) * 0.1 or long(after) < long(before) * 0.7 else BAD, f"戻ったリーフで、前に答えた {len(had)} 個のうち {len(had & has)} 個が答えた", f"back in the Leaf {len(had & has)} of the {len(had)} numbers have answered that had answered before")
    o, n = ([v for s in x for _, v in s.row_values("odo_km")] for x in (before, after))
    if o and n: say(OK if 0 <= n[0] - o[-1] <= 5 else SEE, f"リーフの走行距離計は {o[-1]:.0f} → {n[0]:.0f} km", f"the Leaf's odometer: {o[-1]:.0f}, then {n[0]:.0f} km")


BY_EYE = (("車速・回転数・水温が、メーターと同じだったか。車速はメーターより少し小さいのがふつう", "警告灯が 1 つも点かなかったか（エンジンのほかの警告灯は、記録では分からない）", "画面がずっと出ていたか"),
          ("did speed, revs and coolant agree with the dashboard? A speedometer usually shows a little more than the true speed", "did no warning lamp come on? (Of the lamps a recording knows only the engine's)", "was there always something on the screen?"))


def main():
    global ZONE
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("folder"); p.add_argument("--date"); p.add_argument("--evening", action="store_true"); p.add_argument("--lang", choices=("ja", "en"))
    a = p.parse_args()
    if not pathlib.Path(a.folder).is_dir(): sys.exit(f"{a.folder}: フォルダが無い / there is no such folder")
    stays, events, strange = read(a.folder, set(a.date.split(",")) if a.date else None)
    if not stays: print("記録が見つからない / no recordings here"); return 1
    first = next((r["time"] for s in stays for r in s.rows), None)
    ZONE = when(first).tzinfo if first else datetime.timezone(datetime.timedelta(hours=9))
    report, marks = [], []                          # [(title in Japanese, in English, [(mark, ja, en)])]

    def section(ja, en):
        lines = []
        report.append((ja, en, lines))
        def say(mark, j, e): lines.append((mark, j, e)); marks.append(mark)
        return say
    drives = 0
    for s in stays:
        ja, en = names_of(s.car)
        span = f"{datetime.datetime.fromtimestamp(s.begin, ZONE):%Y-%m-%d %H:%M} - {clock(s.end)}"
        say = section(f"{span}  {ja}（{s.car or '車は不明'}、{(s.end - s.begin) / 60:.0f} 分）", f"{span}  {en} ({s.car or 'unknown car'}, {(s.end - s.begin) / 60:.0f} minutes)")
        how_soon(s, stays, events, say)
        if s.official: official_values(s, say); road(s, events, say); plausible(s, say)
        else: with_a_file(s, say); road(s, events, say)
        allowed(s, say)
        way = km(s.values("010D", lambda d: float(d[0])) if s.official else s.row_values("speed_kmh"))
        drives += way > 1 and (s.official or not a.evening)
    say = section("本体", "The gadget")
    gadget(stays, events, strange, say)
    if a.evening: evening(stays, section("2 台の車", "The two cars"))
    if not drives: section("走行", "A drive")(BAD, "1 km より長い走行が、記録に無い", "there is no drive of more than 1 km in these recordings")
    bad, see = marks.count(BAD), marks.count(SEE)
    for i, lang in enumerate(("ja", "en")):
        if a.lang and a.lang != lang: continue
        if i and not a.lang: print("\n" + "-" * 60 + "\n")
        for t in report:
            print(t[i])
            for mark, *words in t[2]: print(f"  {MARK[lang][mark]}  {words[i]}")
            print()
        print("目で見て確かめること:" if lang == "ja" else "To be seen by eye:")
        for w in BY_EYE[i]: print(f"  ・{w}" if lang == "ja" else f"  - {w}")
        print()
        if lang == "ja": print(f"結果: だめが {bad} つある" if bad else "結果: 記録から分かるかぎり、合格" + (f"（要確認が {see} つ）" if see else ""))
        else: print(f"Result: {bad} thing{'s' * (bad != 1)} went wrong" if bad else "Result: passed, as far as the recordings can tell" + (f" ({see} to look at)" if see else ""))
    return 1 if bad else 0


if __name__ == "__main__": sys.exit(main())
