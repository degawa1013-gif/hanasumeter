#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PC を iPhone の Muse アプリの代わりにして、Core2 の会話（マイクとスピーカー）が途切れないかを確かめる。

  talk.py backup 置き場所        登録と記録を退避する。pair の前に必ず（登録が PC のものに入れ替わり、記録も消える）
  talk.py pair                  nvs を消して、PC を相手に登録する。HANA_BENCH=1 ./build.sh で組んだ本体で
  talk.py hear 声.wav [回数]     PC のスピーカーから話しかけ、Core2 が聞き取って送ってきた声を保存し、抜けを調べる
  talk.py speak 声.wav [回数]    Core2 に返事として鳴らさせ、PC のマイクで録って、途切れを調べる
  talk.py stress 声.wav 回数     くり返す（途中で止める・すぐ押し直す・話の途中で切れる、を混ぜる）
  talk.py restore 置き場所       退避したものを書き戻す（iPhone の登録に戻る）

どれも USB でつないだまま使う（--port）。--busy を付けると、その間フラッシュに書き続ける。静かな部屋で、Core2 を PC のそばに置く。
要: bleak・numpy・pyserial・esptool・cryptography、BlueZ、PulseAudio、muse-gadget-sdk（MUSE_SDK）"""
import argparse, asyncio, contextlib, os, pathlib, random, re, signal, subprocess, sys, tempfile, time, wave
import numpy as np

RATE, KEEP = 16000, {"nvs": (0x11000, 0xF000), "files": (0x820000, 0x7E0000)}     # partitions.csv の、アプリと字の束のほか全部


# ---- 音 ----

def load(f):
    w = wave.open(str(f), "rb")
    x = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels())[:, 0] / 32768
    n = int(len(x) * RATE / w.getframerate())
    return np.interp(np.arange(n) * w.getframerate() / RATE, np.arange(len(x)), x)


def save(f, x):
    with wave.open(str(f), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


@contextlib.contextmanager
def volume(kind, name, percent):
    """PC の音量を変え、終わったら元に戻す。kind: sink（スピーカー）・source（マイク）"""
    was = re.search(r"(\d+)%", subprocess.run(["pactl", f"get-{kind}-volume", name], capture_output=True, text=True, env=dict(os.environ, LANG="C")).stdout)[1]
    try:
        subprocess.run(["pactl", f"set-{kind}-volume", name, f"{percent}%"], check=True)
        yield
    finally:
        subprocess.run(["pactl", f"set-{kind}-volume", name, f"{was}%"], check=True)


def speech_band(x):
    X, f = np.fft.rfft(x), np.fft.rfftfreq(len(x), 1 / RATE)
    X[(f < 300) | (f > 3400)] = 0
    return np.fft.irfft(X, len(x))


def shift(a, b):
    """b の中で a が始まる場所（標本）"""
    n = 1 << int(np.ceil(np.log2(len(a) + len(b))))
    c = np.fft.irfft(np.fft.rfft(b, n) * np.conj(np.fft.rfft(a, n)), n)
    k = int(np.argmax(np.abs(c)))
    return k if k < n // 2 else k - n


def missing(said, heard):
    """話した声と届いた声のずれを、前半と後半で比べる。標本が抜けていれば、後ろほどずれる（声の高さの周期ぶん、±5 ms は読み違える）"""
    a, b = speech_band(said), speech_band(heard)
    k, w, late = shift(a, b), int(0.6 * RATE), []
    for i in range(0, len(a) - w, RATE // 5):
        p, lo = a[i:i + w], i + k - 960
        seg = b[max(0, lo):i + k + w + 960]
        if lo < 0 or len(seg) < w + 1920 or np.sqrt((p ** 2).mean()) < 0.05 * np.abs(a).max(): continue
        r = np.correlate(seg, p, "valid") / (np.sqrt(np.convolve(seg ** 2, np.ones(w), "valid") * (p ** 2).sum()) + 1e-9)
        j = int(np.argmax(np.abs(r)))
        if abs(r[j]) > 0.35: late.append((j - 960) / 16)
    n = max(1, len(late) // 4)
    return (len(late), float(np.median(late[-n:]) - np.median(late[:n]))) if late else (0, float("nan"))


def cuts(said, heard):
    """鳴らした声のうち、大きいはずなのに消えている所（秒、ms）"""
    a, b, h, out = speech_band(said), speech_band(heard), 160, []
    e = lambda x: np.sqrt(np.convolve(x ** 2, np.ones(h) / h, "valid"))[::h]
    k = shift(a, b)
    ea, eb = e(a), e(b[max(0, k):])
    n = min(len(ea), len(eb))
    ea, eb = ea[:n], eb[:n]
    loud = ea > ea.max() * 0.25
    gain, floor = np.median(eb[loud] / ea[loud]), np.percentile(eb, 5)
    bad, i = loud & (eb < ea * gain * 0.1) & (eb < floor * 3), 0
    while i < n:
        j = i
        while j < n and bad[j]: j += 1
        if j - i >= 2: out.append((round(i / 100, 2), (j - i) * 10))
        i = max(j, i + 1)
    return out


# ---- 点検 ----

def busy(a, usb, sec):
    if a.busy: usb.ask(f"hana_busy={int(sec) + 2}")


async def hear(a, phone, x, name="heard"):
    player = []
    with volume("sink", a.sink, a.speaker):
        busy(a, phone.usb, len(x) / RATE)
        got = await phone.listen(lambda: player.append(subprocess.Popen(["paplay", f"--device={a.sink}", a.wav])), len(x) / RATE + 8)
        for p in player: p.terminate()
    save(a.out / f"{name}.wav", got)
    n, late = missing(x, got) if len(got) else (0, float("nan"))
    ok = n > 3 and abs(late) < 9
    print(f"{'ok' if ok else 'NG'}  話した声 {len(x) / RATE:.1f} 秒 → 届いた声 {len(got) * 1000 // RATE} ms、後ろのずれ {late:+.1f} ms ／ {phone.usb.last('talk: ')} ／ {phone.usb.ask('hana_sound', '@hana_sound')}", flush=True)
    return ok


async def speak(a, phone, x, name="spoken"):
    f = a.out / f"{name}.wav"
    with volume("source", a.source, a.mic):
        rec = subprocess.Popen(["parecord", f"--device={a.source}", "--file-format=wav", "--format=s16le", "--rate=48000", "--channels=1", str(f)])
        await asyncio.sleep(0.6)
        busy(a, phone.usb, len(x) / RATE)
        await phone.reply(x)
        await asyncio.sleep(0.8)
        rec.terminate(); rec.wait()
    found = cuts(x, load(f))
    print(f"{'NG' if found else 'ok'}  言葉の途中の途切れ {found} ／ {phone.usb.last('reply over: ')} ／ {phone.usb.ask('hana_sound', '@hana_sound')}", flush=True)
    return not found


async def stress(a, usb, x):
    from phone import Phone
    rnd, done, bad, boots = random.Random(a.seed), 0, 0, lambda: sum("rst:0x" in l for l in usb.lines)
    first = None
    while done < a.count:
        async with Phone(usb) as phone:
            await phone.ready()
            if first is None: first = boots()                          # USB を開いたときの起動し直しは数えない
            while done < a.count:
                done += 1
                kind = rnd.choice(["ふつう", "ふつう", "返事を止める", "二度押し", "切れる"])
                if kind == "二度押し": await phone.press(); await asyncio.sleep(rnd.uniform(0.05, 0.9)); await phone.press(); await asyncio.sleep(1.5)
                elif kind == "切れる": await phone.press(); await asyncio.sleep(rnd.uniform(0.2, 1.5)); break
                else:
                    bad += not await hear(a, phone, x, "stress")
                    await phone.reply(x, rnd.uniform(0.4, 1.8) if kind == "返事を止める" else None)
                    await asyncio.sleep(0.6)
                print(done, kind, usb.ask("hana_tasks", "@hana_task internal"), flush=True)
    print(f"{done} 回。声が抜けた {bad}、再起動 {boots() - first}")
    return not bad and boots() == first


def esptool(a, *args):
    """esptool は、この Python に無ければ ESP-IDF の Python のものを使う"""
    for py in (sys.executable, *sorted(map(str, pathlib.Path.home().glob(".espressif/python_env/*/bin/python")), reverse=True)):
        if subprocess.run([py, "-c", "import esptool"], capture_output=True).returncode == 0: break
    else: raise SystemExit("esptool が無い: pip install esptool")
    subprocess.run([py, "-m", "esptool", "--chip", "esp32", "-p", a.port, "-b", "921600", *map(str, args)], check=True)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("backup", "restore", "pair", "hear", "speak", "stress"))
    p.add_argument("wav", nargs="?", help="声の WAV。backup と restore では置き場所")
    p.add_argument("count", nargs="?", type=int, default=1)
    p.add_argument("--port", default="/dev/ttyACM0")
    p.add_argument("--sink", default="@DEFAULT_SINK@", help="PC のスピーカーの名前（pactl list short sinks）")
    p.add_argument("--source", default="@DEFAULT_SOURCE@", help="PC のマイクの名前（pactl list short sources）")
    p.add_argument("--speaker", type=int, default=75, help="PC のスピーカーの音量（%%）")
    p.add_argument("--mic", type=int, default=35, help="PC のマイクの音量（%%）")
    p.add_argument("--log", help="本体の USB に出た行を、時刻つきで残すファイル")
    p.add_argument("--busy", action="store_true", help="その間、本体のフラッシュに書き続ける")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--out", type=pathlib.Path, default=pathlib.Path(tempfile.gettempdir()) / "hana-talk", help="録った声の置き場所")
    a = p.parse_args()
    if a.what != "pair" and not a.wav: p.error("声の WAV か、置き場所が要る")
    if a.what in ("backup", "restore"):
        os.umask(0o077)                                              # 登録の鍵が入る
        d = pathlib.Path(a.wav)
        d.mkdir(parents=True, exist_ok=True)
        for name, (at, size) in KEEP.items():
            f = d / f"{name}.bin"
            if a.what == "backup": esptool(a, "read-flash", hex(at), hex(size), f)
            elif f.stat().st_size != size: raise SystemExit(f"{f} の大きさが違う。書き戻さない")
        if a.what == "restore": esptool(a, "write-flash", *[v for name, (at, _) in KEEP.items() for v in (hex(at), d / f"{name}.bin")])
        return
    a.out.mkdir(parents=True, exist_ok=True)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))           # 途中で止められても、PC の音量は元に戻す
    if a.what == "pair": esptool(a, "erase-region", "0x11000", "0xC000"); time.sleep(3)
    from phone import Phone, Usb                                     # 退避と書き戻しは、これが無くてもできるように、ここで
    usb = Usb(a.port, a.log)

    async def run():
        if a.what == "stress": return await stress(a, usb, load(a.wav))
        async with Phone(usb) as phone:
            if a.what == "pair": await phone.pair()
            await phone.ready()
            if a.what == "pair": print("登録できた"); return True
            x, do = load(a.wav), hear if a.what == "hear" else speak
            return all([await do(a, phone, x) for _ in range(a.count)])
    sys.exit(0 if asyncio.run(run()) else 1)


if __name__ == "__main__": main()
