#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""日産リーフ ZE1（40 kWh、2018 年ごろ、日本）だけの道具。その車のファイル（components/hana/cars/nissan-leaf-ze1.car.tsv）の番号を「この車が答えた」として本体に教える。
教えなくても、P で止まっている間に本体が自分で 1 つずつ確かめる（全部で 3 分ほど。それまで、走行中は確かめた番号だけを読む）。
  python3 tools/learn.py [--port /dev/ttyACM0]"""
import argparse, pathlib, re, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from add_wifi import command, open_port

FILE = pathlib.Path(__file__).resolve().parent.parent / "components" / "hana" / "cars" / "nissan-leaf-ze1.car.tsv"


def lines(most=180):
    out, now = [], ""
    for ecu, req in ((l.split("\t")[1], w) for l in FILE.read_text(encoding="utf-8").splitlines() if l.startswith("num\t") for w in re.findall(r"[0-9A-F]{4,6}(?![0-9A-F])", re.sub(r"/\d+", "", l.split("\t")[2]))):
        w = f"{ecu}:{req}=1"
        if len(now) + len(w) > most: out.append(now); now = ""
        now += ("," if now else "") + w
    return out + [now]


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyACM0")
    s = open_port(ap.parse_args().port)
    n = None
    for l in lines():
        n = command(s, "hana_learn=" + l, "hana_learn")
        if n is None: sys.exit("本体が答えない")
    n = command(s, "hana_learn=", "hana_learn")
    if n and "other" in n: sys.exit("本体は、リーフの車のファイルを使っていない。教えられるのは、本物の車で確かめてあるリーフの番号だけ。ほかのファイルの番号は、車に聞く（NEWCAR.md の learn）")
    if n is None or "practice" in n: sys.exit("練習中（偽の車）なので、保存されない。hana_fake=0 にしてから、もう一度")
    time.sleep(3)                       # 保存を待つ
    print(n, "個を覚えた")
