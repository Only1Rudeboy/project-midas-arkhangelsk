#!/bin/sh
# flood_v26: the Caverns flood on the designer's data, offline on the real level
# (no game, no SDL). Successor of flood_v20/test.sh.
# Usage: test.sh <stock z64 ROM> <outdir>
# Static hook checks, then test_flood26.c (O0 / O2 / ASan+UBSan) against the
# real bg.c, stan.c, padhalllv.c, chraction.c (run action helpers), the
# production ROM converters and every Caverns room (rooms_cave.pack).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:?Supply an output directory}"
mkdir -p "$OUT"
# --- static: the hooks sit where they must, v20's hooks are all moved to v26
python3 - <<'PY'
import re
def has(path, *needles):
    s = open(path, encoding='latin-1').read()
    for n in needles: assert n in s, '%s: %s' % (path, n)
    return s
s = has('src/game/bg.c', 'portFlood26RoomWater(gdl', 'portFlood26LevelBegin(levelid', 'portFlood26RoomVtx(roomnum', 'portFlood26RoomGdl(roomnum')
assert s.index('portControlLevelBegin(levelid') < s.index('portFlood26LevelBegin(levelid') < s.index('setLevelScale(levelinfotable'), 'S1 stan after the stock load, before the scale'
i = s.index('portTrainRoomVtx(roomnum'); assert i < s.index('portFlood26RoomVtx(roomnum') < s.index('room->vertices = (Vtx *)dst;', i), 'S1 vertices with the room vertices'
i = s.index('portTrainRoomGdl(roomnum'); assert i < s.index('portFlood26RoomGdl(roomnum') < s.index('portGen19RoomGdl(roomnum'), 'S1 DL with the train DL hook'
s = has('src/game/bondview2.c', 'portFlood26Floor(g_CurrentPlayer->stanHeight)', 'portFlood26Drag();', 'portFlood26Gate();', 'portFlood26ScreenTint(gdl)')
i = s.index('portFlood26Drag();'); assert s.index('g_CurrentPlayer->field_7C = new_field_7c;') < i < s.index('if (g_CurrentPlayer->field_7C < -13.333333f)'), 'drag between the fall step and the landing check'
assert s.index('portFlood26Gate();') < s.index('bondviewUpdatePlayerY(use_stanHeight, sp390);'), 'gate before the height update'
has('src/game/prop.c', 'portFlood26Setup();'); has('src/game/lv.c', 'portFlood26Tick();')
s = has('src/game/chr.c', 'ground = portFlood26ChrGround(chr, groundpos->x, groundpos->z, ground);')
assert s.index('ground = stanGetPositionYValue(chr->prop->stan, groundpos->x, groundpos->z);') < s.index('portFlood26ChrGround(chr') < s.index('chr->ground = ground;'), 'chr ground hook before the store'
s = has('src/game/chrai.c', 'portControl16AiHold(ChrEntityp) || portFlood26AiHold(ChrEntityp)', 'portFlood26DoorCloseVeto((ObjectRecord *) obj)')
i = s.index('                case AI_DoorClose:'); assert i < s.index('portFlood26DoorCloseVeto((ObjectRecord *) obj)', i) < s.index('doorActivate(obj, DOORSTATE_CLOSING);', i) < s.index('                case AI_IFDoorStateEqual:', i), 'v27.5: the door-close veto inside AI_DoorClose, before the close'
has('src/game/chraction.c', '!portControl16Driven(self) && !portFlood26Driven(self)')
has('port/src/port_console.c', 'portFlood26ConCmd(arg1, arg2)')
for f in ['src/game/bg.c', 'src/game/bondview2.c', 'src/game/prop.c', 'src/game/lv.c', 'port/src/port_console.c']:
    assert not re.search(r'portFlood20\w+\(', open(f, encoding='latin-1').read()), '%s still calls flood_v20' % f
d = open('port/src/port_flood26_data.h').read()
import hashlib
sha = hashlib.sha256(open('port/tools/designer_flood/data/flut_daten.json', 'rb').read()).hexdigest()
assert sha in d, 'port_flood26_data.h is generated from the current flut_daten.json'
print('static hook checks PASS')
PY
python3 port/tools/sight_v17/extract_levels.py "${1:?Supply stock ROM path}" "$OUT" cave:cave > "$OUT/rom_inputs.log"
python3 port/tools/flood_v26/measure_water.py "$OUT/f26_meas.h" > "$OUT/f26_meas.log" || { echo "FAIL: measure the stored water anims"; exit 1; }
CF="-m32 -ffloat-store -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -I$OUT"
SRC="port/tools/flood_v26/test_flood26.c src/game/bg.c src/game/matrixmath.c src/game/line_tri_intersect.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/padhalllv.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c port/src/port_anim_guard_wade.c port/src/port_anim_guard_swim_surface.c port/src/port_anim_guard_climb_out.c port/src/port_anim_guard_swim_struggle.c port/src/port_anim_guard_death_drown.c"
WEAK="chrStopFiring chrlvStanRoomRelated chrlvSetGoposSegDistTotal chrGoToPad chrAdjustPosForSpawn"
LD="-Wl,--gc-sections -lm"
scale=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$4); print $4}')
vis=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$5); print $5}')
for MODE in ${MODES:-O0 O2 san}; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  D="$OUT/$MODE"; mkdir -p "$D"
  cc $FLAGS $CF -c src/game/chraction.c -o "$D/chraction.o" 2> "$D/chraction.log" || { grep error "$D/chraction.log" | head; echo "FAIL: compile chraction.c"; exit 1; }
  W=""; for s in $WEAK; do W="$W --weaken-symbol=$s"; done
  objcopy $W "$D/chraction.o"
  OBJS=""
  for f in $SRC; do o="$D/$(basename "$f" .c).o"; cc $FLAGS $CF -c "$f" -o "$o" 2>> "$D/compile.log" || { grep -E "error" "$D/compile.log" | head -20; echo "FAIL: compile $f"; exit 1; }; OBJS="$OBJS $o"; done
  : > "$D/stubs.c"
  cc $FLAGS -m32 $OBJS "$D/chraction.o" "$D/stubs.c" $LD -o "$D/t" 2> "$D/link.log" || true
  grep -o "undefined reference to \`[^']*'" "$D/link.log" | sed "s/.*\`//; s/'$//" | sort -u > "$D/undef.txt" || true
  python3 - "$D/undef.txt" "$D/stubs.c" <<'PY'
import sys
names = open(sys.argv[1]).read().split()
with open(sys.argv[2], 'w') as o:
    o.write('#include <stdio.h>\n#include <stdlib.h>\n')
    for x in names:
        if x.startswith(('g_', 'ptr_', 'D_80', 'dword_', 'array_', 'list_', 'unk', 'ai_', 'glist')) or x.endswith(('_header', '_entries', '_details', '_table')):
            o.write('char %s[4096] __attribute__((aligned(16)));\n' % x)
        else:
            o.write('void %s(void){fprintf(stderr,"STUB %s called\\n");abort();}\n' % (x, x))
PY
  cc $FLAGS -m32 -c "$D/stubs.c" -o "$D/stubs.o"
  cc $FLAGS -m32 $OBJS "$D/chraction.o" "$D/stubs.o" $LD -o "$D/t" 2> "$D/link.log" || { grep -E "error|undefined|multiple" "$D/link.log" | head -20; echo "FAIL: build $MODE"; exit 1; }
  echo "== $MODE ($(grep -c abort "$D/stubs.c") abort stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$D/t" "$OUT/Tbg_cave_all_p_stanZ.bin" "$OUT/bg_cave_all_p.bin" "$OUT/UsetupcaveZ.bin" "$OUT/rooms_cave.pack" \
      "$scale" "UsetupcaveZ" "Tbg_cave_all_p_stanZ" "bg/bg_cave_all_p.seg" "$vis" > "$OUT/f26_$MODE.log" 2>&1 || { tail -30 "$OUT/f26_$MODE.log"; echo "FAIL: run $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|STUB" "$OUT/f26_$MODE.log"; then echo "FAIL: error lines in $MODE"; exit 1; fi
  grep -c "^PASS" "$OUT/f26_$MODE.log" | sed "s/^/[$MODE] PASS lines: /"
done
cmp -s "$OUT/f26_O0.log" "$OUT/f26_O2.log" || { diff "$OUT/f26_O0.log" "$OUT/f26_O2.log" | head; echo "FAIL: O0/O2 differ"; exit 1; }
cmp -s "$OUT/f26_O0.log" "$OUT/f26_san.log" || { diff "$OUT/f26_O0.log" "$OUT/f26_san.log" | head; echo "FAIL: O0/ASan differ"; exit 1; }
grep -E "^(PASS|NOTE)" "$OUT/f26_O0.log"
echo "O0, O2 and ASan logs identical"
echo "flood_v26 test.sh PASS"
