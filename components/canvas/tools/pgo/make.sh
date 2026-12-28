#!/usr/bin/env bash
# make.sh <canvas component dir> <output dir> : records which engine code two typical screens run -> quickjs.c.gcda, dtoa.c.gcda
# Works on a copy; the component is not touched. Needs ESP-IDF in the environment and QEMU_RUN = a command that runs a build directory and prints the
# serial output (spike/qrun.sh here; `idf.py qemu` or a flashed board work as well). ~2 minutes.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; canvas="$(cd "$1" && pwd)"; mkdir -p "$2"; dest="$(cd "$2" && pwd)"; T="${KEEP:-$(mktemp -d)}"; mkdir -p "$T"
rm -rf "$T/canvas"; cp -r "$canvas" "$T/canvas"; port="$(find "$T/canvas" -name canvas_port.h)"
sed -i 's/#if defined(__XTENSA__) && __XTENSA_SOFT_FLOAT__ == 0/#if 0/' "$port"            # QEMU has no recip0.s / rsqrt0.s
python3 - "$T/canvas/CMakeLists.txt" "$T/canvas/linker.lf" <<'P'
import re, sys
p = sys.argv[1]; s = open(p).read()
s = re.sub(r';--param=profile-func-internal-id=1;-fprofile-use=[^"]*', '', s)                # an earlier profile
m = re.search(r'set_source_files_properties\("\$\{JS\}/quickjs\.c"[^\n]*PROPERTIES COMPILE_OPTIONS "([^"]*)"\)', s)
s += f'\nset_source_files_properties("${{JS}}/quickjs.c" "${{JS}}/dtoa.c" PROPERTIES COMPILE_OPTIONS "{m.group(1)};--param=profile-func-internal-id=1;-fprofile-arcs;-fprofile-update=single")\ntarget_link_libraries(${{COMPONENT_LIB}} INTERFACE gcov "-Wl,--wrap=__gcov_init")\n'
open(p, 'w').write(s)
p = sys.argv[2]; s = open(p).read()
s = '[scheme:profile_counters]\nentries:\n    bss -> extern_ram\n\n' + s.rstrip('\n') + '\n    quickjs (profile_counters)\n    dtoa (profile_counters)\n'
open(p, 'w').write(s)
P
touch "$here/app/main/CMakeLists.txt"
( cd "$here/app" && PROFILE_GEN=1 CANVAS="$T/canvas" idf.py -B "$T/build" -DIDF_TARGET=esp32 -DSDKCONFIG="$T/sdkconfig" -DSDKCONFIG_DEFAULTS="$here/app/sdkconfig.defaults" build ) > "$T/build.log" 2>&1 || { grep -E "error|undefined" "$T/build.log" | head; exit 1; }
"$QEMU_RUN" "$T/build" > "$T/serial.log" 2>&1 || true
python3 "$here/gcda.py" "$T/serial.log" "$dest"
