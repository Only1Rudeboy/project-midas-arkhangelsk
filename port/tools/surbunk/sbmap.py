"""surbunk native: the one map of the combined level (Surface-authored space, Surface levelscale).
Surface rooms keep their ids; Bunker rooms are moved rigidly (live size 1:1, turned 180 deg) and get new ids;
generated rooms (G1 shaft reducer, C connector) follow. All numbers here are the single source for the
generator, the checks and the C constants header."""
LS_S, LS_B = 0.45445713, 0.53931433
S = LS_S / LS_B                 # 0.842657: Bunker authored -> Surface authored with identical live size
# anchor: Bunker shaft room 28 origin (-748, *, 1250) -> Surface shaft room 33 origin (3100, *, -2479);
# Bunker y 590 (shaft cap rim) -> Y_LEDGE (the ledge of G1 under Surface room 33's bottom at -391)
B_AX, B_AZ, B_AY = -748.0, 1250.0, 590.0
S_AX, S_AZ = 3100.0, -2479.0
S33_BOTTOM = -391.0
Y_LEDGE = -451.0
def T(p):
    """Bunker authored point -> Surface authored point (float). R180 about y = proper rotation."""
    x, y, z = p
    return (S_AX - S * (x - B_AX), Y_LEDGE + S * (y - B_AY), S_AZ - S * (z - B_AZ))
def Tdir(v):
    x, y, z = v
    return (-x, y, -z)
import math
def rnd(c): return int(math.floor(c + 0.5))   # C: floor(x + 0.5) in double (no banker's rounding)
def Ti(p):
    return tuple(rnd(c) for c in T(p))
S_DROP = {34, 35}               # lower Surface shaft (fake bottom doors, pit) -> replaced by G1 + Bunker 28/29/25
B_DROP = {1, 2, 3, 4, 30}       # Bunker entrance tunnel (== Surface 36-39) and outside (== Surface 15/22)
S_ROOMS = list(range(1, 40))    # Surface 1..39 (stock ids; 34/35 become unused slots)
B_KEEP = [r for r in range(1, 31) if r not in B_DROP]
B_BASE = 40                     # Bunker room r -> B_BASE + index in B_KEEP
BMAP = {r: B_BASE + i for i, r in enumerate(B_KEEP)}
G_BASE = B_BASE + len(B_KEEP)   # generated rooms from here
# generated rooms: G1 (shaft ledge) and CW (connector west corner) reuse the freed Surface slots 34/35
R_G1, R_CW, R_CE, R_R1, R_R2 = 34, 35, G_BASE, G_BASE + 1, G_BASE + 2
MAXROOM = R_R2
# portal-only Bunker room remap: Bunker 1 (dropped tunnel) is where CE now sits (Bunker portal 4 = CE - B6)
BPORTAL_ROOM = dict(BMAP); BPORTAL_ROOM[1] = R_CE
ROOM_LIMIT = 139                # firststaninroom[139]; ids + end record must stay below
def room_of(lv, r):
    if lv == 'S': return None if r in S_DROP else r
    return BMAP.get(r)
