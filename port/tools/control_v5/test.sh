#!/bin/sh
# Rebuild/run all historical Control harnesses. Optional second argument: stock z64 ROM.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/control_v5_audit}"
mkdir -p "$OUT"
for v in 1 2 3; do
    sh "port/tools/control_v$v/test.sh" "$OUT/control_v${v}_test"
done
if [ "$#" -gt 1 ]; then
    python3 port/tools/control_v5/probe_rom.py "$2" "$OUT/bg_arec_all_p.bin"
    sh port/tools/control_v4/test.sh "$OUT/control_v4_test" "$OUT/bg_arec_all_p.bin"
else
    sh port/tools/control_v4/test.sh "$OUT/control_v4_test"
fi
