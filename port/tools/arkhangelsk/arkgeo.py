"""Arkhangelsk v0.1 placement (walkthrough build). Host = Dam (stock, levelscale 0.23364); all numbers host-authored
("auth") = Dam units, live = auth / 0.23364. Facility (fa, no rotation) and Runway (fr, 180 deg about axis B) are
moved into the host space with the transforms below - the C runtime (port_ark.c) uses the very same doubles and the
same rounding (floor(v + 0.5)); the combined stan's FNV proves both agree.

v0.1 axes (refined from STACK_PLAN.md so the openings line up with stock geometry):
  A (shaft 1) = centre of Facility room 13's vent cap (x 72..200, z -1218..-1090, y 1042): the cap is masked, the
                shaft runs straight up to the laser plate in the platform at the dam foot.
  B (shaft 2) = the lift head behind room 69's far wall (the left wall quad x 9359..9872 at z -6651 is masked, the
                head room continues 69's cross-section 99 x 99 auth), straight down to Runway room 1's ceiling panel
                (x 619..683, z -519..-476 at y 0, masked; the shaft's ring fills the panel round the shaft)."""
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
FY = DAM_YMIN - G - fa * F_YMAX
def TF(p): return (AX + fa * (p[0] - FSX), FY + fa * p[1], AZ + fa * (p[2] - FSZ))
# ---- Facility exit: room 69 far wall quad (z -6651, x 9359..9872, y -577..-160); head room 99 x 99 auth behind it
F_EXIT = (9359.0, 9872.0, -6651.0, -577.0, -160.0)
HW = fa * (F_EXIT[1] - F_EXIT[0])                   # 99.3 auth: head room / shaft 2 / cage size (square)
BX = AX + fa * ((F_EXIT[0] + F_EXIT[1]) / 2 - FSX)
BZW = AZ + fa * (F_EXIT[2] - FSZ)                   # the far wall plane (host z)
BZ = BZW - HW / 2                                   # axis B (host z)
# ---- Runway: ceiling panel centre of room 1 -> axis B, 180 deg
R_PANEL = (619.0, 683.0, -519.0, -476.0, 0.0)       # x0 x1 z0 z1 y (ceiling)
RSX, RSZ = 651.0, -497.5                            # panel centre (the 4-tri panel's middle vertex)
R_YMAX, R_YMIN = 360.0, -239.0
R_FLOOR = -41.0
F_BOT = FY + fa * F_YMIN
RY = F_BOT - G - fr * R_YMAX
def TR(p): return (BX - fr * (p[0] - RSX), RY + fr * p[1], BZ - fr * (p[2] - RSZ))
# ---- the platform at the dam foot (axis A)
PT = -7465.0                                        # top (= the dam foot / pit rim)
PH = 70.0                                           # half size of the slab
PAR_H, PAR_T = 25.0, 4.0                            # parapet height / thickness
SLAB = 8.0                                          # slab thickness at the hole
PBOT = -7780.0                                      # slab sides go this deep (pit floor -7756)
# the laser plate = Train's floor hatch (UsetuptraZ door 371, pad3d 167: x -2263..-2249, z -15..-2, top y 28) at
# Train -> host scale 1.5556 (Train levelscale 0.1502), centred on the shaft; its 20 bolts (pad3d 129..152) come along
TRA_S = SD / 0.150194
TRA_C = (-2256.0, 28.0, -8.5)
HOLE_X, HOLE_Z = 7.0 * TRA_S, 6.5 * TRA_S           # half sizes of the hole (= the hatch)
CAPY = TF((0, F_CAP[4], 0))[1]                      # shaft 1 bottom (host y of the vent cap)
S1 = [TF((F_CAP[0], 0, F_CAP[2])), TF((F_CAP[1], 0, F_CAP[3]))]
S1X0, S1X1, S1Z0, S1Z1 = S1[0][0], S1[1][0], S1[0][2], S1[1][2]
# ---- shaft 2
HFLOOR = TF((0, F_EXIT[3], 0))[1]
HCEIL = TF((0, F_EXIT[4], 0))[1]
RCEIL = TR((0, R_PANEL[4], 0))[1]
RFLOOR = TR((0, R_FLOOR, 0))[1]
S2X0, S2X1 = BX - HW / 2, BX + HW / 2
S2Z0, S2Z1 = BZ - HW / 2, BZ + HW / 2               # S2Z1 = BZW
# ---- room ids (combined): Dam 1..136, Facility 137..213, Runway 214..230, generated 231..
D_ROOMS, F_ROOMS, R_ROOMS = 136, 77, 17
F_BASE, R_BASE = D_ROOMS, D_ROOMS + F_ROOMS
R_PLAT, R_SHAFT1, R_HEAD, R_SHAFT2 = 231, 232, 233, 234
MAXROOM = 234
def froom(r): return F_BASE + r
def rroom(r): return R_BASE + r
L = lambda v: v / SD
if __name__ == '__main__':
    print('fa %.6f fr %.6f G %.1f' % (fa, fr, G))
    print('A', (AX, AZ), 'B', (round(BX, 1), round(BZ, 1)), 'HW', round(HW, 2), 'A-B', round(math.hypot(BX - AX, BZ - AZ), 1))
    print('platform top', PT, 'shaft1 x %.1f..%.1f z %.1f..%.1f bottom %.1f (drop %.0f auth = %.0f live)' % (S1X0, S1X1, S1Z0, S1Z1, CAPY, PT - CAPY, L(PT - CAPY)))
    print('head floor %.1f ceil %.1f, runway ceiling %.1f floor %.1f (lift drop %.0f auth = %.0f live)' % (HFLOOR, HCEIL, RCEIL, RFLOOR, HFLOOR - RFLOOR, L(HFLOOR - RFLOOR)))
    print('Facility y %.1f..%.1f  Runway y %.1f..%.1f' % (F_BOT, FY + fa * F_YMAX, RY + fr * R_YMIN, RY + fr * R_YMAX))
    print('Runway pad 53', [round(c, 1) for c in TR((654, -41, -485))], 'aircraft pad3d 2', [round(c, 1) for c in TR((935, -35, -1881))])
