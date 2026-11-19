"""designer_flood: shared helpers (geometry, constants, probes) for the
Caverns flood design (flut_design.py) and its offline check (check_flut.py).
Everything is read live from the dump of the stock ROM (cave_geo.json) and
from the port sources; nothing level-specific is fixed here."""
import collections, json, math, os, re, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]

def src_define(path, name):
    m = re.search(r'#define\s+%s\s+\(?\s*([-\d.]+)f?\s*(?:\*\s*([\d.]+))?' % name, (ROOT / path).read_text())
    if not m: raise SystemExit("constant %s not found in %s" % (name, path))
    v = float(m.group(1)); return v * float(m.group(2)) if m.group(2) else v

def enum_index(path, name):
    s = (ROOT / path).read_text(); i = s.find(name)
    st = s.rfind('{', 0, i); en = s.find('}', i)
    body = re.sub(r'//.*|/\*.*?\*/', '', s[st + 1:en], flags=re.S)
    items = [x.strip().split('=')[0].strip() for x in body.split(',') if x.strip()]
    return items.index(name)

def constants(geo):
    sc = geo['scale']
    c = dict(scale=sc, cm_per_unit=1.0 / sc)
    c['eye_above'] = src_define('port/src/port_flood20.c', 'F20_EYE_ABOVE')
    c['head'] = src_define('port/src/port_flood20.c', 'F20_HEAD')
    c['rate_hall'] = src_define('port/src/port_flood20.c', 'F20_RATE_HALL')
    c['air_s'] = src_define('port/src/port_flood20.c', 'F20_AIR_TICKS') / 60.0
    m = re.search(r'static f32 teyeh=([\d.]+)f', (ROOT / 'port/tools/flood_v20/test_flood.c').read_text())
    c['eyeh'] = float(m.group(1))                     # Bond's stand eye height (world), as the v20 harness
    c['float_depth'] = (c['eyeh'] - c['eye_above']) * sc   # authored: feet below the surface while floating
    c['air_need'] = (c['eye_above'] + c['head']) * sc      # authored: air a floating Bond needs
    c['stand_h'] = (c['eyeh'] + c['head']) * sc            # authored: headroom to stand
    c['lift_door_model'] = enum_index('src/bondconstants.h', 'PROP_SILO_LIFT_DOOR')
    return c

def tile_plane_y(t, x, z):
    p = t['pts']; a, b, cc = p[0], p[1], p[2]
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]; vx, vy, vz = cc[0] - a[0], cc[1] - a[1], cc[2] - a[2]
    nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
    if abs(ny) < 1e-9: return sum(q[1] for q in p) / len(p)
    return a[1] - (nx * (x - a[0]) + nz * (z - a[2])) / ny

def inpoly(x, z, pts):
    n = len(pts); c = False
    for i in range(n):
        a = pts[i]; b = pts[(i + 1) % n]
        if (a[2] > z) != (b[2] > z):
            xi = a[0] + (z - a[2]) * (b[0] - a[0]) / (b[2] - a[2])
            if x < xi: c = not c
    return c

def area_xz(pts):
    s = 0.0
    for i in range(len(pts)):
        a = pts[i]; b = pts[(i + 1) % len(pts)]; s += a[0] * b[2] - b[0] * a[2]
    return abs(s) / 2

class Geo:
    def __init__(self, path):
        self.d = json.load(open(path)); d = self.d
        self.T = d['tiles']; self.P = d['portals']
        self.rooms = {r['room']: r for r in d['rooms']}
        self.pads = d['pads'] + d['bound_pads']
        self.byroom = collections.defaultdict(list)
        for i, t in enumerate(self.T): self.byroom[t['room']].append(i)
        # edges: linked stan edges are exactly the shared 3D edges; unlinked = boundary
        self.edge = collections.defaultdict(list)
        for i, t in enumerate(self.T):
            n = len(t['pts'])
            for k in range(n):
                p = t['pts'][k]; q = t['pts'][(k + 1) % n]
                self.edge[frozenset([tuple(p[:3]), tuple(q[:3])])].append((i, k))
        self.adj = collections.defaultdict(list)
        for p in self.P:
            self.adj[p['a']].append((p['b'], p['i'])); self.adj[p['b']].append((p['a'], p['i']))
        # cells per room for point lookup
        self.grid = collections.defaultdict(list)
        for i, t in enumerate(self.T):
            xs = [q[0] for q in t['pts']]; zs = [q[2] for q in t['pts']]
            for gx in range(int(min(xs)) // 64, int(max(xs)) // 64 + 1):
                for gz in range(int(min(zs)) // 64, int(max(zs)) // 64 + 1):
                    self.grid[(gx, gz)].append(i)
    def tiles_at(self, x, z, rooms=None):
        out = []
        for i in self.grid.get((int(math.floor(x)) // 64, int(math.floor(z)) // 64), []):
            t = self.T[i]
            if rooms is not None and t['room'] not in rooms: continue
            if inpoly(x, z, t['pts']): out.append((tile_plane_y(t, x, z), i))
        return out
    def floor_y(self, room, x, z, below=1e9):
        c = [y for y, i in self.tiles_at(x, z, {room}) if y <= below + 1e-6]
        return max(c) if c else None
    def portal_info(self, pi):
        p = self.P[pi]; pts = p['pts']
        ys = [q[1] for q in pts]; xs = [q[0] for q in pts]; zs = [q[2] for q in pts]
        shared = []
        for e, l in self.edge.items():
            if len(l) == 2 and {self.T[l[0][0]]['room'], self.T[l[1][0]]['room']} == {p['a'], p['b']}:
                shared += [q[1] for q in e]
        sill = max(min(ys), min(shared)) if shared else min(ys)
        return dict(portal=pi, rooms=[p['a'], p['b']], sill=sill, top=max(ys), bottom_poly=min(ys),
                    width=math.hypot(max(xs) - min(xs), max(zs) - min(zs)),
                    centre=[sum(xs) / len(xs), sum(ys) / len(ys), sum(zs) / len(zs)],
                    sill_from='stan edge' if shared else 'portal polygon')
    def bfs(self, a, b):
        par = {a: None}; q = collections.deque([a])
        while q:
            r = q.popleft()
            if r == b: break
            for o, pi in sorted(self.adj[r]):
                if o > 0 and o not in par: par[o] = (r, pi); q.append(o)
        if b not in par: return None
        out = []; r = b
        while par[r]: out.append((r, par[r][1])); r = par[r][0]
        out.append((a, None)); return out[::-1]
    def nearest_pad(self, x, y, z, rooms, maxd):
        best = None
        for p in self.pads:
            if p['room'] not in rooms or p['floor'] is None: continue
            dd = math.dist((x, y, z), (p['pos'][0], p['floor'], p['pos'][2]))
            if dd <= maxd and (best is None or dd < best[0]): best = (dd, p['pad'], p['room'])
        return best

class Prober:
    """the independent all-triangle ray of the flood harness (troom.h trAllFirst) on the real rooms"""
    def __init__(self, dumpdir):
        self.exe = os.path.join(dumpdir, 'dump_cave'); self.args = open(os.path.join(dumpdir, 'dump_args.txt')).read().split()
    def run(self, rays):
        if not rays: return []
        with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f:
            for r in rays: f.write('%.3f %.3f %.3f %.3f %.3f %.3f\n' % tuple(r))
            name = f.name
        out = subprocess.run([self.exe] + self.args + [name], capture_output=True, text=True, check=True).stdout
        os.unlink(name)
        vals = [float(l) if float(l) >= 0 else 2.0 for l in out.split('\n') if re.match(r'^-?(\d+\.\d+|nan|inf)$', l)]
        assert len(vals) == len(rays), (len(vals), len(rays))
        return vals
