"""surbunk: assemble the combined stan exactly like the runtime does (port_surbunk.c sbBuildStan)."""
import json
from pathlib import Path
import sbdata as d, sbmap as m
def load(): return json.load(open(Path(__file__).parent / 'build' / 'sbgen.json'))
def assemble(G, bad=lambda s: None):
    S, B = d.stan('S'), d.stan('B')
    sdrop, bdrop = set(G['s_tile_drop']), set(G['b_tile_drop'])
    tiles = {}          # key ('S',i)/('B',i)/('G',k) -> dict(room, pts, links=[key|None])
    for lv, T, drop in (('S', S, sdrop), ('B', B, bdrop)):
        off = {t['off']: t['i'] for t in T}
        for t in T:
            if t['i'] in drop: continue
            pts = t['pts'] if lv == 'S' else [m.Ti(p) for p in t['pts']]
            room = t['room'] if lv == 'S' else m.BMAP[t['room']]
            links = [(lv, off[l * 8 - 0x80]) if l else None for l in t['links']]
            tiles[(lv, t['i'])] = dict(room=room, pts=[list(p) for p in pts], links=links)
    for k, t in enumerate(G['tiles']):
        tiles[('G', k)] = dict(room=t['room'], pts=[list(p) for p in t['pts']], links=[tuple(l) if l else None for l in t['links']])
    for lv, i, e, ref, a, b in G['edits']:
        t = tiles[(lv, i)]; n = len(t['pts']); p, q = t['pts'][e], t['pts'][(e + 1) % n]
        if (p[0], p[2]) != tuple(a) or (q[0], q[2]) != tuple(b): bad('edit %s%d edge %d: points %s %s != %s %s' % (lv, i, e, p, q, a, b))
        t['links'][e] = tuple(ref)
    for lv, i, pi, y in G['yedits']: tiles[(lv, i)]['pts'][pi][1] = y
    return tiles
def order(tiles):
    """runtime order: per room ascending: Surface stock order, Bunker stock order, generated order"""
    out = []
    for room in range(1, m.MAXROOM + 1):
        for src in ('S', 'B', 'G'):
            out += sorted([k for k in tiles if k[0] == src and tiles[k]['room'] == room], key=lambda k: k[1])
    return out
def fnv(tiles, keys):
    h = 0x811c9dc5; idx = {k: i for i, k in enumerate(keys)}
    def put(v):
        nonlocal h
        for b in (v & 0xff, (v >> 8) & 0xff):
            h = ((h ^ b) * 0x01000193) & 0xffffffff
    for k in keys:
        t = tiles[k]; put(t['room']); put(len(t['pts']))
        for p, l in zip(t['pts'], t['links']):
            for c in p: put(c & 0xffff)
            put(idx[l] if l is not None and l in idx else 0xffff)
    return h
