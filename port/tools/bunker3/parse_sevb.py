"""Bunker 2 (sevb) stock data dump: stan tiles, portals, pads, props, room table.
Source: the asset C files in this clone (= the ROM bytes, decompiled). Output data_sevb.json.
Counts are read from the data, never assumed."""
import re, json, sys
from pathlib import Path
R = Path(__file__).resolve().parents[3] / 'assets/obseg'
OUT = Path(__file__).with_name('data_sevb.json')
src = (R / 'stan/Tbg_sevb_all_p_stanZ.c').read_text()
tiles = []
for m in re.finditer(r'StandTile tile_(\d+) = \{\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*(\d+),\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*\{(.*?)\n\s*\}\s*\n\};', src, re.S):
    raw = re.findall(r'\{(-?\d+), (-?\d+), (-?\d+), (0x[0-9a-fA-F]+)\}', m.group(12))
    pts = [tuple(int(v) for v in p[:3]) for p in raw]
    assert len(pts) == int(m.group(8)), m.group(1)
    h = lambda k: int(m.group(k), 16)
    tiles.append(dict(i=int(m.group(1)), name=h(2), room=h(3), special=h(4), rgb=(h(5), h(6), h(7)), hdr=(h(9), h(10), h(11)), pts=pts, links=[int(p[3], 16) for p in raw]))
b = (R / 'bg/bg_sevb_all_p.c').read_text()
ptab = re.findall(r'\{&portal_(\d+), 0x([0-9A-F]+), 0x([0-9A-F]+), 0x[0-9A-F]{4}\}', b)
portals = {}
for i, a, c in ptab: portals[int(i)] = dict(i=int(i), a=int(a, 16), b=int(c, 16))
for m in re.finditer(r'struct portal_\d+_point portal_(\d+) = \{(\d+), 0, 0, 0, (.*?)\};', b):
    v = [float(x) for x in m.group(3).split(',')]
    portals[int(m.group(1))]['pts'] = [tuple(v[k:k+3]) for k in range(0, len(v), 3)]
rooms_tbl = re.findall(r'\{&point_table_binary_(\d+),.*?, (-?[\d.]+), (-?[\d.]+), (-?[\d.]+)\}', b)
s = (R / 'setup/UsetupsevbZ.c').read_text()
def padblock(name):
    blk = s.split(name + '[] = {', 1)[1].split('};', 1)[0]
    out = []
    for m in re.finditer(r'\{ \{(-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?\}, \{([^}]*)\}, \{([^}]*)\}, "([^"]*)"', blk):
        f = lambda t: [float(x.strip().rstrip('f')) for x in t.split(',')]
        out.append(dict(pos=(float(m.group(1)), float(m.group(2)), float(m.group(3))), up=f(m.group(4)), look=f(m.group(5)), name=m.group(6)))
    return out
pads = padblock('PadRecord padlist'); bpads = padblock('BoundPadRecord pad3dlist')
props = []
blk = s.split('s32 propDefs[] = {', 1)[1].split('};', 1)[0]
for m in re.finditer(r'/\* Type = (\w+); index = (\d+) \*/\s*\n(.*?)\n', blk):
    mw = re.findall(r'_mkword\((-?\d+), (-?\d+)\)', m.group(3))
    props.append(dict(type=m.group(1), idx=int(m.group(2)), line=m.group(3)[:300], w1=mw[0] if mw else None))
json.dump(dict(tiles=tiles, portals=[portals[k] for k in sorted(portals)], pads=pads, bpads=bpads, props=props, roomtbl=rooms_tbl), open(OUT, 'w'))
print('tiles', len(tiles), 'portals', len(portals), 'pads', len(pads), 'bpads', len(bpads), 'props', len(props), 'rooms', len(rooms_tbl))
print('stan rooms', len(set(t['room'] for t in tiles)), 'max', max(t['room'] for t in tiles))
