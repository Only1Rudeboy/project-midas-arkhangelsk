#!/bin/sh
# crashkeep_v21_1: the v21.1 crash-log keeping of port/src/main.c, offline on
# Linux. The Windows-only block (crash.log tee, kept crash files, run-log tail)
# is cut out of main.c verbatim and built against tiny shims for
# GetLocalTime/_mkdir, so the real code runs (ASan build: gcc 14 reports a
# bogus -Wformat-overflow on the vfprintf it cannot see through). Usage: test.sh [outdir]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/crashkeep_v21_1}"
rm -rf "$OUT"; mkdir -p "$OUT"
python3 - port/src/main.c "$OUT/keep_block.c" <<'PY'
import sys
s = open(sys.argv[1]).read()
a = s.index("const char *portLogPath(const char *name);\nconst char *portRootPath")
b = s.index("/* Name the module that owns an address")
open(sys.argv[2], "w").write(s[a:b])
PY
for MODE in O0 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wno-format-overflow" ;; *) FLAGS="-O0" ;; esac
  cc $FLAGS -std=gnu11 -Wall -Wextra -Wno-unused-function -I"$OUT" port/tools/crashkeep_v21_1/test_keep.c -o "$OUT/keep_$MODE" 2> "$OUT/cc_$MODE.log" || { cat "$OUT/cc_$MODE.log"; echo "FAIL: build $MODE"; exit 1; }
  if grep -q "keep_block.c.*warning" "$OUT/cc_$MODE.log"; then cat "$OUT/cc_$MODE.log"; echo "FAIL: warnings in main.c block"; exit 1; fi
  R="$OUT/root_$MODE/"; mkdir -p "$R"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/keep_$MODE" "$R" > "$OUT/keep_$MODE.log" 2>&1 || { cat "$OUT/keep_$MODE.log"; echo "FAIL: run $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|AddressSanitizer" "$OUT/keep_$MODE.log"; then echo "FAIL: $MODE"; exit 1; fi
  tail -1 "$OUT/keep_$MODE.log"
done
echo "crashkeep_v21_1 test.sh PASS"
