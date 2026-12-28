#!/usr/bin/env bash
# 字の束を確かめる: ./check.sh [fonts/build.sh の作業場所]。全部の字を、束の 2 つの形（TrueType と圧縮）で比べ、書体の指定 111 通りを読ませる
set -euo pipefail
K="$(cd "$(dirname "$0")" && pwd)"; C="$K/../../components/canvas"; W="${1:-$HOME/.cache/hanasumeter/fonts}"
gcc -O2 -Wall -Wno-unused-function -I "$W/src/stb" -I "$K" -I "$C/include" "$K/test_fonts.c" "$C/fontpack.c" -o "$W/test_fonts" -lm
"$W/test_fonts" "$W/fonts.bin" "$W/coverage.bin" "$W/sheet.ppm" "$W/fonts-compact.bin" | tail -3
