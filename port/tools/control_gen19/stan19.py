"""Stan (collision floor) tiles of Control from the asset C file and the
collision hull of the stock machine block = the hole in room 19's floor."""
import re
from pathlib import Path
from shapely.geometry import Polygon
from shapely.ops import unary_union
ROOT = Path(__file__).resolve().parents[3]
def tiles(room=None):
    src = (ROOT/'assets/obseg/stan/Tbg_arec_all_p_stanZ.c').read_text()
    out = []
    for m in re.finditer(r'StandTile tile_(\d+) = \{\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),.*?\n\s*(\d+),\s*\n.*?\{(.*?)\n\s*\}\s*\n\};', src, re.S):
        pts = [tuple(int(v) for v in p.split(',')[:3]) for p in re.findall(r'\{(-?\d+, -?\d+, -?\d+), 0x[0-9a-fA-F]+\}', m.group(5))]
        assert len(pts) == int(m.group(4))
        t = dict(i=int(m.group(1)), name=int(m.group(2), 16), room=int(m.group(3), 16), pts=pts)
        if room is None or t['room'] == room: out.append(t)
    return out
def floor_union(room=19):
    fl = [Polygon([(p[0], p[2]) for p in t['pts']]).buffer(0) for t in tiles(room) if max(p[1] for p in t['pts']) < 1]
    return unary_union(fl)
def machine_hole(room=19):
    U = floor_union(room)
    assert U.geom_type == 'Polygon' and len(U.interiors) == 1, (U.geom_type, len(getattr(U, 'interiors', [])))
    return Polygon(U.interiors[0].coords)
