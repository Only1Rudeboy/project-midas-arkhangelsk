#!/bin/sh
# v28 MAX_PROPS harness: real chrprop.c + initobjects.c, O0 / O2 / ASan+UBSan, identical logs.
# Unrelated externals become abort() stubs (the sight_v17 pattern). Optional -DV28_STOCK_FREELIST
# is not used: the stock bug is shown by building against git show 49ad6e6:src/game/initobjects.c.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/v28_build/test/props}"
mkdir -p "$OUT"
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
build() {   # $1 mode flags, $2 out exe, $3 initobjects.c
  SRC="port/tools/bunker3_v28/test_props.c src/game/chrprop.c $3"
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
  build "$F" "$OUT/props_$MODE" src/game/initobjects.c
  ASAN_OPTIONS=detect_leaks=0 "$OUT/props_$MODE" > "$OUT/props_$MODE.log" 2>&1 || { cat "$OUT/props_$MODE.log"; exit 1; }
done
cmp "$OUT/props_O0.log" "$OUT/props_O2.log" && cmp "$OUT/props_O0.log" "$OUT/props_san.log"
cat "$OUT/props_O0.log"
# the stock free list (49ad6e6 initobjects.c) at the new size: check 2 must fail - shows the bug the fix closes
git show 49ad6e6:src/game/initobjects.c > "$OUT/initobjects_stock.c"
build "-O0" "$OUT/props_stockfl" "$OUT/initobjects_stock.c"
if "$OUT/props_stockfl" > "$OUT/props_stockfl.log" 2>&1; then echo "FAIL: the stock free list passed check 2"; exit 1; fi
grep "FAIL: 2" "$OUT/props_stockfl.log" | head -1 | sed 's/^/stock free list (expected): /'
# v28.5.1: the a07a97f (v28.5) initobjects.c allocates the 2050-byte lookup list unrounded: check 6 must fail
git show a07a97f:src/game/initobjects.c > "$OUT/initobjects_v28_5.c"
build "-O0" "$OUT/props_v28_5" "$OUT/initobjects_v28_5.c"
if "$OUT/props_v28_5" > "$OUT/props_v28_5.log" 2>&1; then echo "FAIL: the v28.5 lookup list passed check 6"; exit 1; fi
grep "FAIL: 6" "$OUT/props_v28_5.log" | head -1 | sed 's/^/v28.5 lookup list (expected): /'
echo "bunker3_v28 test_props.sh PASS (O0/O2/ASan logs identical)"
