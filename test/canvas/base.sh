#!/usr/bin/env bash
# Long drawing without clearing goes over from the list of shapes to painting straight into the screen's memory. The picture must stay the same. ./base.sh [seeds] [frames], after components/canvas/sim/build.sh. Needs numpy
set -euo pipefail
cd "$(dirname "$0")"
C=../../components/canvas JS="${JS_DIR:-$C/third_party/quickjs}" O="${OUT:-$HOME/.cache/hanasumeter/sim}"
export HANASIM_FONTS="${HANASIM_FONTS:-$PWD/$C/fonts/fonts.bin}"
for at in 0 1000000; do
  gcc -std=gnu17 -O1 -g -fsanitize=address,undefined -fno-strict-aliasing -w -DDEEP_AT=$at -DCJS_NG -DFP_NO_TTF -I$C -I$C/include -I"$JS" base_harness.c $C/canvas{2d,_paint,_font,_color,_png,_image,_js,_pool,_sci}.c "$O/prelude.c" "$O"/{quickjs,libregexp,libunicode,dtoa}.o -lm -lz -o "$O/base_$at"
done
export ASAN_OPTIONS=detect_leaks=0   # diff.sh looks for leaks
python3 - "$O" "${1:-40}" "${2:-60}" <<'P'
import concurrent.futures as cf, os, subprocess, sys
import numpy as np
O, seeds, frames = sys.argv[1], int(sys.argv[2]), sys.argv[3]
def go(k):
    a, b = (np.frombuffer(subprocess.run([f"{O}/base_{at}", os.environ["HANASIM_FONTS"], "fuzz_draw.js", str(k), frames, "0.8"], capture_output=True, check=True).stdout, "<u2").astype(int) for at in (0, 1000000))
    lv = lambda p: np.stack([(p >> 11) * 2, p >> 5 & 63, (p & 31) * 2])        # all in steps of green
    d = np.abs(lv(a) - lv(b)).max(axis=0)
    return k, (d > 4).mean() * 100, int(d.max())       # more than 2 steps of 16-bit colour apart
with cf.ThreadPoolExecutor(12) as ex: R = sorted(ex.map(go, range(1, seeds + 1)), key=lambda r: -r[1])
print(f"{seeds} seeds. Pixels that differ by more than 2 steps: {R[0][1]:.3f}% in the worst one (seed {R[0][0]}, up to {R[0][2]}), {np.mean([r[1] for r in R]):.4f}% on average")
sys.exit(int(R[0][1] > 0.05))
P
