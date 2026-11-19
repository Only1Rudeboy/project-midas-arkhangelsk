"""Offline previews (Entwurf offline, NICHT im Spiel): per-layer plans over the stock map,
overview, perspective views rendered from the generated room meshes + stock rooms."""
import pickle, sys, math, json
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import raster as R, bgroom as B, kit as K
from pathlib import Path
OUTD = Path('/workspace/ge/bunker3'); OUTD.mkdir(parents=True, exist_ok=True)
D = pickle.load(open(Path(__file__).with_name('build')/'bunker3.pkl', 'rb'))
DATA = json.load(open(Path(__file__).with_name('data_sevb.json')))
LABEL = 'Entwurf offline, NICHT im Spiel'
def font(sz):
    for f in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'):
        try: return ImageFont.truetype(f, sz)
        except Exception: pass
    return ImageFont.load_default()
def stamp(img, title=''):
    d = ImageDraw.Draw(img); f = font(18)
    d.rectangle((0, img.height-30, img.width, img.height), fill=(0, 0, 0))
    d.text((8, img.height-26), LABEL + ('  |  ' + title if title else ''), fill=(255, 210, 60), font=f)
    return img
def mesh_tris(key):
    m = D['infos'][key]['mesh']; out = []
    for t in m.t:
        st = t['st']; tex = K.tex_of(st)
        mir = bool([w0 for w0, w1 in st if w0 >> 24 == 0xc0][-1] & (1 << 20))
        out.append((tex, mir, [tuple(v[:8]) for v in t['v']]))
    return out
def stock_room_tris(r):
    d = B.decode(r)
    if r in D['stock']:
        cut = D['stock'][r]['cut']; out = []
        for l in ('pri', 'sec'):
            if l not in d['lists']: continue
            masked = set(cut[l]['masked']) if l in cut else set()
            for t in d['lists'][l]['tris']:
                if (t['off'], t['k']) in masked: continue
                c0 = [w0 for w0, w1 in t['st'] if w0 >> 24 == 0xc0]
                out.append((t['tex'], bool(c0[-1] & (1 << 20)) if c0 else False, [(p[0], p[1], p[2], p[3]/32, p[4]/32, p[5], p[6], p[7]) for p in t['v']]))
            if l in cut:
                for t in cut[l]['new']:
                    tex = K.tex_of(t['st'])
                    out.append((tex, bool([w0 for w0, w1 in t['st'] if w0 >> 24 == 0xc0][-1] & (1 << 20)), [tuple(v[:8]) for v in t['v']]))
        if 'casing' in D['stock'][r]:
            for t in D['stock'][r]['casing']:
                out.append((K.tex_of(t['st']), False, [tuple(v[:8]) for v in t['v']]))
        return out
    return R.stock_tris(d)
def persp(name, eye, at, keys, stock=(), W=960, H=640, fov=68, title=''):
    tris = []
    for k in keys: tris += mesh_tris(k)
    for s in stock: tris += stock_room_tris(s)
    img = R.render(R.Cam(eye, at, W, H, fov), tris)
    stamp(img, title).save(OUTD/('view_%s.png' % name)); return OUTD/('view_%s.png' % name)

LAYERS = [('E0', 'E0 (Stockwerk der Bunker-2-Räume)'), ('E-1', 'E-1 Versorgungsebene, Boden -420'),
          ('E-2', 'E-2 Technikebene, Boden -840'), ('E-3', 'E-3 Tiefebene, Boden -1260')]
COL = {'E0': (230, 170, 60), 'E-1': (90, 170, 230), 'E-2': (120, 210, 120), 'E-3': (220, 110, 200), None: (240, 240, 240)}
def layer_of(r):
    if r['layer']: return r['layer']
    return None
def plan(layer, title, scale=0.21, x0=-2400, x1=2150, z0=-1300, z1=3050, fname=None):
    W = int((x1-x0)*scale); H = int((z1-z0)*scale)
    img = Image.new('RGB', (W, H+80), (16, 16, 20)); d = ImageDraw.Draw(img)
    X = lambda x: (x - x0)*scale; Zs = lambda z: (z1 - z)*scale + 20
    # stock stan (interior rooms; room 68 terrain outline only)
    for t in DATA['tiles']:
        if t['room'] == 68: continue
        P = [(X(p[0]), Zs(p[2])) for p in t['pts']]
        d.polygon(P, fill=(70, 70, 76), outline=(95, 95, 100))
    d.rectangle((X(-2139), Zs(-117), X(2145), Zs(-1300)), outline=(80, 60, 50))
    d.text((X(-2100), Zs(-140)), 'Außengelände (Raum 68) – keine neue Geometrie darüber', fill=(150, 110, 90), font=font(12))
    f = font(11)
    for k, r in D['rooms'].items():
        lay = layer_of(r)
        stair = r['kind'] == 'ustair'
        S = D['stairs'].get(k)
        show = (lay == layer) or (stair and layer in stair_layers(S)) or (k == 'O2' and layer == 'E-1')   # O2 hall reaches down to E-1
        if not show: continue
        c = COL[lay] if not stair else (250, 250, 250)
        for q in r['rects']:
            d.rectangle((X(q[0]), Zs(q[3]), X(q[1]), Zs(q[2])), fill=tuple(int(v*0.55) for v in c), outline=c)
        # walkable stan of this layer
        for t in D['tiles']:
            if t.room != k: continue
            ys = [p[1] for p in t.pts]
            if stair and not (layer_y(layer) - 5 <= max(ys) and min(ys) <= layer_y(layer) + 520): pass
            P = [(X(p[0]), Zs(p[2])) for p in t.pts]
            d.polygon(P, outline=tuple(min(255, int(v*1.0)) for v in c))
        q = max(r['rects'], key=lambda q: (q[1]-q[0])*(q[3]-q[2]))
        cx, cz = (q[0]+q[1])/2, (q[2]+q[3])/2
        txt = '%s %s' % (k, r['de']) if (q[1]-q[0]) > 260 else k
        d.text((X(cx)-len(txt)*2.6, Zs(cz)-6), txt, fill=(255, 255, 255), font=f)
    for dd in D['doors']:
        ra = D['rooms'].get(dd['a']); rb = D['rooms'].get(dd['b'])
        if not any(rr and (layer_of(rr) == layer) for rr in (ra, rb)): continue
        if dd['axis'] == 'x': d.line((X(dd['c']), Zs(dd['lo']), X(dd['c']), Zs(dd['hi'])), fill=(255, 60, 60) if dd['kind'] == 'door' else (60, 255, 60), width=3)
        else: d.line((X(dd['lo']), Zs(dd['c']), X(dd['hi']), Zs(dd['c'])), fill=(255, 60, 60) if dd['kind'] == 'door' else (60, 255, 60), width=3)
    PADS = json.load(open(Path(__file__).with_name('pads.json'))) if Path(__file__).with_name('pads.json').exists() else []
    PC = {'guard': (255, 80, 80), 'patrol': (255, 150, 60), 'sleeper': (200, 120, 120), 'civilian': (240, 240, 120), 'ambush': (255, 40, 160),
          'objective': (80, 255, 255), 'pickup': (120, 255, 120), 'secret': (255, 220, 0)}
    for p in PADS:
        if layer_of(D['rooms'][p['room']]) != layer: continue
        x, _, z = p['pos']; c = PC.get(p['role'], (255, 255, 255))
        d.ellipse((X(x)-4, Zs(z)-4, X(x)+4, Zs(z)+4), fill=c, outline=(0, 0, 0))
    d.text((10, 50), 'Punkte: rot Wache, orange Patrouille, cyan 007-Ziel, grün Pickup, gelb Geheimnis (Vorschlag für den NPC-Bot)', fill=(200, 200, 200), font=font(12))
    d.text((10, 8), 'Bunker 3 – %s' % title, fill=(255, 255, 255), font=font(20))
    d.text((10, 34), 'grau = Bunker 2 (Stock-Stan)   farbig = neu   weiß = Treppenhaus   rot = Tür 120x138   grün = Durchgang   Linien = Stan-Kacheln', fill=(200, 200, 200), font=font(12))
    stamp(img)
    p = OUTD/(fname or ('plan_%s.png' % layer.replace('-', 'm'))); img.save(p); return p
def layer_y(l): return {'E0': 81, 'E-1': -420, 'E-2': -840, 'E-3': -1260}[l]
def stair_layers(S):
    out = []
    for l in ('E0', 'E-1', 'E-2', 'E-3'):
        y = layer_y(l)
        if S['ybot'] - 30 <= y <= S['ytop'] + 30: out.append(l)
    return out
if __name__ == '__main__':
    what = sys.argv[1:] or ['plans']
    if 'plans' in what:
        for l, t in LAYERS: print(plan(l, t))
