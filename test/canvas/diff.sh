#!/usr/bin/env bash
# Random drawings: painting only what has changed must give the same picture as painting everything anew. ./diff.sh [seeds] [frames], after components/canvas/sim/build.sh
set -euo pipefail
cd "$(dirname "$0")"
C=../../components/canvas JS="${JS_DIR:-$C/third_party/quickjs}" O="${OUT:-$HOME/.cache/hanasumeter/sim}"
export HANASIM_FONTS="${HANASIM_FONTS:-$PWD/$C/fonts/fonts.bin}"
gcc -std=gnu17 -O1 -g -fsanitize=address,undefined -fno-strict-aliasing -w -DCJS_NG -DFP_NO_TTF -I$C -I$C/include -I"$JS" diff_harness.c $C/canvas{2d,_paint,_font,_color,_png,_image,_js,_pool,_sci}.c "$O/prelude.c" "$O"/{quickjs,libregexp,libunicode,dtoa}.o -lm -lz -o "$O/diff_harness"
export ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
seq 1 "${1:-40}" | xargs -P 16 -I{} sh -c '"$0/diff_harness" "$HANASIM_FONTS" {} "$1" "$(( {} % 3 ))e-1" 2>&1' "$O" "${2:-120}" > "$O/diff.log" || true
sed -i "/^\[warn\]/d" "$O/diff.log"   # remarks about fonts don't count
B=$(grep -vc "bad 0" "$O/diff.log" || true); echo "$(grep -c "bad 0" "$O/diff.log" || true) seeds agree, $B lines of differences or errors"
[ "$B" = 0 ] || { grep -v "bad 0" "$O/diff.log" | head -20; exit 1; }
sort -t'%' -k1 "$O/diff.log" | sed -n '1p;$p'
