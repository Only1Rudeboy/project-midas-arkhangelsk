#!/bin/sh
# v28 engine glue harness (port_b3v28_game.c on fake engine state), O0 / O2 / ASan+UBSan.
# Unrelated externals become abort() stubs (the sight_v17 pattern).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/v28_build/test/glue}"
mkdir -p "$OUT"
CF="-m32 -DB3V8_MAIN_HOOKS -DB3V8_MAIN_HOOKS_V84 -DB3GD_LOCKER_DOOR=1 -DB3GD_PREVIEW_SURFACE_ONLY=1 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
build() {   # $1 mode flags, $2 out exe, $3 initobjects.c
  SRC="port/tools/bunker3_v28/test_glue.c port/src/port_b3v28_game.c port/src/port_b3v28.c port/src/port_b3v28_hooks.c port/src/port_b3v28_v84.c"
  : > "$2_stubs.c"
  cc $1 $CF $SRC "$2_stubs.c" -Wl,--gc-sections -lm -o "$2" 2> "$2_link.log" || true
  grep -o "undefined reference to \`[^']*'" "$2_link.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s.startswith(("ai_","glist","D_","g_","dword_","ptr_")) or s in ("skeleton_door",):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$2_stubs.c"
  cc $1 $CF $SRC "$2_stubs.c" -Wl,--gc-sections -lm -o "$2" 2> "$2_link.log" || { grep -E "error|undefined" "$2_link.log" | head -20; echo "FAIL: build $2"; exit 1; }
}
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  build "$F" "$OUT/glue_$MODE" ""
  ASAN_OPTIONS=detect_leaks=0 "$OUT/glue_$MODE" > "$OUT/glue_$MODE.log" 2>&1 || { cat "$OUT/glue_$MODE.log"; exit 1; }
done
cmp "$OUT/glue_O0.log" "$OUT/glue_O2.log" && cmp "$OUT/glue_O0.log" "$OUT/glue_san.log"
cat "$OUT/glue_O0.log"
echo "bunker3_v28 test_glue.sh PASS (O0/O2/ASan logs identical)"
