#!/usr/bin/env python3
"""USB でつないだ Core2 に Wi-Fi（iPhone のテザリングなど）を足す。パスワードは画面に出さず、どこにも保存しない。
要: pip install pyserial"""
import argparse, getpass, json, sys, time
import serial


def open_port(port):
    # DTR と RTS は、開いたときのまま（両方 ON）にしておく。両方 OFF を頼むと、先に DTR だけが落ち、RTS がまだ ON の一瞬がリセットになる: 本物の Core2 で 8 回のうち 7 回、起動し直した。ON のままなら 8 回とも動き続けた
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.3
    s.open()
    return s


def command(s, line, answer, wait=24):
    """返事が来るまで 4 秒ごとに送り直す（つないだ直後は、まだ起動の途中のことがある）。"""
    s.reset_input_buffer()
    end, buf, again = time.time() + wait, b"", 0
    while time.time() < end:
        if time.time() >= again:
            s.write(b"\n>" + line.encode() + b"\n")
            again = time.time() + 4
        buf += s.read(4096)
        for x in buf.decode("utf-8", "replace").splitlines(keepends=True):
            if x.startswith("@" + answer + " ") and x.endswith("\n"):
                return x.split(" ", 1)[1].strip()
    return None


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--status", action="store_true", help="今の様子を見るだけ")
    a = ap.parse_args()
    with open_port(a.port) as s:
        if a.status:
            r = command(s, "hana_status", "hana_status")
            print(json.dumps(json.loads(r), ensure_ascii=False, indent=1) if r else "返事がない")
            sys.exit(0 if r else 1)
        ssid = input("Wi-Fi の名前（iPhone は 設定 → 一般 → 情報 → 名前）: ").strip()
        r = command(s, "hana_wifi=" + json.dumps({"ssid": ssid, "password": getpass.getpass("パスワード: ")}, ensure_ascii=False), "hana_wifi")
        print({"ok": "追加した", None: "返事がない"}.get(r, "追加できない（名前 32 字まで、パスワード 8〜63 字）"))
        sys.exit(0 if r == "ok" else 1)
