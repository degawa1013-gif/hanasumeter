#!/usr/bin/env bash
# Builds hanasim: the gadget's drawing engine and the rehearsal of programs, on a PC. ./build.sh [FOLDER]. Needs gcc and the headers of zlib (Ubuntu: apt install gcc zlib1g-dev)
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-$HOME/.cache/hanasumeter/sim}"; mkdir -p "$OUT"
JS="${JS_DIR:-third_party/quickjs}"
CC="${CC:-gcc}" W="-Wall -Wextra -fno-strict-aliasing" F="${SIM_FLAGS:--O2}"
for f in quickjs libregexp libunicode dtoa; do [ "$OUT/$f.o" -nt "$JS/$f.c" ] || $CC -std=gnu11 -O2 -w -funsigned-char -D_GNU_SOURCE -DNDEBUG -c "$JS/$f.c" -o "$OUT/$f.o" & done; wait
{ echo 'const char cjs_prelude[] = {'; od -An -v -tu1 prelude.js | sed 's/ \+/,/g; s/^,//; s/$/,/'; echo '0};'; } > "$OUT/prelude.c"      # od is always there, xxd isn't
$CC -std=gnu17 $F $W -DCJS_NG -DFP_NO_TTF -I. -Iinclude -I"$JS" -I../hana/include sim/hanasim.c canvas2d.c canvas_paint.c canvas_font.c canvas_color.c canvas_png.c canvas_js.c canvas_pool.c canvas_sci.c canvas_shared.c canvas_image.c canvas_trial.c \
  ../hana/hana_car.c ../hana/hana_trend.c ../hana/hana_rules.c ../hana/hana_csv.c ../hana/hana_raw.c ../hana/hana_all.c ../hana/hana_decode.c ../hana/hana_pack.c "$OUT/prelude.c" "$OUT"/{quickjs,libregexp,libunicode,dtoa}.o -lm -lz -o "$OUT/hanasim"
echo "$OUT/hanasim"
