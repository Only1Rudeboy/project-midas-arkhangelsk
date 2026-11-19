#!/bin/sh
# strict gate (mingw i686 + gcc -m32, -Wall -Wextra -Werror) on the self-check sources and the touched port files
set -eu
cd "$(dirname "$0")/../../.."
O="${GATE_OUT:-/workspace/ge/b3_selftest_build/gate}"; mkdir -p "$O"
MINGW="${MINGW_GCC:-$(command -v i686-w64-mingw32-gcc || echo /workspace/mingw13/root/usr/bin/i686-w64-mingw32-gcc-win32)}"
DEFS="-DVERSION_US -DLANG_US -DREFRESH_NTSC -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DNONMATCHING -DAVOID_UB -D_LANGUAGE_C"
INC="-I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iinclude/PR -Iport/include"
FL="-std=gnu11 -fms-extensions -ffreestanding -fno-strict-aliasing -fwrapv -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-comment -Wuninitialized -Winit-self"
for F in port_b3check port_b3check_core port_b3check_sys port_bunker3; do
  "$MINGW" -O2 $FL $DEFS -D__USE_MINGW_ANSI_STDIO=0 $INC -c port/src/$F.c -o $O/b3c_$F.o
  gcc -m32 -O2 $FL $DEFS $INC -c port/src/$F.c -o $O/b3c_${F}_m32.o
  echo "gate $F OK"
done
