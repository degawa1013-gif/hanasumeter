#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Packs a text that goes into the firmware: its length (four bytes, the low one first), then deflate. hana_sync.c unpacks it.  pack.py TEXT OUT"""
import pathlib, sys, zlib


def pack(d):
    z = zlib.compressobj(9, zlib.DEFLATED, -15)
    return len(d).to_bytes(4, "little") + z.compress(d) + z.flush()


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[2]); out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(pack(pathlib.Path(sys.argv[1]).read_bytes()))
