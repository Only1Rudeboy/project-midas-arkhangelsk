"""Pose of every moving part at time t (seconds) - the SAME formulas as the
runtime (port_gen19.c g19PartMtx / g19LampTick). Used by the previews and the
offline tests."""
import math
import numpy as np

def angle_deg(mv, t, info=None):
    k = mv['kind']
    if k == 'rotate': return (mv['dps']*t) % 360.0
    if k == 'rotate_osc':
        return mv['base'] + mv['amp']*math.sin(2*math.pi*mv['freq']*t) + 0.35*mv['amp']*math.sin(2*math.pi*mv['freq']*4.3*t + 1.1)
    if k == 'rotate_linked':
        d = offset(info.moving[mv['link']], t)
        return math.degrees(math.asin(max(-1.0, min(1.0, d/mv['arm']))))
    return 0.0

def offset(mv, t): return mv['amp']*math.sin(2*math.pi*t/mv['period'])

def lamp_on(mv, t): return ((t/mv['period'] + mv['phase']) % 1.0) < 0.5

def rotate(p, axis, ang, piv):
    a = np.array(axis, float); a /= np.linalg.norm(a); piv = np.array(piv, float); q = p - piv
    c, s = math.cos(ang), math.sin(ang)
    return piv + q*c + np.cross(a, q)*s + a*np.dot(a, q)*(1 - c)

def apply(mv, info, part, p, col, t):
    k = mv['kind']
    if k in ('rotate', 'rotate_osc', 'rotate_linked'):
        return rotate(p, mv['axis'], math.radians(angle_deg(mv, t, info)), mv['pivot']), col
    if k == 'translate':
        return p + np.array(mv['axis'], float)*offset(mv, t), col
    if k == 'blink':
        L = info.lamps[part]
        return p, (col if lamp_on(mv, t) else list(L['rgb_off']))
    return p, col
