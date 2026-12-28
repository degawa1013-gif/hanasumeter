# SPDX-License-Identifier: MIT
"""Car files, and finding out what the numbers of a car mean. Python 3 only, no packages, nothing from the internet. The whole way, with what to say to the driver: NEWCAR.md

python3 hanadata.py car, and then
  (nothing)               the car files here, and which car the recordings belong to
  check FILE              is it a proper car file? The first thing that can't be right, with its line. The gadget and the gallery check the same
  take FILE               somebody else's file for this car: checks it and puts it into cars/, under an id of its own if there is one with this id, and with nothing in it called sure
  new ID "WORDS" KIND     a first file for a car nobody has written one for: cars/ID.car.tsv. ID: make-model-year in small letters (suzuki-spacia-2018);
                          KIND: petrol diesel hybrid plugin electric other. It holds the standard numbers and the computers this gadget knows to be harmless in that make
  add ID LIST.json [--year 2019]  candidates out of a public list, OBDb's (github.com/OBDb), into the car file ID: addresses, requests, names, scales, "probably" at most. LIST.json: fetched before, saved under
                          the name of its repository (Toyota-RAV4.json). Without --year the year in the ID counts. What the file knows already stays as it is
  study [--date D] [--all]  what the recorded numbers mean: a table of proposals with place, scale, grade and the reason. --all: also the weak hints
  write [NAME ...]        puts the proposals of the last study (or only these) into the car file. old=new: under another name
  prove [--date D]        does every name in the car file hold on this car, in these recordings (default: the newest day)? Raises and lowers the grades

Options: --car ID or FILE (default: the car of the newest recording), --dir FOLDER, --date (default: all days), --mass KG (electric cars only: weight on the car's papers plus everybody and everything in it; tells what the battery's current counts)

Grades: 2 sure: on this car place, width and scale gave the number itself, two different ones the driver read aloud, a switch they worked three times on and three times off, or an official number on two days.
1 probably (shown with ~): one test. 0 a guess (?). The program gives them, not whoever runs it, and only to names it has given itself: that a place goes like the coolant doesn't make "oil" right. What it compares with:
the numbers of the OBD standard; the gadget's own motion sensor and clock; a satellite receiver; numbers the driver read aloud and switches they worked (hana.car action test)."""
import argparse, bisect, datetime, json, math, operator, os, re, sys

FULL = 700                                                 # readings of one request that are looked at closely; more only cost time
NICE = sorted({m * 10.0 ** e for m in (1, 2, 5, 2.5) for e in range(-4, 3)} | {2.0 ** -e for e in range(0, 12)} | {100 / 255, 0.75, 1.25, 0.0625, 0.03, 0.3, 0.8, 0.4, 0.04} - {250.0, 500.0, 200.0})
KM = [1.0, 0.1, 0.01, 0.001, 10.0, 0.5, 1.609344, 0.1609344] + [2.0 ** -e for e in range(2, 11)]                 # steps of odometers and trip meters
ZEROS = {"°C": (0.0, -40.0, -50.0, -48.0, -30.0, -80.0, -100.0, -60.0), "%": (0.0, -100.0, -125.0), "°": (0.0, -64.0)}      # what is added, by unit. Speed, revs, volts and the like begin at 0
ROOM = {"odo": 300000, "range": 500}                       # km such a place must be able to hold. A shorter reading of it is right until it begins again at 0, in this car or in the next owner's


def dot(a, b): return sum(map(operator.mul, a, b))


def likeness(x, y):
    """Pearson's r"""
    n = len(x)
    if n < 12: return 0.0
    mx, my = sum(x) / n, sum(y) / n
    x, y = [v - mx for v in x], [v - my for v in y]
    q = dot(x, x) * dot(y, y)
    return dot(x, y) / math.sqrt(q) if q > 0 else 0.0


def trimmed(x, y):
    """likeness without the eighth that fits worst"""
    k, b, _ = line(x, y)
    off = [abs(w - k * v - b) for v, w in zip(x, y)]
    cut = sorted(off)[int(len(off) * 0.88)] if off else 0
    keep = [i for i, o in enumerate(off) if o <= cut]
    return likeness([x[i] for i in keep], [y[i] for i in keep])


def rise(x):
    """the longest way up in it"""
    low, most = math.inf, 0
    for v in x: low = min(low, v); most = max(most, v - low)
    return most


def line(x, y):
    """y = k x + b, without the tenth that fits worst (moments when one of the two had moved on): k, b, spread of the rest. Both sides may be a little off, so the ratio of the two ranges, not
    the least squares of one side, which would always come out too flat"""
    for turn in range(3):
        n = len(x)
        mx, my = sum(x) / n, sum(y) / n
        q = sum((v - mx) ** 2 for v in x)
        if not q: return 0.0, my, 0.0
        k = sum((v - mx) * (w - my) for v, w in zip(x, y))
        k = math.copysign(math.sqrt(sum((w - my) ** 2 for w in y) / q), k) if k else 0.0
        b = my - k * mx
        off = [abs(w - k * v - b) for v, w in zip(x, y)]
        if turn == 2 or n < 30: break
        cut = sorted(off)[int(n * 0.93)]
        keep = [i for i, o in enumerate(off) if o <= cut]
        x, y = [x[i] for i in keep], [y[i] for i in keep]
    return k, b, math.sqrt(sum(o * o for o in off) / n)


def fit(columns, y):
    """y as a sum of the columns, by least squares: factors and r2"""
    m, n = len(columns), len(y)
    A = [[dot(columns[i], columns[j]) for j in range(m)] + [dot(columns[i], y)] for i in range(m)]
    for i in range(m):
        p = max(range(i, m), key=lambda r: abs(A[r][i]))
        if abs(A[p][i]) < 1e-12: return None, 0.0
        A[i], A[p] = A[p], A[i]
        for r in range(m):
            if r != i:
                f = A[r][i] / A[i][i]
                A[r] = [a - f * b for a, b in zip(A[r], A[i])]
    w = [A[i][m] / A[i][i] for i in range(m)]
    my = sum(y) / n
    total = sum((v - my) ** 2 for v in y)
    left = sum((v - sum(w[i] * columns[i][j] for i in range(m))) ** 2 for j, v in enumerate(y))
    return w, 1 - left / total if total else 0.0


class Series:
    """one quantity over time. hold: a number is written down only when it has changed, so before a jump after a long silence the old value still held"""
    def __init__(self, name, unit, points, family=None, slow=False, hold=True, by=""):
        self.name, self.unit, self.family, self.slow, self.by = name, unit, family or name, slow, by      # by: "official", "odometer" (read aloud), or neither
        gaps = sorted(b[0] - a[0] for a, b in zip(points, points[1:]))
        step = max(1.0, gaps[len(gaps) // 4]) if gaps else 1.0
        self.t, self.v = [], []
        for t, v in points:
            if hold and self.t and t - self.t[-1] > 2.5 * step and v != self.v[-1] and t - step > self.t[-1]: self.t.append(t - step); self.v.append(self.v[-1])
            self.t.append(t); self.v.append(v)
        d = sorted({abs(b - a) for a, b in zip(self.v, self.v[1:]) if a != b})
        self.step = d[0] if d else 0.0                     # its smallest move
        self.range = max(self.v) - min(self.v) if self.v else 0.0
        self.seen = [a for a, b in zip([None] + self.v, self.v) if a != b]

    def at(self, times, gap, calm=None):
        """its value at these moments; None where nobody knows. calm: only where it hardly moved between two readings, or one of them was very near (share of its range)"""
        out, i, t, v, n = [], 0, self.t, self.v, len(self.t)
        most = calm * self.range if calm else math.inf
        for x in times:
            while i + 1 < n and t[i + 1] <= x: i += 1
            if x < t[0] or i + 1 >= n:
                out.append(v[i] if 0 <= x - t[i] < 2 or (self.slow and x >= t[0] and x - t[i] < 600) else None)
                continue
            d = t[i + 1] - t[i]
            f = (x - t[i]) / d
            jump, near = abs(v[i + 1] - v[i]), min(f, 1 - f)
            out.append(None if d > gap or jump * near > most or (calm and d * near > 0.8 and (jump > most / 2 or d > 4)) else v[i] + (v[i + 1] - v[i]) * f)
        return out


class Record:
    """all recordings of one car: rows[computer:request] = [(time, bytes)]"""
    def __init__(self, D, a, want=None):
        paths = D.files(a)
        starts = set(D.begins(paths).values())
        self.rows, self.trips, self.motion, self.sat, self.tests, self.length = {}, [], [], [], [], {}
        for t, trip, k, d in D.rows(paths, want):
            if not self.trips or self.trips[-1][0] != trip: self.trips.append([trip, t, t])
            self.trips[-1][2] = t
            if k[:7] == "GADGET:":
                w = k[7:]
                if w == "motion" and len(d) >= 14: self.motion.append((t - 0.5, [int.from_bytes(d[i:i + 2], "big", signed=True) for i in range(0, 14, 2)]))
                elif w == "gps" and len(d) >= 16 and d[10:12] != b"\xff\xff": self.sat.append((t, int.from_bytes(d[10:12], "big") / 10))
                elif w == "said": self.tests.append([t, re.sub(r"(?<=\d)(?<!\b0)[., ](?=\d{3}(?!\d))", "", d.decode("utf-8", "replace")), None, 0])      # 48,210 km is 48210 km
                elif w == "done" and self.tests:
                    for x in self.tests:
                        if x[2] is None and t - x[0] < 120: x[2], x[3] = t, int.from_bytes(d[:2], "big")      # not that of the next day, when the car was switched off too soon
                continue
            r = self.rows.setdefault(k, [])
            if t in starts and r and r[-1][0] >= self.trips[-1][1]: continue      # every file begins with everything known: when that was read, nobody wrote down. In the first one of a trip it has just been read
            if r and len(d) != len(r[-1][1]): self.length[k] = self.length.get(k, 0) + 1
            r.append((t, d))
        self.days = sorted({datetime.datetime.fromtimestamp(x[1], D.zone(x[1])).strftime("%Y-%m-%d") for x in self.trips})
        self.parked = [(x[0] - 1, (x[2] or x[0] + 10)) for x in self.tests]

    def trip_of(self, t):
        i = bisect.bisect_right([x[1] for x in self.trips], t) - 1
        return max(0, i)


def places(rows):
    """every way to read a number out of these answers: (byte, type, values). Bytes that never move are left out"""
    n = min(len(d) for _, d in rows)
    seen = [len({d[p] for _, d in rows}) for p in range(n)]
    for p in range(n):
        if seen[p] > 3: yield p, "u8", [d[p] for _, d in rows]
        if p + 1 < n and seen[p + 1] > 3 and seen[p] > 1:
            x = [d[p] << 8 | d[p + 1] for _, d in rows]
            yield (p, "s16", [v - 65536 if v > 32767 else v for v in x]) if signed(x) else (p, "u16", x)
        if p + 1 < n and seen[p] > 3 and seen[p + 1] > 1:
            x = [d[p + 1] << 8 | d[p] for _, d in rows]
            yield (p, "s16l", [v - 65536 if v > 32767 else v for v in x]) if signed(x) else (p, "u16l", x)
        for w, kind in ((3, "u24"), (4, "u32")):
            if p + w > n or seen[p + w - 1] < 3 or seen[p + w - 2] < 2: continue
            x = [int.from_bytes(d[p:p + w], "big") for _, d in rows]
            if w == 4 and signed([v >> 16 for v in x]): yield p, "s32", [v - (1 << 32) if v >> 31 else v for v in x]
            elif seen[p] > 1 or w == 3 or p + 3 < n: yield p, kind, x
        if p + 4 <= n and seen[p] > 2 and seen[p + 1] > 1: yield p, "u32l", [int.from_bytes(d[p:p + 4], "little") for _, d in rows]


def signed(x):
    """does this 16-bit number go below zero? Then it jumps from one end to the other"""
    high = sum(v > 49152 for v in x)
    return high > 0 and high + sum(v < 16384 for v in x) > len(x) * 0.97


def width(kind): return {"u8": 1, "s8": 1, "u7": 1, "therm": 3}.get(kind) or (1 if kind[:3] in ("bit", "not") else int(kind[1:].rstrip("l")) // 8)


def tidy(k, b, x, y, spread, slow, unit="", step=1.0):
    """a clean factor and offset that fit as well as the measured ones, if there are any: (k, b, clean?)"""
    n, my = len(x), sum(y) / len(y)
    noise = spread ** 2 / (sum((v - my) ** 2 for v in y) / n or 1e-9)                          # 1 - r2
    loose = 0.05 if slow else min(0.03, max(0.006, 1.5 * noise))                               # slow ones have to agree in value anyway
    best = None
    for f in NICE:
        far = abs(abs(k) / f - 1)
        if far > loose: continue
        f = math.copysign(f, k)
        mid = (sum(y) - f * sum(x)) / n                    # the offset that goes with this factor
        room = max(0.6 * abs(f), 0.6 * step, spread * 0.5, 0.01 * (max(y) - min(y)))      # the reference itself may be cut off to whole units, and one of the two is always read a moment later
        for z in ZEROS.get(unit, (0.0,)):
            if abs(mid - z) <= room and (best is None or (far, abs(z)) < best[0]): best = ((far, abs(z)), f, z)
    return (best[1], best[2], True) if best else (k, b, False)


class Study:
    def __init__(self, D, car, rec, mass=None, proven=()):
        """proven: names of the file that have been found right on this car. Only they are something to compare with, and the official numbers, as the standard has them, whatever this file makes of them"""
        self.D, self.car, self.rec, self.found, self.notes = D, car, rec, [], []
        self.mass = (mass or car.consts.get("mass") or 0) * (car.kind == "electric")
        if mass and not self.mass: self.notes.append("--mass is of no use here: in a car with an engine nobody knows which part of the work the battery does")
        self.names = {e["tx"]: e["name"].title() for e in car.ecus}
        self.refs, self.taken, self.before, self.watt = {}, {}, {}, {}
        self.known = {(s[1], s[2], s[3]): s for s in car.sigs if s[1] != "GADGET"}
        self.silent = {s[0] for s in car.sigs if s[2][:2] == "01" and D.key(s) not in rec.rows}      # official numbers this car doesn't give: their names are free for what is found
        for s in official(D, car) + [s for s in car.sigs if s[0] in proven and s[11] == 2 and s[2][:2] != "01"]:
            if s[1] == "GADGET" or s[8] > 1 or s[4][:3] in ("bit", "not", "tur"): continue
            pts = [(t, v) for t, d in rec.rows.get(D.key(s), ()) if (v := D.value(s, d)) is not None]
            if len({v for _, v in pts}) > 2: self.add_ref(s[0], s[7], pts, "official" if s[2][:2] == "01" else "")
        self.all = {k: r for k, r in rec.rows.items() if k.split(":")[1][:2] != "01" and len(r) > 1}

    def add_ref(self, name, unit, pts, by=""):
        change = sum(a[1] != b[1] for a, b in zip(pts, pts[1:]))
        up = all(b[1] >= a[1] - 1e-9 for a, b in zip(pts, pts[1:]) if self.rec.trip_of(a[0]) == self.rec.trip_of(b[0]))
        hours = max(0.05, sum(x[2] - x[1] for x in self.rec.trips) / 3600)
        slow = up or change / hours < 260 and unit in ("°C", "%", "V", "km", "s", "min", "kPa", "")
        if name == "speed":                                # a car that stands says 0 once, and nothing until it has started
            q = []
            for t, v in pts:
                if q and q[-1][1] == 0 and v > 0 and t - q[-1][0] > 3: q.append((t - min(3.0, max(1.0, v / 6)), 0.0))
                q.append((t, v))
            pts = q
        self.refs[name] = Series(name, unit, pts, slow=slow, hold=slow, by=by)  # a quiet number is looked at more and more rarely: nobody knows when a quick one began to move
        self.refs[name].counts = up and change > 3

    # ---- 1. the speed, for cars that don't tell it by the standard ----

    def speed_from_motion(self):
        """the gadget feels every start and every stop. The number whose changes go with that is a speed, and how strongly tells its scale. Drives in town tell most: on a motorway the slopes are felt
        more than the changes of speed"""
        seen = {}
        for name, t0, t1 in self.rec.trips:
            m = [x for x in self.rec.motion if t0 <= x[0] <= t1]
            if len(m) < 240: continue
            t, g = [x[0] for x in m], [sum(x[1][a] for x in m) / len(m) for a in range(3)]
            sums, whole = [[0.0], [0.0], [0.0]], [0]         # pushes added up; whole: which unbroken stretch this is
            for i in range(1, len(m)):
                d = t[i] - t[i - 1]
                whole.append(whole[-1] + (d >= 3))
                for a in range(3): sums[a].append(sums[a][-1] + (((m[i][1][a] + m[i - 1][1][a]) / 2 - g[a]) / 8192 * d if d < 3 else 0.0))

            def felt(x):
                i = bisect.bisect_right(t, x) - 1
                if i < 0 or i + 1 >= len(t) or whole[i] != whole[i + 1]: return None
                f = (x - t[i]) / (t[i + 1] - t[i])
                return whole[i], [sums[a][i] + f * (sums[a][i + 1] - sums[a][i]) for a in range(3)]
            for k, rows in self.all.items():
                rows = [r for r in rows if t0 <= r[0] <= t1 and len(r[1]) == len(rows[-1][1])]
                if len(rows) < 60: continue
                at, F, use, A, j = [r[0] for r in rows], [felt(r[0]) for r in rows], [], [], 0
                for i in range(len(rows)):                 # over five seconds and more: over shorter ones a tenth of a second between the two clocks spoils the scale
                    while j < len(rows) and at[j] - at[i] < 5: j += 1
                    if j < len(rows) and at[j] - at[i] < 12 and F[i] and F[j] and F[i][0] == F[j][0]: use.append((i, j)); A.append([(q - p) / (at[j] - at[i]) for p, q in zip(F[i][1], F[j][1])])
                if len(use) < 50: continue
                step = max(1, len(use) // 400)
                use, A = use[::step], A[::step]
                mean = [sum(v[a] for v in A) / len(A) for a in range(3)]
                A = [[v[a] - mean[a] for a in range(3)] for v in A]
                for p, kind, x in places(rows):
                    dx = [(x[j] - x[i]) / (at[j] - at[i]) for i, j in use]
                    drift = sum(dx) / len(dx)
                    dx = [v - drift for v in dx]
                    q = dot(dx, dx)
                    if not q or min(x) < 0: continue
                    b = [dot([v[a] for v in A], dx) / q for a in range(3)]
                    size = math.sqrt(dot(b, b))
                    if not size: continue
                    r = likeness([dot(v, b) / size for v in A], dx)
                    if r > 0.4: seen.setdefault((k, p, kind), []).append((len(use) * r * r / (1.0001 - r * r), r, size * self.D.G * 3.6))
        out = []
        for (k, p, kind), l in seen.items():
            w = sum(q[0] for q in l)
            out.append((w, max(q[1] for q in l), math.exp(sum(q[0] * math.log(q[2]) for q in l) / w), k, p, kind))
        if not out: return
        out.sort(reverse=True)
        good, road = [], self.road_said()
        for w, r, f, k, p, kind in out:
            if w < out[0][0] * 0.3 or r < 0.4: continue
            rows = [q for q in self.all[k] if len(q[1]) == len(self.all[k][-1][1])]
            x = next((q[2] for q in places(rows) if q[0] == p and q[1] == kind), None)
            if x is None or min(x) != 0: continue          # a car that stands has the speed 0
            far = 0
            for t0, t1, km in road:                        # the odometer, read aloud before and after a drive, tells the scale better
                way = sum((b + c) / 2 * (s[0] - q[0] if b else min(3.0, s[0] - q[0])) for q, s, b, c in zip(rows, rows[1:], x, x[1:]) if t0 <= q[0] <= t1 and s[0] - q[0] < 300) / 3600      # an unchanged 0 isn't written down: it has just started
                if way and 0.75 < km / way / f < 1.33: f, far = km / way, km; break      # otherwise the car was driven without the gadget, too
            if not far and (w < out[0][0] * 0.6 or r < 0.8): continue
            near = min(NICE, key=lambda n: abs(f / n - 1))
            if 25 < max(x) * f < 230 and abs(f / near - 1) < 0.05: good.append((width(kind) < 2, round(abs(f / near - 1) / 0.02), -w, k, p, kind, near, f, r, x, rows, far))
        if not good:
            w, r, f, k, p, kind = out[0]
            self.notes.append(f"the motion sensor finds something that goes with the car's speed at {k} byte {p} ({r:.2f} of 1, about {f:.3g} km/h each), but it isn't clear which number is the speed itself. A drive in town with many stops, or a satellite receiver, would settle it")
            return
        upper = lambda g: (g[3], g[4] + (g[5][-1] == "l")) if width(g[5]) == 2 else None
        good = sorted((g for g in good if not any(upper(g) and upper(o) == upper(g) and o[2] < g[2] for o in good)), key=lambda g: g[:3])      # with the wrong lower byte the scale looks the same
        _, _, _, k, p, kind, near, f, r, x, rows, far = good[0]
        by = "odometer" if far >= 50 and abs(f / near - 1) < 0.02 else ""      # read in whole kilometres: a short drive doesn't tell a speed from a wheel that turns about as fast
        self.add(k, p, kind, near, 0.0, "speed", "km/h", 1, f"moves exactly when the gadget's motion sensor feels the car speed up or brake ({r:.2f} of 1), and is 0 when it stands; measured scale {f:.4g}{' by the odometer' if far else ''}, so {near:g}", "speed", scale=2, by=by)
        self.add_ref("speed", "km/h", [(t_, v * near) for (t_, _), v in zip(rows, x)], by)

    def road_said(self):
        """[(from, to, kilometres)] between any two readings of the odometer, if they are ten kilometres or more apart; the longest way first"""
        km = [(done or t, float(m[1].replace(",", ".")) * (1.609344 if m[2] else 1)) for t, text, done, _ in self.rec.tests if (m := re.match(r"\s*(?:odo\w*|mileage|オド\w*|(?:総走行|走行距離)\w*)\s*=\s*(\d+(?:[.,]\d)?)\s*(mi)?", text, re.I))]
        return sorted(((s, t, b - a) for i, (s, a) in enumerate(km) for t, b in km[i + 1:] if b - a >= 10), key=lambda q: -q[2])

    # ---- 2. copies ----

    def sample(self, rows):
        rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
        return rows if len(rows) <= FULL else [rows[i * len(rows) // FULL] for i in range(FULL)]

    def copies(self, refs, least=0.98, note=""):
        """which numbers move exactly like one of these?"""
        self.stage()
        for k, rows in self.all.items():
            rows = self.sample(rows)
            if len(rows) < 25: continue
            T = [t for t, _ in rows]
            now = {}
            for r in refs:
                y = r.at(T, 900 if r.slow else 14, None if r.slow else 0.015)
                ok = [i for i, v in enumerate(y) if v is not None]
                if len(ok) > 40 and len({round(y[i], 6) for i in ok}) > 5: now[r.name] = (r, ok, [y[i] for i in ok])
            if not now: continue
            best = {}
            for p, kind, x in places(rows):
                if self.free(k, p, kind) and (c := self.compare(k, p, kind, x, T, now, least, note)):
                    top = p + (kind[-1] == "l") if width(kind) == 2 else (p, kind)      # of two readings with the same upper byte one has a foreign lower byte. It fits worse, but its scale may look clean by chance
                    if top not in best or c[0] < best[top][0]: best[top] = c
            for _, place, more in best.values(): self.add(*place, **more)

    def belongs(self, x, times):
        """does the last byte belong to this slow number? Then it grows until the byte above it takes a step, and the whole goes in smaller steps than that byte alone. A foreign one makes them larger"""
        trip = [self.rec.trip_of(t) for t in times]        # what happened between two drives, nobody has seen
        whole, above = (sum((b - a) ** 2 for a, b, s, t in zip(q, q[1:], trip, trip[1:]) if s == t) for q in (x, [v >> 8 for v in x]))
        return not above or whole < 0.95 * 65536 * above

    def stage(self): self.before = {k: list(v) for k, v in self.taken.items()}

    def free(self, k, p, kind):
        """had this place an explanation before this step began? Within one step the better one wins (add)"""
        return not any(q < p + width(kind) and p < q + w and g for q, w, g in self.before.get(k, ()))

    def compare(self, k, p, kind, x, T, now, least, note):
        """the reference that this place follows, if there is one: (how far they are apart, what there is to add)"""
        best = []
        for r, ok, y in now.values():
            step = max(1, len(ok) // 100)
            if abs(likeness([x[i] for i in ok[::step]], y[::step])) < 0.85: continue
            z = [x[i] for i in ok]
            most = max(set(y), key=y.count)
            if not r.slow and y.count(most) > len(y) * 0.2:                                      # an engine that stands still for long is 0 in everything. The rest has to fit, too
                other = [i for i, v in enumerate(y) if v != most]
                if len(other) < 30 or abs(trimmed([z[i] for i in other], [y[i] for i in other])) < least - 0.05: continue
            K, B, spread = line(z, y)
            if not K: continue
            f, b, clean = tidy(K, B, z, y, spread, r.slow, r.unit, r.step)
            if width(kind) > 2 and abs(f) < r.step / 60: continue                                # a byte too many: finer than anybody could check
            off = [abs(w - f * v - b) for v, w in zip(z, y)]
            order = sorted(off)
            worst, cut = order[int(len(z) * 0.95)], order[int(len(z) * 0.92)]
            keep = [i for i, o in enumerate(off) if o <= cut]                                    # the twelfth that fits worst: one of the two had moved on between the readings
            half = len(keep) // 2
            z_, y_ = [z[i] for i in keep], [y[i] for i in keep]
            r1, r2 = likeness(z_[:half], y_[:half]), likeness(z_[half:], y_[half:])
            grain = max(abs(f), r.step, 1e-9)
            span = max(y) - min(y)
            if r.slow:                                     # two things that both grow slowly look alike. A copy must agree in value, everywhere
                good = clean and worst <= 1.3 * grain and span >= 6 * grain and len(set(z)) > 5 and abs(f) <= 3 * r.step and (width(kind) == 1 or self.belongs(x, T))
            else: good = min(abs(r1), abs(r2)) >= least and r1 * r2 > 0 and len(set(z)) > 7
            if good: best.append((not clean, max(order[len(order) * 2 // 3], r.step / 4) / span, r, f, b, clean, abs(r1), abs(r2), len(ok), worst, worst <= max(0.04 * span, 1.5 * grain)))
        if not best: return None
        low = min(b[1] for b in best)
        best = sorted((b for b in best if b[1] <= low * 1.6 + 0.002), key=lambda b: (b[0], b[1]))
        _, score, r, f, b, clean, r1, r2, n, worst, near = best[0]
        why = f"moves exactly like {r.name}" + (f", never more than {worst:.2g} {r.unit} apart" if r.slow else f": {r1:.3f} and {r2:.3f} in the two halves") + f", {n} readings{note}"
        others = [o[2].name for o in best[1:] if o[2].family != r.family]
        if others: why += "; also like " + ", ".join(others[:2])
        if clean: what = f, b, r.name, r.unit, 1, why + f"; factor {f:g}" + (f", offset {b:g}" if b else ""), r.family
        elif r.name == "speed" and abs(b) < 1.5:
            what = 1.0, 0.0, "speedLike", "", 1, f"goes with the speed: {1 / f:.4g} for each km/h ({r1:.3f} and {r2:.3f}, {n} readings). A wheel, a shaft or a motor that turns with the car, or a speed on a scale of its own", "turns"
        else: what = float(f"{f:.4g}"), float(f"{b:.3g}"), r.name, r.unit, 1 if r.family == "gearRatio" and min(r1, r2) > 0.98 else 0, why + f"; the factor {f:.4g} isn't a clean number, so what it really counts is open", r.family
        return low, (k, p, kind, *what), dict(score=score, n=n, scale=2 if clean else int(what[2] == "speedLike"), by=r.by if clean and near else "")

    # ---- the list of findings ----

    def add(self, k, p, kind, f, b, name, unit, sure, why, family, score=0.0, n=0, count=1, step=0, gears=None, scale=0, seen="", by=""):
        """seen: what stood there. It is shown in the table but never written into a car file, because an odometer belongs to one car. scale: 2 if factor and offset are known, too; by: see Series"""
        x = dict(at=k, byte=p, type=kind, factor=f, offset=b, name=name, what=name, unit=unit, sure=sure, why=why, family=family, score=score, n=n, count=count, step=step, gears=gears, scale=scale, seen=seen, by=by)
        w = width(kind)
        if count == 1 and kind[:3] not in ("bit", "not"):  # of two readings of the same bytes the one that fits better; when both fit, the shorter one
            for o in [o for o in self.found if o["at"] == k and o["count"] == 1 and o["type"][:3] not in ("bit", "not") and o["byte"] < p + w and p < o["byte"] + width(o["type"])]:
                if (sure, scale) != (o["sure"], o["scale"]): better = (sure, scale) > (o["sure"], o["scale"])
                elif score < o["score"] * 0.87: better = True
                elif score > o["score"] * 1.15: better = False
                else: better = w < width(o["type"])
                if not better: return
                self.drop(o)
        self.found.append(x)
        self.taken.setdefault(k, []).append((p, w * max(1, count), sure))

    def drop(self, o):
        self.found.remove(o)
        t = self.taken[o["at"]]
        t.remove(next(q for q in t if q[0] == o["byte"] and q[1] == width(o["type"]) * max(1, o["count"])))

    # ---- 3. what follows from the speed ----

    def derived(self):
        v = self.refs.get("speed")
        if not v: return []
        out, t0, t1 = [], v.t[0], v.t[-1]
        # distance: counters of kilometres
        d, pts, i = 0.0, [(v.t[0], 0.0)], 0
        for a, b, x, y in zip(v.t, v.t[1:], v.v, v.v[1:]):
            d += (x + y) / 2 * (b - a) / 3600 if b - a < 120 else 0.0
            if b - pts[-1][0] >= 5: pts.append((b, d))
        self.way_km = Series("distance", "km", pts, hold=False)
        grid = [t for t in (t0 + i for i in range(int(t1 - t0)))]
        s = v.at(grid, 14)
        ac = [None] * len(grid)
        for i in range(2, len(grid) - 2):
            if s[i - 2] is not None and s[i + 2] is not None: ac[i] = (s[i + 2] - s[i - 2]) / 3.6 / 4
        self.grid, self.kmh, self.acc = grid, s, ac
        self.accel = Series("acceleration", "m/s²", [(t, a) for t, a in zip(grid, ac) if a is not None], hold=False)
        rpm = self.refs.get("rpm")
        if rpm:
            e = rpm.at(grid, 14)
            pts = [(t, a / b) for t, a, b in zip(grid, e, s) if a and b and b > 12]
            if len(pts) > 200: out.append(Series("gearRatio", "rpm for each km/h", pts, hold=False))
        return out

    def counters(self):
        """numbers that only rise: distance, seconds, and the car's clock"""
        way = getattr(self, "way_km", None)
        for k, rows in self.all.items():
            rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
            if len(rows) < 6: continue
            T = [t for t, _ in rows]
            trip = [self.rec.trip_of(t) for t in T]
            n = min(len(d) for _, d in rows)
            d_ = way.at(T, 300) if way else None
            local = [datetime.datetime.fromtimestamp(t, self.D.zone(t)) for t in T]
            for p in range(n - 1):                         # hours and minutes in two bytes
                for name, read in (("clock", lambda d: (d[p], d[p + 1])), ("clock, digits as in decimal", lambda d: ((d[p] >> 4) * 10 + (d[p] & 15), (d[p + 1] >> 4) * 10 + (d[p + 1] & 15)))):
                    hm = [read(d) for _, d in rows]
                    if len({m for _, m in hm}) < 5 or any(h > 23 or m > 59 for h, m in hm): continue
                    off = {((h * 60 + m) - (x.hour * 60 + x.minute) + 720) % 1440 - 720 for (h, m), x in zip(hm, local)}
                    if max(off) - min(off) <= 1 and abs(min(off)) < 120 and self.free(k, p, "u16"):
                        self.add(k, p, "u8", 1.0, 0.0, "clockHour", "h", 1, f"the car's clock: hours here, minutes in the next byte, {min(off):+d} minutes against the gadget's", "clock")
                        self.add(k, p + 1, "u8", 1.0, 0.0, "clockMinute", "min", 1, "the car's clock, minutes", "clock")
            for p, kind, x in places(rows):
                if kind == "u8" or kind[0] == "s" or not self.free(k, p, kind): continue
                same = [(a, b) for a, b in zip(range(len(x)), range(1, len(x))) if trip[a] == trip[b]]
                if not same or any(x[b] < x[a] for a, b in same) or sum(x[b] > x[a] for a, b in same) < 5: continue
                if d_:                                     # rises with the road?
                    ok = [i for i, v in enumerate(d_) if v is not None]
                    if len(ok) > 5 and d_[ok[-1]] - d_[ok[0]] > 3:
                        z, y = [x[i] for i in ok], [d_[i] for i in ok]
                        K, B, spread = line(z, y)
                        near = min(KM, key=lambda f: abs(K / f - 1)) if K > 0 else 1
                        # the whole kilometre that is shown may be up to one behind
                        if K > 0 and abs(K / near - 1) < 0.04 and spread < max(0.7 * near, 0.02 * (y[-1] - y[0])) + 0.05 and likeness(z, y) > 0.995:
                            value = x[-1] * near
                            self.add(k, p, kind, near, 0.0, "kmCounter" if value > 900 else "trip", "km", 1, f"rises with the distance driven, {near:g} km a step", "distance", score=spread / max(1.0, y[-1]), seen=f"{x[ok[-1]] - x[ok[0]]} steps on {y[-1] - y[0]:.1f} km, now {value:g}")
                            continue
                per = [((x[b] - x[a]), (T[b] - T[a])) for a, b in same if T[b] > T[a]]
                rate = sum(a for a, _ in per) / sum(b for _, b in per)
                near = min((1.0, 10.0, 0.1, 100.0, 1 / 60, 2.0, 0.5), key=lambda f: abs(rate / f - 1))
                first = {}
                off = [x[i] - near * (T[i] - T[first.setdefault(trip[i], i)]) - x[first[trip[i]]] for i in range(len(x))]
                if abs(rate / near - 1) < 0.02 and max(map(abs, off)) < (max(3.0, 3 * near) if near > 0.4 else 1.3): self.add(k, p, kind, round(1 / near, 6), 0.0, "runSeconds", "s", 1, f"counts {near:g} a second, all the time", "time", seen=f"now {x[-1] / near:.0f} s")

    def turns_and_power(self):
        """what the motor has to do: more when the car speeds up, climbs or goes fast"""
        if not getattr(self, "grid", None): return
        v, a = Series("v", "", [(t, s) for t, s in zip(self.grid, self.kmh) if s is not None], hold=False), self.accel
        if len(a.t) < 100: return
        for k, rows in self.all.items():
            rows = self.sample(rows)
            if len(rows) < 80: continue
            T = [t for t, _ in rows]
            V, A = v.at(T, 14), a.at(T, 14)
            ok = [i for i in range(len(T)) if V[i] is not None and A[i] is not None and V[i] > 3]
            if len(ok) < 60: continue
            m = [V[i] / 3.6 for i in ok]
            force = [[A[i] for i in ok], [1.0] * len(ok), [s * s for s in m]]
            power = [[A[i] * s for i, s in zip(ok, m)], [1.0] * len(ok), m, [s ** 3 for s in m]]
            half = len(ok) // 2
            for p, kind, x in places(rows):
                if not self.free(k, p, kind): continue
                y = [x[i] for i in ok]
                if len(set(y)) < 12: continue
                done = []
                for what, cols in (("force", force), ("power", power)):
                    w, r2 = fit(cols, y)
                    if r2 < 0.6 or r2 - fit(cols[1:], y)[1] < 0.2: continue                          # speeding up has to matter: a slowed-down speed is no force
                    r1, r3 = fit([c[:half] for c in cols], y[:half])[1], fit([c[half:] for c in cols], y[half:])[1]
                    if min(r1, r3) > 0.55 and w[0]: done.append((r2, what, w, r1, r3))
                if not done: continue
                r2, what, w, r1, r3 = max(done, key=lambda d: d[0])
                self.guess_load(k, p, kind, x, what, w, r2, r1, r3, len(ok), T)

    def weigh(self, c):
        """how many watts one step of this number is, by the weight of the car"""
        if not self.mass or not getattr(self, "grid", None): return 0
        rows = self.sample(self.all[c["at"]])
        x, T = next(q[2] for q in places(rows) if q[0] == c["byte"] and q[1] == c["type"]), [t for t, _ in rows]
        v = Series("v", "", [(t, s) for t, s in zip(self.grid, self.kmh) if s is not None], hold=False)
        V, A = v.at(T, 14), self.accel.at(T, 14)
        ok = [i for i in range(len(T)) if V[i] is not None and A[i] is not None and V[i] > 3]
        if len(ok) < 60: return 0
        m = [V[i] / 3.6 for i in ok]
        w, r2 = fit([[A[i] * s for i, s in zip(ok, m)], [1.0] * len(ok), m, [s ** 3 for s in m]], [x[i] for i in ok])
        return self.mass * 1.05 / w[0] if w and w[0] and r2 > 0.5 else 0

    def guess_load(self, k, p, kind, x, what, w, r2, r1, r3, n, T):
        both = min(x) < 0 or kind[0] == "s"
        electric = self.car.kind in ("electric", "plugin", "hybrid")
        text = f"explained to {r2:.0%} by what it takes to move the car ({r1:.0%} and {r3:.0%} in the two halves, {n} readings)"
        if what == "force":
            name = "torque" if both else "load"
            self.add(k, p, kind, 1.0, 0.0, name + "Raw", "", 0, f"goes with the force at the wheels, {text}" + (", also below zero: a motor's torque" if both else "") + ". Raw number: the scale isn't known", "force", score=1 - r2, n=n)
        else:
            per_watt = 0.0
            if self.mass and electric and w[0]: per_watt = self.mass * 1.05 / w[0]                   # w[0]: raw units for each (m/s2 x m/s) = watts / mass
            f = 1.0
            why = f"goes with the power that moves the car, {text}"
            self.add(k, p, kind, f, 0.0, "powerRaw", "", 0, why + ". Raw number: current or power of the drive battery" if both and electric else why + ". Raw number", "power", score=1 - r2, n=n)
            self.watt[k, p] = per_watt

    # ---- 4. a battery ----

    def battery(self):
        """a row of nearly equal numbers: the cells. A voltage that sags with the current. Both together tell the scale"""
        for k, rows in self.all.items():
            n = min(len(d) for _, d in rows)
            if n < 16: continue
            rows_of = []
            for size, order in ((2, "big"), (2, "little"), (1, "big")):
                for shift in range(size):
                    best = self.run_of_cells(rows[-1][1], size, order, shift)
                    if not best: continue
                    first, count, mid = best
                    moved = [[int.from_bytes(d[first + i * size:first + (i + 1) * size], order) for i in range(count)] for _, d in rows if len(d) >= first + count * size]
                    if len({tuple(c) for c in moved}) < 2: continue
                    f = next((f for f in (0.001, 0.0001, 0.005, 0.02, 0.01) if 2.4 < mid * f < 4.4), None)
                    if not f or not self.free(k, first, "u16"): continue
                    rows_of.append((max(max(c) - min(c) for c in moved) * f, first, count, size, order, mid, f))
            rows_of = [q for q in rows_of if q[0] < 0.6 and q[5] != 256 ** q[3] - 1]              # a row of ff means "nothing"
            if not rows_of: continue
            spread, first, count, size, order, mid, f = min(rows_of)      # read with the wrong foot forward they are much further apart
            self.add(k, first, ("u16" if order == "big" else "u16l") if size == 2 else "u8", f, 0.0, "cellVolts", "V", 1, f"{count} numbers in a row, all nearly the same ({mid * f:.3f} V, at most {spread:.3f} V apart) and moving together: the cells of the drive battery", "cells", count=count, step=size)
            self.sum_check(k, [(t, sum(int.from_bytes(d[first + i * size:first + (i + 1) * size], order) for i in range(count)) * f) for t, d in rows if len(d) >= first + count * size], count)

    @staticmethod
    def run_of_cells(d, size, order, shift):
        v = [int.from_bytes(d[i:i + size], order) for i in range(shift, len(d) - size + 1, size)]
        best = None
        for i in range(len(v)):
            if v[i] < (1200 if size == 2 else 110) or (best and i < best[0] + best[1]): continue
            j = i
            while j < len(v) and abs(v[j] - v[i]) < v[i] * 0.04: j += 1
            if j - i >= 8 and (not best or j - i > best[1]): best = (i, j - i, sorted(v[i:j])[(j - i) // 2])
        return (shift + best[0] * size, best[1], best[2]) if best else None

    def sum_check(self, cells, pts, count):
        s = Series("sum of the cells", "V", pts, hold=False)
        for k, rows in self.all.items():
            rows = self.sample(rows)
            T = [t for t, _ in rows]
            for calm in (0.03, None):                      # the voltage sags with every push of the pedal: better a few calm moments
                y = s.at(T, 60, calm)
                ok = [i for i, v in enumerate(y) if v is not None]
                if len(ok) >= 20: break
            if len(ok) < 8: continue
            for p, kind, x in places(rows):
                if width(kind) != 2 or not self.free(k, p, kind) or k == cells: continue
                mid = sorted(x[i] for i in ok)[len(ok) // 2]
                want = sorted(y[i] for i in ok)[len(ok) // 2]
                for m in (1, 2, 0.5):                      # some lists hold every second cell, some every cell of two halves
                    f = min((0.1, 0.01, 0.5, 0.25, 0.05, 1 / 16, 1 / 32, 1 / 64, 0.02, 0.125, 0.001, 1.0, 2.0), key=lambda f: abs(mid * f / (want * m) - 1))
                    if abs(mid * f / (want * m) - 1) > 0.012: continue
                    off = sorted(abs(x[i] * f - y[i] * m) for i in ok)
                    if off[int(len(ok) * 0.8)] < 0.012 * want * m: self.add(k, p, kind, f, 0.0, "volts", "V", 1, f"equals the sum of the {count} cells" + ("" if m == 1 else f" times {m:g}") + f", within {off[int(len(ok) * 0.8)]:.1f} V, {len(ok)} readings", "volts", score=off[len(ok) // 3] / want, n=len(ok), scale=2)
                    break

    def sag(self):
        """the drive battery's voltage falls when current is drawn; volts times amps is the power that moves the car"""
        currents = [f for f in self.found if f["family"] == "power" and f["type"][0] == "s"]
        volts = [f for f in self.found if f["family"] == "volts"]
        for c in currents[:4]:
            s = [x for x in places(self.all[c["at"]]) if x[0] == c["byte"] and x[1] == c["type"]]
            if not s: continue
            i = Series("i", "", [(t, v) for (t, _), v in zip(self.all[c["at"]], s[0][2])])
            for k, rows in self.all.items():
                rows = self.sample(rows)
                T = [t for t, _ in rows]
                y = i.at(T, 14)
                ok = [n for n, v in enumerate(y) if v is not None]
                if len(ok) < 80: continue
                fits = []
                for p, kind, x in places(rows):
                    if width(kind) != 2 or not self.free(k, p, kind): continue
                    z = [x[n] for n in ok]
                    if min(z) <= 0 or max(z) > 1.5 * min(z) or len(set(z)) < 6: continue
                    # take the slow part (the charge) away: compare changes
                    dz, dy = [b - a for a, b in zip(z, z[1:])], [y[b] - y[a] for a, b in zip(ok, ok[1:])]
                    r = likeness(dz, dy)
                    if abs(r) < 0.75: continue
                    fits.append((p, kind, r, [f for f in (0.1, 0.5, 0.01, 0.25, 0.125, 1 / 64, 0.05, 0.02, 1.0) if 90 < sorted(z)[len(z) // 2] * f < 460], self.belongs(z, [T[n] for n in ok])))
                for p, kind, r, fs, whole in fits:         # read a byte too early or too late it sags, too, and may have a scale that seems to be the only one
                    only = len(fs) == 1 and whole
                    self.add(k, p, kind, fs[0] if fs else 1.0, 0.0, "volts", "V", int(only), f"sags when {c['at']} byte {c['byte']} rises ({r:+.2f}), as the voltage of a drive battery does; the scale {'is the only one' if only else 'is one'} that gives between 90 and 460 V", "volts", score=1 - abs(r), n=len(ok), scale=2 if only else int(whole))
        volts = sorted((f for f in self.found if f["family"] == "volts" and f["scale"]), key=lambda f: (-f["sure"], f["score"]))
        for c in currents:                                 # by the weight of the car one step of the current is so many watts. Divided by a voltage that such a car can have, that has to be a clean number of amperes
            w, done = self.watt.get((c["at"], c["byte"])) or self.weigh(c), False
            for f in volts if w else ():
                x = next(x for p, kind, x in places(self.all[f["at"]]) if (p, kind) == (f["byte"], f["type"]))
                raw = sum(x) / len(x)
                for v in (f["factor"],) if f["sure"] else (v for v in (0.1, 0.5, 0.01, 0.25, 0.05, 0.02, 1.0) if 250 < raw * v < 900):
                    amps = abs(w) / raw / v
                    near = min((0.01, 0.02, 0.05, 0.1, 0.2, 0.25, 0.5, 1.0), key=lambda q: abs(math.log(amps / q)))
                    if done or abs(math.log(amps / near)) > 0.16: continue
                    why, done = f"; by the car's weight one step is about {abs(w):.3g} W: with {raw * v:.0f} V that is {amps:.3g} A, so {near:g}", True
                    c.update(name="battAmps", what="battAmps", unit="A", scale=2, factor=math.copysign(near, w), family="amps", why=c["why"] + why)
                    if not f["sure"]: f.update(factor=v, sure=c["sure"], scale=2, why=f["why"] + why)

    def motor(self):
        """torque times speed is power, and power is what the battery's current brings: two numbers that go below zero and fit together like that"""
        v = self.refs.get("speed")
        if not v: return
        both, held = [], {}
        for k, rows in self.all.items():
            rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
            if len(rows) < 80: continue
            for p, kind, x in places(rows):
                if kind in ("s16", "s16l") and len(set(x)) > 25 and self.free(k, p, kind): both.append((k, p, kind, [t for t, _ in rows], x))
        best = []
        for a in both:                                     # the torque
            step = max(1, len(a[3]) // FULL)
            T, X = a[3][::step], a[4][::step]
            V = v.at(T, 14, 0.03)
            for b in both:                                 # the current
                if a[:2] == b[:2] or (a[0] == b[0] and abs(a[1] - b[1]) < 2): continue
                s = held.setdefault(b[:3], Series("", "", list(zip(b[3], b[4])), hold=False))
                Y = s.at(T, 14, 0.03)
                ok = [i for i in range(len(T)) if V[i] is not None and Y[i] is not None and V[i] > 5]
                if len(ok) < 60: continue
                m, y = [X[i] * V[i] for i in ok], [Y[i] for i in ok]
                if abs(likeness(m[::3], y[::3])) < 0.8: continue
                K, B, spread = line(m, y)
                off = sorted(abs(w - K * q - B) for q, w in zip(m, y))
                keep = [i for i, (q, w) in enumerate(zip(m, y)) if abs(w - K * q - B) <= off[int(len(off) * 0.92)]]
                r = likeness([m[i] for i in keep], [y[i] for i in keep])
                plain = abs(likeness([X[ok[i]] for i in keep], [y[i] for i in keep]))
                if abs(r) > 0.985 and 1 - abs(r) < (1 - plain) * 0.5: best.append((1 - abs(r), a, b, len(ok)))
        if not best: return
        gap, a, b, n = min(best, key=lambda q: q[0])
        why = f"%s: this times the speed goes exactly like the other ({1 - gap:.3f} of 1, {n} readings). Torque times speed is power, and that is what the battery's current brings"
        self.add(a[0], a[1], a[2], 1.0, 0.0, "torqueRaw", "", 1, "motor torque, " + why % f"with {b[0]} byte {b[1]}" + ". Raw number: the scale isn't known", "force", score=gap, n=n, scale=1)
        self.add(b[0], b[1], b[2], 1.0, 0.0, "powerRaw", "", 1, "current or power of the drive battery, " + why.replace("this times the speed goes exactly like the other", "the other times the speed goes exactly like this") % f"with {a[0]} byte {a[1]}" + ". Raw number", "power", score=gap, n=n, scale=1)

    def charge(self):
        """what the current has carried out of the battery: the state of charge, the energy left"""
        if not hasattr(self, "accel"): return
        c = next((f for f in self.found if f["family"] in ("amps", "power") and f["type"][0] == "s" and f["sure"]), None) or next((f for f in self.found if f["family"] == "power" and f["type"][0] == "s"), None)
        if not c: return
        rows = self.all[c["at"]]
        x = next(q[2] for q in places([r for r in rows if len(r[1]) == len(rows[-1][1])]) if q[0] == c["byte"] and q[1] == c["type"])
        q, pts, T = 0.0, [], [t for t, d in rows if len(d) == len(rows[-1][1])]
        for i in range(1, len(T)):
            if T[i] - T[i - 1] < 60: q += (x[i] + x[i - 1]) / 2 * (T[i] - T[i - 1]) / 3600
            pts.append((T[i], q))
        s = Series("charge", "", pts, hold=False, slow=True)
        for k, rows in self.all.items():
            rows = self.sample(rows)
            if len(rows) < 25: continue
            y = s.at([t for t, _ in rows], 300)
            ok = [i for i, v in enumerate(y) if v is not None]
            if len(ok) < 25: continue
            for p, kind, x in places(rows):
                if not self.free(k, p, kind) or kind[0] == "s": continue
                if len({x[i] for i in ok}) < 6: continue
                z, w = self.by_trip([rows[i][0] for i in ok], [x[i] for i in ok]), self.by_trip([rows[i][0] for i in ok], [y[i] for i in ok])      # what happened between two drives, nobody has seen
                K, B, spread = line(z, w)
                r, by_time = likeness(z, w), likeness(z, self.by_trip([rows[i][0] for i in ok], [rows[i][0] - rows[0][0] for i in ok]))
                if 1 - abs(r) > 0.35 * (1 - abs(by_time)): continue        # many things rise or fall all the time while driving, temperatures for one
                if abs(r) < 0.99 or K * c["factor"] > 0 and self.sign(c) > 0: continue
                if self.car.kind == "hybrid" and min(rise(z), rise([-a for a in z])) < 0.3 * (max(z) - min(z)): continue      # there it goes up and down all the time. The tank only falls
                off = sorted(abs(b - K * a - B) for a, b in zip(z, w))[int(len(z) * 0.9)]
                if off > max(1.6 * abs(K), 0.02 * (max(w) - min(w))): continue
                self.add(k, p, kind, 1.0, 0.0, "chargeRaw", "", 1, f"falls with the charge taken out of the drive battery and rises with what comes back ({abs(r):.3f}, {len(ok)} readings). Raw number: state of charge or energy left. Two readings of the charge from the dashboard tell the scale", "soc", score=1 - abs(r), n=len(ok), scale=1)

    def by_trip(self, times, x):
        """each drive counted from its own mean"""
        trip = [self.rec.trip_of(t) for t in times]
        mean = {q: [v for v, w in zip(x, trip) if w == q] for q in set(trip)}
        mean = {q: sum(l) / len(l) for q, l in mean.items()}
        return [v - mean[q] for v, q in zip(x, trip)]

    def sign(self, c):
        """does a positive current mean using (+1) or charging (-1)? It is used while the car speeds up"""
        a = getattr(self, "accel", None)
        rows = self.all[c["at"]]
        rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
        x = next(q[2] for q in places(rows) if q[0] == c["byte"] and q[1] == c["type"])
        A = a.at([t for t, _ in rows], 14)
        up = [v for v, q in zip(x, A) if q is not None and q > 0.6]
        return 1 if sum(up) > 0 else -1

    def more_copies(self):
        """what has been found is something to compare with, too"""
        new = {}
        for f in sorted((f for f in self.found if f["family"] in ("force", "power", "amps", "volts", "soc") and f["sure"]), key=lambda f: f["score"]):
            if f["family"] in new or f["family"] == "force" and f["type"][0] != "s": continue
            rows = [r for r in self.all[f["at"]] if len(r[1]) == len(self.all[f["at"]][-1][1])]
            x = next((q[2] for q in places(rows) if q[0] == f["byte"] and q[1] == f["type"]), None)
            if x: new[f["family"]] = Series(f["name"], f["unit"], [(t, v * f["factor"]) for (t, _), v in zip(rows, x)], family=f["family"], slow=f["family"] == "soc", hold=False)
        self.copies([s for s in new.values() if len(s.t) > 60], 0.985)

    # ---- 5. gear, brake: what a drive shows ----

    def lever(self):
        v = self.refs.get("speed")
        if not v: return
        for k, rows in self.all.items():
            rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
            n = len(rows[-1][1])
            T = [t for t, _ in rows]
            for p in range(n):
                x = [d[p] for _, d in rows]
                kinds = set(x)
                if not 2 < len(kinds) < 8 or self.half_a_number(rows, p): continue
                self.is_lever(k, p, x, T)

    @staticmethod
    def half_a_number(rows, p):
        """is this byte only the upper half of a longer number? Then the lower half starts again when it goes up by one"""
        small = total = 0
        for (_, a), (_, b) in zip(rows, rows[1:]):
            if p + 1 < len(a) and p + 1 < len(b) and abs(a[p] - b[p]) == 1: total += 1; small += abs((a[p] << 8 | a[p + 1]) - (b[p] << 8 | b[p + 1])) < 110
        return total > 2 and small > total * 0.6 and len({d[p + 1] for _, d in rows if len(d) > p + 1}) > 12

    def is_lever(self, k, p, x, T):
        """P when it is parked, one other value whenever it drives, R at a walking pace in between"""
        s, fast, creep, spans, shaken = self.refs["speed"], {}, {}, [], ([m[0] for m in self.rec.motion], [m[1][6] for m in self.rec.motion])
        for i in range(len(x)):                            # stretches with one value. Only changes are written down, and a quiet number is looked at once a minute at worst: its last minute is uncertain
            if spans and spans[-1][0] == x[i] and self.rec.trip_of(T[i]) == self.rec.trip_of(T[i - 1]): continue
            end = next((T[j] for j in range(i + 1, len(x)) if x[j] != x[i]), T[-1] + 1)
            spans.append((x[i], T[i], min(end, self.rec.trips[self.rec.trip_of(T[i])][2])))
        for q, a, b in spans:
            i, j = bisect.bisect_left(s.t, a), bisect.bisect_left(s.t, b)
            sure = [v for t, v in zip(s.t[i:j], s.v[i:j]) if t < max(b - 60, a + 1.5)]
            fast.setdefault(q, [0, 0])
            fast[q][0] += sum(v > 18 for v in sure); fast[q][1] += len(sure)
            most, first = max(s.v[i:j], default=0), s.v[i - 1] if i and a - s.t[i - 1] < 8 else 0
            m, n = bisect.bisect_left(shaken[0], a + 1), bisect.bisect_left(shaken[0], b)
            rolls = sum(v > 82 for v in shaken[1][m:n]) > 0.5 * (n - m) if n - m > 1 else most > 1    # it moves: the motion sensor tells (over 10 mg). Some cars say speed 0 in reverse
            if rolls and most <= 18 and b - a < 90: creep.setdefault(q, []).append(first)
        quick = sorted((q for q in fast if fast[q][0] > 2), key=lambda q: -fast[q][0])         # D, and on many cars a B, L or S beside it
        if not quick or len(quick) > 3 or sum(fast[q][0] for q in quick) < 30: return
        drive = quick[0]
        rest = [d[p] for t in self.rec.parked if (d := self.value_at(k, t[1])) is not None]
        park = max(set(rest), key=rest.count) if rest else x[0]
        if park in quick or any(q != park for q in rest) or (not rest and x[-1] != park): return
        creep = {q: len(l) for q, l in creep.items() if sorted(l)[len(l) // 2] < 5}            # nobody shifts into R at speed
        others = {q for q in x if q != park and q not in quick}
        after = [b for (a, *_), (b, *_) in zip(spans, spans[1:]) if a == park and b in others]
        back = [q for q in others if creep.get(q)] or after
        if not back or len(others) > 4 or len(spans) > 40 * len(self.rec.trips): return
        back = max(set(back), key=lambda q: (creep.get(q, 0), after.count(q)))
        code = f"{park}P{back}R" + "".join(f"{q}N" for q in sorted(others) if q != back and q and not creep.get(q)) + f"{drive}D" + "".join(f"{q}{c}" for q, c in zip(quick[1:], "BL"))
        sure = 1 if creep.get(back) else 0
        self.add(k, p, "u8", 1.0, 0.0, "gear", "", sure, f"{park} whenever the car was parked, {' or '.join(map(str, quick))} whenever it drove faster than 18 km/h, {back} " + ("only at a walking pace: P, D and R" if sure else "in between: P, D and perhaps R"), "gear", gears=code, scale=2)

    def pedal(self):
        """a switch that is on in every hard slowing down and off in every speeding up: the brake"""
        a = getattr(self, "accel", None)
        if not a: return
        for k, rows in self.all.items():
            rows = [r for r in rows if len(r[1]) == len(rows[-1][1])]
            T = [t for t, _ in rows]
            A, V = a.at(T, 14), self.refs["speed"].at(T, 14)
            still = [i for i, q in enumerate(V) if q == 0]
            down, up = [i for i, q in enumerate(A) if q is not None and q < -1.3], [i for i, q in enumerate(A) if q is not None and q > 0.7]
            if len(down) < 15 or len(up) < 15: continue
            for p in range(len(rows[-1][1])):
                if not 1 < len({d[p] for _, d in rows}) < 17 or not self.free(k, p, "u8"): continue      # more values than that: a number, not a row of switches
                hits = []
                for b in range(8):
                    on = [rows[i][1][p] >> b & 1 for i in down]
                    off = [rows[i][1][p] >> b & 1 for i in up]
                    for turned in (0, 1):
                        hit = sum(q ^ turned for q in on) / len(on), sum(q ^ turned for q in off) / len(off)
                        held = sum((rows[i][1][p] >> b & 1) ^ turned for i in still) / len(still) if still else 1      # who stands in D has a foot on it
                        if hit[0] > 0.96 and hit[1] < 0.02 and held > 0.3: hits.append((f"{'not' if turned else 'bit'}{b}", hit))
                if len(hits) == 1:                         # several at once: the upper half of a number that goes below zero
                    (kind, hit), = hits
                    self.add(k, p, kind, 1.0, 0.0, "brakePedal", "", 1, f"on in {hit[0]:.0%} of {len(down)} moments of firm braking, off in {1 - hit[1]:.0%} of {len(up)} moments of speeding up", "brake")

    # ---- 6. what the driver said and did ----

    def value_at(self, k, t):
        r = self.all.get(k) or self.rec.rows.get(k)
        i = bisect.bisect_right([x[0] for x in r], t + 0.05) - 1
        return r[i][1] if i >= 0 else None

    def aloud(self):
        """numbers read from the dashboard: "odometer=48210 km". Every place that holds this number, at every reading"""
        said = {}
        for t, text, done, left in self.rec.tests:
            m = re.fullmatch(r"\s*([^=]+?)\s*=\s*(-?\d+(?:[.,]\d+)?)\s*(\S.*)?", text)
            if not m: continue
            v, unit = float(m[2].replace(",", ".")), (m[3] or "").strip()
            one = 10.0 ** -len(m[2].replace(",", ".").partition(".")[2])
            if re.match(r"mi(le|\b)", unit, re.I): v, one, unit = v * 1.609344, one * 1.609344, "km"      # what is written down is always in km and °C
            elif re.match("°?F|℉", unit): v, one, unit = (v - 32) / 1.8, one / 1.8, "°C"
            said.setdefault(m[1].lower(), []).append((done or t + 10, v, unit, one))
        for what, reads in said.items():
            values = {v: one for _, v, _, one in reads}
            name, unit, factors = self.dash_name(what, reads[0][2])
            hits, tried, need, moved = [], {}, ROOM.get(name, 0), len(values) > 1
            for k, rows in self.all.items():
                n = min(len(d) for _, d in rows)
                now = [self.value_at(k, t) for t, *_ in reads]
                if any(d is None for d in now): continue
                for p in range(n):
                    for kind in ("u8", "u16", "u16l", "u24", "u24l", "u32", "u32l"):
                        w, low = width(kind), kind[-1] == "l"
                        if p + w > n: continue
                        raw = [int.from_bytes(d[p:p + w], "little" if low else "big") for d in now]
                        if moved and len(set(raw)) < 2: continue      # what stands still holds no two numbers
                        tried[w] = tried.get(w, 0) + len(factors)
                        for f, b in factors:
                            if not all(-0.51 * one - (abs(f) > 0.4) * 0.5 <= r * f + b - v <= 1.01 * one for r, (_, v, _, one) in zip(raw, reads)): continue
                            if w > 1 and max(raw) < 256 ** (w - 1) and 256 ** (w - 1) * f >= need: continue       # the shorter reading says the same
                            top = p + w if low else p - 1
                            if 256 ** w * f < need and 0 <= top < n and not any(d[top] for d in now): continue      # nothing but 0 above it: that belongs to it
                            if w == 1 or self.belongs([int.from_bytes(d[p:p + w], "little" if low else "big") for _, d in rows], [t for t, _ in rows]): hits.append((k, p, kind, f, b))
            hits.sort(key=lambda h: (256 ** width(h[2]) * h[3] < need, h[3], width(h[2])))
            best, seen = [], set()
            for h in hits:                                 # overlapping readings of the same place: the finest
                if any(q in seen for q in ((h[0], h[1] + i) for i in range(width(h[2])))): continue
                seen |= {(h[0], h[1] + i) for i in range(width(h[2]))}
                best.append(h)
            family = {"odo": "distance", "trip": "distance", "dash": "soc"}.get(name, name)
            there = lambda k, p, kind: [o for o in self.found if o["at"] == k and o["count"] == 1 and o["type"][:3] not in ("bit", "not") and o["byte"] < p + width(kind) and p < o["byte"] + width(o["type"])]
            best = [h for h in best if any(o["family"] == family for o in there(*h[:3]))] or best      # where something of the kind had been found already
            if not best: self.notes.append(f"{what}: no place holds {', '.join(f'{v:g}' for v in sorted(values))}. Perhaps its computer wasn't asked, or it was read aloud before the gadget had looked")
            told = len(best) < 4
            def twins(g, h):                                 # do two places that held these numbers agree all the time? If not, at most one of them is right, and nobody knows which
                at = [(t, d) for t, d in self.sample(self.all[g[0]])]
                v = lambda q, d: int.from_bytes(d[q[1]:q[1] + width(q[2])], "little" if q[2][-1] == "l" else "big") * q[3] + q[4]
                off = [abs(v(g, d) - v(h, e)) for t, d in at if (e := self.value_at(h[0], t)) is not None and len(e) >= h[1] + width(h[2])]
                return not off or sorted(off)[int(len(off) * 0.95)] <= 2 * max(abs(g[3]), abs(h[3]), *(q[3] for q in reads))
            alone = all(twins(g, h) for i, g in enumerate(best) for h in best[i + 1:]) if told else True
            for k, p, kind, f, b in best if told else ():
                old = next((o for o in there(k, p, kind) if o["family"] == family), None)
                luck, heard = float(len(factors) if old else tried[width(kind)]), []      # how many places would hold these numbers by chance
                for v, one in values.items(): luck *= 0.5 if any(abs(v - q) < 5 * one for q in heard) else min(1.0, 1.6 * one / abs(f) / 256 ** width(kind)); heard.append(v)      # 9 degrees and then 10: whatever drifts holds that
                grade = 2 if luck < 0.01 and (moved or old and old["factor"] == f) and 256 ** width(kind) * f >= need else 1 if old or luck < 0.3 and len(best) == 1 else 0
                if not alone: grade = min(grade, 1)
                told &= grade > 0
                why = f"held the {what} the driver read aloud, {len(reads)} of {len(reads)} times" + ("" if len(best) == 1 else f"; {len(best)} places do")
                if old: self.drop(old); why += "; " + old["why"]       # this place, width and scale gave the number that was read. What rose or fell with it may have been a part of it only
                self.add(k, p, kind, f, b, name, unit, grade, why, family, score=1.0, scale=2, seen="; ".join(filter(None, (", ".join(f"{v:g}" for _, v, _, _ in reads[:4]), old and old["seen"]))))
            if best and not told: self.notes.append(f"{what}: {len(best)} place{'s' * (len(best) > 1)} hold{'s' * (len(best) == 1)} {', '.join(f'{v:g}' for v in sorted(values))}: too little to tell. Read it aloud again when it has changed by a good deal")

    @staticmethod
    def dash_name(what, unit):
        """the first line whose word and unit fit; otherwise the driver's own word"""
        plain, miles = [(f, 0.0) for f in (1.0, 0.1, 0.01, 0.001, 0.5, 0.25)], [(f * 1.609344, 0.0) for f in (1.0, 0.1, 0.01)]      # some cars count miles
        share, warm = plain + [(100 / 255, 0.0)], lambda *fs: [(f, b) for f in fs for b in (0.0, -40.0, -50.0)]
        unit = next((u for u, words in (("km", r"km(?![\w/])|kilom|キロ"), ("°C", r"°?c(?![\w/])|℃|度|deg"), ("%", "%|per|パ"), ("L", r"l(?![\w/])|lit|リ")) if re.match(words, unit, re.I)), unit)
        for words, name, u, factors in (("fuel|petrol|gasoline|diesel|燃料|ガソリン|軽油", "fuelLevel", "%", share), ("fuel|petrol|gasoline|diesel|燃料|ガソリン|軽油", "fuel", "L", plain), ("soh|health|健康", "soh", "%", plain), ("range|航続", "range", "km", plain),
                                        ("trip|トリップ", "trip", "km", plain[:4] + miles), ("odo|mileage|総走行|走行距離|オド", "odo", "km", plain[:4] + miles), ("outside|ambient|外気", "outside", "°C", warm(1.0, 0.5, 0.1, 0.25)),
                                        ("charge|soc|battery|充電|残量|電池|バッテリー", "dash", "%", share), ("temp|温度", "temperature", "°C", warm(1.0, 0.5, 0.1))):
            if re.search(words, what) and (unit == u or not unit and u != "L" and name != "fuelLevel"): return name, u, factors
        clean = re.sub("[^A-Za-z0-9]", "", what.title())
        return (clean[:1].lower() + clean[1:20]) if len(clean) > 1 and clean.isascii() and clean[0].isalpha() else "dashValue", unit[:12], plain

    def switches(self):
        """"lights on", "lights off", three times each: the bit that followed every time and stood still in all other tests"""
        steps = []
        for t, text, done, left in self.rec.tests:
            m = re.fullmatch(r"\s*(.+?)[\s:=]*(on|off|open|closed|pressed|released|down|up|オン|オフ|入|切|開|閉|1|0)\s*", text, re.I)
            if m and "=" not in text: steps.append((m[1].strip().lower(), m[2].lower() in ("on", "open", "pressed", "down", "オン", "入", "開", "1"), t, done, left))
            elif not re.search(r"=\s*-?\d", text): self.notes.append(f'"{text[:60]}" was not understood. A number: odometer=48210 km. A switch: lights on')
        groups = {}
        for s in steps: groups.setdefault(s[0], []).append(s)
        if not groups: return
        begin, end = steps[0][2] - 1, (steps[-1][3] or steps[-1][2] + 10) + 1
        during = {k: [d for t, d in rows if begin <= t <= end] for k, rows in self.all.items()}      # the whole session: what flips by itself is no switch
        for what, g in groups.items():
            on, off = sum(s[1] for s in g), sum(not s[1] for s in g)
            if on < 2 or off < 2: self.notes.append(f"{what}: {on} times on and {off} times off are too few. Three and three"); continue
            hits = []
            for k in self.all:
                state = [self.value_at(k, s[3] or s[2] + 10) for s in g]
                if any(d is None for d in state): continue
                n = min(map(len, state))
                if self.switch_name(what) == "brakePedal":     # what only looked like it on the road, and stood still under the driver's foot, is something else
                    for o in [o for o in self.found if o["family"] == "brake" and o["at"] == k and o["byte"] < n and len({d[o["byte"]] >> int(o["type"][3]) & 1 for d in state}) < 2]: self.drop(o)
                other = [(self.value_at(k, s[3] or s[2] + 10), s) for s in steps if s[0] != what]
                for p in range(n):
                    if len({d[p] for d in state}) < 2: continue
                    follow = [(b, turned) for b in range(8) for turned in (0, 1) if all((d[p] >> b & 1) ^ turned == s[1] for d, s in zip(state, g))]
                    seen = [state[0]] + [d for d in during[k] if len(d) > p]
                    follow = [(b, turned) for b, turned in follow if sum((d[p] ^ e[p]) >> b & 1 for d, e in zip(seen, seen[1:])) <= len(g) + 1]
                    if not follow: continue
                    # it must not follow anything else
                    quiet = [(b, turned) for b, turned in follow if len({d[p] >> b & 1 for d, _ in other if d and len(d) > p}) < 2]
                    hits.append((k, p, quiet or follow, bool(quiet), {d[p] for d, s in zip(state, g) if s[1]}, {d[p] for d, s in zip(state, g) if not s[1]}))
            enough = on >= 3 and off >= 3
            clear = [h for h in hits if h[3]] or hits
            name = self.switch_name(what)
            if not clear: self.notes.append(f"{what}: nothing followed it. Perhaps its computer isn't in the car file")
            for k, p, bits, quiet, a, b in clear[:6]:
                why = f"followed \"{what}\" {len(g)} of {len(g)} times" + (", and stood still in every other test" if quiet and len(groups) > 1 else "")
                grade = 2 if enough and quiet and len(groups) > 1 else 1
                if len(bits) > 1 and len(a) == len(b) == 1:
                    self.worked(k, p, "u8", name, grade, why + f"; {b.pop()} is off, {a.pop()} is on", "switch " + what)
                else: self.worked(k, p, f"{'not' if bits[0][1] else 'bit'}{bits[0][0]}", name, grade, why, "switch " + what)
            if len(clear) > 6: self.notes.append(f"{what}: {len(clear)} places followed it; the first six are shown. A second test on another day would sort them out")

    def worked(self, k, p, kind, name, grade, why, family):
        """a drive may have shown this switch already. When it comes to its name, whoever worked it knows better"""
        old = next((o for o in self.found if (o["at"], o["byte"], o["type"]) == (k, p, kind)), None)
        if old:
            self.drop(old)
            if old["name"] == name: grade = 2              # two tests, and one of them was the driver's foot
            why += "; " + ("" if old["name"] == name else f"on the road it looked like {old['name']}: ") + old["why"]
        self.add(k, p, kind, 1.0, 0.0, name, "", grade, why, family, scale=2)

    @staticmethod
    def switch_name(what):
        """a common name only where the words leave no doubt: with "parking brake" as brakePedal every screen would show a foot on the pedal"""
        left, right, rear = (re.search(w, what) for w in ("left|左", "right|右", "rear|back|behind|後|リア"))
        for words, name in (("park.*brake|hand.?brake|サイド.*ブレーキ|^サイド$|(パーキング|駐車).*ブレーキ", "parkingBrake"), ("defog|demist|defrost|曇り|デフロスタ|デフォッガ", "defogger"), ("belt|ベルト", "seatBelt"), ("window|窓|ウ[イィ]ンドウ|seat|シート|mirror|ミラー", ""),
                            ("back.?door|(tail|lift).?gate|hatch|trunk|boot|バックドア|ゲート|ハッチ|トランク", "backDoor"), ("^(the )?doors?$|driver.*door|^ドア$|運転席.*ドア", "" if rear else "doorDriver"), ("passenger.*door|助手席.*ドア", "" if rear else "doorPassenger"),
                            ("hazard|ハザード", "hazard"), ("(high|main|full).?beam|ハイビーム", "highBeam"), ("indicator|blinker|turn|winker|ウ[イィ]ンカー|方向指示|^(left|right|左|右)$", "blinkerLeft" if left else "blinkerRight" if right else ""),
                            ("^(the )?lights?$|head.?(light|lamp)|low.?beam|^ライト$|ヘッド(ライト|ランプ)|ロービーム|前照灯", "headlights"), ("^(the |foot.?)?brakes?( pedal)?$|^(フット)?ブレーキ(ペダル)?$", "brakePedal"),
                            (r"\ba/?c\b|air.?con|エアコン|冷房", "acSwitch"), ("wiper|ワイパー", "wiper"), (r"\bfan\b|blower|風量|ファン", "fan")):
            if re.search(words, what):
                if name: return name
                break
        if "ドア" in what: return "door" + "Rear" * bool(rear) + ("Left" if left else "Right" if right else "")
        clean = re.sub("[^A-Za-z0-9]", "", what.title())
        return (clean[:1].lower() + clean[1:20]) if len(clean) > 1 and clean.isascii() and clean[0].isalpha() else "switchX"

    # ---- all of it ----

    def run(self):
        if "speed" not in self.refs and len(self.rec.sat) > 60: self.add_ref("speed", "km/h", self.rec.sat); self.notes.append("the speed to compare with came from the satellite receiver")
        if "speed" not in self.refs: self.speed_from_motion()
        if "speed" not in self.refs: self.notes.append("no speed to compare with: neither by the standard nor by motion sensor or satellites. Record a drive of 20 minutes in town, with the gadget fixed firmly")
        self.copies(list(self.refs.values()))
        self.copies(self.derived(), 0.95, ", in all gears")
        for step in (self.counters, self.battery, self.motor, self.turns_and_power, self.sag, self.charge, self.more_copies, self.lever, self.pedal, self.aloud, self.switches):
            self.stage()
            step()
        self.days_and_names()
        return self.found

    def days_and_names(self):
        other = lambda x, f: x[4] != f["type"] or abs(x[5] / f["factor"] - 1) > 0.03
        self.found = [f for f in self.found if not any(x[11] and called(self.car, x[0], f) and self.D.key(x) == f["at"] and lower_end(x, f) for x in self.known.values())]
        self.found = [f for f in self.found if (*f["at"].split(":"), f["byte"]) not in self.known or f["scale"] == 2 and any(other(x, f) for x in older(self.D, self.car, f))]      # what the file has already, unless it has it wrong
        order = {"speed": 0, "rpm": 1}
        self.found.sort(key=lambda f: (-f["sure"], order.get(f["family"], 5), f["name"], f["score"] > 0, f["score"]))
        used = {s[0] for s in self.car.sigs} - self.silent
        if "soc" not in used:                              # the charge the driver reads is the only one this car tells
            for f in self.found: f["what"] = "soc" if f["what"] == "dash" else f["what"]
        unit = {x[0]: x[7] for x in self.car.sigs if x[0] in self.silent}
        for f in self.found:
            used -= {x[0] for x in older(self.D, self.car, f)}
            tx = f["at"].split(":")[0]
            ecu = self.names.get(tx, tx)
            f["name"] = next(n for n in (f["what"][:24], (f["what"] + ecu)[:24], *((f["what"] + ecu)[:22] + str(i) for i in range(2, 99))) if n not in used and unit.get(n, f["unit"]) == f["unit"])      # the name of an official number only for the same thing
            used.add(f["name"])

    def beside(self, x):
        """what has been found in the bytes of this name of a car file, first of all what is called the same"""
        near = [f for f in self.found if f["sure"] and overlap(self.D, x, f)]
        return min(near, key=lambda f: (not called(self.car, x[0], f), (f["byte"], f["type"]) != (x[3], x[4])), default=None)

    def same(self, x, f, rows):
        """does this name of a car file give the numbers of what was found, answer by answer? Whether four bytes are read or the last three of them makes no difference then"""
        if x[8] > 1 or f["count"] > 1 or x[4][0] not in "us": return (x[3], x[4], x[8]) == (f["byte"], f["type"], f["count"]) and abs(f["factor"] / x[5] - 1) < 0.03
        if lower_end(x, f): return True
        g = [*x[:3], f["byte"], f["type"], f["factor"], f["offset"], *x[7:10], ()]
        pairs = [(p, q) for _, d in self.sample(rows) if (p := self.D.value(x, d)) is not None and (q := self.D.value(g, d)) is not None]
        room = max(2 * abs(x[5]), 2 * abs(f["factor"]), 1.0 if x[7] == "°C" else 0.0) + 0.03 * max((abs(q) for _, q in pairs), default=0) * (x[7] != "km")      # clean scales lie up to 3 % beside each other (0.4 and 100/255), and one of the two may see the upper byte only
        return bool(pairs) and all(abs(p - q) <= room for p, q in pairs)


def called(car, name, f):
    """is this a name of what was found there? odo, odoMeter and odoMeter2 are: what stands behind it says only in which computer it is"""
    tx = f["at"].split(":")[0]
    what, ecu = {"soc": "soc|dash", "dash": "soc|dash", "kmCounter": "kmCounter|odo|trip", "trip": "kmCounter|odo|trip"}.get(f["what"], re.escape(f["what"])), car.ecu(tx)      # which of them it is, only the driver's word tells
    return bool(re.fullmatch(f"({what})({re.escape(ecu['name'].title() if ecu else tx)})?\\d*", name))


def overlap(D, x, f):
    """does this name of a car file read the bytes (or the bit) of what was found?"""
    if D.key(x) != f["at"] or (x[4][0] in "us") != (f["type"][0] in "us"): return False
    if x[4][0] in "bn": return (x[3], x[4][3:]) == (f["byte"], f["type"][3:])
    return x[3] < f["byte"] + width(f["type"]) * f["count"] and f["byte"] < x[3] + (width(x[4]) if x[4] != "turns" else 1) * x[8]


def lower_end(x, f):
    """was only the lower end of the number found that this name of a car file reads? Then they are the same as far as it goes, and the longer reading doesn't begin again at 0"""
    if x[8] > 1 or f["count"] > 1 or x[4][0] not in "us" or f["type"][0] not in "us": return False
    w, v = width(x[4]), width(f["type"])
    return w > v and f["byte"] == (x[3] if x[4][-1] == "l" else x[3] + w - v) and abs(f["factor"] / x[5] - 1) < 0.01 and abs(f["offset"] - x[6]) < 0.01


def older(D, car, f):
    """names of the car file for the same quantity in the same bytes, read in another way and no surer: this finding takes their place"""
    return [x for x in car.sigs if overlap(D, x, f) and x[11] <= f["sure"] and (called(car, x[0], f) or f["what"] == "odo" and called(car, x[0], {**f, "what": "kmCounter"}))]


# ---- the commands ----

def main(D, argv):
    p = argparse.ArgumentParser(prog="hanadata.py car", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", nargs="?", default=""); p.add_argument("args", nargs="*")
    p.add_argument("--car"); p.add_argument("--dir"); p.add_argument("--date"); p.add_argument("--trip"); p.add_argument("--mass", type=float); p.add_argument("--all", action="store_true"); p.add_argument("--out"); p.add_argument("--year")
    a = p.parse_args(argv)
    a.told = False
    do = {"": overview, "check": check, "take": take, "new": new, "add": add, "study": study, "write": write, "prove": prove}.get(a.what)
    if not do: sys.exit("car what? One of: check take new add study write prove. Or nothing: an overview")
    do(D, a)


def of(D, a):
    a.date = a.date or (None if a.trip else "all")
    if a.car: c = D.car_file(a.car)
    else:
        D.use(D.Car())
        c = D.car_file(D.newest(argparse.Namespace(**{**vars(a), "date": None})))
    D.use(c)
    return c


def overview(D, a):
    folder = os.path.join(D.HERE, "cars")
    for f in sorted(os.listdir(folder)) if os.path.isdir(folder) else ():
        if not f.endswith(".car.tsv"): continue
        with open(os.path.join(folder, f), "rb") as x: c = D.read_car(x.read())
        if c.error: print(f"{f}: {c.error}"); continue
        n = [sum(s[11] == g for s in c.sigs if s[1] != "GADGET") for g in (2, 1, 0)]
        print(f"{c.id}: {c.words}; {len(c.ecus)} computers, {len(c.nums)} numbers, {n[0]} names checked, {n[1]} that fit, {n[2]} guesses")
    d, whose = a.dir or os.path.join(D.HERE, "logs", "raw"), {}
    for day in sorted(os.listdir(d)) if os.path.isdir(d) else ():
        for f in sorted(os.listdir(os.path.join(d, day))): whose.setdefault(D.car_id_of(os.path.join(d, day, f)), set()).add(day)
    for c, days in whose.items(): print(f"recordings with {c}: {', '.join(sorted(days))}")


def check(D, a):
    if not a.args: sys.exit("check which file?")
    try:
        with open(a.args[0], "rb") as f: c = D.read_car(f.read())
    except OSError as e: sys.exit(str(e))
    if c.error: sys.exit(f"{a.args[0]}: {c.error}")
    n = [sum(s[11] == g for s in c.sigs if s[1] != "GADGET") for g in (2, 1, 0)]
    print(f"a proper car file: {c.id}, {c.words} ({c.kind}). {len(c.ecus)} computers, {len(c.nums)} numbers, {sum(n)} names: {n[0]} checked on a car, {n[1]} that a source says and that fit, {n[2]} guesses")
    for e in c.ecus:
        rule, words = D.who(c.id, e["tx"])
        if e["rule"] == 1 and e["asked"] == 0: print(f"  {e['name']} ({e['tx']}): the gadget asks it only while the car is parked, whatever the file says: nobody has told it what this address is")
    lacks = [w for w, r in (("the speed", "speed"), ("the gear", "gear"), ("whether the car is switched on", "on")) if r not in c.roles]
    if lacks: print("  not in it: " + ", ".join(lacks) + (". Without the speed it is a draft: good for finding out, not for sharing" if "speed" not in c.roles else ""))


def load(path):
    """the words that load it, with the path by which the gadget knows it"""
    return 'Load it: hana.car {"action":"load","text":"' + path[max(0, path.rfind("workspace/hana-log/")):] + '"}'


def take(D, a):
    """what was sure on another car is "probably" on this one, until car prove has seen it here. The driver's own file with this id stays: the recordings are kept apart by the id"""
    if not a.args: sys.exit("take which file? (Save it outside cars/)")
    check(D, a)
    with open(a.args[0], "rb") as f: c = D.read_car(f.read())
    path = lambda i: os.path.join(D.HERE, "cars", i + ".car.tsv")
    ident = next(i for i in (c.id, *(f"{c.id[:38]}-{x}" for x in "bcdefghijklmnopqrstuvwxyz")) if not os.path.exists(path(i)) and not built_in(D, i))
    lines = [l.split("\t") for l in c.text.rstrip("\n").split("\n")]
    for f in lines:
        if f[0].strip() == "car": f[1] = ident
        elif f[0].strip() == "sig" and f[13].strip() == "2": f[13] = "1"
    with open(path(ident), "w", encoding="utf-8") as f: f.write("\n".join("\t".join(f) for f in lines) + "\n")
    print(f"taken as {ident}" + (f" (there is a {c.id} already, and it stays as it is)" if ident != c.id else "") + "; nothing in it is called sure until car prove has seen it on this car. " + load(path(ident)))


def official(D, car):
    """the numbers of the OBD standard by its own file, at the address of this car's engine"""
    if not os.path.isfile(os.path.join(D.HERE, "cars", "standard-obd.car.tsv")): return [s for s in car.sigs if s[2][:2] == "01"]
    return [[s[0], "18DA10F1" if car.ecu("18DA10F1") else s[1], *s[2:]] for s in D.car_file("standard-obd").sigs if s[1] != "GADGET"]


def built_in(D, ident): return ident in (D.FIRST, "standard-obd", "standard-obd-29")


LISTS = {"nissan": "2100-2160 221100-2213E0", "infiniti": "2100-2160 221100-2213E0"}
ANSWERS = {"nissan": {"79B": "7BB", "797": "79A", "743": "763", "744": "764", "745": "765", "792": "793", "784": "78C", "74D": "76D"}}      # elsewhere the answer comes from 8 higher


def new(D, a):
    """standard numbers, and the harmless computers of this make with the lists they may keep"""
    if len(a.args) < 3 or a.args[2] not in D.KINDS or a.args[3:] not in ([], ["official"]): sys.exit('car new suzuki-spacia-2018 "Suzuki Spacia (2018), 660 cc" petrol        (electric official: this electric car does answer some official numbers)')
    ident, words, kind = a.args[:3]
    path = os.path.join(D.HERE, "cars", ident + ".car.tsv")
    if os.path.exists(path): sys.exit(f"{path} is there already")
    make, lists = ident.split("-")[0], LISTS.get(ident.split("-")[0], "2100-2160")
    standard = D.car_file("standard-obd")
    known = [(rule, x, w) for makes, rule, addresses, w in (l.split("\t") for l in D.WHO) if make in makes.split() for x in addresses.split()]
    a.date = a.trip = None
    seen = D.newest(a)
    numbers = kind != "electric" or bool(a.args[3:])      # most electric cars give no official numbers. With them in its file the gadget waits for the answer to 0100, and takes the car for asleep. That they are recorded says nothing: it may have been in a petrol car before
    wide = seen == "standard-obd-29" or bool(known) and all(len(x) == 8 for _, x, _ in known)      # long addresses (Honda): the gadget has found out, or the make has no others
    known = [k for k in known if len(k[1]) == (8 if wide else 3)]
    # 7E0 to 7E3 are the same in every make: engine, gearbox control, and two more
    ecus = [("ENGINE", "7E0", "7E8", "0100-01E0 " * numbers + lists, "engine"), ("TRANS", "7E1", "7E9", lists, "transmission control"), ("CTRL7E2", "7E2", "7EA", lists, "hybrid control in many hybrids")]
    if wide: ecus = [("ENGINE", "18DA10F1", "18DAF110", "0100-01E0 " * numbers + lists, "engine")]
    for rule, x, w in known:
        if rule != "free" or x in ("7E0", "7E1", "7E2", "7E3"): continue
        ecus.append(("C" + x[-4:-2] if wide else "C" + x, x, "18DAF1" + x[4:6] if wide else ANSWERS.get("nissan" if make == "infiniti" else make, {}).get(x) or f"{int(x, 16) + 8:03X}", lists, "one of: " + w))
    out = ["# car file 1", f"# {words}: a first file, made by hanadata.py car new on {datetime.date.today()}. {'Official numbers, and c' if numbers else 'C'}omputers to ask for their own lists", f"car\t{ident}\t{words}\t{kind}", f"bus\t{29 if wide else 11}\t500"]
    out += [f"ecu\t{n}\t{t}\t{r}\tfree\t5\t{l}\t{w}" for n, t, r, l, w in ecus]
    out += [l.replace("\t7E0", "\t18DA10F1").replace("\t7E8", "\t18DAF110") if wide else l for l in standard.text.splitlines() if numbers and l.split("\t")[0] in ("num", "sig", "role", "codes")]
    text = "\n".join(out) + "\n"
    c = D.read_car(text.encode())
    if c.error: sys.exit(c.error)
    with open(path, "w", encoding="utf-8") as f: f.write(text)
    print(f"{path}: {len(ecus)} computers ({', '.join(e[1] for e in ecus)})" + ("" if known else f". This gadget doesn't know the addresses of {make}: only those every make has are asked on the road. More can go in from a list for this car, as candidates (NEWCAR.md)"))


# ---- a public list ----

# OBDb's units (unitEnum in its schema, github.com/OBDb/.schemas) in our words, and those a car file doesn't have: what they become, factor, offset. Whatever isn't here goes into the meaning
UNITS = {k: (u, 1.0, 0.0) for k, u in (x.split("=") for x in """ampereHours=Ah amps=A bars=bar celsius=°C centimeters=cm degrees=deg gramsPerLiter=g/L gramsPerSecond=g/s gravity=g hertz=Hz hex= hours=h kilogramsPerHour=kg/h
    kilometers=km kilometersPerHour=km/h kiloohms=kOhm kilopascal=kPa kilowattHours=kWh kilowattHoursPer100Kilometers=kWh/100km kilowatts=kW liters=L litersPerHour=L/h megaohms=MOhm meters=m metersPerSecond=m/s
    metersPerSecondSquared=m/s2 milliamps=mA milligramsPerStroke=mg/stroke millimeters=mm milliohms=mOhm milliseconds=ms millivolts=mV minutes=min newtonMeters=Nm noyes= offon= ohms=Ohm onoff= percent=% radians=rad rpm=rpm
    scalar= seconds=s volts=V watts=W yesno=""".split())} | {"miles": ("km", 1.609344, 0.0), "milesPerHour": ("km/h", 1.609344, 0.0), "fahrenheit": ("°C", 5 / 9, -160 / 9), "kelvin": ("°C", 1.0, -273.15), "psi": ("bar", 0.0689475729, 0.0),
    "gallons": ("L", 3.785411784, 0.0), "gallonsPerHour": ("L/h", 3.785411784, 0.0), "poundFoot": ("Nm", 1.355817948, 0.0)}
SAME = {("bar", "kPa"): 100, ("mV", "V"): 0.001, ("mA", "A"): 0.001}
# suggestedMetric of OBDb: the name every car has for it, its unit, its roles. The drive battery's current has none: which sign means using, the list doesn't say
COMMON = {k: x.split(" ") for k, _, x in (l.partition("=") for l in """speed=speed km/h speed|engineSpeed=rpm rpm rpm|odometer=odo km odo|stateOfCharge=soc % soc|stateOfHealth=soh % soh|engineCoolantTemperature=coolantTemp °C coolant
engineOilTemperature=oilTemp °C oil|fuelTankLevel=fuelLevel % fuel|starterBatteryVoltage=v12 V v12|tractionBatteryVoltage=volts V volts|tractionBatteryCurrent=battAmps A|electricRange=range km range|gearSelector=gear  gear
intakeAirTemperature=intakeTemp °C|absoluteBoostPressure=intakePressure kPa|massAirFlow=airFlow g/s|barometricPressure=airPressure kPa|engineLoad=engineLoad %|throttlePosition=throttle %|shortTermFuelTrim=fuelTrimShort %
fuelRate=fuelRate L/h|o2Lambda=lambda |commandedLambda=lambdaWanted |distanceSinceDTCsCleared=clearedKm km""".replace("\n", "|").split("|"))}
OUTSIDE = re.compile(r"(outside|ambient|exterior)( ambient)?( air)? temperature", re.I)
LEAD = re.compile(r"(?i:https?:|www\.|javascript:)|<\w|&#|[A-Z0-9]{17}|[A-Z0-9]{2,6}-\d{6}")      # what no car file may hold
NOT_THESE = ("airbag", "driverAssistance", "gateway", "keyless", "parkingAssist", "telematics")


WRONG = (KeyError, TypeError, ValueError, AttributeError, ArithmeticError)


class Left(Exception): pass


def plain(s): return re.sub(r"[\s\x00-\x1f\x7f]+", " ", str(s)).strip().encode("utf-8", "ignore").decode()


def in_year(f, y):
    """their filter: from and to inclusive, years besides; from after to: everything but what lies between"""
    if not f or not y: return True
    a, b = f.get("from"), f.get("to")
    return y in f.get("years", ()) or bool(a or b) and ((a or 0) <= y <= (b or 9999) if not (a and b and a > b) else y >= a or y <= b)


def wire(D, x, known):
    """the addresses of a command. hdr 7E4 and rax 7EC are whole; hdr DA01 is the middle of 18DA01F1, rax 01 or DAF101 the end of 18DAF101"""
    h, r = x["hdr"].upper(), x.get("rax", "").upper()
    if "eax" in x: raise Left("extended addresses (eax), which this gadget can't send")
    if x.get("tst", "F1").upper() != "F1" or x.get("pri", "18") != "18": raise Left("another tester address or priority (tst, pri) than this gadget's")
    if len(h) == 4:
        tx, rx = f"18{h}F1", "18DAF1" + h[2:]
        if r and not (len(r) in (2, 6, 8) and rx.endswith(r)): raise Left("the answer comes from an address that doesn't belong to the question's")
    else: tx, rx = h, r or known.get(h) or (f"{int(h, 16) + 8:03X}" if re.fullmatch("7E[0-7]", h) else "")
    if not rx: raise Left("the list doesn't say from which address the answer comes (rax)")
    if not D.address(tx, rx): raise Left("addresses outside 700 to 7FF and 18DAxxF1: the gadget sends nothing there")
    if known.setdefault(tx, rx) != rx: raise Left("two answer addresses for one computer: only the first can stand in a car file")
    return tx, rx


def field(s):
    """fmt -> byte, type, factor, offset, unit, none, words. Bits are counted from the highest one of the first byte behind the echo; value = raw * mul / div + add"""
    F, _ = s["fmt"], s["id"] + s["name"]
    bit, n, unit = F.get("bix", 0), F["len"], F.get("unit", "scalar")
    if unit == "ascii": raise Left("text instead of a number")
    ours, by, more = UNITS.get(unit, ("", 1.0, 0.0))
    factor, off = F.get("mul", 1) / F.get("div", 1), F.get("add", 0)
    words = plain(s["name"]) + (f"; {plain(s['description'])[:160]}" if s.get("description") else "") + ("" if unit in UNITS else f" (unit: {plain(unit)[:20]})")
    if "map" in F: words += ": " + ", ".join(f"{int(k)} {plain(v.get('description') or v['value'] if isinstance(v, dict) else v)}" for k, v in F["map"].items())[:200]
    if n == 1 and (factor, off) == (1, 0): kind = ("not" if unit in ("yesno", "onoff") else "bit") + str(7 - bit % 8)
    elif unit in ("yesno", "onoff"): raise Left("a switch the wrong way round in more than one bit")
    elif n == 7 and bit % 8 == 1 and not F.get("sign"): kind = "u7"
    elif n in (8, 16, 24, 32) and not bit % 8: kind = "us"[bool(F.get("sign"))] + str(n) + "l" * (bool(F.get("blsb")) and n > 8)
    else: raise Left("fields that are neither one bit nor 1 to 4 whole bytes")
    none = []
    if kind[0] in "us" and factor:
        low, high = (-1 << n - 1, (1 << n - 1) - 1) if kind[0] == "s" else (0, (1 << n) - 1)
        for key, up in (("nullmin", factor < 0), ("nullmax", factor > 0)):      # what lies at or beyond these is no value
            if key not in F: continue
            edge = (F[key] - off) / factor
            a, b = (max(low, math.ceil(edge - 1e-6)), high) if up else (low, min(high, math.floor(edge + 1e-6)))
            if b < a: continue
            none += range(a, b + 1) if b - a < 2 or b - a < 4 and not ("nullmin" in F and "nullmax" in F) else (a, b)
            if b - a > 3: words += f"; {F[key] * by + more:g} and {'more' if key == 'nullmax' else 'less'} means nothing"
    return bit // 8, kind, factor * by, off * by + more, ours, tuple(sorted({v % (1 << n) for v in none})), words


def name_of(ident, lead):
    """RAV4_ENG_OIL_T -> engOilT, at most 24 letters: the longest parts give way"""
    t = [w for w in re.split("[^A-Za-z0-9]+", ident) if w] or ["value"]
    if len(t) > 1 and t[0] == lead: t = t[1:]
    if t[0][0].isdigit(): t[0] = "n" + t[0]
    while sum(map(len, t)) > 24: i = max(range(len(t)), key=lambda i: (len(t[i]), i)); t[i] = t[i][:-1]
    return (t[0].lower() + "".join(w.capitalize() for w in t[1:])).ljust(2, "x")


def spots(kind, at, count=1, step=0): return {(p + i) * 8 + b for p in range(at, at + max(step, 1) * count, max(step, 1)) for i in range(1 if kind[0] in "bn" or kind == "turns" else width(kind)) for b in ((int(kind[3]),) if kind[0] in "bn" else range(8))}


def add(D, a):
    """what a list of OBDb knows goes into a car file as candidates: "probably" at most. What the format can't say is left out and counted, and what stands in the file stays as it is"""
    if len(a.args) != 2: sys.exit("car add toyota-rav4-2019 Toyota-RAV4.json [--year 2019]        (the list: raw.githubusercontent.com/OBDb/Toyota-RAV4/main/signalsets/v3/default.json, saved under the name of its repository)")
    c, source = D.car_file(a.args[0]), re.sub(r"\.json$", "", os.path.basename(a.args[1]))
    if built_in(D, c.id): sys.exit(f"{c.id} is built in and stays as it is: begin a file of your own (car new, or car take)")
    if not re.fullmatch(r"[A-Z][\w.]*-[\w.-]+", source, re.A): sys.exit("save the list under the name of its repository, Toyota-RAV4.json: the car file has to name its source")
    if m := D.other_make(c.id, re.sub("[-_]", " ", source)): sys.exit(f"this list is for a {m}, the file for a {c.id.split('-')[0]}: addresses never carry over from one make to another")
    try:
        with open(a.args[1], "rb") as f: d = json.loads(f.read())
        commands = [x for x in d["commands"] if isinstance(x, dict) and [type(x.get(k)) for k in ("hdr", "cmd", "signals")] == [str, dict, list] and isinstance(x.get("rax", ""), str)]
        for x in commands: x["signals"] = [s for s in x["signals"] if isinstance(s, dict)]
    except (OSError, ValueError, KeyError, TypeError, RecursionError) as e: sys.exit(f"{a.args[1]}: no list of OBDb (signalsets/v3): {e}")
    named = sorted({y for x in commands for k in ("filter", "dbgfilter") if isinstance(x.get(k), dict) for v in x[k].values() for y in (v if isinstance(v, list) else [v]) if isinstance(y, int)})
    year = a.year or next(iter(re.findall(r"(?<!\d)(?:19[89]|20[0-4])\d(?!\d)", c.id + " " + c.words)), "")
    if not re.fullmatch(r"\d{4}|all", year): sys.exit("which model year is the car? --year 2019" + f" (the years this list names: {named[0]} to {named[-1]})" * bool(named) + ", or --year all: everything, also what this one can't have")
    year = 0 if year == "all" else int(year)
    n = D.read_car(c.text.encode())
    n.own, n.line = False, 0
    left, asked, held, rows, lines, taken = {}, {(q[0], q[1]) for q in n.nums}, {}, [], [], [0, 0]
    def out(why, k): left[why] = left.get(why, 0) + k
    for x in n.sigs: held.setdefault((x[1], x[2], x[4][0] in "bn"), set()).update(spots(x[4], x[3], x[8], x[9]))
    known, heads = {e["tx"]: e["rx"] for e in n.ecus}, [str(s.get("id")).split("_")[0] for x in commands for s in x["signals"]]
    lead = max(set(heads), key=heads.count, default="")
    for x in commands: known.setdefault(x["hdr"].upper(), x["rax"].upper()) if x.get("rax") and len(x["hdr"]) == 3 and "eax" not in x else 0
    secret = {x["hdr"] for x in commands for s in x["signals"] if re.match("Airbags|Keys", str(s.get("path")))}
    for x in commands:
        signals = x["signals"]
        try:
            tx, rx = wire(D, x, known)
            (service, number), = x["cmd"].items()
            req, (rule, what) = service + number.upper(), D.who(c.id, tx)
            kinds = [e for e in d.get("ecu") or () if e["hdr"] == x["hdr"] and "eax" not in e and e.get("rax", x.get("rax")) == x.get("rax") and in_year(e.get("filter"), year)]
            sort = max(kinds, key=len)["type"] if kinds else ""
            here = re.sub("([A-Z])", r" \1", sort).lower() or "the list doesn't say what it is"
            strict = max((k for k, w in D.GUARDED if w.search(here)), default=0)
            if rule == 2 or strict == 2 or sort in NOT_THESE or x["hdr"] in secret and not what and not sort: raise Left("airbag, cameras, radar, keys, gateways: never asked, whatever a list says")
            if not D.READS.fullmatch(req): raise Left("requests other than 01, 21 and 22")
            if D.closed(tx, req): raise Left("serial numbers and other closed numbers")
            if "din" in x: raise Left("only in a diagnostic session (din), and this gadget never opens one")
            if not in_year(x.get("filter"), year): raise Left(f"not for a car of {year} (filter)")
            if service == "01" and not any(q[1][:2] == "01" for q in n.nums): raise Left('official numbers (01): this file has none, because most electric cars give none ("car new ... electric official")')
            doubt = bool(x.get("dbg") or year and x.get("dbgfilter") and in_year(x["dbgfilter"], year))      # as in their tests: outside these years a car has answered it
            ecu, pace = (sort[:12 - len(tx[-4:-2] if len(tx) > 3 else tx)].upper() or "C") + (tx[-4:-2] if len(tx) > 3 else tx), min(3600, max(1, round(x.get("freq", 5))))
            part = []
            for s in signals:
                try: part.append((s, *field(s)))
                except Left as e: out(str(e), 1)
                except WRONG: out("not in the form of OBDb's schema", 1)
            part.sort(key=lambda p: p[1])
            while part:                                    # cells, one after another in the same form, are one name with a list
                s, at, kind, *form, words = part.pop(0)
                same = lambda p: (p[2], *p[3:-1]) == (kind, *form) and re.sub(r"\d+", "#", p[0]["id"]) == re.sub(r"\d+", "#", s["id"]) and kind[0] in "us"
                row = [p for p in part if same(p)]
                step = row[0][1] - at if len(row) > 6 else 0
                count = 1 + (len(row) if step and [p[1] for p in row] == [at + step * (i + 1) for i in range(len(row))] and len(row) < 160 else 0)
                if count > 1: part = [p for p in part if not same(p)]
                rows.append(((s.get("suggestedMetric") not in COMMON and not OUTSIDE.fullmatch(s["name"]), doubt, bool(rule or strict), bool(s.get("hidden")), form[2] == "" and kind[0] in "us"), s, words, tx, rx, req, at, kind, *form, count, step * (count > 1), ecu, here, pace))
        except Left as e: out(str(e), len(signals))
        except WRONG: out("not in the form of OBDb's schema", len(signals))
    rows.sort(key=lambda r: r[0])
    every, size, reserved, passed = [re.sub(r"\d+", "#", str(s.get("id"))) for x in commands for s in x["signals"]], len(c.text.encode()) + 1500, {*D.ROLES, *(x[0] for x in COMMON.values()), *(x[0] for x in official(D, c))}, []
    for (other, doubt, slow, *_), s, words, tx, rx, req, at, kind, factor, off, unit, none, count, step, ecu, here, pace in rows:
        place, spot = (tx, req, kind[0] in "bn"), spots(kind, at, count, step)
        if spot & held.get(place, set()): out("in the file already, or the same bytes twice in the list", count); continue
        common, want, *roles = COMMON.get(s.get("suggestedMetric")) or (["outside", "°C", "outside"] if not other else ["", ""])
        whole = count > 1 and "cell" in words.lower() and unit in ("V", "mV") and every.count(re.sub(r"\d+", "#", s["id"])) == count
        if whole: common, want, roles = "cellVolts", "V", ["cells"]
        elif count > 1: common = ""
        if common == "soc" and re.search("displ|dash|gauge", words, re.I): common, roles = "dash", ["dash"]
        k = 1 if unit == want else SAME.get((unit, want), 0)
        old = ""
        if common and k and (kind[0] in "us" or common == "gear"):
            factor, off, unit = factor * k, off * k, want
            if common in n.by: old, common = common, ""
        else: common = ""
        name = first = common or ((old + (n.ecu(tx) or {"name": ecu})["name"].title())[:24] if old else name_of(re.sub(r"\d+", "", s["id"]) if count > 1 else s["id"], lead))      # odoMeter, as car study names what it finds: car prove knows what that is
        i = 1
        while not common and (name in n.by or name in reserved or name in D.OWN): i += 1; name = first[:24 - len(str(i))] + str(i)
        if count > 1: words += f", and the ones after it: {count} in a row"
        if s.get("suggestedMetric") == "tractionBatteryCurrent": words += " (which sign means using: not known)"
        if LEAD.search(words): words = name
        new = [["ecu", ecu, tx, rx, "parked" if slow else "free", "5", "-", here]] if not n.ecu(tx) else []
        if (tx, req) not in asked: new.append(["num", tx, f"{req}/{pace}"])      # should the name be refused, computer and request stay for the next one
        new.append(["sig", name, tx, req, str(at), kind, f"{factor:.12g}", f"{off:.12g}", unit, str(count), str(step), ",".join(map(str, none)), "", "0" if doubt else "1", words[:400], ""])
        codes = "".join(f"{int(k)}{v['value'][0]}" for k, v in s["fmt"].get("map", {}).items() if isinstance(v, dict) and str(v.get("value"))[:1] in tuple("PRNDBLSM")) if common == "gear" else ""
        for r in roles if common and (codes or common != "gear") else ():
            if r not in n.roles and not (slow and r in ("speed", "rpm", "gear", "volts")): new.append(["role", r, name] + [codes] * bool(codes))      # what is read only while parked is no speed
        more = sum(len("\t".join(f).encode()) + 1 for f in new)
        if size + more > 90 * 1024 or len(n.nums) > 599 and (tx, req) not in asked or len(n.sigs) > 639 or len(n.ecus) > 45 and not n.ecu(tx):
            out("no more room. A car file holds 96 KB, 640 requests, 700 names and 48 computers, and some of it is kept for what this car will teach", count); continue
        try:
            for f in new: D.one_line(n, f); lines.append(f)
        except D.Refused as e: out(str(e).replace(name, "..."), count); asked.add((tx, req)); continue
        held.setdefault(place, set()).update(spot); asked.add((tx, req)); size += more; taken[doubt] += count
        if old: passed.append((old, name))
    print(f"OBDb/{source}, {f'model year {year}' if year else 'all years'}: {len(commands)} requests with {len(heads)} values. {sum(taken)} values taken: {taken[0]} the list calls confirmed{' for that year' * bool(year)} (\"probably\"), {taken[1]} not (a guess)")
    for why, k in sorted(left.items(), key=lambda x: -x[1]): print(f"  {k} left out: {why}")
    if d.get("diagnosticLevel"): print("  This list opens a diagnostic session before it asks. The gadget never does: some of it may stay without an answer")
    if d.get("notice"): print("The list has a notice: whoever ships a product with its data is asked to write to OBDb (obdb@clutch.engineering) first. Tell the user, if that is what they are doing; for their own car it asks nothing")
    if not lines: print("Nothing new: the file stays as it is"); return
    if "dash" not in n.roles and "soc" in {f[2] for f in lines if f[0] == "role"}: lines.append(["role", "dash", "soc"])
    lines.sort(key=lambda f: ("ecu", "num", "sig", "role").index(f[0]))
    order = {}
    for f in lines:
        if f[0] == "num": order.setdefault(f[1], []).append(f[2])
    body = [f for f in lines if f[0] == "ecu"] + [["num", t, " ".join(q[i:i + 12])] for t, q in order.items() for i in range(0, len(q), 12)] + [f for f in lines if f[0] in ("sig", "role")]
    text = c.text.rstrip("\n") + f"\n# From here on adapted from the OBDb (github.com/OBDb/{source}), by OBDb contributors, licensed under CC BY-SA 4.0 (creativecommons.org/licenses/by-sa/4.0); {f'model year {year}' if year else 'all years'}, taken over by car add on {datetime.date.today()}. This file is shared under the same licence only\n" + "\n".join("\t".join(f) for f in body) + "\n"
    if D.read_car(text.encode()).error: sys.exit(f"not written: {D.read_car(text.encode()).error}")
    with open(c.path, "w", encoding="utf-8") as f: f.write(text)
    print("Names and tables are OBDb's, under CC BY-SA 4.0: whoever shares this car file shares it under that licence and names the source (it stands in the file)")
    if passed: print("These names were taken: " + ", ".join(f"{x} (now {y})" for x, y in dict(reversed(passed)).items()) + '. If the car refuses the one that has the name, give its role to the other: a line "role<TAB>odo<TAB>the other" at the end')
    if any(f[:2] == ["sig", "battAmps"] for f in lines): print("battAmps has no role: is it + when the car uses it? Then add the line role<TAB>amps<TAB>battAmps. Otherwise turn the sign of factor and offset first")
    check(D, argparse.Namespace(args=[c.path]))
    print(load(c.path))


def shown(f): return [f["name"], f["at"], f["byte"], f["type"] + (f" x{f['count']}" if f["count"] > 1 else ""), f"{f['factor']:g}", f"{f['offset']:g}", f["unit"], f["sure"], f["why"] + (f" ({f['seen']})" if f["seen"] else "")]


def study(D, a):
    c = of(D, a)
    rec = Record(D, a)
    if not rec.rows: sys.exit("nothing recorded yet for this car")
    s = Study(D, c, rec, a.mass, {x[0] for x in c.sigs} if built_in(D, c.id) else {n for n, x in remember(D, c).items() if x["days"]})
    s.run()
    good = [f for f in s.found if f["sure"] or a.all]
    minutes = sum(x[2] - x[1] for x in rec.trips) / 60
    print(f"# {c.id}: {len(rec.rows)} requests answered, {minutes:.0f} minutes on {len(rec.days)} day(s); compared with {', '.join(s.refs) or 'nothing'}")
    print("# grade 2: sure, 1: probably, 0: a guess. " + ("car write puts them into the car file" if good else "Nothing found yet"))
    D.write(a, ["name", "place", "byte", "type", "factor", "offset", "unit", "grade", "why"], map(shown, good))
    hidden = len(s.found) - len(good)
    if hidden: print(f"# {hidden} weak hints are not shown: --all")
    for n in s.notes: print("# " + n)
    with open(os.path.join(D.HERE, "cars", c.id + ".study.json"), "w", encoding="utf-8") as f: json.dump(dict(car=c.id, days=rec.days, silent=sorted(s.silent), found=s.found), f, ensure_ascii=False, indent=0)


ROLE = {**{r: r for r in "speed rpm gear odo volts dash outside range soh".split()}, "battAmps": "amps", "cellVolts": "cells", "soc": "soc dash"}


def write(D, a):
    """the found names go into the car file. An official number this car has never answered, and an older reading of the same bytes, make way for what was found: name and role, so that car.speed, car.odo and the
    columns of the record have it"""
    c = of(D, a)
    p = os.path.join(D.HERE, "cars", c.id + ".study.json")
    if not os.path.exists(p): sys.exit("first: hanadata.py car study")
    with open(p, encoding="utf-8") as f: last = json.load(f)
    found, pick, gone = {f["name"]: f for f in last["found"]}, [], set()
    for x in a.args or [n for n, f in found.items() if f["sure"]]:
        old, _, name = x.partition("=")
        if old not in found: sys.exit(f"{old}: not in the last study")
        f = found[old]
        gone |= {n for n in last["silent"] if n == (name or old)} | {x[0] for x in older(D, c, f)}
        pick.append({**f, "name": name or old, "sure": min(f["sure"], 2 if called(c, name or old, f) else 1)})      # the program was sure of its own name, not of this one
    remember(D, c, {f["name"]: (f["at"], f["byte"], f["type"]) for f in pick}, last["days"])
    asked, sigs, nums = {(n[0], n[1]) for n in c.nums}, [], {}
    role = {r: "" for r, n in c.roles.items() if n not in gone}
    for f in pick:
        tx, req = f["at"].split(":")
        why = re.sub(r"[\t\n]", " ", f["why"])[:400]
        sigs.append("\t".join(["sig", f["name"], tx, req, str(f["byte"]), f["type"], f"{f['factor']:.9g}" if f["factor"] != int(f["factor"]) else str(int(f["factor"])), f"{f['offset']:g}", f["unit"], str(f["count"]), str(f["step"]), "", "", str(f["sure"]), why, ""]))
        if (tx, req) not in asked: nums.setdefault(tx, []).append(req); asked.add((tx, req))
        for r in ROLE.get(f["what"] if called(c, f["name"], f) else f["name"], "").split(): role.setdefault(r, "\t".join(["role", r, f["name"]] + [f["gears"] or ""] * (r == "gear")))
    lines = [l for l in c.text.rstrip("\n").split("\n") if not ((w := [x.strip() for x in l.split("\t")])[0] == "sig" and w[1] in gone or w[0] == "role" and w[2] in gone)]
    text = "\n".join(lines + [f"num\t{t}\t{' '.join(q)}" for t, q in nums.items()] + sigs + [r for r in role.values() if r]) + "\n"
    n = D.read_car(text.encode())
    if n.error: sys.exit(f"not written: {n.error}")
    with open(c.path, "w", encoding="utf-8") as f: f.write(text)
    print(f"{len(sigs)} names written into {c.path}{' in place of ' + ', '.join(sorted(gone)) if gone else ''}. " + load(c.path))


def remember(D, c, held={}, days=(), against={}):
    """what has been seen on this car is kept beside the car file, not in it: {name: its place, on which days it held, on which it didn't}"""
    p = os.path.join(D.HERE, "cars", c.id + ".proof.json")
    old = {}
    if os.path.exists(p):
        with open(p, encoding="utf-8") as f: old = json.load(f)
    for names, key in ((held, "days"), (against, "against")):
        for n, place in names.items():
            if old.get(n, {}).get("place") != list(place): old[n] = dict(place=list(place), days=[])
            old[n][key] = sorted(set(old[n].get(key, ())) | set(days))[-9:]
    if held or against:
        with open(p, "w", encoding="utf-8") as f: json.dump(old, f, ensure_ascii=False, indent=0)
    return old


def prove(D, a):
    """every name in the file that isn't the standard's own: what do the recordings of the newest day say?"""
    day, c = a.date, of(D, a)
    a.date = day                                           # not named: the newest day alone
    rec, before, ours = Record(D, a), remember(D, c), built_in(D, c.id)
    s = Study(D, c, rec)
    s.mass = 0                                             # by the car's weight a step of the current is known to a sixth at best: that proves nothing, neither for a name nor against it
    s.known = {}
    s.run()
    standard = {(x[1], x[2], x[3]): x for x in official(D, c)}
    body, grades, held, against = [], {}, {}, {}
    for x in c.sigs:
        if x[1] == "GADGET": continue
        rows, place, seen = rec.rows.get(D.key(x), []), (D.key(x), x[3], x[4]), before.get(x[0], {})
        mine = seen.get("place") == list(place) and bool(seen["days"])
        grades[x[0]] = grade = was = x[11] if ours or mine else min(x[11], 1)      # checked on another car isn't checked on this one
        f, y = s.beside(x), standard.get((x[1], x[2], x[3]))
        if x[2][:2] == "01":
            if not y or x[4:7] == y[4:7]: continue
            verdict = f"doesn't hold: by the standard it is {y[0]}, {y[4]} x{y[5]:g}"      # a stranger may have written anything beside an official number
        elif not f: verdict = "can't be told from these recordings" + (": this car didn't answer it" if not rows else ": it never moved" if len({d for _, d in rows}) < 2 else "")
        elif f["scale"] < 2 and not called(c, x[0], f) or not s.same(x, f, rows):
            if f["scale"] == 2 and x[7] == f["unit"] and (called(c, x[0], f) or x[7] in ("km/h", "km")): verdict = f"doesn't hold: here {f['what']} is {f['type']} x{f['factor']:g} {f['offset']:+g} at byte {f['byte']}"
            else: verdict = f"can't be told: it goes with {f['what']}" + ("" if f["scale"] == 2 else ", and how much a step is, these recordings don't say")
        elif not called(c, x[0], f): verdict, grade = f"its place shows {f['what']}: is the name right? {f['why']}", was if ours else min(was, 1)
        else:
            verdict, held[x[0]] = "holds: " + f["why"], place
            grade = max(was, 2 if f["sure"] == 2 or f["sure"] and f["by"] and mine and set(seen["days"]) - set(rec.days) else f["sure"])
        if verdict[:3] == "doe":
            against[x[0]] = place
            if set(rec.days) - set(seen.get("against", ())): grade = max(0, was - 1)      # one down for a day, however often it is looked at
        grades[x[0]] = grade
        body.append([x[0], D.key(x), x[11], grade, verdict + "; it was sure on another car but not yet on this one" * (grade == was < x[11])])
    kinds = ("doe", "its", "hol", "can")                   # how the four verdicts begin
    body.sort(key=lambda b: (kinds.index(b[4][:3]), b[0]))
    remember(D, c, held, rec.days, against)
    n = [sum(b[4][:3] == w for b in body) for w in kinds]
    print(f"# {len(body)} names: {n[2]} hold, {n[0]} don't, {n[1]} stand where something else was found (is the name right?), {n[3]} can't be told from these recordings")
    if not ours: print("# on this car now: {} sure, {} probably, {} a guess".format(*(sum(b[3] == k for b in body) for k in (2, 1, 0))))
    D.write(a, ["name", "place", "grade before", "grade now", "what the recordings say"], body)
    text = "\n".join("\t".join(f[:13] + [str(grades[f[1].strip()])] + f[14:]) if (f := l.split("\t"))[0].strip() == "sig" and f[1].strip() in grades else l for l in c.text.split("\n"))
    if text != c.text and not D.read_car(text.encode()).error:
        with open(c.path, "w", encoding="utf-8") as f: f.write(text)
        print(f"# the grades in {c.path} are up to date now")
