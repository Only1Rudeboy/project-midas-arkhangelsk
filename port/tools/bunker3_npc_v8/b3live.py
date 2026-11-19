"""NPC bot v8: live reader for the designer header port/src/port_bunker3_geo.h (ef70147).
Names, kinds, positions, rooms, looks and the waynet come ONLY from the header (never guessed)."""
import re, math, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = (ROOT / 'port/src/port_bunker3_geo.h').read_text()
KINDS = {0: 'wp', 1: 'pad', 2: 'cam', 3: 'alarm', 4: 'grate', 5: 'seat', 6: 'hidden', 7: 'bunk', 8: 'bolt'}
def _arr(name):
    m = re.search(r'%s\[[^\]]*\] = \{(.*?)\};' % name, G, re.S); return m.group(1)
def _def(k): return int(re.search(r'#define %s (\d+)' % k, G).group(1))
FL = r'(-?[\d.]+)f'
NAMES = {n: (int(k), int(i)) for n, k, i in re.findall(r'\{"([^"]+)",(\d),(\d+)\}', _arr('kB3Names'))}
assert len(NAMES) == _def('B3_NNAMES'), (len(NAMES), _def('B3_NNAMES'))
WP = []
for x in re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},(\d+),(\d+),(\d+),(\d+),(\d+)\}' % ((FL,) * 6), _arr('kB3WPads')):
    WP.append(dict(p=tuple(map(float, x[:3])), look=tuple(map(float, x[3:6])), room=int(x[6]), group=int(x[7]), nb0=int(x[8]), nnb=int(x[9]), role=int(x[10])))
assert len(WP) == _def('B3_NWPADS')
NB = [int(v) for v in _arr('kB3WayNb').split(',')]
XP = [dict(p=tuple(map(float, x[:3])), look=tuple(map(float, x[3:6])), room=int(x[6]), role=int(x[7]))
      for x in re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},(\d+),(\d+)\}' % ((FL,) * 6), _arr('kB3XPads'))]
SP = [dict(p=tuple(map(float, x[:3])), look=tuple(map(float, x[3:6])), bind=tuple(map(float, x[6:9])), room=int(x[9]))
      for x in re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},\{%s,%s,%s\},(\d+)\}' % ((FL,) * 9), _arr('kB3SitPads'))]
NSEATS = _def('B3_NSEATS')
ROOMS = [dict(name=n, room=int(r)) for n, r in re.findall(r'\{kB3Vtx_(\w+),\d+,kB3Dl_\w+,\d+,\{[^}]*\},(\d+),', G)]
ROOMKEY = {r['room']: r['name'] for r in ROOMS}
ROOMID = {r['name']: r['room'] for r in ROOMS}
SHAFTS = set(int(v) for v in _arr('kB3ShaftRooms').split(','))
WP_ROOMS = {}
for i, w in enumerate(WP): WP_ROOMS.setdefault(w['room'], []).append(i)
def rec(name):
    k, i = NAMES[name]
    if k == 0: return WP[i]
    if k == 1: return XP[i]
    if k == 5: return SP[i]
    if k == 7: return SP[NSEATS + i]
    return None
def info(name):
    """dict(kind, idx, p, look, room, roomkey) or None if the name does not exist"""
    if name not in NAMES: return None
    k, i = NAMES[name]; r = rec(name)
    d = dict(kind=KINDS[k], idx=i)
    if r: d.update(p=r['p'], look=r['look'], room=r['room'], roomkey=ROOMKEY.get(r['room']))
    return d
def nbrs(i): w = WP[i]; return NB[w['nb0']:w['nb0'] + w['nnb']]
def wp_path(a, b):
    """BFS over the waynet between waypoint indices; list of indices or None"""
    from collections import deque
    prev = {a: None}; q = deque([a])
    while q:
        u = q.popleft()
        if u == b: break
        for v in nbrs(u):
            if v not in prev: prev[v] = u; q.append(v)
    if b not in prev: return None
    out = [b]
    while prev[out[-1]] is not None: out.append(prev[out[-1]])
    return out[::-1]
def nearest_wp(p, room=None):
    best = None
    for i, w in enumerate(WP):
        if room is not None and w['room'] != room: continue
        d = math.dist((p[0], p[2]), (w['p'][0], w['p'][2]))
        if best is None or d < best[1]: best = (i, d)
    return best
WPNAME = {}
for n, (k, i) in NAMES.items():
    if k == 0: WPNAME.setdefault(i, n)
# v8.2: connected parts of the waynet (designer 69a3545 has two islands: S3K, A5). COMP[i] = part of waypoint i,
# MAIN = the part with the door network (the largest). A guard can only walk inside its own part.
COMP = [-1] * len(WP)
_c = 0
for _s in range(len(WP)):
    if COMP[_s] >= 0: continue
    COMP[_s] = _c; _st = [_s]
    while _st:
        _u = _st.pop()
        for _v in nbrs(_u):
            if COMP[_v] < 0: COMP[_v] = _c; _st.append(_v)
    _c += 1
MAIN = max(range(_c), key=COMP.count) if _c else -1
