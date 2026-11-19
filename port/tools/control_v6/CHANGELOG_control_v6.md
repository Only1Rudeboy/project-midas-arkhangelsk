# Control v6 — restore collision scale after late stan reload

- Fix the instant Control load crash introduced when v5 first enabled the rooms.
- `stanLoadFile` resets `level_scale` to 1. The Control BG hook runs AFTER BG
  selected 0.49886572, while setup pad scaling still uses its reciprocal
  2.00454736. v5 therefore tested both stock and new pads in the wrong collision
  coordinate space. Pad 231 was outside room 93's bounds; stock autogun pad 44
  also lost its floor. The autogun had no spawned prop.
- Preserve/restore the existing scale around the extra stan reload. Do not change
  global stan loading semantics or Train.
- Check the scale product and all four guard floors with the real engine finder
  before exposing the new BG rooms/portals. On candidate floor rejection, restore
  the stock packed stan, room index and scale, leaving stock BG pointers intact.
- Diagnose every setup refusal, including pad number, position, scale and hinted
  room for all four guard and four door pad floor misses.
- Room IDs, geometry, guard/door identities, pad positions, AI, teleport landing
  spots, stock assets, ROM and INI are unchanged.

## Exact v5 crash decode

Audited executable SHA256:
`271d6863d3d5803b8cb1e50c71ed8cb36b558220e2039e2fae923ec34ba6fc7a`

PE image base is `0x10000000` (not `0x00400000`). Existing DWARF symbols resolve:

| Offset | Function / source |
|---|---|
| +0xddfc6 | setupAutogun, src/game/prop.c:916 |
| +0xe0a9a | proplvreset2, src/game/prop.c:2373 |
| +0xafb3f | lvlStageLoad, src/game/lv.c:944 |
| +0x12ba82 | bossMainloop, src/boss.c:529 |
| +0x12c44a | src/boss.c:320 (addr2line function unknown) |
| +0x20f6e6 | main, port/src/main.c:861 |

Faulting instruction: `subss 0x8(%edx),%xmm0`; EDX is `autogun->prop`,
loaded from `0x10(%ebx)` immediately before the fault. `prop->pos.x` read at
NULL+8 corresponds exactly to `xdiff = pad->pos.x - prop->pos.x`.

The crash is not evidence that all pad100xx warnings were new, nor that room
93's tiles were unindexed. ROM tests confirm those tiles are indexed and find
floors at the original spots once the collision scale is restored.

## Offline verification (no game launch)

`sh port/tools/control_v6/test.sh /path/to/stock.z64 /tmp/control_v6_audit`

- Production ROM stan converter: 2275 stock tiles, then 16 appended tiles;
  actual room indexes and real stanFindTileBelowPos, not a finder mock.
- Control scale 0.49886572 and authored pads scaled by its reciprocal.
- Reproduce v5 pad231 lookup failure and pad44 binding failure at scale 1.
- Restored scale: guard pads 231/232 -> room93; 233/234 -> room94; all four
  door boundpads 197..200 find floors; setup publishes all 305 records.
- Actual ROM BG + actual ROM setup (both production-converted), 141-portal
  path completes setup; fixture 141 and 148 paths pass.
- All 231 stock pads retain floor-availability and tile IDs; real stock binder
  resolves critical pads 44, 48, 229. No stock pad or boundpad records changed.
- Candidate missing-floor rollback and inconsistent incoming-scale rejection.
- New ROM suite at -O0 and -O2 plus AddressSanitizer/UBSan (-O1, leak checks
  disabled for retained process-lifetime images); historical v1..v5 fixture and
  real-BG regressions.

Windows i386 Release, GE_ROMDATA_FALLBACK=OFF. No game started, no PC copy or
installation performed. A live user test remains necessary after approved install.
