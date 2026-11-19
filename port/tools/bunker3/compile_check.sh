#!/bin/sh
# Bunker 3 runtime: Windows target compile gate (mingw-w64 i686, -Wall -Wextra -Werror)
# plus the host -m32 gate. Compile only; nothing is linked or started.
set -eu
cd "$(dirname "$0")/../../.."
DEFS="-DVERSION_US -DLANG_US -DREFRESH_NTSC -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DNONMATCHING -DAVOID_UB -D_LANGUAGE_C"
INC="-I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Isrc/inflate -Iport/include -Isrc/libultra"
FL="-std=gnu11 -fms-extensions -ffreestanding -fno-strict-aliasing -fwrapv -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-comment -Wuninitialized -Winit-self"
OUT=${TMPDIR:-/tmp}/bunker3_cc; mkdir -p "$OUT"
i686-w64-mingw32-gcc -O2 $FL $DEFS -D__USE_MINGW_ANSI_STDIO=0 $INC -c port/src/port_bunker3.c -o "$OUT/port_bunker3_mingw.o"
echo "mingw-i686 -Werror: OK ($(stat -c %s "$OUT/port_bunker3_mingw.o") bytes)"
gcc -m32 -O2 $FL $DEFS $INC -c port/src/port_bunker3.c -o "$OUT/port_bunker3_m32.o"
echo "gcc -m32 -Werror: OK"
