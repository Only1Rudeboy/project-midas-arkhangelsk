#!/bin/sh
# Animation converter + runtime-append skeleton: offline tests
# (Python + C at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_converter_audit}"
mkdir -p "$OUT"

echo "== Python round-trip (death_neck, death_forward_face_down, idle, walking)"
python3 port/tools/anim_converter/animfmt.py --root . roundtrip \
    death_neck death_forward_face_down idle walking | tee "$OUT/python_roundtrip.log"
grep -q 'round-trip PASS' "$OUT/python_roundtrip.log"

echo "== BASE channel (joint 0/1 share mtxA 0; the authored pelvis must be stored)"
python3 port/tools/anim_converter/test_base_channel.py | tee "$OUT/base_channel.log"
grep -q 'base channel PASS' "$OUT/base_channel.log"

echo "== stored C data: == generator per joint, foot mesh floor every frame, Y jump, end slide"
python3 port/tools/anim_converter/check_stored.py "$OUT/check_stored.json" | tee "$OUT/check_stored.log"
grep -q 'check_stored PASS' "$OUT/check_stored.log"

echo "== loop table: portAnimExtIsLoop == enum loop comments, each a stored cycle"
python3 port/tools/anim_converter/test_loop_table.py | tee "$OUT/loop_table.log"
grep -q '^OK: ' "$OUT/loop_table.log"

echo "== dump N64-endian segments for the C codec"
python3 port/tools/anim_converter/animfmt.py --root . dump-segments -o "$OUT"

# Codec tests use the host libc (do not put -Iinclude first: the repo's
# include/string.h would shadow libc and hide memset). The append-skeleton
# tests use the same include set as the other port/tools/<feature> harnesses.
CCF="-m32 -std=gnu11 -fno-strict-aliasing -fwrapv -funsigned-char -fno-omit-frame-pointer -Iport/tools/anim_converter"
GCF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -fno-omit-frame-pointer -fno-pie -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -Iport/tools/anim_converter -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC"

for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE -g" ;;
  esac
  D="$OUT/$MODE"
  mkdir -p "$D"
  echo "== $MODE"
  cc $FLAGS $CCF -c port/tools/anim_converter/animfmt.c -o "$D/animfmt.o"
  cc $FLAGS $CCF -c port/tools/anim_converter/test_codec.c -o "$D/test_codec.o"
  cc $FLAGS $CCF "$D/animfmt.o" "$D/test_codec.o" -o "$D/test_codec"
  cc $FLAGS $GCF -c port/src/port_animext.c -o "$D/port_animext.o"
  cc $FLAGS $GCF -c port/tools/anim_converter/b3_switch_test.c -o "$D/b3_switch_test.o"
  DEATH_OBJS=""
  for f in port/src/port_anim_death_*.c port/src/port_anim_guard_*.c port/src/port_anim_bond_b3_*.c port/src/port_anim_golden_s2.c port/src/port_anim_golden_s3.c port/src/port_anim_golden_stump_data.c port/src/port_anim_golden_s3_data.c \
           port/src/port_anim_bond_heli_*.c port/src/port_anim_natalya_heli_*.c \
           port/src/port_anim_alec_vent_climb.c port/src/port_anim_r65_*.c port/src/port_anim_p3_glass_jump.c; do
    bn=$(basename "$f" .c)
    cc $FLAGS $GCF -c "$f" -o "$D/$bn.o"
    DEATH_OBJS="$DEATH_OBJS $D/$bn.o"
  done
  cc $FLAGS $GCF -c port/tools/anim_converter/test_animext.c -o "$D/test_animext.o"
  cc $FLAGS $GCF -no-pie "$D/port_animext.o" "$D/b3_switch_test.o" $DEATH_OBJS "$D/test_animext.o" -lm -o "$D/test_animext"

  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$D/test_codec" "$OUT/animation_data.bin" "$OUT/animation_entries.bin" \
    > "$OUT/codec_$MODE.log" 2>&1 || { tail -40 "$OUT/codec_$MODE.log"; echo "FAIL: codec $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|AddressSanitizer" "$OUT/codec_$MODE.log"; then
    echo "FAIL: error lines in codec $MODE log"; exit 1
  fi
  grep -c '^PASS' "$OUT/codec_$MODE.log" | sed 's/^/codec PASS lines: /'
  tail -1 "$OUT/codec_$MODE.log"

  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$D/test_animext" > "$OUT/animext_$MODE.log" 2>&1 || { tail -40 "$OUT/animext_$MODE.log"; echo "FAIL: animext $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|AddressSanitizer" "$OUT/animext_$MODE.log"; then
    echo "FAIL: error lines in animext $MODE log"; exit 1
  fi
  grep -c '^PASS' "$OUT/animext_$MODE.log" | sed 's/^/animext PASS lines: /'
  tail -1 "$OUT/animext_$MODE.log"
done

cmp "$OUT/codec_O0.log" "$OUT/codec_O2.log" || { echo "FAIL: codec O0 and O2 logs differ"; exit 1; }
cmp "$OUT/animext_O0.log" "$OUT/animext_O2.log" || { echo "FAIL: animext O0 and O2 logs differ"; exit 1; }
echo "O0 and O2 logs identical"
echo "anim_converter test.sh PASS"
