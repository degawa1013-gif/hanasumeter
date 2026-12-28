#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""USB でつないだ本体に、画面や裏のプログラムを直接入れて試す（Muse を通さない。Muse の作業場所には何も送らない）。
  screen.py my.js                      画面 main として見せる
  screen.py watch.js --program --name watch
  screen.py --do hana.screen '{"action": "undo"}'
  screen.py --get main > main.js       入っているプログラムを読み出す（裏のものは --program も）
本体が無いときは gadget.py。要: pyserial"""
import argparse, base64, json, pathlib, sys, time
from add_wifi import open_port


def get(s, name):
    """プログラムの中身。無ければ None"""
    s.reset_input_buffer()
    s.write(b">hana_source=" + name.encode() + b"\n")
    buf, end = b"", time.time() + 20
    while time.time() < end:
        buf += s.read(8192)
        lines = buf.decode("utf-8", "replace").splitlines()[:-1]
        done = [l for l in lines if l.startswith("@hana_source_end ")]
        if done:
            n, code = int(done[0].split()[1]), b"".join(base64.b64decode(l.split(" ", 1)[1]) for l in lines if l.startswith("@hana_source "))
            return code if n == len(code) else None
    return None


def ask(s, line, mark, wait):
    s.write(b">" + line.encode() + b"\n")
    buf, end = b"", time.time() + wait
    while time.time() < end:
        buf += s.read(8192)
        for l in buf.decode("utf-8", "replace").splitlines(keepends=True):
            if l.startswith(mark) and l.endswith("\n"): return l.split(" ", 1)[1].strip()
    return None


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("file", nargs="?"); ap.add_argument("--name", default="main"); ap.add_argument("--program", action="store_true", help="画面なしで動き続けるもの")
ap.add_argument("--get", metavar="名前"); ap.add_argument("--do", nargs=2, metavar=("命令", "JSON")); ap.add_argument("--port", default="/dev/ttyACM0")
a = ap.parse_args()
if not a.file and not a.do and not a.get: ap.error("ファイルか --do か --get を")
with open_port(a.port) as s:
    for _ in range(8):      # USB を開くと本体が起動し直すことがある。答えるまで待つ
        if ask(s, "hana_js0" if a.do else "hana_js+", "@hana_js", 3) is not None or a.do: break
    if a.get:
        code = get(s, ("+" if a.program else "") + a.get)
        if code is None: sys.exit(f"{a.get} は入っていない（または、読み出せなかった）")
        sys.stdout.buffer.write(code)
        sys.exit(0)
    name, args = ("hana.program" if a.program else "hana.screen", {"name": a.name}) if a.file else (a.do[0], json.loads(a.do[1]))
    if a.file:
        d = pathlib.Path(a.file).read_bytes()
        ask(s, "hana_js0", "@none", 0.2)
        for i in range(0, len(d), 630):
            for _ in range(4):
                r = ask(s, "hana_js+" + base64.b64encode(d[i:i + 630]).decode(), "@hana_js", 3)
                if r and int(r) == min(i + 630, len(d)): break
            else: sys.exit("送れない")
    r = ask(s, f"hana_js!{name} {json.dumps(args, ensure_ascii=False)}", "@hana_prog", 130)
    print(json.dumps(json.loads(r), ensure_ascii=False, indent=1) if r else "返事がない")
    sys.exit(not (r and json.loads(r).get("ok")))
