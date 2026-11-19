#!/bin/sh
# Compile test of port/src/port_gen19.c with the project's Windows flags
# (i686-w64-mingw32, as build_win compiles port_controlpatch.c) plus -Wall -Wextra -Werror,
# and a host gcc compile of the same file. Objects go to $TMPDIR only.
# Optional link test against an existing build tree: G19_LINK_BUILD=/path/to/build_win
set -e
cd "$(dirname "$0")/../../.."
OUT=${TMPDIR:-/tmp}/gen19_compile; mkdir -p "$OUT"
DEFS="-DAVOID_UB -DBUGFIX_R0 -DGE_VIDEO=1 -DLANG_US -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DNONMATCHING -DREFRESH_NTSC -DVERSION_US -D_LANGUAGE_C -D__USE_MINGW_ANSI_STDIO=0"
INC="-I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Isrc/inflate -Iport/include -Isrc/libultra"
[ -n "$G19_LINK_BUILD" ] && INC="$INC -I$G19_LINK_BUILD/generated"
WARN="-Wall -Wextra -Werror -Wno-unused-parameter -Wno-comment -Wno-unused-function"
if command -v i686-w64-mingw32-gcc >/dev/null; then
  i686-w64-mingw32-gcc $DEFS $INC -std=gnu11 -m32 -msse2 -mfpmath=sse -fno-strict-aliasing -fwrapv -funsigned-char -fno-omit-frame-pointer -O2 -ffreestanding -fms-extensions -fcommon $WARN -c port/src/port_gen19.c -o "$OUT/port_gen19.obj"
  echo "PASS mingw-i686 compile (project flags + -Wall -Wextra -Werror): $OUT/port_gen19.obj"
fi
gcc $DEFS $INC -std=gnu11 -m32 -fno-strict-aliasing -fwrapv -funsigned-char -O2 -ffreestanding -fms-extensions -fcommon $WARN -c port/src/port_gen19.c -o "$OUT/port_gen19_host.o" 2>/dev/null \
  && echo "PASS host gcc -m32 compile" || { gcc $DEFS $INC -std=gnu11 -fsyntax-only -fno-strict-aliasing -fwrapv -funsigned-char -ffreestanding -fms-extensions -fcommon $WARN port/src/port_gen19.c && echo "PASS host gcc syntax check (64-bit)"; }
if [ -n "$G19_LINK_BUILD" ] && [ -f "$G19_LINK_BUILD/CMakeFiles/ge.dir/objects1.rsp" ]; then
  ( cd "$G19_LINK_BUILD" && rm -f "$OUT/objects.a" && i686-w64-mingw32-ar qc "$OUT/objects.a" @CMakeFiles/ge.dir/objects1.rsp "$OUT/port_gen19.obj" \
    && i686-w64-mingw32-g++ -g -m32 -static-libgcc -static-libstdc++ -Wl,--image-base=0x10000000 -Wl,--disable-dynamicbase -Wl,--stack,16777216 -Wl,--large-address-aware -Wl,--subsystem,windows \
       -Wl,--whole-archive "$OUT/objects.a" -Wl,--no-whole-archive -o "$OUT/linktest.exe" @CMakeFiles/ge.dir/linkLibs.rsp )
  echo "PASS link test with $G19_LINK_BUILD objects (all symbols resolve; exe in $OUT, never run)"
  rm -f "$OUT/linktest.exe" "$OUT/objects.a"
fi
