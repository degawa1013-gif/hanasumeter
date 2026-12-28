# SPDX-License-Identifier: MIT
"""Made-up Toyota RAV4s with petrol engines for the rehearsal of an evening (test_evening.py): what their engine computer lists, how it behaves from the first press of the start button to the last,
and a drive made of physics. No line in here was recorded in a car. What they are made after (looked up on 28 December 2026):
  which numbers a RAV4's engine lists      OBDb, Toyota-RAV4 (https://github.com/OBDb/Toyota-RAV4, CC BY-SA 4.0; read as a source of facts, nothing is copied): the years 2007, 2008, 2012, 2019 to 2025, and other cars
                                           with the 2.0 l engine of the Japanese one (Corolla, Corolla Cross, C-HR, UX). In none of them is there a manifold pressure (010B) or, before 2023, a fuel rate (015E). The
                                           odometer (01A6), and with it the fuel level (012F), stand in the lists of cars for the United States; the same engines sold elsewhere lack both
  what a Japanese one gives by the standard  the lists of cars of makers of radar detectors and meters for the Japanese market:
                                           https://www.blitz.co.jp/new-product/tl_obdadapter_toyota.pdf (ACA31W, ACA36W: speed, revs, coolant, intake air, throttle, air flow, ignition; no oil temperature, no outside temperature)
                                           https://www.yupiteru.co.jp/harness/obd2.pdf and https://www.hks-power.co.jp/product/electronics/monitor/ob-link/application.pdf (MXAA54: by the standard no oil temperature)
                                           https://www.e-comtec.co.jp/taiou/set/obd.pdf
  the start button, the lamps, the needle  https://manual.toyota.jp/pdf/rav4/rav4_202111.pdf: pressed without the brake, the button goes from off to "accessory" to "ignition on"; then the lamps light up to be checked, and go
                                           out after some seconds or when the engine runs (page 60); coolant is a needle without numbers. Page 7 advises against plugging anything but a service tester into the socket
  no idling stop in the petrol MXAA52/54   a test report of 2019 (https://autoc-one.jp/nenpi/5004568/0002.html), and that manual knows none. One dealer lists it for October 2022 to December 2024
                                           (https://221616.com/catalog/toyota/rav4/201904_202512/10145625/); Toyota has built it into other cars, so there is the switch idle_stop
  silence, not a refusal                   SAE J1979 on CAN: a computer that hasn't got the number doesn't answer
What the recording says besides the answers (tx TRUE: speed, gear, awake, usb, volts, mute01) is read by test/car/sim.c"""
import math, random

import othercar

STEP = othercar.STEP

# the numbers of service 01 each of them lists, by computer
OLD = "03 04 05 06 07 0C 0D 0E 0F 10 11 13 1C"
J_OBD = "01 " + OLD + " 15 1F 21 24 2E 30 31 33 34 3C 3E 41 42 43 44 45 47 49 4A 4C 4D 4E 51 53"
TNGA = "01 " + OLD + " 1F 21 2E 30 31 33 34 3C 3E 41 42 43 44 45 46 47 49 4A 4C 4D 4E 51 53 55 56 62 63 65 69 6D 8E 9D 9E"
GEARBOX = "01 04 05 0C 0D 0F 11 1C 1F 21 30 31 41 42 46 4D 4E 65"
MODELS = {
    "2006": dict(name="ACA31W, first years, before Japan asked for J-OBD II: stingy, one page of numbers", lists={"7E0": OLD}, litres=2.4, low=101.6, high=18.2, idle=680, cold=1500),
    "2012": dict(name="ACA31W with J-OBD II", lists={"7E0": J_OBD}, litres=2.4, low=101.6, high=18.2, idle=680, cold=1450),
    "2019": dict(name="MXAA54, as sold in Japan", lists={"7E0": TNGA, "7E1": GEARBOX}, litres=2.0, low=124.0, high=16.4, idle=760, cold=1650),
    "2019us": dict(name="the same as sold in the United States: fuel level, oil temperature, odometer", lists={"7E0": TNGA + " 2F 5C A6", "7E1": GEARBOX}, litres=2.5, low=110.0, high=16.0, idle=720, cold=1550),
}


def bits(numbers, page):
    """the answer to 0100, 0120 ...: which of the next 32 there are; the last one says whether there is another page"""
    v = sum(1 << (32 - (n - page)) for n in numbers if page < n <= page + 32) | any(n > page + 32 for n in numbers)
    return v.to_bytes(4, "big")


class Evening:
    """one stay in the RAV4. acc: seconds with the start button pressed once (the socket gives power, the engine's computer is off); on: ignition without the engine; then the engine, a minute until the car leaves,
    minutes of town, country road and a bit of motorway, P, and off. outside: °C. battery: volts with the ignition on and the engine off, 0.2 less five
    minutes later. The sockets lose their power while the starter turns, as in most cars"""

    def __init__(self, acc=0.0, on=300.0, idle=40.0, drive=1080.0, stay=30.0, after=120.0, seed=1, outside=6.0, warm=False, idle_stop=False, crank=1.0, deaf=0.0, linger=4.0, odo=83412.0, parked_before=0.0, battery=12.25):
        self.on_at, self.start_at = parked_before + acc, parked_before + acc + on
        self.leave_at = self.start_at + crank + idle
        self.stop_at = self.leave_at + drive
        self.off_at = self.stop_at + stay
        self.seconds = self.off_at + after
        self.acc_at = parked_before
        trip = othercar.Journey(drive + 60, seed, "petrol", parked=0.0)      # only its speed, its road and its turning are used. It begins with R and ends in P
        self.n, r = int(self.seconds / STEP), random.Random(seed * 31 + 5)
        self.t = [i * STEP for i in range(self.n)]
        keys = "speed accel gear slope yaw rpm load throttle air coolant oil intake outside volts catalyst fuel odo runtime torque accelerator engine awake usb spark trim shake".split()
        q = self.q = {k: [0.0] * self.n for k in keys}
        coolant, oil, intake, catalyst, fuel, dist, rpm, run = (88.0 if warm else outside + 1.5), (85.0 if warm else outside + 1), outside + 2, outside + 10, 61.0, 0.0, 0.0, 0.0
        stood, base = 0.0, 1.0
        for i, t in enumerate(self.t):
            engine = self.start_at + crank <= t < self.off_at
            cranking = self.start_at <= t < self.start_at + crank
            k = int((t - self.leave_at) / STEP)
            moving = 0 <= k < trip.n and t < self.stop_at + 25
            v, a, slope, yaw = (trip.q[x][k] for x in ("speed", "accel", "slope", "yaw")) if moving else (0.0, 0.0, 0.0, 0.0)
            if t >= self.stop_at and v: v = max(0.0, q["speed"][i - 1] - 6 * STEP); a = -6 / 3.6
            gear = "P" if not moving or (t >= self.stop_at and not v) else "PRND"[trip.q["gear"][k]] if v or trip.q["gear"][k] != 0 else "P"
            stood = 0.0 if v or not engine else stood + STEP
            stopped = idle_stop and engine and moving and stood > 3 and coolant > 60 and gear == "D"
            kw = max(0.0, (1650 * a + 1650 * 9.81 * (0.011 * (v > 0) + slope * (v > 0)) + 0.44 * (v / 3.6) ** 2) * v / 3.6 / 1000)
            if engine and not stopped:
                run += STEP
                want = 700 + 900 * math.exp(-run / 50) * (coolant < 60)
                pull = 1050 + 38 * kw ** 0.95                                # a CVT turns the engine as fast as the power needs it
                goal = max(want, min(v * 101, max(v * 17.0, pull))) if v > 1 else want
                rpm += (goal - rpm) * 0.45 + r.gauss(0, 6)
                rpm = max(600.0, rpm)
            elif cranking: rpm = 230 + r.gauss(0, 20)
            else: rpm = 0.0
            foot = v > 0 and kw > 0.5 and not (a < -0.4)
            push = (kw / 0.86 + 1.6) if engine and not stopped else 0.0
            fuel_gs = 0.0 if not engine or stopped or (v > 25 and a < -0.5) else 0.16 + push * 0.072
            air = fuel_gs * 14.6 + (0.4 if engine and not stopped else 0.0)
            load = min(100.0, 100 * push * 9.55 / max(rpm, 500) / 0.21) if engine and not stopped else 0.0
            coolant += ((0.09 + push * 0.0085) * (coolant < 88) * (engine and not stopped) - (coolant - outside) * 0.00016 * (1 + v / 45) - (0.05 if coolant > 90 else 0)) * STEP      # cold to warm in seven or eight minutes on the road
            oil += ((coolant + 6 * engine) - oil) * 0.0017 * STEP * 2
            intake += (outside + 3 + 16 * math.exp(-v / 25) * engine - intake) * 0.012 * STEP
            catalyst += ((430 + kw * 9 if engine and not stopped else outside) - catalyst) * (0.02 if engine else 0.004) * STEP
            fuel -= fuel_gs * STEP / 745 / 55 * 100                        # percent of 55 l
            dist += v / 3.6 * STEP
            on = self.on_at <= t < self.off_at
            awake = self.on_at <= t < self.off_at + linger and not (cranking and t < self.start_at + deaf)
            volts = 14.1 + 0.15 * math.sin(t / 60) if engine else 10.1 + r.gauss(0, 0.3) if cranking else battery - 0.18 * min(1, (t - self.on_at) / 300) if on else battery + 0.25
            row = dict(speed=v, accel=a, gear="PRND".index(gear), slope=slope, yaw=yaw, rpm=rpm, load=load, throttle=14 + min(78, push * 0.72) if engine or on else 14.0, air=air, coolant=coolant, oil=oil, intake=intake, outside=outside + 0.6 * math.sin(t / 700),
                       volts=volts + r.gauss(0, 0.02), catalyst=catalyst, fuel=fuel, odo=odo + dist / 1000, runtime=run, torque=min(100, load * 0.95) - (6 if engine and not foot else 0), accelerator=15 + (min(60, kw * 1.1) if foot else 0), engine=float(engine),
                       awake=float(awake), usb=float(self.acc_at <= t < self.off_at and not self.start_at <= t < self.start_at + crank + 0.6), spark=5.0 if not engine else 14 + 18 * (v > 0) + r.gauss(0, 2), trim=r.gauss(0, 1.5) if engine else 0.0,
                       shake=(0.0035 + 0.0045 * engine * (rpm < 1100) + abs(r.gauss(0, 0.0012))) if not v else 0.013 + v * 0.0005 + abs(r.gauss(0, 0.006)))
            for w, x in row.items(): q[w][i] = x

    def at(self, name, t): return self.q[name][min(self.n - 1, max(0, int(t / STEP)))]


class Rav4:
    """one of MODELS. rows(evening): a recording for test/car/sim.c"""

    def __init__(self, year="2019"):
        self.year, m = year, MODELS[year]
        self.__dict__.update({k: v for k, v in m.items() if k != "lists"})
        self.numbers = {tx: sorted(int(x, 16) for x in l.split()) for tx, l in m["lists"].items()}

    def listed(self, tx="7E0"): return {f"01{n:02X}" for n in self.numbers[tx]} | {f"01{p:02X}" for p in self.pages(tx)}
    def pages(self, tx): return [p for p in range(0, 0xE0, 32) if p == 0 or any(n > p for n in self.numbers[tx])]

    def official(self, q, i):
        u8 = lambda x: bytes([int(othercar.clip(round(x), 0, 255))])
        two = lambda x: int(othercar.clip(round(x), 0, 65535)).to_bytes(2, "big")
        on = q["engine"][i]
        lam = two(32768 * (1.0 + q["trim"][i] / 400) if on else 65535)
        return {
            0x01: bytes([0, 7, 0xE1, 0]), 0x03: bytes([2 if on and q["coolant"][i] > 40 else 1, 0]), 0x04: u8(q["load"][i] * 2.55), 0x05: u8(q["coolant"][i] + 40), 0x06: u8(128 + q["trim"][i] * 1.28), 0x07: u8(130), 0x0C: two(q["rpm"][i] * 4), 0x0D: bytes([int(q["speed"][i])]),
            0x0E: u8((q["spark"][i] + 64) * 2), 0x0F: u8(q["intake"][i] + 40), 0x10: two(q["air"][i] * 100), 0x11: u8(q["throttle"][i] * 2.55), 0x13: b"\x03", 0x15: bytes([0x90 if on else 0x12, 0xFF]), 0x1C: b"\x0A", 0x1F: two(q["runtime"][i]), 0x21: b"\0\0", 0x24: lam + two(26000),
            0x2E: u8(20 * on), 0x2F: u8(q["fuel"][i] * 2.55), 0x30: b"\xFF", 0x31: two(9120 + q["odo"][i] - q["odo"][0]), 0x33: b"\x65", 0x34: lam + two(32768 + q["trim"][i] * 9), 0x3C: two((q["catalyst"][i] + 40) * 10), 0x3E: two((q["catalyst"][i] * 0.8 + 40) * 10),
            0x41: bytes([0, 7, 0xE1, 0]), 0x42: two(q["volts"][i] * 1000), 0x43: two(q["load"][i] * 2.1), 0x44: two(32768), 0x45: u8(max(0, q["throttle"][i] - 14) * 2.55), 0x46: u8(q["outside"][i] + 40), 0x47: u8(q["throttle"][i] * 1.27 + 30), 0x49: u8(q["accelerator"][i] * 2.55), 0x4A: u8(q["accelerator"][i] * 1.27 + 20),
            0x4C: u8(q["throttle"][i] * 2.55), 0x4D: b"\0\0", 0x4E: b"\x4E\x20", 0x51: b"\x01", 0x53: two(20000), 0x55: b"\x80", 0x56: b"\x81", 0x5C: u8(q["oil"][i] + 40), 0x62: u8(q["torque"][i] + 125), 0x63: two(205), 0x65: bytes([0x0F, 4]), 0x69: bytes([7, 0, 0, 0x80, 0, 0, 0]),
            0x6D: bytes([3]) + two(700 if on else 400) + two(690 if on else 400) + u8(30) + bytes(5), 0x8E: u8(125 + 8 * on), 0x9D: two(q["air"][i] / 14.6 * 50) * 2, 0x9E: two(q["air"][i] * 5), 0xA6: round(q["odo"][i] * 10).to_bytes(4, "big")}

    def rows(self, e):
        q, last, out, noise = e.q, {}, [], random.Random(7)

        def put(t, tx, what, d):
            if last.get((tx, what)) == d: return
            last[tx, what] = d
            out.append(f"{t:.1f} {tx} {what} {d.hex()}\n")
        put(0, "TRUE", "mute01", b"\1")
        for i in range(e.n):
            t = e.t[i]
            put(t, "TRUE", "speed", int(q["speed"][i] * 10 + (0.99 if q["speed"][i] else 0)).to_bytes(2, "big"))
            put(t, "TRUE", "gear", "PRND"[int(q["gear"][i])].encode())
            put(t, "TRUE", "awake", bytes([int(q["awake"][i])]))
            put(t, "TRUE", "usb", bytes([int(q["usb"][i])]))
            if i % 4 == 0 or q["usb"][i] != q["usb"][i - 1]: put(t, "TRUE", "volts", round(q["volts"][i] * 100).to_bytes(2, "big"))
            if i % 2 == 0:
                a = q["accel"][i] / 9.81
                m = [noise.gauss(0, 0.001), 0.42 + a * 0.907 + q["slope"][i] * 0.907, 0.907 - a * 0.42, 0.4 + noise.gauss(0, 0.03), -q["yaw"][i] * 6 + 0.2, -0.3, q["shake"][i]]
                put(t, "GADGET", "motion", b"".join(int(othercar.clip(round(x * k), -32768, 32767)).to_bytes(2, "big", signed=True) for x, k in zip(m, (8192, 8192, 8192, 64, 64, 64, 8192))))
            all_ = self.official(q, i)
            for tx, numbers in self.numbers.items():
                if not i:
                    for p in self.pages(tx): put(0, tx, f"01{p:02X}", bytes([0x41, p]) + bits(numbers, p))
                for n in numbers: put(t, tx, f"01{n:02X}", bytes([0x41, n]) + all_[n])
        return out

    def write(self, path, evening): path.write_text("".join(self.rows(evening)))


if __name__ == "__main__":                      # rav4.py FILE [model]: the recording of one evening
    import pathlib, sys
    e = Evening()
    Rav4((sys.argv + ["2019"])[2] if len(sys.argv) > 2 else "2019").write(pathlib.Path(sys.argv[1]), e)
    print({k: round(getattr(e, k)) for k in ("acc_at", "on_at", "start_at", "leave_at", "stop_at", "off_at", "seconds")})
