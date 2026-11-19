#!/bin/bash
# Headless screenshot regression test (CTest).
#   run_scene.sh <exe> <rom> <refdir> <scene> <frames> [VAR=val | ini:key=val ...]
# Runs the dev build (MIDAS_DEV_HARNESS=ON: GE_FRAMES/GE_SHOT/GE_STAGE/GE_MENU)
# under xvfb at 1280x720 with a fixed midas.ini, grabs the last frame and
# compares it to <refdir>/<scene>.png (compare.py: PSNR + mean-diff gates).
# Reference images are rendered from the ROM, so they live OUTSIDE the repo
# (GE_TEST_REFDIR, default <build>/imagediff_ref) and are never committed.
# GE_TEST_BLESS=1 writes/refreshes the reference instead of comparing.
# Exit 77 = skipped (no ROM, no xvfb-run, no reference yet).
set -u
EXE=$1; ROM=$2; REF=$3; SCENE=$4; FR=$5; shift 5
HERE=$(cd "$(dirname "$0")" && pwd)
[ -f "$ROM" ] || { echo "skip: ROM $ROM not found"; exit 77; }
command -v xvfb-run >/dev/null || { echo "skip: xvfb-run missing"; exit 77; }
python3 -c "import PIL, numpy" 2>/dev/null || { echo "skip: python3 PIL/numpy missing"; exit 77; }
if [ "${GE_TEST_BLESS:-0}" != 1 ] && [ ! -f "$REF/$SCENE.png" ]; then
    echo "skip: no reference $REF/$SCENE.png (run once with GE_TEST_BLESS=1)"; exit 77
fi
B=$(dirname "$EXE")
W=$(mktemp -d /tmp/ge_imgdiff_${SCENE}_XXXX)
trap '[ "${GE_TEST_KEEP:-0}" = 1 ] || rm -rf "$W"' EXIT
mkdir -p "$W/Data/Saves" "$W/Data/Devices"
cp "$EXE" "$W/ProjectMidas"
for f in gamecontrollerdb.txt gamecontrollerdefault.txt; do [ -f "$B/$f" ] && cp "$B/$f" "$W/"; done
[ -f "$B/Data/shaders_base.txt" ] && cp "$B/Data/shaders_base.txt" "$W/Data/"
[ -f "$B/Data/Saves/eeprom.bin" ] && cp "$B/Data/Saves/eeprom.bin" "$W/Data/Saves/"
[ -d "$B/Data/Devices" ] && cp "$B"/Data/Devices/* "$W/Data/Devices/" 2>/dev/null
# optional asset overlay (HD fonts/textures/models) - GE_TEST_EXTRA, ROM-derived, outside the repo
[ -n "${GE_TEST_EXTRA:-}" ] && [ -d "$GE_TEST_EXTRA" ] && cp -r "$GE_TEST_EXTRA"/. "$W/"
cp "$HERE/test.ini" "$W/midas.ini"
ENVS=()
for a in "$@"; do
    case "$a" in
        ini:*) echo "${a#ini:}" >> "$W/midas.ini" ;;   # extra [display] key
        *) ENVS+=("$a") ;;
    esac
done
cd "$W"
env GE_NOINISAVE=1 GE_NOINPUT=1 GE_FIXEDTICK=1 GE_SEED=1 GE_FRAMES="$((FR + 40))" GE_SHOT="$FR" "${ENVS[@]}" \
    timeout 600 xvfb-run -a -s "-screen 0 1280x720x24" ./ProjectMidas "$ROM" > log.txt 2>&1
SHOT=$(ls shot_*.bmp 2>/dev/null | sort | tail -1)
[ -n "$SHOT" ] || { echo "FAIL: no screenshot"; tail -30 log.txt; exit 1; }
if grep -q "ASSERT\|SIGSEGV\|crash" log.txt; then echo "FAIL: crash/assert in log"; grep -m5 "ASSERT\|SIGSEGV\|crash" log.txt; exit 1; fi
if [ "${GE_TEST_BLESS:-0}" = 1 ]; then
    mkdir -p "$REF"; python3 "$HERE/compare.py" --bless "$SHOT" "$REF/$SCENE.png"; exit $?
fi
python3 "$HERE/compare.py" "$SHOT" "$REF/$SCENE.png" --diff "$REF/${SCENE}_last_diff.png"
