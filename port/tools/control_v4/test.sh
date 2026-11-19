#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/control_v4_test}"
cc -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
  -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
  -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
  port/tools/control_v4/test_runtime.c src/game/stan.c src/game/loadobjectmodel.c port/src/romfile_bg.c \
  -Wl,--gc-sections -lm -o "$OUT"
python3 port/tools/control_v2/fixture.py "$OUT.stan"
"$OUT" "$OUT.stan" ${2:+"$2"}
