# SPDX-License-Identifier: MIT
"""PC を、iPhone の Muse アプリと、Muse の自分用サーバの代わりにする部品。talk.py（声）と muse.py（命令）が使う。
Bluetooth の手順は SDK の mg_ble_client.py、中身の形は SDK の protocols/test-vectors/mg_session_ref.py のもの。
要: bleak・cryptography・pyserial・BlueZ、muse-gadget-sdk（MUSE_SDK）"""
import argparse, asyncio, contextlib, email.utils, json, os, pathlib, re, subprocess, sys, threading, time, urllib.parse
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
SDK = pathlib.Path(os.environ.get("MUSE_SDK", pathlib.Path.home() / "dev/muse-gadget-sdk-hana"))
KEYS = pathlib.Path.home() / ".cache/hanasumeter/talk"                # 登録の鍵。pair が作る
KEYS.mkdir(parents=True, exist_ok=True, mode=0o700)
os.environ["MG_BLE_CLIENT_HOME"] = str(KEYS)
sys.path[:0] = [str(HERE.parents[1] / "tools"), str(SDK / "esp32/tools"), str(SDK / "protocols/test-vectors")]
import mg_ble_client as M
import mg_session_ref as R
from add_wifi import open_port

P, RATE = M.P, 16000


# ---- 本体の USB ----

class Usb:
    def __init__(self, port, log=None):
        """log: 本体の USB に出た行を、時刻つきで残すファイル"""
        self.port, self.lines, self.new, self.log = open_port(port), [], threading.Condition(), open(log, "a") if log else None
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        b = b""
        while True:
            b += self.port.read(4096)
            *whole, b = b.split(b"\n")
            if whole:
                whole = [x.decode("utf8", "replace").strip() for x in whole]
                if self.log: self.log.writelines(f"{time.strftime('%H:%M:%S')} {x}\n" for x in whole); self.log.flush()
                with self.new:
                    self.lines += whole
                    self.new.notify_all()

    def ask(self, line, start=None, sec=3.0):
        """1 行送り、start で始まる行を待つ"""
        at = len(self.lines)
        self.port.write(b">" + line.encode() + b"\n")
        end = time.time() + sec
        with self.new:
            while start and time.time() < end:
                for x in self.lines[at:]:
                    if x.startswith(start): return x
                self.new.wait(0.1)

    def last(self, word): return next((x[x.index(word):] for x in reversed(self.lines) if word in x), "")


# ---- iPhone 役（SDK の試験用の部品を使う） ----

class Phone:
    def __init__(self, usb): self.usb = usb

    @staticmethod
    def known():
        """前につないだことのある本体。探すほうだけ固まる PC があり（LE の広告が 1 つも届かなくなる）、そのときも名指しならつながる。
        まだ知らなければ、fake_obd.py を動かして本体のほうから 1 度つながせると、BlueZ が覚える"""
        from bleak.backends.device import BLEDevice
        r = subprocess.run(["bluetoothctl", "devices"], capture_output=True, text=True).stdout
        for at, name in re.findall(r"^Device (\S+) (MuseGadget-\S+)", r, re.M):
            return BLEDevice(at, name, {"path": f"/org/bluez/hci0/dev_{at.replace(':', '_')}", "props": {"Address": at, "AddressType": "public", "Name": name, "Alias": name, "Adapter": "/org/bluez/hci0"}})

    async def find(self):
        """探し続けると見えなくなる PC の Bluetooth があるので、そのたびに入れ直す"""
        from bleak import BleakScanner
        if self.known(): return self.known()
        for _ in range(20):
            for x in ("off", "on"): subprocess.run(["bluetoothctl", "power", x], capture_output=True); time.sleep(1.2)
            hit, got = asyncio.Event(), []

            def seen(d, a):
                if P["MG_SERVICE_UUID"] in a.service_uuids or M.SETUP_SERVICE_UUID in a.service_uuids: got.append(d); hit.set()
            async with BleakScanner(detection_callback=seen):
                with contextlib.suppress(asyncio.TimeoutError): await asyncio.wait_for(hit.wait(), 14)
            if got: return got[0]
        raise SystemExit("Core2 が見つからない（iPhone とつながっていないか、近くにあるか）")

    async def __aenter__(self):
        from bleak import BleakClient
        for _ in range(5):
            d = await self.find()
            self.c, self.address = BleakClient(d, timeout=20.0), d.address
            with contextlib.suppress(Exception):
                await self.c.connect()
                self.g = M.Gadget(self.c, verbose=False)
                return self
        raise SystemExit("つながらない")

    async def __aexit__(self, *_):
        with contextlib.suppress(Exception): await self.c.disconnect()

    async def pair(self):
        link = M.SetupLink(self.c)
        await link.start()

        async def confirm():
            for _ in range(3): await asyncio.to_thread(self.usb.ask, "hana_confirm", "@hana_confirm", 2); await asyncio.sleep(0.35)
            return True
        access, refresh = M.setup_tokens(argparse.Namespace(tokens=None))
        got = await M.setup_flow(link, access, refresh, confirm=confirm, set_up=True)
        M.save_proof_record(self.address, got["node_id"], got["proof_key"], access)

    async def ready(self):
        await self.g.start(nus=False)
        self.control = self.g.control                                # Vm が動いている間は、そちらが仕分けて渡す
        st = await self.g.status()
        if await M.prove_connection(self.g, self.address, st) != "match": raise SystemExit("この PC には登録されていない: talk.py pair")
        await self.g.send(P["mg_command_set_settings"], M.setting_id("push_to_talk_enabled"), 1)
        await asyncio.sleep(0.3)

    async def press(self): await asyncio.to_thread(self.usb.ask, "hana_talk")

    async def listen(self, began, limit=20):
        """触って、話し終わるまでに届いた声"""
        g, got, fmt, end = self.g, [], None, time.monotonic() + limit
        while not self.control.empty(): self.control.get_nowait()
        g.data_hook = got.append
        await self.press()
        while time.monotonic() < end:
            try: p = await asyncio.wait_for(self.control.get(), end - time.monotonic())
            except asyncio.TimeoutError: break
            if p[0] == P["mg_command_change_data_type"]: fmt = M.parse_change_data_type(p); got.clear(); began()
            elif p[0] == P["mg_command_stop_mic"] and fmt: break
        await asyncio.sleep(0.3)
        g.data_hook = None
        return np.array(M.Decoder().decode(fmt, got)[0], float) / 32768 if fmt else np.zeros(0)

    async def reply(self, x, press_at=None):
        """返事の声を送る。press_at 秒で、触って止める"""
        g, sa = self.g, P["mg_command_stream_audio"]
        frames, size = M.Decoder().sbc_encode([int(v * 32767) for v in x], RATE, 26)
        per = max(1, M.att_payload(await M.att_mtu(self.c) or 23) // size)
        g.stops.clear(); g.buf_event.clear()

        async def room():
            g.buf_event.clear()
            await self.c.write_gatt_char(P["MG_CONTROL_UUID"], bytes([sa, P["mg_stream_audio_request_buffer_update"]]), response=False)
            await asyncio.wait_for(g.buf_event.wait(), 2)
        await g.send(P["mg_command_assistant_state"], M.assistant_state("responding"))
        await self.c.write_gatt_char(P["MG_CONTROL_UUID"], M.start_streaming(P["mg_data_type_audio_sbc"], RATE), response=False)
        await asyncio.wait_for(g.buf_event.wait(), 3)
        t0, sent, stopper = time.monotonic(), 0, asyncio.get_running_loop().call_later(press_at, lambda: asyncio.ensure_future(self.press())) if press_at else None
        with contextlib.suppress(asyncio.TimeoutError):              # 止められると、返事が来なくなる
            for i in range(0, len(frames), per):
                w = b"".join(frames[i:i + per])
                while sent - g.buf_received + len(w) > g.buf_avail and not g.stops: await room(); await asyncio.sleep(0.02)
                if g.stops: break
                await self.c.write_gatt_char(P["MG_DATA_UUID"], w, response=False)
                sent += len(w)
        await g.send(sa, P["mg_stream_audio_stop_streaming"], P["mg_stream_audio_buffer_keep"])
        while not g.stops and time.monotonic() - t0 < len(x) / RATE + 5: await asyncio.sleep(0.05)
        if stopper: stopper.cancel()
        await g.send(P["mg_command_assistant_state"], M.assistant_state("done"))

# ---- Muse の自分用サーバ役 ----

class Vm:
    """命令を送り、ファイルの受け渡しに答える。root が、Muse の作業場所（workspace/ の親）になる"""
    SESSION, SEALED = P["mg_command_session"], P["mg_session_flag_sealed"]

    def __init__(self, phone, root):
        self.phone, self.g, self.root = phone, phone.g, pathlib.Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        self.waiting, self.streams, self.count, self.part = {}, {}, 0, None
        self.uploads, self.requests, self.register = [], [], None     # 届いたファイル・頼みごと・登録の知らせ
        self.registered, self.space, self.one = asyncio.Event(), asyncio.Event(), asyncio.Lock()
        self.slow = self.refuse = 0                                   # 試験用: 返事を遅らせる秒、断る回数
        self.faults = []                                              # 途中で欠けた知らせ
        phone.control = asyncio.Queue()

    async def open(self):
        """証明（ready）のあとに 1 回。道を開き、本体の登録を待つ"""
        rec, (mine, theirs) = M.load_proof_record(self.phone.address), self.g.proof_nonces
        self.enc, self.mac = M.seal_keys(rec["proof_key"], mine, theirs, rec["node_id"])
        self.sent = self.taken = self.epoch = 0
        self.g.drain()
        # 一度に受ける量は 16 KB まで: Linux の Bluetooth の受け口は、読むのが遅れて 90 個ほどたまると、黙って捨てる
        await self.write(bytes([self.SESSION, R.HELLO, 1]) + R.le32(32768) + R.le32(16384) + bytes([1]))
        a = await self.g.expect(self.SESSION, sub=R.HELLO)
        self.largest, self.window = int.from_bytes(a[3:7], "little"), int.from_bytes(a[7:11], "little")
        self.room = self.window
        self.mtu = await M.att_mtu(self.phone.c) or 247
        self.reader = asyncio.create_task(self.read())
        await self.reopen()

    async def reopen(self):
        self.epoch += 1
        for state in (R.CONNECTING, R.OPEN): await self.write(R.state(state, self.epoch))
        await asyncio.wait_for(self.registered.wait(), 20)

    async def close(self, why=R.CLOSED):
        self.epoch += 1
        self.streams.clear(); self.registered.clear(); self.part = None
        self.room = self.window
        await self.write(R.state(why, self.epoch))

    async def write(self, b): await self.phone.c.write_gatt_char(P["MG_CONTROL_UUID"], b, response=False)

    async def read(self):
        while True:
            p = await self.g.control.get()
            if p[0] != self.SESSION: self.phone.control.put_nowait(p); continue
            if p[1] == R.CREDIT: self.room += int.from_bytes(p[2:6], "little"); self.space.set()
            elif p[1] == R.ABORT: self.part = None
            elif p[1] in (R.DATA, R.CREDENTIALS):
                if p[2] & R.FIRST: self.part, self.total = bytearray(p[7:]), int.from_bytes(p[3:7], "little")
                elif self.part is not None: self.part += p[3:]
                if not p[2] & R.LAST or self.part is None: continue
                blob, self.part = bytes(self.part), None
                n = int.from_bytes(blob[:4], "big")                  # 途中でやめた知らせのぶん、番号は飛ぶことがある
                plain = M.unseal(self.enc, self.mac, 1, n, blob) if n >= self.taken else None
                if plain is None: await self.broken(f"届いた知らせが壊れている: {self.total} バイトのはずが {len(blob)}、番号 {n}（次は {self.taken} のはず）"); continue
                self.taken = n + 1
                if p[1] == R.DATA:
                    await self.write(R.credit(len(blob)))
                    asyncio.create_task(self.frame(R.parse(R.parse(plain)[2][0])))

    async def broken(self, why):
        """決まりどおり、道を閉じて開き直す（mgcommands.h: the client closes the session）"""
        self.faults.append(why)
        print(time.strftime("%H:%M:%S"), why, file=sys.stderr, flush=True)
        for w in self.waiting.values():
            if not w.done(): w.set_result({"ok": False, "error": why})
        self.waiting.clear()
        await self.close()
        await asyncio.sleep(0.5)
        asyncio.create_task(self.reopen())

    async def message(self, frame):
        async with self.one:
            blob, at = M.seal(self.enc, self.mac, 2, self.sent, R.response_envelope(frame)), 0
            if len(blob) > self.largest: raise ValueError(f"本体が受け取れる長さを超える: {len(blob)}")
            self.sent += 1
            while at < len(blob):
                n = min(min(self.mtu - 3, 512) - (R.DATA_HEADER if at else R.FIRST_HEADER), len(blob) - at)
                while self.room < min(n, 1 if at else 4): self.space.clear(); await asyncio.wait_for(self.space.wait(), 10)
                n = min(n, self.room)
                self.room -= n
                flags = (0 if at else R.FIRST) | (R.LAST if at + n == len(blob) else 0) | self.SEALED
                await M.wait_write_room(self.phone.c)
                await self.write(bytes([self.SESSION, R.DATA, flags]) + (b"" if at else R.le32(len(blob))) + blob[at:at + n])
                at += n

    async def frame(self, f):
        sid = f.get(1, [0])[0]
        if 2 in f:                                                    # 頼みごとの頭: 動詞・場所・見出し・中身・終わり
            q = R.parse(f[2][0])
            head = {h.get(1, [b""])[0].decode().lower(): h.get(2, [b""])[0].decode() for h in map(R.parse, q.get(3, []))}
            st = self.streams[sid] = {"verb": q[1][0].decode(), "path": q[2][0].decode(), "head": head, "body": bytearray(q.get(4, [b""])[0]), "at": time.monotonic()}
            if st["path"].startswith("/link-control"): await self.message(R.response_frame(sid, 200))
            elif q.get(5, [0])[0]: await self.answer(sid)
        elif 4 in f and sid in self.streams:                          # 中身の続き
            c = R.parse(f[4][0])
            self.streams[sid]["body"] += c.get(1, [b""])[0]
            if self.streams[sid]["path"].startswith("/link-control"): await self.control(sid)
            elif c.get(2, [0])[0]: await self.answer(sid)
        elif sid in self.streams: del self.streams[sid]

    async def control(self, sid):
        b = self.streams[sid]["body"]
        while len(b) >= 4 and len(b) >= 4 + (n := int.from_bytes(b[:4], "little")):
            m = json.loads(bytes(b[4:4 + n])) if n else {}
            del b[:4 + n]
            if m.get("method") == "link.register":
                self.register = m["params"]
                await self.message(R.body_chunk_frame(sid, R.control_message({"type": "res", "id": m["id"], "result": {"status": "registered", "node_id": m["params"]["node_id"]}})))
                self.link = sid
                self.registered.set()
            elif m.get("method") == "link.result" and (w := self.waiting.pop(m["id"], None)) and not w.done(): w.set_result(m)

    async def invoke(self, command, params=None, sec=120):
        """Muse が命令を 1 つ送る。返り値: {"ok": …, "payload" か "error", "sec": かかった秒}"""
        self.count += 1
        name, t = f"inv-{self.count}", time.monotonic()
        w = self.waiting[name] = asyncio.get_running_loop().create_future()
        await self.message(R.body_chunk_frame(self.link, R.control_message({"method": "link.invoke", "id": name, "command": command, "params": params or {}, "timeout_ms": sec * 1000})))
        try: m = await asyncio.wait_for(w, sec + 5)
        except asyncio.TimeoutError: return {"ok": False, "error": "返事が来ない", "sec": sec}
        return {**{k: m[k] for k in ("ok", "payload", "error") if k in m}, "sec": round(time.monotonic() - t, 1)}

    def file(self, path):
        f = (self.root / path.lstrip("/")).resolve()
        if self.root not in f.parents: raise ValueError(path)
        return f

    async def reply(self, sid, status, body=b"", head=()):
        head, big = [("date", email.utils.formatdate(usegmt=True)), *head], self.largest - 2068
        if self.slow: await asyncio.sleep(self.slow)
        await self.message(R.response_frame(sid, status, head, body[:big], len(body) <= big))
        for i in range(big, len(body), 8192): await self.message(R.body_chunk_frame(sid, body[i:i + 8192], i + 8192 >= len(body)))

    async def answer(self, sid):
        st = self.streams.pop(sid)
        path, body = urllib.parse.urlsplit(st["path"]).path, bytes(st["body"])
        self.requests.append((st["verb"], path, body[:2000] if path.startswith("/chat") else len(body)))
        if path == "/fs/upload":
            if self.refuse: self.refuse -= 1; await self.reply(sid, 503, b'{"error":"busy"}'); return
            mark = b"--" + re.search(r"boundary=(\S+)", st["head"]["content-type"])[1].encode()
            part = {re.search(rb'name="(\w+)"', h)[1].decode(): d[:-2] for h, _, d in (x[2:].partition(b"\r\n\r\n") for x in body.split(mark)[1:-1])}
            f = self.file(part["path"].decode())
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(part["file"])
            self.uploads.append((str(f.relative_to(self.root)), len(part["file"])))
            await self.reply(sid, 200, b'{"ok":true}')
        elif path.startswith("/fs/raw/"):
            f = self.file(urllib.parse.unquote(path[8:]))
            if not f.is_file(): await self.reply(sid, 404, b'{"error":"not found"}'); return
            d, r = f.read_bytes(), re.match(r"bytes=(\d+)-(\d*)", st["head"].get("range", ""))
            a = int(r[1]) if r else 0
            z = min(int(r[2] or len(d)), len(d) - 1) if r else len(d) - 1
            if r and a >= len(d): await self.reply(sid, 416, b"", [("content-range", f"bytes */{len(d)}")])
            else: await self.reply(sid, 206 if r else 200, d[a:z + 1], [("content-range", f"bytes {a}-{z}/{len(d)}")] if r else [])
        elif path.startswith("/chat/"): await self.reply(sid, 200, b'{"result":{"message_id":"pc-1"}}')
        else: await self.reply(sid, 404, b'{"error":"no such path"}')
