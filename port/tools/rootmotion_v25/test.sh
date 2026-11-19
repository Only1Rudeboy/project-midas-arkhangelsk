#!/bin/sh
# rootmotion_v25: every port animation through the REAL model.c game loop
# (O0 / O2 / ASan+UBSan), offline. NOT the game. Checks (check.py): stock
# death limits from the ROM table, Python engine model == real loop, every
# port anim inside the limits. Repro: the same harness on the anims of BASE
# (default c44d6b7, absolute roots) must FAIL.
# Usage: test.sh [outdir]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/rootmotion_v25_audit}"
BASE="${BASE:-c44d6b7}"
mkdir -p "$OUT"
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffunction-sections -fdata-sections -msse2 -mfpmath=sse -ffloat-store -fno-pie -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"

build_run() {   # $1 = mode, $2 = dir with port_anim_*.c, $3 = log
  MODE="$1"; SRC="$2"; LOG="$3"
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE -g" ;;
  esac
  D="$OUT/build_${MODE}_$(basename "$LOG" .log)"; rm -rf "$D"; mkdir -p "$D"
  OBJS=""
  for f in port/tools/rootmotion_v25/test_rootmotion.c src/game/model.c src/game/math_floor.c port/src/port_animext.c \
           "$SRC"/port_anim_death_*.c "$SRC"/port_anim_guard_*.c; do
    o="$D/$(basename "$f" .c).o"; cc $FLAGS $CF -c "$f" -o "$o"; OBJS="$OBJS $o"
  done
  : > "$D/stubs.c"
  cc $FLAGS -m32 -rdynamic -no-pie $OBJS "$D/stubs.c" -Wl,--gc-sections -lm -ldl -o "$D/t" 2> "$D/link.log" || true
  grep -o "undefined reference to \`[^']*'" "$D/link.log" | sed "s/.*\`//; s/'$//" | sort -u > "$D/undef.txt" || true
  python3 - "$D/undef.txt" "$D/stubs.c" <<'PY'
import sys
names = open(sys.argv[1]).read().split()
with open(sys.argv[2], 'w') as o:
    o.write('#include <stdio.h>\n#include <stdlib.h>\n')
    for x in names:
        if x.startswith(('g_', 'ptr_', 'D_80', 'dword_', 'array_', 'list_', 'unk', 'animation_')) or x.endswith(('_header', '_entries', '_details', '_table')):
            o.write('char %s[4096] __attribute__((aligned(16)));\n' % x)
        else:
            o.write('void %s(void){fprintf(stderr,"STUB %s called\\n");abort();}\n' % (x, x))
PY
  cc $FLAGS -m32 -c "$D/stubs.c" -o "$D/stubs.o"
  cc $FLAGS -m32 -rdynamic -no-pie $OBJS "$D/stubs.o" -Wl,--gc-sections -lm -ldl -o "$D/t"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$D/t" > "$LOG" 2>&1 || true
  if grep -E "STUB|runtime error|AddressSanitizer" "$LOG"; then echo "FAIL: error lines in $LOG"; exit 1; fi
  grep -q "rootmotion_v25 harness" "$LOG" || { tail -20 "$LOG"; echo "FAIL: $LOG incomplete"; exit 1; }
}

for MODE in O0 O2 san; do
  echo "== $MODE"
  build_run "$MODE" port/src "$OUT/rootmotion_$MODE.log"
done
cmp "$OUT/rootmotion_O0.log" "$OUT/rootmotion_O2.log" || { echo "FAIL: O0 and O2 logs differ"; exit 1; }
cmp "$OUT/rootmotion_O0.log" "$OUT/rootmotion_san.log" || { echo "FAIL: O0 and ASan logs differ"; exit 1; }
echo "O0, O2 and ASan logs identical"
python3 port/tools/rootmotion_v25/check.py "$OUT/rootmotion_O0.log" port/src | tee "$OUT/check.log"
grep -q "^PASS rootmotion_v25" "$OUT/check.log" || { echo "FAIL: check.py"; exit 1; }

echo "== repro: the anims of $BASE (before v25) must fail"
R="$OUT/base_anims"; rm -rf "$R"; mkdir -p "$R"
for f in $(git ls-tree --name-only "$BASE" port/src/ | grep -E 'port_anim_(death|guard)_'); do git show "$BASE:$f" > "$R/$(basename "$f")"; done
build_run O0 "$R" "$OUT/rootmotion_base.log"
python3 port/tools/rootmotion_v25/check.py --expect-fail "$OUT/rootmotion_base.log" "$R" | tee "$OUT/repro_check.log"
grep -q "^PASS repro" "$OUT/repro_check.log" || { echo "FAIL: the old anims were not caught"; exit 1; }
echo "rootmotion_v25 test.sh PASS"
