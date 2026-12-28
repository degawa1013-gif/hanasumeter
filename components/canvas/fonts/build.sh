#!/usr/bin/env bash
# 字の束 fonts.bin を作り直す: ./build.sh [作業場所]。元の書体を決まった版で落とし（照合つき）、使う字だけにして 1 つにまとめる。要: uv、gcc、ネット。4 分ほど
# できあがりは毎回同じになる。書体や字を変えたら（faces.py・charsets.py）、--pin で照合の一覧も作り直す: PIN=1 ./build.sh
set -euo pipefail
cd "$(dirname "$0")"
O="${1:-$HOME/.cache/hanasumeter/fonts}"; mkdir -p "$O"
[ -x "$O/venv/bin/python" ] || { uv venv --python 3.12 "$O/venv"; uv pip install --python "$O/venv/bin/python" -r requirements.txt; }
"$O/venv/bin/python" -I build_fonts.py --work "$O" ${PIN:+--pin}
cp "$O/fonts-compact.bin" fonts.bin; cp "$O/NOTICE-fonts.txt" .
ls -la fonts.bin
