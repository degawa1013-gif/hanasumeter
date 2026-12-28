#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""偽の OBD アダプタ。PC の Bluetooth で「FAKE-OBD」という名の ELM327（BLE、FFF0）になり、実車から取った応答を、走っているように動かして返す。
本体は `>hana_fake=1` で、これだけにつながる（読んだ値は何も残さない）。

  sudo なしで: python3 fake_obd.py [--gear D|P] [--soc 62] [--log 要求の記録.txt]
  動いている間に 1 行: gear P / gear D / off（車が答えなくなる）/ on / slow 0.3（返事を遅らせる）/ drop（電波を切る）/ quit
     set 797 221304 00fe（この番号の答えの中身を決める）/ unset 797 221304 / volts 12.4（12V。volts 0 で元に戻す）/ charge 45（45 kW で充電しているように。charge 0 で終わり）

  --replay 記録.jsonl [--at 秒] [--loop 秒]: 実車の走行の記録（1 行に {"t":, "tx":, "req":, "d":}）を、そのときの速さで再生する。
     全部の番号が、記録の時刻どおりの値で答える。1 行 at 300 で、300 秒の所へ飛ぶ

要: python3-dbus、python3-gi、BlueZ 5.48 以上"""
import argparse, bisect, json, math, pathlib, random, sys, threading, time
import dbus, dbus.exceptions, dbus.mainloop.glib, dbus.service
from gi.repository import GLib

FIXTURES = pathlib.Path(__file__).resolve().parents[1] / "fixtures"
REC = {}
for f in ("ze1_charging_on.json", "ze1_on.json"):
    for r in json.loads((FIXTURES / f).read_text())["responses"]: REC[r["tx"], r["req"]] = r
ap = argparse.ArgumentParser(); ap.add_argument("--gear", default="D"); ap.add_argument("--soc", type=float, default=62.0); ap.add_argument("--log"); ap.add_argument("--replay"); ap.add_argument("--at", type=float, default=0); ap.add_argument("--loop", type=float, default=0); A = ap.parse_args()
LOG = open(A.log, "a", buffering=1) if A.log else None
S = dict(gear=A.gear, soc=A.soc, on=True, slow=0.06, t0=time.time(), weak=None, volts=0.0, charge=0.0, charge_t=0.0)
FIX = {}                                 # 決めた答え（set）


class Replay:
    """記録した答えを、時刻どおりに返す。まだ答えの無い時刻なら、いちばん近いあとの答え"""
    RX = {"707": "727", "70C": "700", "70E": "70F", "71D": "72D", "71E": "72E", "73D": "73E", "73F": "761", "740": "760", "742": "762", "743": "763", "744": "764", "745": "765", "746": "783", "747": "767", "74D": "76D", "74E": "76E", "752": "772", "755": "775", "75D": "77D", "784": "78C", "792": "793", "796": "7B6", "797": "79A", "79B": "7BB", "79D": "7BD", "7D4": "7D5", "7F1": "7F9"}     # 2026-12-24 に答えた 27 台
    def __init__(s, path, at, loop):
        s.d, s.times = {}, []
        for l in open(path):
            r = json.loads(l)
            if "tx" in r and r.get("d"): s.d.setdefault((r["tx"], r["req"]), []).append((r["t"], bytes.fromhex(r["d"]))); s.times.append(r["t"])
        s.t0, s.end, s.loop = min(s.times), max(s.times), loop
        s.go(at)
        print(f"再生: {len(s.d)} 種類、{len(s.times)} 個、{(s.end - s.t0) / 60:.1f} 分", flush=True)
    def go(s, at): s.start = time.time() - at
    def now(s):
        t = time.time() - s.start
        return s.t0 + (t % s.loop if s.loop else min(t, s.end - s.t0))
    def answer(s, tx, req):
        v = s.d.get((tx, req))
        if not v: return (s.RX[tx], bytes([0x7F, int(req[:2], 16), 0x12])) if tx in s.RX else None
        k = bisect.bisect_right(v, (s.now(), b"\xff" * 9)) - 1
        return s.RX[tx], bytearray(v[max(k, 0)][1])


def payload(r):
    d, n = [], 0
    for l in r["lines"]:
        b = bytes.fromhex(l[4:].replace(" ", ""))
        k = b[0] >> 4
        if k == 0: return bytearray(b[1:1 + (b[0] & 15)])
        if k == 1: n = (b[0] & 15) << 8 | b[1]; d += b[2:]
        elif k == 2: d += b[1:]
    return bytearray(d[:n])


def frames(rx, p):
    if len(p) <= 7: return [f"{rx} {len(p):02X} " + " ".join(f"{b:02X}" for b in p)]
    o = [f"{rx} {0x10 | len(p) >> 8:02X} {len(p) & 255:02X} " + " ".join(f"{b:02X}" for b in p[:6])]
    for i, k in enumerate(range(6, len(p), 7)): o.append(f"{rx} {0x20 | (i + 1) & 15:02X} " + " ".join(f"{b:02X}" for b in p[k:k + 7].ljust(7, b"\xff")))
    return o


PLAY = Replay(A.replay, A.at, A.loop) if A.replay else None


def car():
    """いまの車速（km/h）と出力（kW）。発進・巡航・減速・停止をくり返す"""
    if S["gear"] != "D": return 0.0, 0.6
    t = (time.time() - S["t0"]) % 90
    v = 60 * (t / 20) if t < 20 else 60 + 4 * math.sin(t) if t < 60 else 60 * (75 - t) / 15 if t < 75 else 0
    a = 3 if t < 20 else 0 if t < 60 else -4 if t < 75 else 0
    return max(v, 0), 0.6 + v * .09 + v * v * .0015 + a * v * (.075 if a > 0 else .05) + random.gauss(0, .2) * (v > 0)


def charging(tx, req, p):
    """充電しているように、電池の電流と残量と、充電の印を書き換える"""
    if tx == "79B" and req == "2101" and len(p) > 38:
        d, volts = 2, int.from_bytes(p[20:22], "big") / 100
        soc = min(97.0, int.from_bytes(p[d + 30:d + 34], "big") / 1e4 + S["charge"] * (time.time() - S["charge_t"]) / 3600 / 33 * 100)
        p[d + 6:d + 10] = int(S["charge"] * 1e6 / max(volts, 300)).to_bytes(4, "big", signed=True)          # 電池に入る向きが正（mA）
        p[d + 30:d + 34] = int(soc * 1e4).to_bytes(4, "big")
    if tx == "797" and req in ("22114E", "221234", "221156", "22121A"): p[3:] = {"22114E": b"\x03", "221234": b"\x02", "221156": b"\x01", "22121A": b"\0\0"}[req] + p[3 + (2 if req == "22121A" else 1):]
    return p


def answer(tx, req):
    if not S["on"]: return None
    if (tx, req) in FIX: return (PLAY or Replay).RX[tx], bytearray([int(req[:2], 16) + 0x40]) + bytes.fromhex(req[2:]) + FIX[tx, req]
    if PLAY:
        r = PLAY.answer(tx, req) if len(req) in (4, 6) else None
        return (r[0], charging(tx, req, bytearray(r[1]))) if r and S["charge"] else r
    if len(req) == 2: return None
    v, kw = car()
    r = REC.get((tx, req))
    if tx == "79B" and req == "2101":
        p = payload(r); d = 2; volts = 345 + (S["soc"] - 50) * .5 - kw * .22
        S["soc"] -= kw / 3600 * 3 / 38 * 100
        p[d + 31:d + 34] = int(S["soc"] * 1e4).to_bytes(3, "big"); p[d + 6:d + 10] = int(-kw * 1000 / volts * 1000).to_bytes(4, "big", signed=True); p[d + 18:d + 20] = int(volts * 100).to_bytes(2, "big")
        return r["rx"], p
    if tx == "79B" and req == "2102":
        p = payload(r)
        if S["weak"]: k = 2 + 2 * (S["weak"] - 1); p[k:k + 2] = (int.from_bytes(p[k:k + 2], "big") - 90).to_bytes(2, "big")
        return r["rx"], p
    if tx == "797" and req == "221156": return "79A", bytearray.fromhex("621156") + bytes([{"P": 1, "R": 2, "N": 3, "D": 4, "B": 7}[S["gear"]]])
    if tx == "797" and req == "22121A": return "79A", bytearray.fromhex("62121A") + int(v * 10).to_bytes(2, "big")
    if tx == "797" and req == "221255": return "79A", bytearray.fromhex("621255") + int(v * 68).to_bytes(2, "big")
    if tx == "797" and req == "221254": return "79A", bytearray.fromhex("621254") + int(max(-200, min(300, kw * 60 / max(v, 5) * 3)) * 64).to_bytes(2, "big", signed=True)
    if r: return r["rx"], payload(r)
    return None


class Elm:
    def __init__(s): s.buf = ""; s.sh = "7DF"; s.out = None
    def feed(s, data):
        for c in data.decode("latin1"):
            if c != "\r": s.buf += c.strip(); continue
            cmd, s.buf = s.buf.upper(), ""
            s.run(cmd)
    def run(s, cmd):
        obd = not cmd.startswith("AT")
        if LOG or obd: (LOG or sys.stdout).write(f"{time.strftime('%H:%M:%S')}.{int(time.time() * 1000) % 1000:03d} {S['gear']} {s.sh if obd else ''} {cmd}\n") if obd else None
        if cmd in ("ATWS", "ATZ"): t = "\r\rELM327 v1.5\r\r>"
        elif cmd == "ATI": t = "ELM327 v1.5\r\r>"
        elif cmd == "ATRV":                                          # 記録があれば、そのときの 12V（車を切ると下がり、READY で上がる）
            r = PLAY.answer("797", "221103") if PLAY and S["on"] else None
            v = S["volts"] or (r[1][3] * 0.08 if r and len(r[1]) >= 4 else 13.4 if S["on"] else 12.4)
            t = f"{v:.1f}V\r\r>"
        elif cmd == "ATDPN": t = "6\r\r>"
        elif not obd:
            if cmd.startswith("ATSH"): s.sh = cmd[4:]
            t = "OK\r\r>"
        else:
            most = int(cmd[-1], 16) if len(cmd) % 2 else 999          # 後ろの 1 桁 = 答えは何枠で終わりか
            a = answer(s.sh, cmd[:-1] if len(cmd) % 2 else cmd)
            t = "NO DATA\r\r>" if a is None else "".join(l + " \r" for l in frames(*a)[:most]) + "\r>"
        GLib.timeout_add(int(S["slow"] * 1000) if obd else 8, lambda: s.out(t) and False)


BUS, MGR, ADV, SVC, CHR, PROP, OM = "org.bluez", "org.bluez.GattManager1", "org.bluez.LEAdvertisingManager1", "org.bluez.GattService1", "org.bluez.GattCharacteristic1", "org.freedesktop.DBus.Properties", "org.freedesktop.DBus.ObjectManager"
U = "0000{}-0000-1000-8000-00805f9b34fb".format


class Obj(dbus.service.Object):
    def __init__(s, bus, path, iface, props): s.path, s.iface, s.props = path, iface, props; super().__init__(bus, path)
    @dbus.service.method(PROP, in_signature="s", out_signature="a{sv}")
    def GetAll(s, i): return s.props
    @dbus.service.signal(PROP, signature="sa{sv}as")
    def PropertiesChanged(s, i, c, x): pass


class App(dbus.service.Object):
    def __init__(s, bus, objs): s.objs = objs; super().__init__(bus, "/fake")
    @dbus.service.method(OM, out_signature="a{oa{sa{sv}}}")
    def GetManagedObjects(s): return {o.path: {o.iface: o.props} for o in s.objs}


class Notify(Obj):
    on = False
    @dbus.service.method(CHR)
    def StartNotify(s): s.on = True; print("本体がつながった", flush=True)
    @dbus.service.method(CHR)
    def StopNotify(s): s.on = False; print("本体が離れた", flush=True)
    @dbus.service.method(CHR, in_signature="aya{sv}")
    def WriteValue(s, v, o): pass
    def send(s, t):
        b = t.encode("latin1")
        for i in range(0, len(b), 20): s.PropertiesChanged(CHR, {"Value": dbus.Array([dbus.Byte(x) for x in b[i:i + 20]], signature="y")}, [])
        return True


class Write(Obj):
    @dbus.service.method(CHR, in_signature="aya{sv}")
    def WriteValue(s, v, o): elm.feed(bytes(v))


class Ad(Obj):
    @dbus.service.method("org.bluez.LEAdvertisement1")
    def Release(s): pass


def drop():
    """つながっている相手を切る（電波が途切れたのと同じ）"""
    for path, i in dbus.Interface(bus.get_object(BUS, "/"), OM).GetManagedObjects().items():
        d = i.get("org.bluez.Device1")
        if d and d.get("Connected") and rx.on: dbus.Interface(bus.get_object(BUS, path), "org.bluez.Device1").Disconnect(reply_handler=lambda: None, error_handler=lambda e: print("切れない", e, flush=True))
    return False


def typed():
    for l in sys.stdin:
        w = l.split()
        if not w: continue
        if w[0] == "gear": S["gear"] = w[1]; S["t0"] = time.time()
        elif w[0] in ("on", "off"): S["on"] = w[0] == "on"
        elif w[0] == "slow": S["slow"] = float(w[1])
        elif w[0] == "at" and PLAY: PLAY.go(float(w[1]))
        elif w[0] == "soc": S["soc"] = float(w[1])
        elif w[0] == "weak": S["weak"] = int(w[1]) or None
        elif w[0] == "set": FIX[w[1], w[2]] = bytes.fromhex(w[3])
        elif w[0] == "unset": FIX.pop((w[1], w[2]), None)
        elif w[0] == "volts": S["volts"] = float(w[1])
        elif w[0] == "charge": S["charge"], S["charge_t"] = float(w[1]), time.time()
        elif w[0] == "drop": GLib.idle_add(drop)
        elif w[0] == "quit": GLib.idle_add(loop.quit)
        print("いま", {k: v for k, v in S.items() if k != "t0"}, flush=True)


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
hci = next(p for p, i in dbus.Interface(bus.get_object(BUS, "/"), OM).GetManagedObjects().items() if MGR in i and ADV in i)
a = bus.get_object(BUS, hci)
svc = Obj(bus, "/fake/s", SVC, {"UUID": U("fff0"), "Primary": True})
rx = Notify(bus, "/fake/s/r", CHR, {"UUID": U("fff1"), "Service": dbus.ObjectPath("/fake/s"), "Flags": ["notify", "write"]})
tx = Write(bus, "/fake/s/w", CHR, {"UUID": U("fff2"), "Service": dbus.ObjectPath("/fake/s"), "Flags": ["write", "write-without-response"]})
elm = Elm(); elm.out = rx.send
app = App(bus, [svc, rx, tx])
ad = Ad(bus, "/fake/ad", "org.bluez.LEAdvertisement1", {"Type": "peripheral", "LocalName": "FAKE-OBD", "ServiceUUIDs": dbus.Array([U("fff0")], signature="s")})
fail = lambda what: lambda e: (print(what, e, flush=True), loop.quit())
loop = GLib.MainLoop()
dbus.Interface(a, MGR).RegisterApplication("/fake", {}, reply_handler=lambda: print("サービス OK", flush=True), error_handler=fail("サービス"))
dbus.Interface(a, ADV).RegisterAdvertisement("/fake/ad", {}, reply_handler=lambda: print("名乗り OK", flush=True), error_handler=fail("名乗り"))
threading.Thread(target=typed, daemon=True).start()
loop.run()
