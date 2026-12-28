# SPDX-License-Identifier: MIT
"""Invented cars for the tests: a journey made of physics (Journey), and cars that tell it in their own way (Car): other addresses, scales, offsets and byte orders for every seed, among
constants, counters and noise. Nothing in here comes from a real car. Car.rows() is a recording for the simulated car (test/car/sim.c), Car.truth says what is where, so that the tests can count
what hanadata.py finds and what it gets wrong."""
import math, random

STEP = 0.5                                      # seconds


def clip(x, a, b): return a if x < a else b if x > b else x


class Journey:
    """town, country road, motorway, stops, one reverse, P at both ends. kind: petrol, hybrid, electric. steps: what the driver does while still parked, [(second, switch, on)]"""

    def __init__(self, seconds=2400, seed=1, kind="petrol", parked=90, steps=()):
        r = random.Random(seed * 7919 + 13)
        self.kind, self.n = kind, int(seconds / STEP)
        self.t = [i * STEP for i in range(self.n)]
        plan, t = [("P", parked, 0), ("R", 9, 5), ("D", 4, 0)], parked + 13                 # what the driver wants: (gear, seconds, km/h)
        while t < seconds - 150:
            k = r.random()
            if k < 0.55: legs = [("D", r.uniform(20, 70), r.choice([25, 30, 38, 42, 50])), ("D", r.uniform(8, 40), 0)]
            elif k < 0.8: legs = [("D", r.uniform(60, 160), r.choice([55, 60, 68])), ("D", r.uniform(5, 15), r.choice([0, 30]))]
            elif k < 0.95: legs = [("D", r.uniform(120, 260), r.choice([80, 92, 104]))]
            else: legs = [("D", 25, 0), ("P", r.uniform(40, 80), 0), ("D", 5, 0)]
            for x in legs: plan.append(x); t += x[1]
        plan += [("D", 20, 0), ("P", 1e9, 0)]
        q = {k: [0.0] * self.n for k in "speed accel gear rpm load accelerator throttle torque kw coolant oil intake fuel used odo trip volts outside cabin evaporator steering brake brakePressure "
             "ratio turbine wheelTurns boost slope soc packVolts current motorRpm motorTorque battTemp runtime yaw lights left right door belt ac fan clutch".split()}
        v, i, wobble, slope, dist, turn, pace, accelerator = 0.0, 0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0
        gear, want = plan[0][0], 0.0
        end = plan[0][1]
        coolant, oil, intake, cabin = 11.0, 10.0, 12.0, 10.5
        soc, batt = r.uniform(55, 80), 14.0
        fuel, odo = r.uniform(18, 26), r.uniform(21000, 88000)
        hill = [(r.uniform(300, 900), r.uniform(0, 6.3), r.uniform(0.004, 0.02)) for _ in range(3)]
        mass, ice = {"petrol": (930, True), "hybrid": (1250, True), "electric": (1600, False)}[kind]
        for n in range(self.n):
            t = self.t[n]
            while t >= end: i += 1; end += plan[i][1]
            gear, _, want = plan[i]
            wobble += (r.gauss(0, 0.8) - wobble * 0.05) * STEP
            goal = max(0.0, want + wobble * 2.2) if want else 0.0
            pace += (clip((goal - v) * 0.2, -2.9, 2.1 if v < 60 else 1.1) - pace) * 0.4     # m/s2; nobody's foot jumps
            before = v
            v = max(0.0, v + pace * 3.6 * STEP)
            if not want and v < 1.2: v = pace = 0.0
            a = (v - before) / 3.6 / STEP
            dist += v / 3.6 * STEP
            slope = sum(h * math.sin(dist / w + p) for w, p, h in hill)
            force = mass * a + mass * 9.81 * (0.012 * (v > 0) + slope * (v > 0)) + 0.36 * (v / 3.6) ** 2      # N at the wheels
            kw = force * v / 3.6 / 1000
            aux = 0.45 + 0.25 * math.sin(t / 97) ** 2
            foot = v > 0 and kw > -1 and want > 0
            accelerator += (clip(3 + kw * (1.9 if ice else 1.2), 0, 100) * foot - accelerator) * 0.6
            braking = (gear == "D" and not v) or a < -0.7 or (gear == "P" and t < 6)
            engine = ice and (kind == "petrol" or kw > 9 or (t < 75))
            push = max(0.0, kw) / 0.88 + 1.2
            if kind == "petrol": ratio = clip(2.45 - v / 42 + accelerator / 130, 0.42, 2.45)
            else: ratio = 1.0
            rpm = max(780 + 420 * math.exp(-t / 45), v * 23.4 * ratio + 6 * accelerator) if engine else 0.0
            if engine: rpm += r.gauss(0, 7)
            torque = push * 9549 / rpm - 6 if engine and v and foot else (4.0 if engine else 0.0)
            load = clip(torque / 95 * 100 + 18, 0, 100) if engine else 0.0
            motor = 0.0 if kind == "petrol" else (kw if kind == "electric" else kw - (push * 0.7 if engine else 0))
            coolant += ((0.03 + push * 0.007) * (coolant < 88) * engine - (coolant - 9) * 0.00013 * (1 + v / 40) - (0.045 if coolant > 89 else 0)) * STEP * 3
            oil += (coolant * 1.05 - oil) * 0.0016 * STEP * 2
            intake += (9 + 14 * math.exp(-v / 30) + coolant * 0.06 - intake) * 0.012 * STEP
            cabin += (22 - cabin) * 0.0022 * STEP + r.gauss(0, 0.004)
            used = (0.35 + 0.27 * push) / 3600 * STEP if engine else 0.0
            fuel -= used
            amps = (motor * (1.08 if motor > 0 else 0.9) + (aux if kind != "petrol" else 0)) * 1000 / (355 if kind == "electric" else 202)
            soc -= amps * STEP / 3600 / (95 if kind == "electric" else 6.5) * 100
            soc = clip(soc, 30 if kind == "hybrid" else 3, 98)
            batt += amps * amps * 2e-7 * STEP
            turn = turn * 0.93 + (r.gauss(0, 24) if v and v < 35 and r.random() < 0.12 else 0) + r.gauss(0, 0.35)
            row = dict(speed=v, accel=a, gear="PRND".index(gear), rpm=max(0, rpm), load=load, accelerator=accelerator, throttle=clip(12 + accelerator * 0.8, 0, 100) if engine else 14.0, torque=torque, kw=kw,
                       coolant=coolant, oil=oil, intake=intake, fuel=fuel, odo=odo + dist / 1000, trip=dist / 1000, volts=(14.25 - 0.35 * (load > 70) + r.gauss(0, 0.02)) if engine or kind != "petrol" else 12.4,
                       outside=9.2 + 0.8 * math.sin(t / 1300), cabin=cabin, evaporator=4 + 3 * math.sin(t / 41) ** 2, steering=turn * 6, brake=1.0 * braking, brakePressure=(8 + max(0, -a) * 14 + r.gauss(0, 0.3)) if braking else 0.0,
                       ratio=ratio, turbine=v * 23.4 * ratio, wheelTurns=v * 8.62, boost=101 + clip(load - 45, -40, 60) * 0.9, slope=slope, soc=soc, packVolts=(355 if kind == "electric" else 202) + (soc - 60) * 0.5 - amps * 0.07,
                       current=amps, motorRpm=v * (81.6 if kind == "electric" else 63.0), motorTorque=motor * 9549 / max(60, v * 70) if v else 0.0, battTemp=batt, runtime=t, yaw=turn * v / 260,
                       lights=1.0 * (420 < t < 1500), left=1.0 * (turn > 9 and int(t / 0.75) % 2 == 0), right=1.0 * (turn < -9 and int(t / 0.75) % 2 == 0), door=1.0 * (3 < t < 11 or t > seconds - 20), belt=1.0 * (t < 24),
                       ac=1.0 * (700 < t < 1900), fan=3.0 if t < 900 else 2.0, clutch=1.0 * (700 < t < 1900 and int(t / 22) % 3 != 0))
            if t < parked and steps:
                for w in {w for _, w, _ in steps}: row[w] = 0.0
                for at, w, on in steps:
                    if t >= at: row[w] = float(on)
                row["clutch"] = row["ac"] if "ac" in {w for _, w, _ in steps} else row["clutch"]
            for k, x in row.items(): q[k][n] = x
        self.q = q

    def motion(self, n, r, engine=True):
        """what the gadget's own sensor feels: x, y, z in g, turning in degrees a second, shake in g"""
        q = self.q
        v, a = q["speed"][n], q["accel"][n] / 9.81
        y, z = 0.42 + a * 0.907 + q["slope"][n] * 0.907, 0.907 - a * 0.42
        shake = 0.004 + 0.0004 * abs(r.gauss(0, 1)) if v == 0 else 0.013 + v * 0.0005 + abs(r.gauss(0, 0.006))
        return [r.gauss(0, 0.001), y, z, 0.4 + r.gauss(0, 0.03), -q["yaw"][n] * 6 + 0.2, -0.3, shake]


# quantity: (what it is called in a car file, what kinds of car have it, widths in bytes with factors and offsets a maker might choose)
U8, U16, U32 = 1, 2, 4
SHAPES = {
    "speed": [(U16, 0.01, 0), (U16, 0.1, 0), (U8, 1, 0), (U16, 1 / 128, 0)], "rpm": [(U16, 0.25, 0), (U16, 1, 0), (U16, 0.5, 0)], "coolant": [(U8, 1, -40), (U8, 0.75, -48), (U8, 1, -50)],
    "oil": [(U8, 1, -40), (U8, 1, -50)], "intake": [(U8, 1, -40), (U8, 0.5, -30)], "accelerator": [(U8, 0.5, 0), (U16, 0.01, 0), (U8, 100 / 255, 0)], "throttle": [(U8, 100 / 255, 0), (U16, 0.01, 0)],
    "torque": [(-U16, 0.1, 0), (-U16, 0.25, 0)], "load": [(U8, 100 / 255, 0)], "volts": [(U8, 0.1, 0), (U16, 0.001, 0), (U16, 0.01, 0)], "fuel": [(U16, 0.01, 0), (U8, 0.2, 0)], "odo": [(U32, 0.1, 0), (U32, 1, 0), (3, 1, 0)],
    "trip": [(U16, 0.1, 0)], "outside": [(U8, 0.5, -40), (U8, 1, -40)], "cabin": [(U8, 0.5, -40), (U8, 0.25, 0)], "evaporator": [(U8, 0.5, -30)], "steering": [(-U16, 0.1, 0)], "brakePressure": [(U16, 0.01, 0), (U8, 0.5, 0)],
    "ratio": [(U16, 0.001, 0)], "turbine": [(U16, 1, 0), (U16, 0.25, 0)], "wheelTurns": [(U16, 1, 0), (U16, 0.5, 0)], "boost": [(U16, 0.1, 0), (U8, 1, 0)], "soc": [(U8, 0.5, 0), (U16, 0.01, 0)], "packVolts": [(U16, 0.1, 0), (U16, 0.5, 0)],
    "current": [(-U16, 0.1, 0), (-U16, 0.01, 0)], "motorRpm": [(-U16, 1, 0)], "motorTorque": [(-U16, 0.125, 0), (-U16, 0.1, 0)], "battTemp": [(U8, 1, -40)], "runtime": [(U16, 1, 0), (U32, 1, 0)], "yaw": [(-U16, 0.01, 0)],
}
HOLDS = {                                       # which computer keeps what
    "petrol": {"ENGINE": "rpm torque coolant oil intake accelerator throttle load volts boost runtime", "TRANS": "ratio turbine wheelTurns oil accelerator", "METER": "speed odo trip fuel outside coolant", "CLIMATE": "cabin evaporator outside",
               "ABS": "speed brakePressure yaw", "BODY": "volts"},
    "hybrid": {"ENGINE": "rpm coolant intake accelerator load volts", "HYBRID": "soc packVolts current motorRpm motorTorque accelerator battTemp speed", "METER": "speed odo trip fuel outside", "CLIMATE": "cabin evaporator outside", "ABS": "speed brakePressure yaw", "BODY": "volts"},
    "electric": {"HYBRID": "soc packVolts current motorRpm motorTorque battTemp accelerator speed", "METER": "speed odo trip outside", "CLIMATE": "cabin evaporator outside", "ABS": "speed brakePressure yaw", "BODY": "volts"},
}
SWITCHES = {"ENGINE": "brake clutch", "TRANS": "", "HYBRID": "brake", "METER": "left right belt lights", "CLIMATE": "ac", "ABS": "brake", "BODY": "door lights left right"}
ADDRESS = {"ENGINE": ("7E0", "7E8"), "TRANS": ("7E1", "7E9"), "HYBRID": ("7E2", "7EA"), "METER": ("7C0", "7C8"), "CLIMATE": ("7C4", "7CC"), "ABS": ("7B0", "7B8"), "BODY": ("7B6", "7BE")}      # with make "daihatsu": ABS only while parked, 7B6 known to nobody


class Car:
    """one car, invented from its seed. lists: does it keep lists of its numbers (2100, 2120 ...), like many Japanese cars"""

    def __init__(self, seed=1, kind="petrol", standard=None, address=ADDRESS, lists=True):
        r = self.r = random.Random(seed * 104729 + 7)
        self.seed, self.kind, self.address = seed, kind, address
        self.standard = kind != "electric" if standard is None else standard
        self.confirmed = self.pending = b""                        # trouble codes of the engine, two bytes each
        self.shadows = {}                                          # (tx, request, at): the quantity that this place follows in a way of its own
        self.truth, self.records = {}, {}                          # name: (tx, request, at, bytes (negative: signed), little, factor, offset) / (tx, request): the parts of its answer
        for ecu, what in HOLDS[kind].items():
            tx = address[ecu][0]
            parts = [("value", w) for w in what.split() if r.random() < 0.9 or w in ("speed", "rpm", "odo", "soc")] + [("bits", SWITCHES[ecu])]
            if ecu in ("TRANS", "HYBRID"): parts.append(("gear", "gear"))
            parts += [("constant", None)] * r.randint(2, 5) + [("counter", None)] * r.randint(1, 2) + [("noise", None)] * r.randint(0, 2) + [("smooth", r.choice(what.split()))]
            r.shuffle(parts)
            number, at, left = r.randint(1, 4), 0, 0
            for part in parts:
                if at >= left:
                    if at: number += r.choice([1, 1, 1, 2, 3])
                    req, at, left = f"21{number:02X}", 0, r.choice([2, 4, 6, 10, 14])
                    self.records[tx, req] = []
                self.records[tx, req].append(self.part(ecu, tx, req, at, *part))
                at += abs(self.records[tx, req][-1]["n"])
        self.lists = {}
        for tx in {k[0] for k in self.records}:
            have = {int(q[2:], 16) for t, q in self.records if t == tx}
            for page in range(0, max(have) + 1, 32) if lists else ():
                bits = sum(1 << (32 - (x - page)) for x in have if page < x <= page + 32) | (max(have) > page + 32)
                self.lists[tx, f"21{page:02X}"] = bits.to_bytes(4, "big")

    def part(self, ecu, tx, req, at, how, what):
        r = self.r
        if how == "value":
            n, k, off = r.choice(SHAPES[what])
            p = dict(how=how, what=what, n=n, k=k, off=off, little=abs(n) == 2 and ecu in ("METER", "CLIMATE") and r.random() < 0.5)
            name = what if (what not in self.truth) else f"{what}_{ecu}"
            self.truth[name] = (tx, req, at, n, p["little"], k, off)
            return p
        if how == "gear":
            codes = r.choice([(1, 2, 3, 4), (0, 1, 2, 3), (0x10, 0x20, 0x40, 0x80), (8, 7, 6, 5)])
            self.truth["gear" if "gear" not in self.truth else f"gear_{ecu}"] = (tx, req, at, 1, False, codes, 0)
            return dict(how=how, n=1, codes=codes)
        if how == "bits":
            bits = {}
            for w in what.split():
                b = r.choice([x for x in range(8) if x not in bits.values()]); bits[w] = b
                self.truth[f"{w}_{ecu}"] = (tx, req, at, "bit", b, 1, 0)
            return dict(how=how, n=1, bits=bits, base=r.randrange(256) & ~sum(1 << b for b in bits.values()))
        if how == "constant": n = r.choice([1, 2, 4]); return dict(how=how, n=n, d=bytes(r.randrange(256) for _ in range(n)))
        if how == "counter": return dict(how=how, n=1, k=r.choice([1, 2, 5]))
        if how == "noise": return dict(how=how, n=1)
        self.shadows[tx, req, at] = what
        return dict(how="smooth", what=what, n=1, lag=r.uniform(0.02, 0.2), scale=r.uniform(0.3, 1.7), y=0.0)       # the car's own filtered or odd version of something: no name is right for it

    def answer(self, parts, q, n, noise):
        o = b""
        for p in parts:
            how, size = p["how"], abs(p["n"])
            if how == "value":
                raw = round((q[p["what"]][n] - p["off"]) / p["k"])
                top = 1 << size * 8
                raw = int(clip(raw, -top // 2, top // 2 - 1)) if p["n"] < 0 else int(clip(raw, 0, top - 1))
                o += raw.to_bytes(size, "little" if p["little"] else "big", signed=p["n"] < 0)
            elif how == "gear": o += bytes([p["codes"][int(q["gear"][n])]])
            elif how == "bits": o += bytes([p["base"] | sum((q[w][n] > 0) << b for w, b in p["bits"].items())])
            elif how == "constant": o += p["d"]
            elif how == "counter": o += bytes([int(n * p["k"]) & 255])
            elif how == "noise": o += bytes([noise.randrange(256)])
            else: p["y"] += (q[p["what"]][n] - p["y"]) * p["lag"]; o += bytes([int(abs(p["y"]) * p["scale"]) & 255])
        return o

    def standards(self, q, n):
        """service 01 at the engine, for cars that have it"""
        u8 = lambda x: int(clip(round(x), 0, 255))
        two = lambda x: int(clip(round(x), 0, 65535)).to_bytes(2, "big")
        d = {0x01: bytes([0, 7, 0xE1, 0]), 0x04: bytes([u8(q["load"][n] * 2.55)]), 0x05: bytes([u8(q["coolant"][n] + 40)]), 0x06: bytes([128 + n // 90 % 5]), 0x0B: bytes([u8(min(q["boost"][n], 255))]), 0x0C: two(q["rpm"][n] * 4), 0x0D: bytes([u8(q["speed"][n])]),
             0x0F: bytes([u8(q["intake"][n] + 40)]), 0x11: bytes([u8(q["throttle"][n] * 2.55)]), 0x1C: b"\x01", 0x1F: two(q["runtime"][n]), 0x21: b"\0\0", 0x2F: bytes([u8(q["fuel"][n] / 30 * 255)]), 0x31: two(q["trip"][n] + 812), 0x33: b"\x65",
             0x42: two(q["volts"][n] * 1000), 0x46: bytes([u8(q["outside"][n] + 40)]), 0x49: bytes([u8(q["accelerator"][n] * 1.6 + 30)]), 0x51: b"\x01"}
        for page in (0, 0x20, 0x40): d[page] = (sum(1 << (32 - (x - page)) for x in d if page < x <= page + 32 and x % 32) | (page < 0x40)).to_bytes(4, "big")
        return d

    def rows(self, journey, begin=0.0):
        """lines "t tx request answer" for test/car/sim.c, only where something has changed"""
        q, noise, last, out = journey.q, random.Random(self.seed), {}, []
        for p in (p for parts in self.records.values() for p in parts): p.pop("y", None); p["y"] = 0.0

        def put(t, tx, req, d):
            if last.get((tx, req)) == d: return
            last[tx, req] = d
            out.append(f"{begin + t:.1f} {tx} {req} {d.hex()}\n")
        for (tx, req), d in self.lists.items(): put(0, tx, req, b"\x61" + bytes.fromhex(req[2:]) + d)
        if self.standard:                                           # the engine's trouble codes, in the way the law asks: how many, two bytes each
            for req, answer, codes in (("03", 0x43, self.confirmed), ("07", 0x47, self.pending)): put(0, self.address["ENGINE"][0], req, bytes([answer, len(codes) // 2]) + codes)
        for n in range(journey.n):
            t = journey.t[n]
            put(t, "TRUE", "speed", int(q["speed"][n] * 10 + (0.99 if q["speed"][n] else 0)).to_bytes(2, "big"))
            put(t, "TRUE", "gear", "PRND"[int(q["gear"][n])].encode())
            if n % 2 == 0:
                m = journey.motion(n, noise)
                put(t, "GADGET", "motion", b"".join(int(clip(round(x * k), -32768, 32767)).to_bytes(2, "big", signed=True) for x, k in zip(m, (8192, 8192, 8192, 64, 64, 64, 8192))))
            for (tx, req), parts in self.records.items(): put(t, tx, req, b"\x61" + bytes.fromhex(req[2:]) + self.answer(parts, q, n, noise))
            if self.standard:
                for pid, d in self.standards(q, n).items(): put(t, self.address["ENGINE"][0], f"01{pid:02X}", bytes([0x41, pid]) + d)
        return out

    def ecus(self, make="daihatsu"):
        """the lines of a car file that say where to ask, and nothing about what it means"""
        lists = {t for t, _ in self.lists}
        return "".join(f"ecu\t{e}\t{a}\t{b}\t{'parked' if e in ('ABS', 'BODY') else 'free'}\t5\t{'0100-01E0 ' if e == 'ENGINE' and self.standard else ''}{'2100-2160' if a in lists else ''}\t-\n".replace("\t\t", "\t-\t") for e, (a, b) in self.address.items() if e in HOLDS[self.kind])


def write(path, car, journey): path.write_text("".join(car.rows(journey)))


if __name__ == "__main__":                      # othercar.py FILE [seed] [kind] [seconds]: a recording, and what is where
    import json, pathlib, sys
    a = sys.argv[1:] + ["", "", "", ""]
    seed, kind = int(a[1] or 1), a[2] or "petrol"
    c = Car(seed, kind)
    write(pathlib.Path(a[0]), c, Journey(float(a[3] or 2400), seed, kind))
    print(json.dumps({k: list(v) for k, v in c.truth.items()}))
