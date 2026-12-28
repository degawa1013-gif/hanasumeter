#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes the two car files the gadget has built in as the gallery posts them, from the gadget's own: seeds/standard-obd.car.tsv, the official numbers, and seeds/leaf-ze1.car.tsv, with made-up values where a car's history would stand."""
import pathlib, runpy
HERE = pathlib.Path(__file__).resolve().parent
MADE_UP = runpy.run_path(str(HERE / "make_data.py"))["MADE_UP"]
for name, seed in ("standard-obd", "standard-obd"), ("nissan-leaf-ze1", "leaf-ze1"):
    out = []
    for i, l in enumerate((HERE.parent.parent / f"components/hana/cars/{name}.car.tsv").read_text(encoding="utf-8").splitlines()):
        f = l.split("\t")
        if i and l.startswith("#"): continue                 # remarks are about how it was found on one car
        if f[0] == "sig" and f[1] in MADE_UP and name != "standard-obd": f[12] = str(MADE_UP[f[1]])
        out.append("\t".join(f))
    (HERE.parent / f"seeds/{seed}.car.tsv").write_text("\n".join(out) + "\n", encoding="utf-8"); print(seed, sum(l.startswith("sig\t") for l in out), "names")
