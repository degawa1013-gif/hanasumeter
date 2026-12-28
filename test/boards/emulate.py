#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""本体のファームを、Espressif の QEMU で、持っていない機種のつもりで動かして確かめる（起動・見分け・点検・画面・タッチ・音の経路・続けて動くか）。
本物の部品の代わりは fake_chips.c。Bluetooth は無い。実機での確認の代わりにはならない（docs/BOARDS.md）。

  HANA_BENCH=1 HANA_EMULATE=1 PUBLIC=1 BOARD=core2 ./build.sh      （CoreS3 の仲間は BOARD=cores3）
  test/boards/emulate.py [機種の id ...] [--page 画面.js ...] [--out 置き場所] [--sec 続けて動かす秒]
  test/boards/emulate.py core2 --car                              the whole gadget, new, in an invented petrol car (test/othercar.py)
  test/boards/emulate.py core2 --car leaf                         new, in a car whose file is built in: the Leaf of test/test_car.py

要: qemu-system-xtensa（Espressif 版。PATH か環境変数 QEMU）、Pillow"""
import argparse, base64, bisect, functools, json, os, pathlib, re, shutil, socket, struct, subprocess, sys, tempfile, threading, time

CACHE = pathlib.Path.home() / ".cache/hanasumeter"
BOARDS = {"core2": "M5Stack Core2", "core2-v1.1": "M5Stack Core2 v1.1", "core2-v1.3": "M5Stack Core2 v1.3", "core2-aws": "M5Stack Core2 for AWS", "core2-aws-v1.3": "M5Stack Core2 for AWS v1.3", "tough": "M5Stack Tough",
          "cores3": "M5Stack CoreS3", "cores3-se": "M5Stack CoreS3 SE", "stackchan": "M5Stack StackChan"}
S3 = ("cores3", "cores3-se", "stackchan")
EFUSE = {"esp32": (124, {13: 0x80, 22: 0x10}), "esp32s3": (1024, {38: 0x0c})}   # チップの版だけが入った eFuse（ESP-IDF の qemu_ext.py と同じ）


def free_port():
    with socket.socket() as s: s.bind(("127.0.0.1", 0)); return s.getsockname()[1]


class Emulator:
    def __init__(self, board, folder):
        self.board, chip = board, "esp32s3" if board in S3 else "esp32"
        build = CACHE / ("cores3-ble-public-bench-emulate" if board in S3 else "ble-public-bench-emulate")
        flash = bytearray(b"\xff" * (16 << 20))
        for at, f in json.loads((build / "flasher_args.json").read_text())["flash_files"].items():
            d = (build / f).read_bytes()
            flash[int(at, 16):int(at, 16) + len(d)] = d
        flash[0x820000:0x820000 + len(board) + 1] = board.encode() + b"\0"
        self.image, self.fuse, self.chip, self.folder = folder / "flash.bin", folder / "efuse.bin", chip, folder
        self.image.write_bytes(flash)
        self.fuse.write_bytes(bytes(EFUSE[chip][1].get(i, 0) for i in range(EFUSE[chip][0])))
        self.lines, self.new, self.log = [], threading.Condition(), open(folder / "log.txt", "w")
        self.start()

    def start(self):
        board, chip, image, fuse, folder = self.board, self.chip, self.image, self.fuse, self.folder
        ports = [free_port() for _ in range(3)]
        self.p = subprocess.Popen([os.environ.get("QEMU", "qemu-system-xtensa"), "-M", chip, "-m", "8M" if board in S3 else "4M", "-drive", f"file={image},if=mtd,format=raw", "-drive", f"file={fuse},if=none,format=raw,id=efuse",
                                   "-global", f"driver=nvram.{chip}.efuse,property=drive,value=efuse", "-global", f"driver=timer.{chip}.timg,property=wdt_disable,value=true", "-nographic", "-monitor", "none",
                                   "-serial", f"tcp:127.0.0.1:{ports[0]},server,nowait", "-serial", f"tcp:127.0.0.1:{ports[1]},server,nowait", "-serial", f"tcp:127.0.0.1:{ports[2]},server,nowait"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=open(folder / "qemu.err", "w"))
        self.main, self.side, self.gps = [self.join(x) for x in ports]
        threading.Thread(target=self.read, daemon=True).start()

    def again(self):
        """the power goes off and on, the flash stays. QEMU's own software reset doesn't stop the chip's timers, and ESP-IDF stumbles over them while it starts: a restart of the gadget has to be done this way"""
        self.p.kill(); self.p.wait(); time.sleep(1); self.lines = []; self.start()

    def join(self, port):
        for _ in range(100):
            try: return socket.create_connection(("127.0.0.1", port))
            except OSError:
                if self.p.poll() is not None: raise SystemExit("QEMU が終わった")
                time.sleep(0.1)
        raise SystemExit("QEMU につながらない")

    def read(self):
        b, line = b"", self.main
        def more():
            try: return line.recv(65536)
            except OSError: return b""
        while d := more():
            *whole, b = (b + d).split(b"\n")
            whole = [x.decode("utf8", "replace").strip() for x in whole]
            self.log.writelines(f"{time.strftime('%H:%M:%S')} {x}\n" for x in whole); self.log.flush()
            with self.new: self.lines += whole; self.new.notify_all()

    def receiver(self):
        """a satellite receiver on the third serial line, driving north"""
        say = lambda t: f"${t}*{functools.reduce(lambda a, c: a ^ ord(c), t, 0):02X}\r\n"
        for n in range(100000):
            t, lat = time.strftime("%H%M%S.000", time.gmtime()), 3540.9 + n / 100
            try: self.gps.sendall((say(f"GNRMC,{t},A,{lat:.4f},N,13946.0000,E,30.0,0.0,261226,,,A") + say(f"GNGGA,{t},{lat:.4f},N,13946.0000,E,1,11,0.9,128.4,M,38.2,M,,")).encode())
            except OSError: return
            time.sleep(1)

    def wait(self, pattern, sec, at=0):
        end = time.time() + sec
        with self.new:
            while True:
                for x in self.lines[at:]:
                    if m := re.search(pattern, x): return m
                at = len(self.lines)
                if time.time() > end or self.p.poll() is not None: return None
                self.new.wait(0.2)

    def cmd(self, line, pattern=None, sec=10):
        at = len(self.lines)
        self.main.sendall(b">" + line.encode() + b"\n")
        return self.wait(pattern, sec, at) if pattern else None

    def hand(self, line): self.side.sendall(line.encode() + b"\n")

    def state(self):
        at = len(self.lines)
        self.hand("state")
        m = self.wait(r"@emu (.*)", 5, at)
        return {k: int(v) for k, v in (x.split("=") for x in m[1].split())} if m else {}

    def invoke(self, command, args=None, code=None, sec=240):
        """hana.* の命令を、本物と同じ口から"""
        self.cmd("hana_js0"); time.sleep(0.2)
        for i in range(0, len(code or b""), 630):
            for _ in range(4):
                m = self.cmd("hana_js+" + base64.b64encode(code[i:i + 630]).decode(), r"^@hana_js (\d+)", 10)
                if m and int(m[1]) == min(i + 630, len(code)): break
            else: return {"ok": False, "error": {"message": "the program couldn't be sent"}}
        m = self.cmd(f"hana_js!{command} {json.dumps(args or {}, ensure_ascii=False)}", r"^@hana_prog (\{.*\})", sec)
        return json.loads(m[1]) if m else {"ok": False, "error": {"message": "no answer"}}

    def shot(self, out):
        from PIL import Image
        at = len(self.lines)
        if not self.cmd("hana_shot", r"^@px 239 ", 60): return None
        im = Image.new("RGB", (320, 240))
        for l in self.lines[at:]:
            if m := re.match(r"@px (\d+) ([0-9a-f]{1280})$", l):
                for x, v in enumerate(struct.unpack("<320H", bytes.fromhex(m[2]))): im.putpixel((x, int(m[1])), ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
        im.save(out)
        return im

    def troubles(self): return [x for x in self.lines if re.search(r"TROUBLE|Guru Meditation|abort\(\)|assert failed|task_wdt|stack overflow|Backtrace|rst:0x[^1]", x)]

    def close(self):
        self.p.kill(); self.p.wait(); self.log.close()


class Adapter:
    """an ELM327 on the second serial line, with a recorded or invented car behind it: rows of "second computer request answer", as test/car/sim.c takes them. at(): what second it is there; go: whether time runs"""
    def __init__(self, e, rows, addresses, volts=12.6):
        self.e, self.volts, self.rx, self.q, self.asked, self.now, self.go, self.since = e, volts, dict(addresses), {}, [], 0.0, False, time.time()
        for l in rows:
            t, tx, req, h = l.split()
            times, answers = self.q.setdefault((tx, req), ([], []))
            times.append(float(t)); answers.append(bytes.fromhex(h))
        self.plug()

    def plug(self):
        self.tx = "7DF"
        threading.Thread(target=self.run, args=(self.e.side,), daemon=True).start()
        self.e.hand("obd 1")

    def second(self): return self.now + (time.time() - self.since if self.go else 0)
    def at(self, second, go=True): self.now, self.go, self.since = second, go, time.time()

    def value(self, tx, req, default=None):
        times, answers = self.q.get((tx, req), ([], []))
        k = bisect.bisect_right(times, self.second()) - 1
        return answers[k] if k >= 0 else default

    def run(self, line):
        b = b""
        while True:
            try: d = line.recv(4096)
            except OSError: return
            if not d: return
            b += d
            while b"\r" in b:
                cmd, b = b.split(b"\r", 1)
                r = "|".join(self.reply(cmd.decode("latin1").replace(" ", "").upper())) + "||>"
                for i in range(0, len(r), 300): self.e.hand("obd=" + r[i:i + 300])

    def reply(self, c):
        if c == "ATWS" or c == "ATI": return ["ELM327 v2.1"]
        if c == "ATDPN": return ["6"]
        if c == "ATRV": return [f"{self.volts:.1f}V"]
        if c.startswith("ATSH"): self.tx = c[4:]
        if c.startswith("AT"): return ["OK"]
        req = c[:len(c) // 2 * 2]                                       # an odd digit behind it: how many frames to wait for
        self.asked.append((round(self.second(), 1), self.tx, req))
        rx = self.rx.get(self.tx)
        if not rx or (self.tx, "") in self.q: return ["NO DATA"]
        d = self.value(self.tx, req) or bytes([0x7F, int(req[:2], 16), 0x12])
        x = lambda b: f"{rx} " + " ".join(f"{v:02X}" for v in b)
        if len(d) < 8: return [x(bytes([len(d)]) + d)]
        return [x(bytes([0x10 | len(d) >> 8, len(d) & 255]) + d[:6])] + [x(bytes([0x20 | (i // 7 + 1) & 15]) + d[6 + i:13 + i]) for i in range(0, len(d) - 6, 7)]


def check_car(e, a, folder):
    """a gadget fresh from the box, in a petrol car: it reads the official numbers at once, shows and records them, and reads trouble codes only after a touch of its button"""
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
    import othercar
    bad = []

    def ok(what, fine, more=""):
        if not fine: bad.append(what)
        print(f"  {'ok' if fine else 'NG'}  {what}{'' if fine else ' — ' + str(more)[:400]}", flush=True)
    car, trip = othercar.Car(1, "petrol"), othercar.Journey(600, 1, "petrol", parked=60)
    drive = next(t for t in trip.t if t > 120 and trip.q["speed"][int(t / othercar.STEP)] > 40)
    ok("up", e.wait(r"recorder .* started", 60), e.lines[-5:])
    o = Adapter(e, car.rows(trip), car.address.values())
    o.at(20, False)
    ok("its official numbers are read", e.wait(r"hana: trip ", 90), e.lines[-8:])
    time.sleep(25)
    ok("without starting again", not any("another kind of car" in l or "rst:0xc" in l for l in e.lines), e.lines[-8:])
    r = e.invoke("hana.car", {"names": "speed,rpm,coolantTemp,v12,motorTemp"})
    v = r.get("payload", {}).get("values", {})
    ok(f"its values: {json.dumps(v, ensure_ascii=False)[:160]}", v.get("speed (km/h)") == 0 and (v.get("rpm (rpm)") or 0) > 400 and (v.get("coolantTemp (°C)") or 0) > 5 and "doesn't have it" in str(v.get("motorTemp")), r)
    r = e.invoke("hana.car")
    c = r.get("payload", {}).get("car", {})
    ok(f"hana.car: {c.get('id')}, {c.get('fits')}", c.get("id") == "standard-obd" and "chosen by the gadget itself" in c.get("file", ""), r)
    ok("nothing in it waits for the driver", "waiting_until_the_car_is_parked" not in r.get("payload", {}), r)
    im = e.shot(folder / "parked.png")
    ok("the built-in screen shows what this car has", im and len(im.getcolors(99999)) > 8)
    # a picture takes half a minute over the serial line, and meanwhile nobody feels whether the gadget stands still: the command gives up behind the picture of its question, and is given once more
    got = {}
    def codes(): got.clear(); got.update(e.invoke("hana.car", {"action": "codes"}, sec=100))
    n = len(o.asked)
    time.sleep(8); t = threading.Thread(target=codes); t.start(); time.sleep(4); e.shot(folder / "question.png"); t.join()
    ok("before the driver has touched the button nothing but service 01 goes out", {q[:2] for _, _, q in o.asked} <= {"01", "21"} and not any(q in ("03", "07") or q.startswith("19") for *_, q in o.asked), o.asked[-5:])
    for _ in range(3):                                     # on a busy computer the emulated gadget still feels itself being shaken: like a driver, ask once more
        time.sleep(8); t = threading.Thread(target=codes); t.start(); time.sleep(3); e.hand("swipe 160 200 160 200 600"); t.join()
        if "something shakes the gadget" not in json.dumps(got): break
    ok(f"the trouble codes are read then: {json.dumps(got.get('payload', got), ensure_ascii=False)[:140]}", any(q in ("03", "1902FF") for *_, q in o.asked[n:]) and "error" not in got.get("payload", {"error": 1}), got)
    e.hand("shake 30 9"); o.at(drive); time.sleep(12)
    v = e.invoke("hana.car", {"names": "speed,rpm"}).get("payload", {}).get("values", {})
    im = e.shot(folder / "driving.png")
    ok(f"driving: {json.dumps(v, ensure_ascii=False)}", (v.get("speed (km/h)") or 0) > 10 and im, v)
    e.hand("swipe 260 120 60 120 150"); time.sleep(20); e.shot(folder / "chart.png")
    r = e.invoke("hana.screen", {"name": "speed"}, b"function draw(){ ctx.fillStyle='#000'; ctx.fillRect(0,0,320,240); ctx.fillStyle='#fff'; ctx.font='bold 60px sans-serif'; ctx.fillText(car.has('soc') ? 'soc' : Math.round(car.speed) + ' km/h', 10, 100); ctx.font='24px sans-serif'; ctx.fillText(car.info.kind + ' ' + car.get('motorTemp') + ' ' + Math.round(car.rpm), 10, 180); }", 400)
    ok("a page written for any car", r["ok"], r)
    time.sleep(4); e.shot(folder / "page.png")
    print(f"      {len(o.asked)} questions, to {sorted({x for _, x, _ in o.asked})}")
    m = e.cmd("hana_heap", r"@hana_heap .*", 5); m2 = e.cmd("hana_tasks", r"@hana_task internal.*", 5)
    print("     ", m[0][:200] if m else "", m2[0][:200] if m2 else "")
    ok("no trouble on the way", not e.troubles(), e.troubles()[:5])
    return bad


def check_leaf(e, a, folder):
    """a gadget fresh from the box, in a car whose file is built in: it begins with the official question, then asks the one that car is known by, and starts again once with its file"""
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
    import test_car
    bad = []

    def ok(what, fine, more=""):
        if not fine: bad.append(what)
        print(f"  {'ok' if fine else 'NG'}  {what}{'' if fine else ' — ' + str(more)[:400]}", flush=True)
    test_car.car(folder / "car.txt")
    rows = [l for l in (folder / "car.txt").read_text().splitlines() if l.split()[1] not in ("TRUE", "GADGET")]
    here = {l.split("\t")[2]: l.split("\t")[3] for l in (test_car.HANA / "cars/nissan-leaf-ze1.car.tsv").read_text().splitlines() if l.startswith("ecu\t")}
    ok("up", e.wait(r"recorder .* started", 60), e.lines[-5:])
    o = Adapter(e, rows, here.items())
    o.at(5, False)
    ok("the official numbers are silent, the one question answers", e.wait(r"another kind of car|rst:0xc", 120), e.lines[-8:])
    ok(f"what it was asked before: {sorted({(x, q) for _, x, q in o.asked})}", {(x, q) for _, x, q in o.asked} <= {("7E0", "0100"), ("7DF", "0100"), ("18DA10F1", "0100"), ("DA10F1", "0100"), ("79B", "2101")}, o.asked[-9:])
    e.wait(r"rst:0xc", 30); time.sleep(1); e.again()
    m = e.wait(r"hana\.garage: (car: .*)", 60)
    ok(f"after its restart: {m[1] if m else '-'}", m and "nissan-leaf-ze1 (auto)" in m[1], e.lines[-5:])
    e.wait(r"recorder .* started", 60)
    o.plug(); ok("it reads", e.wait(r"hana: trip ", 90), e.lines[-8:]); time.sleep(25)
    r = e.invoke("hana.car", {"names": "soc,speed,motorTemp"})
    v = r.get("payload", {}).get("values", {})
    ok(f"its values: {json.dumps(v, ensure_ascii=False)[:160]}", (v.get("soc (%)") or 0) > 5 and v.get("speed (km/h)") == 0 and (v.get("motorTemp (°C)") or 0) > 0, r)
    r = e.invoke("hana.car"); c = r.get("payload", {}).get("car", {})
    ok(f"hana.car: {c.get('id')}, {c.get('fits')}", c.get("id") == "nissan-leaf-ze1" and "chosen by the gadget itself" in c.get("file", ""), r)
    im = e.shot(folder / "parked.png")
    ok("the built-in screen", im and len(im.getcolors(99999)) > 8)
    ok("no trouble on the way", not e.troubles(), e.troubles()[:5])
    return bad


def check(e, a, folder):
    bad = []

    def ok(what, fine, more=""):
        if not fine: bad.append(what)
        print(f"  {'ok' if fine else 'NG'}  {what}{'' if fine else ' — ' + str(more)[:300]}", flush=True)
    t = time.time()
    m = e.wait(r"hana\.hw: (.*) \(([a-z0-9.-]+)\): power chip", 60)
    ok(f"見分け: {m[1] if m else '—'}", m and m[1] == BOARDS[e.board] and m[2] == e.board, m)
    ok("記録係まで起動", e.wait(r"recorder .* started", 60), e.lines[-5:])
    ok(f"最初の絵（{time.time() - t:.0f} 秒）", e.wait(r"emulate: first picture", 30))
    time.sleep(4)
    s = e.state()
    ok(f"明かり {s.get('light')} mV、振動は止まっている", 2500 <= s.get("light", 0) <= 3300 and s.get("motor") == 0, s)
    im = e.shot(folder / "start.png")
    ok("標準の画面", im and len(im.getcolors(99999)) > 8)
    r = r0 = e.invoke("hana.hardware")
    ok("hana.hardware が機種を答える", r["ok"] and r["payload"]["board"] == BOARDS[e.board], r)
    parts = r.get("payload", {}).get("parts", {})
    ok("知らない部品が無い: " + "、".join(parts.values()), parts and not any("unknown" in v for v in parts.values()), parts)
    r = e.invoke("hana.hardware", {"action": "test"}, sec=90)
    p = r.get("payload", {})
    wrong = {k: v for k, v in p.items() if v.startswith("PROBLEM")}
    want = {"motion"} if e.board in ("tough", "cores3-se") else set()
    ok("点検" + (f"（この機種に無い部品: {', '.join(wrong)}）" if wrong else ""), r["ok"] and set(wrong) == want, p)
    print("      " + " / ".join(f"{k}: {v}" for k, v in p.items() if k in ("motion", "vibration", "speaker", "microphone"))[:600])
    ok("差し込み口は空", "none plugged in" in r0.get("payload", {}).get("satellite_receiver", ""), r0)
    if e.board not in S3:                                 # この QEMU の ESP32-S3 には、3 本目の線が無い
        threading.Thread(target=e.receiver, daemon=True).start()
        r = e.invoke("hana.hardware")
        ok("挿した GPS を、自分で見つける", "position known" in r.get("payload", {}).get("satellite_receiver", ""), r)
        v = e.invoke("hana.car", {"names": "lat,lon,altitude"}).get("payload", {}).get("values", {})
        ok("位置と標高が読める", 35.68 < (v.get("lat (°)") or 0) < 35.8 and v.get("lon (°)") == 139.766667 and v.get("altitude (m)") == 128.4, v)
        time.sleep(13)                                    # 「GPS を見つけた」の知らせが、画面を 12 秒おおう
    r = e.invoke("hana.hardware", {"set": {"screen": {"swap_colors": True}, "speaker": {"gain": 0.5}}})
    ok("直しを試して戻す", r["ok"] and e.invoke("hana.hardware", {"action": "undo"})["ok"], r)
    for f in a.page:
        r = e.invoke("hana.screen", {"name": f.stem[:16]}, f.read_bytes(), 400)
        ok(f"画面 {f.name}（{r.get('payload', {}).get('speed', '')[:60]}）", r["ok"], r)
        time.sleep(3)
        im = e.shot(folder / f"{f.stem}.png")
        ok("  映っている", im and len(im.getcolors(99999)) > 4)
    # 話す: 帯のある機種は帯を触る。無い機種は、下の縁から上へ払う。PC が忙しいと、絵を撮る前に知らせが消えるので、3 回まで
    slide, said = "swipe 160 236 160 100 400" if e.board in S3 or e.board == "tough" else "swipe 160 262 160 262 200", False
    for _ in range(3):
        at = len(e.lines)
        e.hand(slide)
        if e.board != "tough": said = e.wait(r"hana\.voice: no way to Muse|hana\.voice: talk", 10, at)
        time.sleep(1)
        im = e.shot(folder / "talk.png")
        said = im and im.getpixel((160, 84)) == (255, 121, 106) and (said or e.board == "tough")      # 赤い丸
        if said: break
        time.sleep(5)
    ok("話しかけると、マイクが無いことを伝える" if e.board == "tough" else "話す操作が届く", said, e.lines[-4:])
    time.sleep(5)
    n, t = e.state().get("bands", 0), time.time()
    time.sleep(a.sec)
    ok(f"{a.sec} 秒続けて動く（{(e.state().get('bands', 0) - n) / 24 / (time.time() - t):.1f} 枚/秒ぶん描いた）", e.p.poll() is None and not e.troubles(), e.troubles()[:3])
    m = e.cmd("hana_heap", r"@hana_heap .*", 5) or e.cmd("hana_tasks", r"@hana_task internal.*", 5)
    print("     ", m[0][:200] if m else "")
    ok("途中の異常なし", not e.troubles(), e.troubles()[:5])
    return bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("board", nargs="*", help="、".join(BOARDS))
    p.add_argument("--page", type=pathlib.Path, action="append", default=[])
    p.add_argument("--out", type=pathlib.Path, default=pathlib.Path(tempfile.gettempdir()) / "hana-emulate")
    p.add_argument("--sec", type=int, default=20)
    p.add_argument("--car", nargs="?", const="petrol", choices=("petrol", "leaf"), help="in this simulated car, with an emulated adapter")
    a = p.parse_args()
    if set(a.board) - set(BOARDS): p.error("機種は: " + " ".join(BOARDS))
    all_bad = {}
    for b in a.board or BOARDS:
        for last in (False, True):                                # QEMU そのものが、まれに落ちる（SIGSEGV）。ファームのせいではないので、1 回だけやり直す
            print(f"{b}", flush=True)
            folder = a.out / b
            shutil.rmtree(folder, ignore_errors=True); folder.mkdir(parents=True)
            e = Emulator(b, folder)
            try: all_bad[b] = ({'petrol': check_car, 'leaf': check_leaf}.get(a.car, check))(e, a, folder)
            except OSError as x:                                  # 相手が居なくなった
                if e.p.poll() is None: raise
                all_bad[b] = [f"QEMU stopped: {x}"]
            finally: died = e.p.poll(); e.close(); (folder / "flash.bin").unlink(missing_ok=True)
            if died is None or last: break
            print(f"  --  QEMU が自分で落ちた（{died}）。ファームの結果ではない。もう一度", flush=True)
    print("全部よい" if not any(all_bad.values()) else {k: v for k, v in all_bad.items() if v})
    sys.exit(any(all_bad.values()))


if __name__ == "__main__": main()
