#!/usr/bin/env python3
"""USB でつないだ Core2 の今の画面を PNG にする。--tap で先にページを送る。要: pyserial、Pillow"""
import argparse, re, struct, sys, time
from PIL import Image
from add_wifi import open_port
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("out"); ap.add_argument("--port", default="/dev/ttyACM0"); ap.add_argument("--tap", action="store_true")
a = ap.parse_args()
with open_port(a.port) as s:
    if a.tap:
        s.write(b">hana_tap\n"); time.sleep(1.5)
    s.reset_input_buffer(); s.write(b">hana_shot\n")
    buf, end = b"", time.time() + 60
    while time.time() < end and b"@px 239 " not in buf: buf += s.read(8192)
    buf += s.read(4096)
rows = {int(m[1]): bytes.fromhex(m[2].decode()) for m in re.finditer(rb"@px (\d+) ([0-9a-f]{1280})", buf)}
im = Image.new("RGB", (320, 240), (255, 0, 255))
for y, r in rows.items():
    for x, v in enumerate(struct.unpack("<320H", r)): im.putpixel((x, y), ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
im.save(a.out); print(len(rows), "行"); sys.exit(len(rows) < 230)
