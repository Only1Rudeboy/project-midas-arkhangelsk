"""Arkhangelsk stack placement (design numbers). Host = Dam (stock, untouched, levelscale 0.23364).
Host auth = Dam-authored units; live = auth / 0.23364. Facility/Runway mapped live 1:1."""
SD, SF, SR = 0.23363999, 1.20648, 0.089571431
fa, fr = SD / SF, SD / SR
G_LIVE = 20000.0; G = G_LIVE * SD                 # layer gap (>= far fog 15000 live + 5000)
A = (0.0, 250.0)                                  # shared axis (x, z) host auth: bungee end / plate / vent
DAM_BG_YMIN, DAM_BG_YMAX = -8455, 2811
PLAT_Y = -7465                                    # dam-foot level (rooms 56-59 bottom), platform top
F_VENT = (137.0, 562.0, -1154.0)                  # Facility pad 167 (stock start, vent duct room 13)
F_YMIN, F_YMAX = -1266, 1042
F_TOP = DAM_BG_YMIN - G
YF = F_TOP - fa * F_YMAX
def TF(p): return (A[0] + fa * (p[0] - F_VENT[0]), YF + fa * p[1], A[1] + fa * (p[2] - F_VENT[2]))
F_BOT = YF + fa * F_YMIN
F_EXIT = (9614.0, -577.0, -6720.0)                # just past end room 69's far wall (z -6651), floor -577
B = TF(F_EXIT)
R_START = (654.0, -41.0, -485.0)                  # Runway pad 53 (x,z) at its tile floor -41 (room 1)
R_YMIN, R_YMAX = -239, 360
R_TOP = F_BOT - G
YR = R_TOP - fr * R_YMAX
def TR(p, rot180=True):
    dx, dz = fr * (p[0] - R_START[0]), fr * (p[2] - R_START[2])
    if rot180: dx, dz = -dx, -dz
    return (B[0] + dx, YR + fr * p[1], B[2] + dz)
L = lambda v: v / SD
if __name__ == '__main__':
    pr = lambda n, p: print('%-34s host (%8.1f %8.1f %8.1f)  live (%8.0f %8.0f %8.0f)' % ((n,) + tuple(p) + tuple(L(c) for c in p)))
    print('fa %.6f fr %.6f G %.1f auth (%.0f live)' % (fa, fr, G, G_LIVE))
    pr('Dam bungee pad 330', (-1, 0, -709)); pr('Axis A / plate (platform top)', (A[0], PLAT_Y, A[1]))
    print('Dam layer y', DAM_BG_YMIN, DAM_BG_YMAX, 'live', round(L(DAM_BG_YMIN)), round(L(DAM_BG_YMAX)))
    print('Facility layer y %.1f .. %.1f (live %.0f .. %.0f) YF %.1f' % (F_BOT, F_TOP, L(F_BOT), L(F_TOP), YF))
    pr('Facility vent pad 167', TF(F_VENT)); pr('Facility vent duct top (room13 y1042)', TF((137, 1042, -1154)))
    pr('Facility exit doors 133/134', TF((9615.5, -516, -6240))); pr('Axis B (exit shaft head, floor)', B)
    print('Runway layer y %.1f .. %.1f (live %.0f .. %.0f) YR %.1f' % (YR + fr * R_YMIN, R_TOP, L(YR + fr * R_YMIN), L(R_TOP), YR))
    pr('Runway start pad 53 (floor)', TR(R_START)); pr('Runway aircraft pad3d 2', TR((935, -35, -1881)))
    pr('Facility bbox centre', TF((5396.5, 0, -1282))); pr('Runway bbox centre', TR((924.5, 0, -1452.5))); pr('Dam bbox centre', (-303, 0, -1008))
    print('drop platform->vent top %.0f auth = %.0f live' % (PLAT_Y - TF((137, 1042, -1154))[1], L(PLAT_Y - TF((137, 1042, -1154))[1])))
    print('drop exit floor->runway floor %.0f auth = %.0f live' % (B[1] - TR(R_START)[1], L(B[1] - TR(R_START)[1])))
    print('bungee crest(0)->platform %.0f auth = %.0f live; horizontal %.0f auth = %.0f live' % (-PLAT_Y, L(-PLAT_Y), 959, L(959)))
    print('A-B horizontal %.0f auth = %.0f live' % (((B[0]-A[0])**2 + (B[2]-A[1])**2) ** .5, L(((B[0]-A[0])**2 + (B[2]-A[1])**2) ** .5)))
