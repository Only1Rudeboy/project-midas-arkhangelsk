"""surbunk: decode stock room triangles (uses bunker3/bgroom.py on the asset C; vtx verified == ROM in P0)."""
import sys, functools
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'bunker3'))
import bgroom as B
LVN = {'S': 'sevx', 'B': 'sev'}
@functools.lru_cache(None)
def tris(lv, r, lname='pri'):
    B.use(LVN[lv]); d = B.decode(r); B.use('sevb')
    return d['lists'].get(lname, dict(tris=[]))['tris']
