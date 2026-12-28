"""A made-up drive with a known truth, as the gadget would record it: used by test_hanadata.py (the exact calculation afterwards) and test_hill.py (the live one)."""
import math, random

KG, G = 1595.0, 9.80665
M, GEAR = KG * 1.05, 69.95 * 2 * math.pi / 60 * 3.6


def turned(v, a, i, j): return [v[k] if k not in (i, j) else v[i] * math.cos(a) - v[j] * math.sin(a) if k == i else v[i] * math.sin(a) + v[j] * math.cos(a) for k in range(3)]


LEFT = math.radians(10)                                     # a street corner, a second
# one round each, (seconds, m/s2, turning in rad/s): the foot is firmer than in the streets of drive(), the speed changes more
TOWN = ((6, 0, 0), (9, 1.7, 0), (30, 0, 0), (4, -1.5, 0), (12, 0, 0), (5, 1.2, 0), (10, 0, 0), (6, -1.5, 0), (9, 0, LEFT), (5, -1.4, 0))
COUNTRY = ((12, 0, 0), (16, 1.4, 0), (15, 0, 0), (8, -1.2, 0), (18, 0, LEFT / 2), (8, 1.2, 0), (25, 0, 0), (15, -1.5, 0))


def drive(seed=4, rounds=2, bias=(0.8, -13.0, 0.5), motion=True, tilt=(0.6, -0.25, 0.9), hills=0.03, gps=None, counter=False, silent=(), motorway=0, rest=0, legs=None, slope=None, jump=(0, 0)):
    """rows of the raw record, [(second, height)], and at the end: seconds, metres, height, kWh out of the battery. Every round is four streets with a left turn after each, back to where it began.
    gps=120: a satellite receiver, too, and the drive begins 120 m above the sea. Its height is off by about 5 m, to the same side for minutes.
    counter: the battery counts its charge, as the Leaf's does. silent: [(from, to)] seconds in which nobody asks the car (somebody is talking), only the gadget's own rows go on. motorway: so many seconds at 86 km/h instead of the streets.
    rest: the motorway twice, and so many seconds standing between them.
    legs: something else for one round, (seconds, m/s2, turning in rad/s, kW from a charger). slope: the road's, by the metres driven. jump: (second, points) at which the battery corrects its count"""
    left, quiet = 70.0, lambda t: any(a < t < b for a, b in silent)      # %
    rnd = random.Random(seed)
    mount = lambda v: turned(turned(turned(v, tilt[0], 1, 2), tilt[1], 0, 2), tilt[2], 0, 1)       # the car's ahead, left, up -> the gadget's own axes
    slope = slope or (lambda s: hills * math.sin(s / 350) + hills / 7.5)
    t = v = s = h = e = 0.0
    out, truth, a_, w_, n = [], [], [], [], 0
    way, lat, lon, off, luck = math.radians(30), 35.6812362, 139.7671248, 4.0, random.Random(seed + 1)
    streets = ((6, 0, 0), (12, 1.3, 0), (45, 0, 0), (10, -1.0, 0), (9, 0, LEFT), (6, -0.95, 0))       # stand, speed up, go, slow down, turn left, stop
    if motorway: streets = ((6, 0, 0), (20, 1.2, 0), (motorway, 0, 0), (24, -1.0, 0)) + ((rest, 0, 0), (20, 1.2, 0), (motorway, 0, 0), (24, -1.0, 0)) * bool(rest)
    for _ in range(rounds if legs else 1 if motorway else 4 * rounds):
        for long_, acc, yaw, *plug in legs or streets:
            for _ in range(int(long_ * 10)):
                a, th = acc if v + acc * 0.1 > 0 else -v / 0.1, slope(s)
                push = M * a + KG * G * th + (0.0110 * KG * G if v > 0.1 else 0) + 0.3973 * v * v
                brake = max(0.0, -push - 900) if a < -0.5 else 0.0
                nm = (push + brake) / GEAR
                nm = nm / 0.965 if nm > 0 else nm * 0.965
                a_.append(mount([(a + G * th) / G, v * yaw / G, 1.0])); w_.append(mount([0, 0, math.degrees(yaw)]))
                way -= yaw * 0.1; lat += v * 0.1 * math.cos(way) / 111000; lon += v * 0.1 * math.sin(way) / 111320 / math.cos(math.radians(lat))
                if gps is not None and n % 10 == 8:
                    off += -off / 180 + luck.gauss(0, 5 * math.sqrt(2 / 180))
                    out.append(f"{t:.1f},GADGET,gps,{round(lat * 1e7) & 0xffffffff:08x}{round(lon * 1e7) & 0xffffffff:08x}{round((gps + h + off + luck.gauss(0, 1) + 1000) * 10):04x}{round(v * 36):04x}{round(math.degrees(way) % 360 * 10):04x}0c09\n")
                v += a * 0.1; s += v * 0.1; h += v * 0.1 * th; t += 0.1; n += 1
                if n % 10 == 0:
                    m = [sum(x[k] for x in a_) / 10 * 1.03 + rnd.gauss(0, 0.004) for k in range(3)] + [sum(x[k] for x in w_) / 10 + bias[k] + rnd.gauss(0, 0.05) for k in range(3)]
                    if motion: out.append(f"{t:.1f},GADGET,motion," + "".join(f"{round(x * (8192 if k < 3 else 64)) & 0xffff:04x}" for k, x in enumerate(m)) + ("00f0\n" if v > 0.1 else "0020\n"))      # shaking: 0.03 g on the road, 0.004 g standing
                    a_, w_ = [], []
                    truth.append((t, h))
                if n % 20 == 0: out.append(f"{t:.1f},797,22121A,{round(v * 36):04x}\n")
                if n % 20 == 7: out.append(f"{t:.1f},797,221255,{round(v * 3.6 * 69.95):04x}\n")
                if n % 20 == 12: out.append(f"{t:.1f},797,221254,{round(nm * 64) & 0xffff:04x}\n")
                if n % 40 == 3: out.append(f"{t:.1f},797,221119,{round(brake / 10):04x}\n")
                kw = nm * GEAR * v / 1000 * (1 / 0.9 if nm > 0 else 0.9) + 0.5
                if counter: kw = nm * GEAR * v / 1000 * (1.06 if nm > 0 else 1 / 1.06) + 1.36 * (v > 0.1) + 0.3 - sum(plug); left -= kw / 0.35 / 36000 / 0.96      # 96 Ah when full, 0.3 kW of lamps, 1.36 kW that motor and inverter want while they turn
                if n == round(jump[0] * 10): left += jump[1]
                if n % 20 == 16:
                    out.append(f"{t:.1f},79B,2101,000000000000{round(-kw * 1e6 / 350) & 0xffffffff:08x}0000000000000000{35000:04x}{'00' * 10}{round(left * 1e4) if counter else 0:08x}{960000 if counter else 0:08x}{'00' * 3}\n"); e += kw * 2 / 3600
    return [l for l in out if "GADGET" in l or not quiet(float(l.split(",", 1)[0]))], truth, t, s, h, e
