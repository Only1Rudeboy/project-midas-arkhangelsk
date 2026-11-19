# control_v7 tooling

Replaces the v1–v6 rooms 93/94 with one room 93 north of room 85 (see CHANGELOG_control_v7.md).

- `generate.py` — builds `port/src/port_controlpatch_geo.h` (room 85 + 93 vertex/DL
  streams, room-93 stan tiles, portal, pads, teleport spots) from the audited stock
  room-85 streams in this directory; writes `geometry.json`. Deterministic.
- `test.sh ROM [OUT]` — offline only: real ROM stan/BG/setup converters, real
  `stanFindTileBelowPos`/walker/pad binder, Control scale 0.49886572; 141-portal
  fixture, real ROM BG (141) + real setup, 148-portal fixture, fail-closed cases,
  teleport, Train inertness; -O0, -O2, ASan/UBSan. Also checks the header is reproducible.
- `audit.py live_stan.txt OUT` — clearance check and top-down overview PNG from the
  live stan dumped by the test (`CP7_DUMP=... control_v7_O2 ...`).
- `package.py BUILD OUT` — package a committed Windows Release build (never installs).
- `install.ps1` — installer template; requires the control_v6 EXE as baseline.

The control_v2..v6 tools describe the old rooms 93/94 and must not be used with
this source (control_v2/generate.py would overwrite the v7 header).
Never run the game or install without a separate approved install step.
