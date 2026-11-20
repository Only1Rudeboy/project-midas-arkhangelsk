"""Arkhangelsk v0.2.1 placement (v0.2 + Rudi 19.11.: the jump ends on the STOCK dam-face ledge, Dam room 59, whose
steel plate becomes the laser plate; Facility + Runway moved rigidly by (0, +1210, -535.5) so the vent sits under it).
v0.2 (walkthrough, ground level, variant N). Host = Dam (stock, levelscale 0.23364); all numbers
host-authored ("auth") = Dam units, live = auth / 0.23364. Plan: /workspace/ge/ark/V02_LAYOUT_PLAN.md (B-sections).
  A (shaft 1) = centre of Facility room 13's vent cap (x 72..200, z -1218..-1090, y 1042), straight under the laser plate
                in the platform at the dam foot; shaft 1 = the stock vent length (770 fac = 149.1 auth).
  Facility: fa, no rotation, directly under the platform (no layer gap).
  Runway: fr, no rotation, no mirror: its start-hut door hole (room 4 back wall x 674..692, y -41..-22, z -446) sits
          exactly in Facility's exit doorway (portal 66|69 x 9487..9744, y -577..-304, z -6234) = ONE door (57 / 58)."""
import math
SD, SF, SR = 0.23363999, 1.20648, 0.089571431
fa, fr = SD / SF, SD / SR
G = 20000.0 * SD                                    # layer gap (auth)
def rnd(v): return int(math.floor(v + 0.5))
# ---- Facility: vent cap centre -> axis A
F_CAP = (72.0, 200.0, -1218.0, -1090.0, 1042.0)    # x0 x1 z0 z1 y
FSX, FSZ = (F_CAP[0] + F_CAP[1]) / 2, (F_CAP[2] + F_CAP[3]) / 2
AX, AZ = 0.0, -285.5                               # v0.2.1: the stock ledge plate centre (room 59: x -10..10, z -294..-277)
DAM_YMIN = -8455.0
F_YMAX, F_YMIN = 1042.0, -1266.0
PT0 = -6255.0; SLAB0 = 8.0                         # v0.2.1: ledge top (stock); SLAB0 keeps v0.2's vent depth (shaft = stock vent length)
L1 = fa * (1042.0 - 272.0)                         # shaft 1 = stock vent length (auth)
FY_V028 = PT0 - SLAB0 - L1 - fa * F_YMAX            # v0.2.8: vent cap 1042 -> PT - SLAB - L1 (6.34 tiles: a cut tile at the top)
# v0.2.9 (Rudi): shaft 1 = exactly 6 texture-671 tiles (stock band 128 fac each), cap -> plate; Facility + Runway rise
# rigidly by DY_V029 (= the old 8.0 slab + 2 fac); the stock well's tile phase at the cap is a tile boundary
SHAFT_TILES = 6
BAND = fa * 128.0
FY = PT0 - SHAFT_TILES * BAND - fa * F_YMAX
DY_V029 = FY - FY_V028
import os as _os
SHAFT_BLUE = (165, 205, 213)                        # stock F13 well, lit band (texture 671 x this = the Facility blue)
SHAFT_GREEN = tuple(int(c) for c in (_os.environ.get('GE_ARK_SHAFT_GREEN') or '140,185,140').split(','))
def TF(p): return (AX + fa * (p[0] - FSX), FY + fa * p[1], AZ + fa * (p[2] - FSZ))
# ---- Runway: door hole bottom centre R_O == Facility doorway bottom centre F_O (no rotation)
F_O = (9615.5, -577.0, -6234.0)
R_O = (683.0, -41.0, -446.0)
DX, DY, DZ = AX + fa * (F_O[0] - FSX), FY + fa * F_O[1], AZ + fa * (F_O[2] - FSZ)
def TR(p): return (DX + fr * (p[0] - R_O[0]), DY + fr * (p[1] - R_O[1]), DZ + fr * (p[2] - R_O[2]))
F_BOT = FY + fa * F_YMIN
R_YMAX, R_YMIN = 360.0, -239.0
R_FLOOR = -41.0
F_DOOR_HW, F_DOOR_H = fa * (9744.0 - 9487.0) / 2, fa * (-304.0 - -577.0)   # 24.885 / 52.87
# ---- v0.2.1: the stock ledge in Dam room 59 (the bungee's end: stan ramp 64 -> 51 ends above it, pad 366 on it)
PT = -6255.0                                        # ledge top (stock tiles), = top of the steel plate
SLAB = 8.0                                          # (v0.2 compatibility: shaft 1 length is measured from PT - SLAB)
LEDGE = (-50.0, 50.0, -329.0, -242.0, -6420.0)      # stock ledge block x0 x1 z0 z1, underside y
HOLE_X, HOLE_Z = 10.0, 8.5                          # the stock plate / recess opening (half sizes, centred on A)
RECESS_Y = -6282.0                                  # stock recess floor (black, masked) = top of the new shaft room
LAND = (-25.0, -295.0)                              # landing spot = stock pad 366 (x, z)
# the laser plate = Train's floor hatch (UsetuptraZ door 371, pad3d 167: x -2263..-2249, z -15..-2, top y 28), uniform
# scale 20 / 14 so it spans the stock plate's 20 in x (13 -> 18.6 in z: 0.8 over the frame each side, lifted 0.5 so it
# never z-fights the ledge top); its 20 bolts (pad3d 129..152) come along
TRA_S = 20.0 / 14.0
# v0.2.8: the hole is opened to the F13 well section (24.79 square); the plate covers it with 0.8
# over each edge: per-axis scale of the Train hatch (14 x 13 in x / z), thickness keeps TRA_S
WELL = 128.0 * (SD / SF)
# v0.2.9 (Rudi): the plate fills the hole exactly (no 0.8 over the moss) so its top can lie coplanar with the ledge
TRA_SX, TRA_SY, TRA_SZ = WELL / 14.0, TRA_S, WELL / 13.0
TRA_C = (-2256.0, 28.0, -8.5)
HATCH_LIFT = 0.5
CAPY = TF((0, F_CAP[4], 0))[1]                      # shaft 1 bottom (host y of the vent cap)
S1 = [TF((F_CAP[0], 0, F_CAP[2])), TF((F_CAP[1], 0, F_CAP[3]))]
S1X0, S1X1, S1Z0, S1Z1 = S1[0][0], S1[1][0], S1[0][2], S1[1][2]
# ---- room ids (combined): Dam 1..136, Facility 137..213, Runway 214..230, generated 231..
D_ROOMS, F_ROOMS, R_ROOMS = 136, 77, 17
F_BASE, R_BASE = D_ROOMS, D_ROOMS + F_ROOMS
R_GEN0 = 231                                        # v0.2.1: no platform room any more
R_SHAFT1, R_F70CAP, R_ROCK = 231, 232, 233
MAXROOM = 233
def froom(r): return F_BASE + r
def rroom(r): return R_BASE + r
L = lambda v: v / SD
if __name__ == '__main__':
    print('fa %.6f fr %.6f FY %.3f' % (fa, fr, FY))
    print('platform top', PT, 'shaft1 x %.1f..%.1f z %.1f..%.1f bottom %.2f (len %.2f auth = %.0f live)' % (S1X0, S1X1, S1Z0, S1Z1, CAPY, PT - SLAB - CAPY, L(PT - SLAB - CAPY)))
    print('door', (round(DX, 2), round(DY, 2), round(DZ, 2)), 'F door', [round(c, 2) for c in TF(F_O)], 'R hole', [round(c, 2) for c in TR(R_O)])
    print('Runway pad 53', [round(c, 1) for c in TR((654, -41, -485))], 'aircraft pad3d 2', [round(c, 1) for c in TR((935, -35, -1881))])
