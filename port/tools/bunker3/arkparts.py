"""Facility (bg_ark) room 12 = the stock GE washroom. Split it into connected
triangle components to reuse its fixtures (toilets, urinals, sinks, stall walls)
as stock geometry in the Bunker 3 WC rooms (scaled from Facility to Bunker scale)."""
import numpy as np, collections, json, sys
import bgroom as B
SCALE_ARK, SCALE_SEVB = 1.20648, 0.53931433
def components(room=12):
    B.use('ark'); d = B.decode(room); B.use('sevb')
    tris = [(l, t) for l, L in d['lists'].items() for t in L['tris']]
    key = lambda v: (round(v[0]), round(v[1]), round(v[2]))
    par = list(range(len(tris)))
    def f(i):
        while par[i] != i: par[i] = par[par[i]]; i = par[i]
        return i
    owner = {}
    for i, (l, t) in enumerate(tris):
        for v in t['v']:
            k = key(v)
            if k in owner: par[f(i)] = f(owner[k])
            else: owner[k] = i
    g = collections.defaultdict(list)
    for i in range(len(tris)): g[f(i)].append(tris[i])
    out = []
    for c in g.values():
        P = np.array([v[:3] for l, t in c for v in t['v']])
        tx = collections.Counter(t['tex'] for l, t in c)
        out.append(dict(tris=c, lo=P.min(0), hi=P.max(0), tex=tx))
    return out
if __name__ == '__main__':
    cs = components()
    cs.sort(key=lambda c: (round(c['lo'][2]), round(c['lo'][0])))
    for i, c in enumerate(cs):
        print(i, len(c['tris']), c['lo'].round(), c['hi'].round(), (c['hi']-c['lo']).round(), dict(c['tex']), {l for l, t in c['tris']})
