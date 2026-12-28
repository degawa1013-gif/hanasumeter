#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PC で採った記録（1 行 {"t","tx","req","d"}）を、本体が送るのと同じ形（logs/raw/<日付>/<走行>-000.csv.gz …）にする。
  python3 to_raw.py 記録.jsonl 出力先 [--from 時刻（1970 年からの秒）] [--to 時刻] [--part 分（1 本の長さ。0: 分けない）]"""
import argparse, datetime, gzip, json, pathlib
ap = argparse.ArgumentParser(); ap.add_argument("src"); ap.add_argument("out"); ap.add_argument("--from", dest="since", type=float, default=0); ap.add_argument("--to", dest="until", type=float, default=1e12); ap.add_argument("--part", type=float, default=0); A = ap.parse_args()
# 本体が読まないもの（車台番号・部品の個体番号・鍵・動作の履歴。hana_raw.c の hana_raw_refuse と同じ）と、一覧に無いコンピューターは、書き出さない
PRIVATE = {"2181", "2183", "2184", "2190", "22F18C", "22F190", "745 2103", "745 2104", "745 210B", "745 2121", "797 22125C"}
KNOWN = {"79B", "797", "743", "744", "745", "792", "784", "74D", "740", "742", "70E", "79D"}
JST = datetime.timezone(datetime.timedelta(hours=9))
iso = lambda t: datetime.datetime.fromtimestamp(t, JST).strftime("%Y-%m-%dT%H:%M:%S%z")
now, parts, trip = {}, [], None
for l in open(A.src):
    r = json.loads(l)
    if "tx" not in r or not r.get("d") or r["req"][:2] not in ("21", "22") or r["t"] >= A.until: continue
    if r["tx"] not in KNOWN or r["req"] in PRIVATE or f"{r['tx']} {r['req']}" in PRIVATE: continue
    k, h = (r["tx"], r["req"]), r["d"][4 if r["req"][:2] == "21" else 6:]
    if r["t"] < A.since: now[k] = h; continue
    if not parts or (A.part and r["t"] - parts[-1][0] > A.part * 60):
        parts.append((int(r["t"]), [f"0.0,{a},{b},{x}\n" for (a, b), x in sorted(now.items())]))      # 本体の頭の時刻は 1 秒刻み
        trip = trip or datetime.datetime.fromtimestamp(parts[0][0], JST).strftime("%Y%m%d-%H%M%S")
    if now.get(k) == h: continue
    now[k] = h
    parts[-1][1].append(f"{r['t'] - parts[-1][0]:.1f},{k[0]},{k[1]},{h}\n")
for i, (t0, body) in enumerate(parts):
    f = pathlib.Path(A.out) / iso(parts[0][0])[:10] / f"{trip}-{i:03d}.csv.gz"
    f.parent.mkdir(parents=True, exist_ok=True)
    with gzip.open(f, "wt") as g: g.write(f"# hana-raw 1, start {iso(t0)}, trip {trip}, part {i}. The first block (s 0.0) is every value known at the start; after that only changes. See CAR.md\ns,ecu,request,hex\n" + "".join(body))
    print(f, len(body), "行", f.stat().st_size, "バイト")
