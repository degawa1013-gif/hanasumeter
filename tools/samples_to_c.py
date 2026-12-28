#!/usr/bin/env python3
"""実車の記録（test/fixtures）から、試し描きで返す見本の応答 hana_raw_samples.inc を作る。"""
import json, pathlib
HERE = pathlib.Path(__file__).resolve().parent.parent
seen = {}
for f in ("ze1_on.json", "ze1_charging_on.json"):
    for r in json.loads((HERE / "test" / "fixtures" / f).read_text())["responses"]:
        d, total = b"", None
        for line in r["lines"]:
            b = bytes.fromhex(line.split(" ", 1)[1].replace(" ", ""))
            k = b[0] >> 4
            if k == 0: d, total = b[1:1 + (b[0] & 15)], b[0] & 15
            elif k == 1: total, d = (b[0] & 15) << 8 | b[1], b[2:]
            elif k == 2: d += b[1:]
        n = len(r["req"]) // 2
        if total is None or d[0] != int(r["req"][:2], 16) + 0x40: continue
        body = d[n:total]
        if r["req"] == "220E01": body = (40000).to_bytes(3, "big")   # 総走行距離は、その車のものを配らない
        seen.setdefault((r["tx"], r["req"]), body)
out = "/* tools/samples_to_c.py が作る。実車（ZE1、ON・P）の応答の中身 */\nstatic const struct { const char *tx, *req; uint16_t n; const char *d; } SAMPLE[] = {\n"
for (tx, req), d in sorted(seen.items()):
    out += f'    {{"{tx}", "{req}", {len(d)}, "' + "".join(f"\\x{b:02x}" for b in d) + '"},\n'
(HERE / "components" / "hana" / "hana_raw_samples.inc").write_text(out + "};\n")
print(len(seen), "件", sum(len(d) for d in seen.values()), "バイト")
