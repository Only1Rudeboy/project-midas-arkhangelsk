#!/bin/sh
# Offline only: no game/SDL. Supply legally obtained z64 ROM as first argument.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v6_audit}"
mkdir -p "$OUT"
python3 port/tools/control_v6/extract_rom.py "$ROM" "$OUT"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
    -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
    port/tools/control_v6/test_runtime.c src/game/stan.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/control_v6_$MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/control_v6_$MODE" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/bg_arec_all_p.bin" "$OUT/UsetupcontrolZ.bin"
done
sh port/tools/control_v5/test.sh "$OUT/historical" "$ROM"
