"""Bunker 2 stock survey: decode every BG room live from the asset bytes (= ROM),
AABBs, vtx/tri counts, textures, stan floor area per room, portals, doors.
Writes survey_sevb.json (input for the design, checks and previews)."""
import json, collections, math, re
import numpy as np
import bgroom as B
from pathlib import Path
HERE = Path(__file__).parent
D = json.load(open(HERE / 'data_sevb.json'))
SCALE = 0.53931433           # bg.c levelinfotable LEVELID_BUNKER2
def poly_area(pts):
    a = 0.0
    for i in range(len(pts)):
        x0, z0 = pts[i][0], pts[i][2]; x1, z1 = pts[(i+1) % len(pts)][0], pts[(i+1) % len(pts)][2]
        a += x0*z1 - x1*z0
    return abs(a)/2
def main():
    nrooms = len(D['roomtbl'])
    rooms = {}
    for r in range(1, nrooms + 1):
        try: dec = B.decode(r)
        except Exception as e: rooms[r] = dict(error=str(e)); continue
        P = [v for l in dec['lists'].values() for t in l['tris'] for v in t['v']]
        tx = collections.Counter(t['tex'] for l in dec['lists'].values() for t in l['tris'])
        ntri = {k: len(l['tris']) for k, l in dec['lists'].items()}
        if not P: rooms[r] = dict(nvtx=dec['nvtx'], ntri=ntri, empty=True); continue
        A = np.array([p[:3] for p in P]); C = np.array([p[5:8] for p in P], float)
        rooms[r] = dict(origin=dec['origin'], nvtx=dec['nvtx'], ntri=ntri, vtx_sha=dec['vtx_sha'],
                        dl_sha={k: l['sha'] for k, l in dec['lists'].items()}, dl_bytes={k: l['bytes'] for k, l in dec['lists'].items()},
                        aabb=[A.min(0).tolist(), A.max(0).tolist()], tex=tx.most_common(),
                        col_mean=C.mean(0).round(1).tolist(), col_p10=np.percentile(C, 10, 0).round(1).tolist(), col_p90=np.percentile(C, 90, 0).round(1).tolist())
    # stan: tiles are in stan units = BG units? derive the factor from AABBs
    st = collections.defaultdict(list)
    for t in D['tiles']: st[t['room']].append(t)
    ratios = []
    for r, ts in st.items():
        if r in rooms and 'aabb' in rooms[r]:
            xs = [p[0] for t in ts for p in t['pts']]
            bx = rooms[r]['aabb'][1][0] - rooms[r]['aabb'][0][0]
            if bx > 50: ratios.append((max(xs) - min(xs))/bx)
    k = float(np.median(ratios))
    for r, ts in st.items():
        area = sum(poly_area(t['pts']) for t in ts)/(k*k)
        ys = [p[1]/k for t in ts for p in t['pts']]
        rooms.setdefault(r, {})['stan'] = dict(tiles=len(ts), floor_area=round(area, 1), floor_y=[round(min(ys), 1), round(max(ys), 1)])
    out = dict(level='Bunker 2 (sevb)', scale=SCALE, stan_per_bg=k, nrooms_table=nrooms, rooms=rooms,
               portals=D['portals'], n_portals=len(D['portals']), n_tiles=len(D['tiles']), n_pads=len(D['pads']), n_bpads=len(D['bpads']))
    json.dump(out, open(HERE / 'survey_sevb.json', 'w'), indent=1)
    tot = sum(v.get('stan', {}).get('floor_area', 0) for v in rooms.values())
    print('rooms in table', nrooms, 'stan/bg', round(k, 4), 'portals', len(D['portals']), 'floor area', round(tot), 'bg units^2')
    for r, v in sorted(rooms.items()):
        if 'aabb' in v: print(r, v['nvtx'], v['ntri'], [round(a) for a in v['aabb'][0]], [round(a) for a in v['aabb'][1]], v.get('stan', {}).get('floor_area'), v['tex'][:4], v['col_mean'])
        else: print(r, v)
main()
