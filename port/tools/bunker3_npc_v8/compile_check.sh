#!/bin/sh
# NPC bot plan v8: compile gate (compile only, nothing linked or started) for the v8 guard runtime:
# mingw-w64 i686 and host gcc -m32, -Wall -Wextra -Werror, the flags of port/tools/bunker3/compile_check.sh.
set -eu
cd "$(dirname "$0")/../../.."
DEFS="-DVERSION_US -DLANG_US -DREFRESH_NTSC -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DNONMATCHING -DAVOID_UB -D_LANGUAGE_C"
INC="-I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Isrc/inflate -Iport/include -Isrc/libultra"
FL="-std=gnu11 -fms-extensions -ffreestanding -fno-strict-aliasing -fwrapv -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-comment -Wuninitialized -Winit-self"
OUT=${TMPDIR:-/tmp}/bunker3_npc_v8_cc; mkdir -p "$OUT"
for F in port_bunker3_guards port_bunker3_npc_v8 port_bunker3_hooks_v8 port_bunker3_npc; do
  i686-w64-mingw32-gcc -O2 $FL $DEFS -D__USE_MINGW_ANSI_STDIO=0 $INC -c port/src/$F.c -o "$OUT/${F}_mingw.o"
  gcc -m32 -O2 $FL $DEFS $INC -c port/src/$F.c -o "$OUT/${F}_m32.o"
  echo "$F.c: mingw-i686 + gcc -m32 -Werror OK"
done
