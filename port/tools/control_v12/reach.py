"""control_v12 point 5: barrel range of the Control roof gun.

For every yaw the highest pitch (rad, negative = down) such that the gun at
that yaw and at EVERY pitch from there down to straight down keeps clear of
the room (walls, shaft, hatch mechanism, carriage, ...). The runtime clamps
the drawn pitch to this table (port_controlpatch.c cpGunPitchLimit).

Proof method (conservative, no gaps between samples):
  * surfaces sampled every 0.8 units (same convention as clearance.py);
  * the environment is voxelised (cell H) and dilated: a cell is marked when
    its box comes within THR of any environment sample, so an unmarked cell
    means every point in it is >= THR from all environment samples;
  * gun poses sampled every 0.5 deg of yaw and 0.01 rad of pitch; any pose in
    between is within 0.25 deg / 0.005 rad of a sampled one, which moves no
    gun point by more than R*(0.00437+0.005) (R = max distance from the
    joints, < 70) = 0.66 units. THR = CLEAR + 0.7 with CLEAR = 0.9 (the
    clearance of every other v9-v12 check), so every pose in between keeps
    >= 0.9 too.
Table: node i (1 deg) = min of the sampled limits at i-0.5, i, i+0.5 deg,
rounded down to 0.01 rad; the runtime uses min(node i, node i+1) for a yaw in
[i, i+1) deg, which is <= the sampled limit at both ends and the middle.
"""
import math
import numpy as np
import gunmodel as GM
H = 0.5
CLEAR = 0.9
THR = CLEAR + 0.7
PSTEP = 0.01
P_TOP = 0.50                     # highest pitch ever allowed (the stock rest pitch is 0)
P_BOT = -math.pi/2               # straight down
YSTEP = 0.5                      # deg
def _sample(tris, step=0.8):
    import clearance as CL
    return CL.sample(tris, step)
def gun_local(axis, pad_y=287.0, lift=0.0):
    """Gun sample points at yaw 0, pitch 0 per lateral, split into turn (yaw only) and
    body+barrel (pitch too), as (c, y, a) = (lateral offset, height, forward offset)."""
    out = {}
    for lat in (1, -1):
        T = GM.gun_tris(axis=axis, pad_y=pad_y, yaw=0.0, lift=lift, lateral=lat)
        turn = _sample([t for p, _, t in T if p == 'turn']); pb = _sample([t for p, _, t in T if p in ('body', 'barrel')])
        f = lambda P: np.stack([P[:, 0] - axis[0], P[:, 1], P[:, 2] - axis[1]], 1)
        out[lat] = (f(turn), f(pb))
    yj = pad_y + GM.K*(GM.PITCH_JOINT_Y - 200) + lift
    return out, yj
def pose_pts(loc, yj, axis, yaw, pitch):
    turn, pb = loc
    cp, sp = math.cos(pitch), math.sin(pitch)
    a, dy = pb[:, 2], pb[:, 1] - yj
    P = np.stack([pb[:, 0], yj + a*sp + dy*cp, a*cp - dy*sp], 1)
    Q = np.vstack([turn, P])
    cy, sy = math.cos(yaw), math.sin(yaw)
    return np.stack([axis[0] + Q[:, 0]*cy + Q[:, 2]*sy, Q[:, 1], axis[1] - Q[:, 0]*sy + Q[:, 2]*cy], 1)
class Vox:
    """Fast prefilter (conservative voxel dilation) + exact sample-distance check of the
    few gun points that land in marked cells (clearance.Grid, same as every other check)."""
    def __init__(self, env, lo, hi, thr=THR, h=H):
        import clearance as CL
        self.lo = np.asarray(lo, float) - thr - 2*h; self.h = h
        self.n = np.ceil((np.asarray(hi, float) + thr + 2*h - self.lo)/h).astype(int) + 1
        self.g = np.zeros(self.n, bool)
        env = env[np.all((env >= self.lo) & (env < self.lo + self.n*h), axis=1)]
        c = np.unique(np.floor((env - self.lo)/h).astype(np.int64), axis=0)
        r = int(math.ceil(thr/h)) + 1
        d = np.array([(i, j, k) for i in range(-r, r+1) for j in range(-r, r+1) for k in range(-r, r+1)
                      if (max(abs(i)-1, 0)**2 + max(abs(j)-1, 0)**2 + max(abs(k)-1, 0)**2)*h*h <= thr*thr])
        for off in d:
            q = c + off
            ok = np.all((q >= 0) & (q < self.n), axis=1); q = q[ok]
            self.g[q[:, 0], q[:, 1], q[:, 2]] = True
        self.env_n = len(env)
        self.grid = CL.Grid(None, None); self.occ = self.grid.occ(env, thr); self.exact = 0
    def hit(self, pts):
        q = np.floor((pts - self.lo)/self.h).astype(np.int64)
        if np.any(q < 0) or np.any(q >= self.n): raise SystemExit('reach: gun point outside the voxel box')
        m = self.g[q[:, 0], q[:, 1], q[:, 2]]
        if not m.any(): return False
        self.exact += 1
        return len(self.grid.hits(self.occ, pts[m])) > 0
def radius(loc, yj, jt):
    """bound on every gun point's distance from the turn joint and from the yaw axis, for any
    pitch/tilt: distance from the pitch joint (rigid under pitch) + the joint offset"""
    return max(float(np.sqrt(((np.vstack(L) - (0.0, yj, 0.0))**2).sum(1)).max()) for L in loc.values()) + abs(jt - yj)
def margin_ok(loc, yj, jt):
    R = radius(loc, yj, jt); gap = (math.radians(YSTEP/2) + PSTEP/2)*R
    if gap > THR - CLEAR: raise SystemExit('reach: sampling gap %.2f exceeds the margin %.2f' % (gap, THR - CLEAR))
    return R, gap
def pitches():
    n = int(round((P_TOP - P_BOT)/PSTEP))
    return [P_TOP - i*PSTEP for i in range(n)] + [P_BOT]
def limits(vox, loc, yj, axis):
    """sampled limit per 0.5-deg yaw: highest pitch with every pitch below it clear (both laterals);
    None = not even straight down is clear."""
    P = pitches(); out = []
    for k in range(int(360/YSTEP)):
        yaw = math.radians(k*YSTEP); best = None
        for i in range(len(P) - 1, -1, -1):            # from straight down upwards
            if any(vox.hit(pose_pts(loc[lat], yj, axis, yaw, P[i])) for lat in (1, -1)): break
            best = P[i]
        out.append(best)
    return out
def table(lim):
    n = len(lim); per = int(round(1/YSTEP)); T = []
    for i in range(360):
        vals = [lim[(i*per + d) % n] for d in (-1, 0, 1)]
        if any(v is None for v in vals): raise SystemExit('reach: yaw %d deg: barrel clips even straight down' % i)
        T.append(math.floor(min(vals)/PSTEP + 1e-9)*PSTEP)
    return T
def limit_at(T, yaw):
    d = math.degrees(yaw) % 360.0; i = int(d) % 360
    return min(T[i], T[(i + 1) % 360])
def _rod(P, k, t):
    c, s = math.cos(t), math.sin(t); k = np.asarray(k, float)
    return P*c + np.cross(k, P)*s + np.outer(P @ k, k)*(1 - c)
def local_pose(loc, yj, pitch, jt=None, nose=0.0, roll=0.0):
    """yaw-0 frame points (x lateral, y, z forward) at pitch, optionally with the destroyed-gun
    tilt (= gunmodel.tilt_rot / cpGunTiltMtx at yaw 0: nose about +x, then roll about +z, at the turn joint)."""
    turn, pb = loc
    cp, sp = math.cos(pitch), math.sin(pitch)
    a, dy = pb[:, 2], pb[:, 1] - yj
    Q = np.vstack([turn, np.stack([pb[:, 0], yj + a*sp + dy*cp, a*cp - dy*sp], 1)])
    if nose or roll:
        Q = Q - (0.0, jt, 0.0); Q = _rod(_rod(Q, (1.0, 0.0, 0.0), nose), (0.0, 0.0, 1.0), roll) + (0.0, jt, 0.0)
    return Q
def place(Q, axis, yaw):
    cy, sy = math.cos(yaw), math.sin(yaw)
    return np.stack([axis[0] + Q[:, 0]*cy + Q[:, 2]*sy, Q[:, 1], axis[1] - Q[:, 0]*sy + Q[:, 2]*cy], 1)
def wreck_table(vox, loc, yj, jt, axis, T, wpitch, nose, roll):
    """Destroyed gun (point 4) under the range limit. Per 1-deg yaw interval [i, i+1) the
    droop W[i] = highest pitch <= min(wreck droop, range limit over the interval), in 0.01 steps,
    at which the whole sag k 0..1 (turn/body/barrel about the turn joint) stays clear.
    Yaw sampled at i, i+0.5, i+1 (same pitch), k in steps small enough that sample gaps
    stay inside the 0.7 margin. The pitch blend from the live aim to W[i] stays under the
    range limit (covered by the range proof). Returns (W, poses, k steps)."""
    R = radius(loc, yj, jt)
    gap_yaw = math.radians(YSTEP/2)*R
    if gap_yaw >= THR - CLEAR: raise SystemExit('reach: yaw sampling too coarse for the margin')
    kstep = 2*(THR - CLEAR - gap_yaw)/((nose + roll)*R)
    nk = int(math.ceil(1.0/kstep)); ks = [i/nk for i in range(nk + 1)]
    n = 0; W = []
    for i in range(360):
        p = math.floor(min(wpitch, T[i], T[(i + 1) % 360])/PSTEP + 1e-9)*PSTEP
        while True:
            ok = True
            for lat in (1, -1):
                for k in ks:
                    Q = local_pose(loc[lat], yj, p, jt, nose*k, roll*k)
                    for yd in (i, i + 0.5, i + 1 - 1e-6):
                        n += 1
                        if vox.hit(place(Q, axis, math.radians(yd))): ok = False; break
                    if not ok: break
                if not ok: break
            if ok: break
            p -= PSTEP
            if p < P_BOT: raise SystemExit('reach: destroyed gun clips at yaw %d deg at every droop' % i)
        W.append(p)
    return W, n, nk
