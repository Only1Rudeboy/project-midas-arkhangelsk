#!/bin/sh
# control_gen19 offline tests (no game start, nothing installed):
#  1. regenerate the header   2. geometry / clearance / crane / sound checks
#  3. runtime core vs motion.py + fail-closed paths + snapshot bytes   4. compile check of port_gen19.c
#  v18: 5. crane (content find, motion envelope, snapshot)   6. room 93 hum constants
set -e
cd "$(dirname "$0")"
python3 generate.py
python3 -u checks.py
python3 -u test_gen19.py
./compile_check.sh
python3 -u test_crane.py
python3 -u check_hum93.py
