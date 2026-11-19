"""Arkhangelsk v0.2 placement (walkthrough, ground level, variant N). Host = Dam (stock, levelscale 0.23364); all numbers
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
AX, AZ = 0.0, 250.0
DAM_YMIN = -8455.0
F_YMAX, F_YMIN = 1042.0, -1266.0
PT0 = -7465.0; SLAB0 = 8.0
L1 = fa * (1042.0 - 272.0)                         # shaft 1 = stock vent length (auth)
FY = PT0 - SLAB0 - L1 - fa * F_YMAX                 # vent cap 1042 -> PT - SLAB - L1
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
# ---- the platform at the dam foot (axis A)
PT = -7465.0                                        # top (= the dam foot / pit rim)
PH = 70.0                                           # half size of the slab
PAR_H, PAR_T = 25.0, 4.0                            # parapet height / thickness
SLAB = 8.0                                          # slab thickness at the hole
PBOT = -7660.0                                      # pedestal sides go this deep (pool floor in the footprint >= -7650.6, Facility <= -7671.9 outside the vent)
# the laser plate = Train's floor hatch (UsetuptraZ door 371, pad3d 167: x -2263..-2249, z -15..-2, top y 28) at
# Train -> host scale 1.5556 (Train levelscale 0.1502), centred on the shaft; its 20 bolts (pad3d 129..152) come along
TRA_S = SD / 0.150194
TRA_C = (-2256.0, 28.0, -8.5)
HOLE_X, HOLE_Z = 7.0 * TRA_S, 6.5 * TRA_S           # half sizes of the hole (= the hatch)
CAPY = TF((0, F_CAP[4], 0))[1]                      # shaft 1 bottom (host y of the vent cap)
S1 = [TF((F_CAP[0], 0, F_CAP[2])), TF((F_CAP[1], 0, F_CAP[3]))]
S1X0, S1X1, S1Z0, S1Z1 = S1[0][0], S1[1][0], S1[0][2], S1[1][2]
# ---- room ids (combined): Dam 1..136, Facility 137..213, Runway 214..230, generated 231..
D_ROOMS, F_ROOMS, R_ROOMS = 136, 77, 17
F_BASE, R_BASE = D_ROOMS, D_ROOMS + F_ROOMS
R_PLAT, R_SHAFT1, R_F70CAP, R_ROCK = 231, 232, 233, 234
MAXROOM = 234
def froom(r): return F_BASE + r
def rroom(r): return R_BASE + r
L = lambda v: v / SD
if __name__ == '__main__':
    print('fa %.6f fr %.6f FY %.3f' % (fa, fr, FY))
    print('platform top', PT, 'shaft1 x %.1f..%.1f z %.1f..%.1f bottom %.2f (len %.2f auth = %.0f live)' % (S1X0, S1X1, S1Z0, S1Z1, CAPY, PT - SLAB - CAPY, L(PT - SLAB - CAPY)))
    print('door', (round(DX, 2), round(DY, 2), round(DZ, 2)), 'F door', [round(c, 2) for c in TF(F_O)], 'R hole', [round(c, 2) for c in TR(R_O)])
    print('Runway pad 53', [round(c, 1) for c in TR((654, -41, -485))], 'aircraft pad3d 2', [round(c, 1) for c in TR((935, -35, -1881))])
