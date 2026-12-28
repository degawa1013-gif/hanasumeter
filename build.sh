#!/usr/bin/env bash
# ./build.sh [build|flash|monitor] [port]
#   BOARD=core2 (default: every Core2, Tough) or BOARD=cores3 (CoreS3, SE, Lite, StackChan)
#   PUBLIC=1        without your SDK token, for others
#   TRANSPORT=wifi  the older kind that needs Wi-Fi: records only, no talking, no screens from Muse. Default: ble, through the phone
set -euo pipefail
umask 077   # トークン入りのビルドは自分だけ
cd "$(dirname "$0")"
export MUSE_SDK="${MUSE_SDK:-$HOME/dev/muse-gadget-sdk-hana}"
SDK_COMMIT=dfff3ea5e2b97b493b0b6495cb290dd2221662ed      # the one this was tried with
[ -d "$MUSE_SDK/esp32" ] || { git clone https://github.com/meta/muse-gadget-sdk "$MUSE_SDK" && git -C "$MUSE_SDK" checkout -q "$SDK_COMMIT"; }
[ "$(git -C "$MUSE_SDK" rev-parse HEAD)" = "$SDK_COMMIT" ] || { echo "$MUSE_SDK is another version of the SDK than this was tried with. Either  git -C $MUSE_SDK fetch origin $SDK_COMMIT && git -C $MUSE_SDK checkout $SDK_COMMIT  or a folder of its own:  MUSE_SDK=/some/new/folder ./build.sh" >&2; exit 1; }
command -v idf.py >/dev/null || { [ -f "${IDF_PATH:-$HOME/esp/esp-idf-v6}/export.sh" ] || { echo "ESP-IDF v6.0.3 is needed: in ~/esp/esp-idf-v6, or tell where with IDF_PATH" >&2; exit 1; }; . "${IDF_PATH:-$HOME/esp/esp-idf-v6}/export.sh" >/dev/null; }
BOARD="${BOARD:-core2}"
case "$BOARD" in core2) CHIP=esp32;; cores3) CHIP=esp32s3;; *) echo "BOARD is core2 or cores3" >&2; exit 1;; esac
TRANSPORT="${TRANSPORT:-ble}"
case "$TRANSPORT" in ble) ;; wifi) TRANSPORT=;; *) echo "TRANSPORT is ble or wifi" >&2; exit 1;; esac
OUT="$HOME/.cache/hanasumeter/$([ "$BOARD" = core2 ] || echo "$BOARD-")${TRANSPORT:+$TRANSPORT-}$([ -n "${PUBLIC:-}" ] && echo public || echo private)${HANA_BENCH:+-bench}${HANA_EMULATE:+-emulate}"   # リポジトリの外（トークンが入る）
D="$MUSE_SDK/esp32/sdkconfig.defaults"
[ ! -f "$D.$CHIP" ] || D="$D;$D.$CHIP"
D="$D;$PWD/sdkconfig.hana;$PWD/sdkconfig.$BOARD"
if [ "${TRANSPORT:-}" = ble ]; then
  D="$D;$PWD/sdkconfig.ble"
  # SDK への変更は sdk-ble.patch だけ（音声のない機器でも Bluetooth だけの構成を選べるように・iPhone への合図を増やす・声をためてから鳴らす）
  if ! git -C "$MUSE_SDK" apply --reverse --check "$PWD/sdk-ble.patch" 2>/dev/null; then
    git -C "$MUSE_SDK" apply "$PWD/sdk-ble.patch" || { echo "the SDK in $MUSE_SDK has other changes in it. Use a clean copy: MUSE_SDK=/some/new/folder ./build.sh" >&2; exit 1; }
  fi
fi
[ -z "${HANA_EMULATE:-}" ] || D="$D;$PWD/test/boards/sdkconfig.emulate"      # エミュレーターで動かす本体: HANA_BENCH=1 HANA_EMULATE=1 PUBLIC=1（test/boards/emulate.py）
T="$HOME/.config/muse-gadgets/sdkconfig.sdk_token"
[ -z "${PUBLIC:-}" ] && [ -f "$T" ] && D="$D;$T"
[ -n "${PUBLIC:-}" ] || [ -f "$T" ] || echo "There is no SDK token in $T, so no phone can pair a gadget with this build (README). A gadget that is paired already has to be updated with its own token, too" >&2
ln -sfn "$MUSE_SDK/esp32/dev_signing_key.pem" dev_signing_key.pem
VER="$(sed -n 's/^#define HANA_VERSION "\(.*\)"$/\1/p' components/hana/include/hana.h)"      # 配る用は、この版の名前で名乗る（ブラウザのページが、書いたあとに確かめる）
ACT="${1:-build}" PORT="${2:-}"
idf() { idf.py -B "$OUT" -DIDF_TARGET=$CHIP -DSDKCONFIG="$OUT/sdkconfig" -DSDKCONFIG_DEFAULTS="$D" ${PUBLIC:+-DPROJECT_VER="$VER"} ${PORT:+-p "$PORT"} -b 230400 "$1"; }
case "$ACT" in build|*flash) idf build; python3 tools/room.py "$OUT" ;; esac      # before anything is written: the letters for Muse's pages have to fit, too. No && here: bash would go on after a build that failed, and say that all is well
[ "$ACT" = build ] || idf "$ACT"
