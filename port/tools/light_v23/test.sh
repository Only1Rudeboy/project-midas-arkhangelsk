#!/bin/sh
# light_v23 "the room 93 lamp": offline harness (O0 / O2 / ASan+UBSan) + static
# hook checks. NOT the game. Usage: test.sh [OUT]
# Real port_controlpatch.c + stock lightfixture.c + stock glass2.c; room 93 as
# portControlRoomData serves it; origin = the generator's room 85 origin
# (control_v14 checks that against the ROM).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/light_v23_audit}"
mkdir -p "$OUT"
# --- static: hooks and tick order
python3 - <<'PY'
import re
cp = open('port/src/port_controlpatch.c').read()
i = cp.index('static void cpRuntimeTick(void) {'); body = cp[i:i+3000]
order = [body.index(x) for x in ('cpLightTick();', 'cpLampTick();', 'cpAnimApply();', 'cpLightApply();', 'cpGlowTick();')]
assert order == sorted(order), 'v23 tick order (light, lamp, anim, colours, glow)'
i = cp.index('void portControlBgHit('); body = cp[i:i+600]
assert 'check_if_imageID_is_light(texnum)) cpLampHit(pos,room)' in body, 'BG hit hook'
assert 'static s32 cpLampGate(void) { return cpIs007() && getPlayerCount()==1; }' in cp, '007 solo gate'
c = open('src/game/chrprop.c').read()
i = c.index('lightFixtureBreak(bghit.tricmd'); j = c.index('portControlBgHit(&visiblehitpos', i)
assert j - i < 2000, 'chrprop.c: stock light break, then portControlBgHit'
g = open('port/tools/control_v13/generate.py').read()
for k, v in (('LIGHT_BASE, LIGHT_GAIN, LIGHT_R', '0.94, 0.45, 650.0'),):
    assert '%s = %s' % (k, v) in g, 'generator bake constants changed: ' + k
for k, v in (('CP_LAMP_R', '650.0f'), ('CP_LAMP_GAIN', '0.45f'), ('CP_LAMP_BASE', '0.94f')):
    assert re.search(r'#define %s %s' % (k, re.escape(v)), cp), k + ' = generator'
i = cp.index('/* ------------------------------------ control_v23'); j = cp.index('static s32 cpVtxIs(', i)
assert 'fabsf(' not in cp[i:j] and 'lroundf(' not in cp[i:j], 'v23 block: no fabsf/lroundf (port lesson)'
print('static hook checks PASS')
PY
ORG=$(python3 -c "import re;s=open('port/tools/control_v13/generate.py').read();m=re.search(r'^ORIGIN = \((-?\d+), (-?\d+), (-?\d+)\)',s,re.M);print(*m.groups())")
echo "room 85/93 origin (generate.py): $ORG"
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
SRCS="port/tools/light_v23/test_light.c src/game/lightfixture.c src/game/glass2.c"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  D="$OUT/$MODE"; mkdir -p "$D"
  OBJS=""
  for f in $SRCS; do o="$D/$(basename "$f" .c).o"; cc $FLAGS $CF -c "$f" -o "$o" 2> "$o.warn" || { cat "$o.warn"; exit 1; }; OBJS="$OBJS $o"; done
  if grep -E "port_controlpatch.c.*warning|light_v23.*warning|glass2.c:(89[0-9]|9[0-9][0-9]).*warning|lightfixture.c:7[7-9][0-9].*warning" "$D"/*.warn; then echo "FAIL: warnings in v23 code"; exit 1; fi
  : > "$D/stubs.c"
  cc $FLAGS -m32 $OBJS "$D/stubs.c" -Wl,--gc-sections -lm -o "$D/t" 2> "$D/link.log" || true
  grep -o "undefined reference to \`[^']*'" "$D/link.log" | sed "s/.*\`//; s/'$//" | sort -u > "$D/undef.txt" || true
  python3 - "$D/undef.txt" "$D/stubs.c" <<'PY'
import sys
names = open(sys.argv[1]).read().split()
with open(sys.argv[2], 'w') as o:
    o.write('#include <stdio.h>\n#include <stdlib.h>\n')
    for x in names:
        if x.startswith(('g_', 'ptr_', 'D_80', 'dword_', 'array_', 'list_', 'unk', 's_')) or x.endswith(('_header', '_entries', '_details', '_table')):
            o.write('char %s[4096] __attribute__((aligned(16)));\n' % x)
        else:
            o.write('void %s(void){fprintf(stderr,"STUB %s called\\n");abort();}\n' % (x, x))
PY
  cc $FLAGS -m32 -c "$D/stubs.c" -o "$D/stubs.o"
  cc $FLAGS -m32 $OBJS "$D/stubs.o" -Wl,--gc-sections -lm -o "$D/t"
  echo "== $MODE ($(wc -l < "$D/undef.txt") stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$D/t" $ORG > "$OUT/light_v23_$MODE.log" 2> "$OUT/light_v23_$MODE.err" || { tail -20 "$OUT/light_v23_$MODE.log"; tail -20 "$OUT/light_v23_$MODE.err"; echo "FAIL: $MODE"; exit 1; }
  if grep -E "^FAIL|STUB|runtime error|AddressSanitizer" "$OUT/light_v23_$MODE.log" "$OUT/light_v23_$MODE.err"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c '^PASS' "$OUT/light_v23_$MODE.log" | sed 's/^/PASS lines: /'
  grep "^timing" "$OUT/light_v23_$MODE.err" || true
  tail -1 "$OUT/light_v23_$MODE.log"
done
cmp "$OUT/light_v23_O0.log" "$OUT/light_v23_O2.log" || { echo "FAIL: O0 and O2 logs differ"; exit 1; }
echo "O0 and O2 logs identical"
echo "light_v23 test.sh PASS"
