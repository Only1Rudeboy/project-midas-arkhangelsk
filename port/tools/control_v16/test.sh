#!/bin/sh
# control_v16 "the air runs out": offline real-ROM harness (O0 / O2 / ASan+UBSan)
# + static hook checks. NOT the game. Usage: test.sh ROM.z64 [OUT]
# ROM inputs are extracted by the control_v14 extractor (same files).
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v16_audit}"
mkdir -p "$OUT"
python3 port/tools/control_v14/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
# --- static: the hooks sit where they must
python3 - <<'PY'
import re
s = open('src/game/chraction.c').read()
i = s.index('s32 spawnflags)\n{'); body = s[i:i+1200]
assert body.index('portControl16BlockSpawn') < body.index('chrGetNumFree'), 'spawn hook before the first slot touch'
i = s.index('void chrlvTickGoPos(ChrRecord *self)\n{'); body = s[i:i+2500]
assert '!portControl16Driven(self)' in body, 'v16 run exempt from the 10-guards throttle'
s = open('src/game/chrai.c').read()
i = s.index('void                   ai(PropDefHeaderRecord *Entityp'); body = s[i:i+4000]
assert body.index('ChrEntityp->ailist') < body.index('portControl16AiHold') < body.index('if (AiListp) // continue'), 'AI hold after the list load, before the interpreter'
s = open('src/game/lv.c').read()
assert s.index('portControlTick(); }') < s.index('portControl16Tick(); }'), 'v16 tick after the v14 tick (air state of this tick)'
s = open('port/src/port_console.c').read()
assert 'conStrEqI(cmd, "control_luft")' in s and 'control_luft          007' in s, 'console command + help line'
de = open('port/src/port_lang_de.c', encoding='latin-1').read()
m = re.search(r'/\* 46 \*/ "(Natalya: [^"]*)"', de); assert m, 'DE Larec.46'
t = m.group(1).encode('latin-1').decode('unicode_escape')
assert len(t.encode('latin-1')) <= 150 and t.endswith('\n'), 'DE line fits the top text buffer'
cp = open('port/src/port_controlpatch.c').read()
m = re.search(r'slot==CP_NAT_AIR_TEXT\) return "([^"]*)"', cp); assert m, 'EN Larec.46'
e = m.group(1).encode().decode('unicode_escape'); assert len(e) <= 150 and e.startswith('Natalya: ')
en = open('assets/obseg/text/LarecE.c').read().split('{', 1)[1].split('};')[0]
items = [x.strip() for x in re.split(r',\n', en) if x.strip()]
assert items[46] == '0', 'Larec.46 is empty in the ROM text (EN)'
m = re.search(r'/\* 47 \*/ "(Boris: [^"]*)"', de); assert m, 'DE Larec.47'
t = m.group(1).encode('latin-1').decode('unicode_escape')
assert len(t.encode('latin-1')) <= 150 and t.endswith('\n') and 'Luft wird d\xfcnn hier' in t and 'nichts wie weg!' in t, 'DE Boris line'
m = re.search(r'slot==CP_BORIS_AIR_TEXT\) return "([^"]*)"', cp); assert m, 'EN Larec.47'
assert len(m.group(1)) <= 150 and m.group(1).startswith('Boris: ')
assert items[47] == '0', 'Larec.47 is empty in the ROM text (EN)'
o = open('src/game/objective_status.c').read()
i = o.index('OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum)'); body = o[i:i+1500]
assert body.index('portControl16ObjectivesFailed()') < body.index('portControlObjectiveStatus(objectiveNum'), 'objective hook first'
c = open('src/game/chr.c').read()
assert '{ PTR_ANIM_death_neck, 0, -1.0, 0.5, 0, 87.0, 203.0 }' in c, 'stock death_neck StruckAnim = the v16 constants'
print('static hook/text checks PASS')
PY
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
SRCS="port/tools/control_v16/test_air.c port/src/port_control16.c src/game/padhalllv.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c src/game/line_tri_intersect.c port/src/romfile_stan.c port/src/romfile_setup.c"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  D="$OUT/$MODE"; mkdir -p "$D"
  # the real chraction.c (run action helpers, chrIsNotDeadOrShot, route finder); the test's stand-ins override
# chrGoToPad / chrStopFiring / chrlvStanRoomRelated (rendered rooms) / chrlvSetGoposSegDistTotal (model turn)
  cc $FLAGS $CF -c src/game/chraction.c -o "$D/chraction.o"
  objcopy --weaken-symbol=chrGoToPad --weaken-symbol=chrStopFiring --weaken-symbol=chrlvStanRoomRelated --weaken-symbol=chrlvSetGoposSegDistTotal "$D/chraction.o"
  OBJS=""
  for f in $SRCS; do o="$D/$(basename "$f" .c).o"; cc $FLAGS $CF -c "$f" -o "$o"; OBJS="$OBJS $o"; done
  # everything else the linker asks for: abort stubs (functions) / zero blocks (data)
  : > "$D/stubs.c"
  cc $FLAGS -m32 $OBJS "$D/chraction.o" "$D/stubs.c" -Wl,--gc-sections -lm -o "$D/t" 2> "$D/link.log" || true
  grep -o "undefined reference to \`[^']*'" "$D/link.log" | sed "s/.*\`//; s/'$//" | sort -u > "$D/undef.txt" || true
  python3 - "$D/undef.txt" "$D/stubs.c" <<'PY'
import sys
names = open(sys.argv[1]).read().split()
with open(sys.argv[2], 'w') as o:
    o.write('#include <stdio.h>\n#include <stdlib.h>\n')
    for x in names:
        if x.startswith(('g_', 'ptr_', 'D_80', 'dword_', 'array_', 'list_', 'unk')) or x.endswith(('_header', '_entries', '_details', '_table')):
            o.write('char %s[4096] __attribute__((aligned(16)));\n' % x)
        else:
            o.write('void %s(void){fprintf(stderr,"STUB %s called\\n");abort();}\n' % (x, x))
PY
  cc $FLAGS -m32 -c "$D/stubs.c" -o "$D/stubs.o"
  cc $FLAGS -m32 $OBJS "$D/chraction.o" "$D/stubs.o" -Wl,--gc-sections -lm -o "$D/t"
  echo "== $MODE ($(wc -l < "$D/undef.txt") stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$D/t" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/UsetupcontrolZ.bin" > "$OUT/control_v16_$MODE.log" 2>&1 || { tail -40 "$OUT/control_v16_$MODE.log"; echo "FAIL: $MODE"; exit 1; }
  if grep -E "^FAIL|STUB|runtime error|AddressSanitizer" "$OUT/control_v16_$MODE.log"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c '^PASS' "$OUT/control_v16_$MODE.log" | sed 's/^/PASS lines: /'
  tail -1 "$OUT/control_v16_$MODE.log"
done
cmp "$OUT/control_v16_O0.log" "$OUT/control_v16_O2.log" || { echo "FAIL: O0 and O2 logs differ"; exit 1; }
echo "O0 and O2 logs identical"
echo "control_v16 test.sh PASS"
