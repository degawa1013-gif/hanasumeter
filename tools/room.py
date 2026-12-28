#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Is there room for the letters? An ESP32 sees 4 MB of its flash as constants at one time, in 64 windows of 64 KB. The firmware's own constants (texts, tables, pictures) and components/canvas/fonts/fonts.bin have to
fit in there together. If they don't, everything builds, starts and records, but the gadget has no letters for Muse's pages and shows only the built-in ones: that was found on a real Core2 on 28 December 2026, the
emulator's build is a little smaller. build.sh asks after every build.  room.py BUILD-FOLDER"""
import json, pathlib, struct, sys

WINDOW, WINDOWS, FROM, TO = 0x10000, 64, 0x3F400000, 0x3F800000


def windows(app):
    """how many windows the constants of this firmware take"""
    at, used = 24, 0
    for _ in range(app[1]):
        where, n = struct.unpack_from("<II", app, at)
        if FROM <= where < TO: used += -(-((where & WINDOW - 1) + n) // WINDOW)
        at += 8 + n
    return used


def main():
    build = pathlib.Path(sys.argv[1]); a = json.loads((build / "flasher_args.json").read_text())
    if a["extra_esptool_args"]["chip"] != "esp32": return 0                      # the ESP32-S3 sees 32 MB
    files = {int(at, 16): (build / f).resolve() for at, f in a["flash_files"].items()}
    mine, letters = windows(files[0x20000].read_bytes()), -(-files[0x420000].stat().st_size // WINDOW) if 0x420000 in files else 0      # TRANSPORT=wifi has none
    left = WINDOWS - mine - letters
    print(f"room for constants: {mine} windows of 64 KB for the firmware, {letters} for the letters, {left} of {WINDOWS} left")
    if left < 0: print(f"THE LETTERS DON'T FIT ANY MORE: this firmware would show no page of Muse's. Take {-left * 64} KB of constants out of it (texts that Muse gets are packed by tools/pack.py; see hana_font_*.c, *.inc)", file=sys.stderr)
    return left < 0


if __name__ == "__main__": sys.exit(main())
