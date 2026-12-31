#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Run after build.sh has patched the pinned SDK.
set -euo pipefail
cd "$(dirname "$0")/.."
sdk="${MUSE_SDK:-$HOME/dev/muse-gadget-sdk-hana}"
mg="$sdk/esp32/components/muse_gadget_ble"
sbc="$sdk/xplat/libsbc"
temp="$(mktemp -d)"
trap 'rm -rf "$temp"' EXIT
bytes="$(sed -n 's/^CONFIG_MUSE_GADGET_BLE_PLAY_BUFFER=//p' sdkconfig.ble)"
gcc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -DREPLY_BYTES="$bytes" \
    -I"$mg" -I"$sdk/protocols" -I"$sbc/include" test/reply.c "$mg/mg_play.c" \
    "$sbc/src/sbc.c" "$sbc/src/bits.c" -lm -o "$temp/reply"
"$temp/reply"
