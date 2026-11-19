"""b3_meta.json for Main / NPC bot / Animation Bot (offline, NOT tested in game): gratings (live room ids from the
build, nearest waynet pad, bolts), lamps with the vertices to dim when shot out, alarm tint per room, monitor
surfaces (dyntex), floor material per room/surface, the fan vent, idle anchors, cover pads, shafts (length,
bends, ASCII plan), prop counts. Vertex / triangle indices are those of kB3Vtx_<room> / kB3Dl_<room> in
port_bunker3_geo.h (emit.py order, rotor vertices excluded). Positions BG (world = BG / 0.53931433)."""
import pickle, json, math, collections, re
from pathlib import Path
import numpy as np
import kit as K, layout as LY
HERE = Path(__file__).parent
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb'))
SJ = json.load(open(HERE/'build'/'setup.json'))
NJ = json.load(open(HERE/'docs'/'bunker3_names.json'))
rooms, infos = D['rooms'], D['infos']
RID = {k: r['id'] for k, r in rooms.items()}
NAMES = {n['name']: n for n in NJ['names']}
r1 = lambda v: round(float(v), 1)
def origin_of(r):
    q = np.array(r['rects']); x = (q[:, 0].min()+q[:, 1].max())/2; z = (q[:, 2].min()+q[:, 3].max())/2
    return (float(round(x/10)*10), float(r['y']), float(round(z/10)*10))
# ---- emitted vertex / triangle order per room (same calls as emit.py)
EM = {}
def emitted(k):
    if k in EM: return EM[k]
    r = rooms[k]; org = origin_of(r)
    stat = [t for t in infos[k]['mesh'].t if not t['part'].startswith('rotor:')]
    vbuf = []; K.emit(stat, org, vbuf)
    # triangle order: groups by render state in first-seen order, degenerate tris skipped (kit.emit)
    groups = collections.OrderedDict()
    for i, t in enumerate(infos[k]['mesh'].t):
        if not t['part'].startswith('rotor:'): groups.setdefault(t['st'], []).append(i)
    order = {}; n = 0
    for st, ids in groups.items():
        for i in ids:
            t = infos[k]['mesh'].t[i]
            su = math.floor(min(v[3] for v in t['v'])/256.0)*256.0; sv = math.floor(min(v[4] for v in t['v'])/256.0)*256.0
            lv = [K.local([v[0], v[1], v[2], v[3]-su, v[4]-sv, *v[5:]], org) for v in t['v']]
            if len(set(lv)) < 3: continue
            order[i] = n; n += 1
    P = np.array([[v[0]+org[0], v[1]+org[1], v[2]+org[2]] for v in vbuf], float)
    EM[k] = dict(org=org, vbuf=vbuf, P=P, order=order, ntri=n)
    return EM[k]
def tri_vidx(k, ids):
    """emitted vertex indices of mesh triangles `ids` (match by local position)"""
    E = emitted(k); want = set()
    for i in ids:
        for v in infos[k]['mesh'].t[i]['v']: want.add((int(round(v[0]-E['org'][0])), int(round(v[1]-E['org'][1])), int(round(v[2]-E['org'][2]))))
    return [j for j, v in enumerate(E['vbuf']) if tuple(v[:3]) in want]
def ranges(ix):
    ix = sorted(set(int(i) for i in ix)); out = []
    for i in ix:
        if out and i == out[-1][1] + 1: out[-1][1] = i
        else: out.append([i, i])
    return out
# ---- waynet pads (door / pass / path / hub waypoints) with names
WPN = {}
for n in NJ['names']:
    if n['kind'] == 'wp': WPN[n['idx']] = n['name']
WP = [(i, p) for i, p in enumerate(SJ['pads'])]
def nearest_wp(room, pos):
    rid = RID[room]
    c = [(math.dist(p['pos'], pos), i) for i, p in WP if p['room'] == rid]
    if not c: c = [(math.dist(p['pos'], pos), i) for i, p in WP]
    d, i = min(c)
    return dict(name=WPN.get(i, 'wp%d' % i), wp_index=i, pos=[r1(v) for v in SJ['pads'][i]['pos']], dist_bg=r1(d))
# ---- gratings
BOLTS = collections.defaultdict(list)
for b in SJ['bolts']: BOLTS[b['grate']].append(b)
grates = []
for g in SJ['grates']:
    duct = g['b'] if rooms[g['b']].get('shaft') else g['a']
    below = g['a'] if g['kind'] == 'ceil' else (g['a'] if duct == g['b'] else g['b'])
    shaft = next((s for s, v in D['shafts'].items() if duct in v['rooms']), 'S3' if duct == 'S3T' else None)
    grates.append(dict(name=g['id'], kind=g['kind'], shaft=shaft, duct_room=duct, duct_room_id=RID[duct], room_below=below,
                       room_below_id=RID[below], room_below_name=rooms[below]['de'] if 'de' in rooms[below] else rooms[below].get('name', below),
                       center=[r1(v) for v in g['pos']], size=[r1(g['w']), r1(g['h'])], normal=list(g['up']), drop=g.get('drop'),
                       bond_side=g['bond'], role=g['role'], nearest_waypoint=nearest_wp(below, g['pos']),
                       plan_center_xz=list(D['plan_grates'].get(g['id'], [])),
                       bolts=[dict(name=b['name'], pos=[r1(v) for v in b['pos']], obj=b['obj'], model=b['model']) for b in BOLTS[g['id']]]))
    e = grates[-1]
    # normal convention (Main v28.1, item c): ceiling gratings normal = (0,-1,0), i.e. it points DOWN into room_below (the face the
    # room sees, the side Bond drops out of); wall gratings normal = horizontal, from the room into the duct room
    e['normal_into'] = below if g['kind'] == 'ceil' else duct
    if g['kind'] == 'ceil':
        # the opening runs through the slab between the room ceiling (yc) and the shaft floor (yf): "chimney" = yf - yc
        yb = rooms[below]['y']; e['ceiling_y'] = r1(g['yc']); e['shaft_floor_y'] = r1(g['yf'])
        e['chimney_bg'] = r1(g['yf'] - g['yc']); e['fall_bg'] = r1(g['yf'] - yb); e['fall_m'] = round((g['yf'] - yb)/0.53931433/100, 2)
# ---- lamps: vertices to dim when the lamp is shot out
DIM = 0.35
lamps = []
by_room = collections.defaultdict(list)
for i, L in enumerate(D['meta']['lamps']): by_room[L['room']].append((i, L))
for k, Ls in by_room.items():
    E = emitted(k); P = E['P']
    if not len(P): continue
    pos = np.array([L['pos'] for _, L in Ls]); rad = np.array([L['radius'] for _, L in Ls])
    d = np.linalg.norm(P[:, None, :] - pos[None, :, :], axis=2)/rad[None, :]
    near = d.argmin(1)
    for j, (i, L) in enumerate(Ls):
        own = tri_vidx(k, range(L['tris'][0], L['tris'][1]))
        core = [v for v in np.where((near == j) & (d[:, j] < 0.6))[0] if v not in own]
        ring = [v for v in np.where((near == j) & (d[:, j] >= 0.6) & (d[:, j] < 1.0))[0] if v not in own]
        lamps.append(dict(id='L%03d' % (len(lamps)+1), room=k, room_id=RID[k], pos=[r1(v) for v in L['pos']], object='ceiling lamp quad (stock tex, glow), %d BG' % L['size'],
                          radius=r1(L['radius']), fixture_vertices=ranges(own), dim_vertices=ranges(core), dim_to=DIM,
                          ring_vertices=ranges(ring), ring_dim_to=0.6, fixture_dim_to=0.15,
                          note='multiply vertex RGB: fixture 0.15 (off), core %.2f, ring 0.6' % DIM))
# ---- alarm tint (E): GE-subtle red, multiply vertex RGB by mul*strength + (1-strength)
alarm = []
for k, r in rooms.items():
    if r.get('shaft') or k == 'S3K': s = 0.0
    else: s = round(min(0.6, 0.35 + 0.5*max(0.0, 0.25 - (r.get('amb') or 0.2))), 2)
    alarm.append(dict(room=k, room_id=r['id'], mul=[1.0, 0.42, 0.36], strength=s, pulse_hz=1.0 if s else 0.0))
# ---- monitors (H)
mon = []
for sc in D['meta']['screens']:
    k = sc['room']; E = emitted(k); ids = list(range(sc['tris'][0], sc['tris'][1]))
    mon.append(dict(room=k, room_id=RID[k], tex=sc['tex'], center=[r1(v) for v in sc['center']], normal=sc['normal'], w=r1(sc['w']), h=r1(sc['h']),
                    kind=sc.get('kind', 'geometry'), triangles=[E['order'][i] for i in ids if i in E['order']], vertices=tri_vidx(k, ids)))
# ---- floor material (I)
METAL_KINDS = {'vent', 'plant', 'generator', 'fanroom', 'pump', 'workshop', 'switch'}
floor = []
for k, r in rooms.items():
    if r.get('shaft') and k != 'S3T': m = 'metal'
    elif k == 'S3K': m = 'snow'
    elif k == 'S3T': m = 'stone'
    elif r['kind'] in METAL_KINDS: m = 'metal'
    else: m = 'stone'
    e = dict(room=k, room_id=r['id'], material=m)
    sub = []
    if k == 'S3T': sub.append(dict(material='metal', what='tower grating S3_grate_tower (wall, z 840)', rect=[-1921.5, -1878.5, 830, 840]))
    for f in D['meta']['fixtures']:
        if f['kind'] == 'snowdrift' and f['room'] == k:
            sub.append(dict(material='snow', what='snow drift under W4_grate_exit', ellipse=dict(c=f['pos'], r=f['r'])))
    if sub: e['surfaces'] = sub
    floor.append(e)
# ---- fan vent (C)
F = D['fanvent']; fx, _, fz = F['pos']
yc = rooms[F['below']]['y'] + rooms[F['below']]['h']
lampA = min((L for L in D['meta']['lamps'] if L['room'] == F['below']), key=lambda L: math.hypot(L['pos'][0]-fx, L['pos'][2]-fz))
fan = dict(shaft_room=F['shaft'], room_below=F['below'], room_below_id=RID[F['below']], center=[r1(fx), r1(yc - F['collar']/2), r1(fz)], axis=[0, 1, 0],
           radius=F['r'], collar_depth=F['collar'], grille='sec 674 fixed (not a grating door)', on_main_route='D2c (amb3 -> A1/L3)',
           lamp=dict(id=[l['id'] for l in lamps if l['room'] == F['below'] and l['pos'] == [r1(v) for v in lampA['pos']]][:1], pos=[r1(v) for v in lampA['pos']],
                     dist_bg=r1(math.hypot(lampA['pos'][0]-fx, lampA['pos'][2]-fz))),
           note='Main animates the wheel (stock fan blade model or 4 quads), shadow from the lamp up through the grille')
# ---- idle anchors (G) and cover pads (J)
NM = {e['name']: e for e in SJ['named']}
idle = [dict(name=n, room=NM[n]['room'], room_id=RID[NM[n]['room']], pos=[r1(v) for v in NM[n]['pos']], look=NM[n]['look'],
             **{k: NM[n][k] for k in ('idle', 'surface_top', 'surface_h', 'locker_top_h', 'front_plane', 'hinge', 'door_opens', 'door_w', 'door', 'renamed_from') if k in NM[n]},
             note=NM[n]['note']) for n in SJ['idle']]
cover = [dict(name=n, room=NM[n]['room'], room_id=RID[NM[n]['room']], pos=[r1(v) for v in NM[n]['pos']], look=NM[n]['look'], cover_h=NM[n]['cover_h'],
              stance=NM[n]['stance'], note=NM[n]['note']) for n in SJ['cover']]
# ---- shafts: lengths, bends, ASCII plan
def ascii_plan(sh):
    rs = D['shafts'][sh]['rooms']
    R = [q for k in rs for q in rooms[k]['rects']]
    x0 = min(q[0] for q in R); x1 = max(q[1] for q in R); z0 = min(q[2] for q in R); z1 = max(q[3] for q in R)
    c = max(30.0, max(x1-x0, z1-z0)/40.0)
    W = int(math.ceil((x1-x0)/c)); H = int(math.ceil((z1-z0)/c))
    G = [[' ']*W for _ in range(H)]
    for q in R:
        for i in range(W):
            for j in range(H):
                cx0, cz0 = x0+i*c, z0+j*c   # the cell overlaps the rect by more than a third of a cell
                if min(q[1], cx0+c) - max(q[0], cx0) > c/3 and min(q[3], cz0+c) - max(q[2], cz0) > c/3: G[j][i] = '#'
    for g in SJ['grates']:
        if g['a'] in rs or g['b'] in rs:
            i = int((g['pos'][0]-x0)/c); j = int((g['pos'][2]-z0)/c)
            if 0 <= i < W and 0 <= j < H: G[j][i] = 'E' if g['kind'] == 'wall' and g['role'].startswith('Einstieg') else 'O' if 'grate_obs' in g['id'] or g['id'].startswith(('O7_', 'Z1_')) else 'X'
    return ['%s' % ''.join(row).rstrip() for row in G[::-1]] + ['(x right, z up/north; 1 char = %.0f BG; # duct, E entry, O observation, X exit)' % c]
shafts = {}
for sh, v in D['shafts'].items():
    shafts[sh] = dict(rooms=v['rooms'], length_before_bg=D['shaft_before'].get(sh), length_after_bg=round(v['length']), bends=v['bends'],
                      straight_max_bg=round(max((math.dist(a, b) for rt in v['routes'] for a, b in zip(rt, rt[1:])), default=0)), plan=ascii_plan(sh))
# ---- prop counts (all difficulties: every Bunker 3 record loads on Agent..007; guards are the NPC bot's)
H = (HERE.parents[1]/'src'/'port_bunker3_geo.h').read_text()
dv = lambda n: int(re.search(r'#define %s (\d+)' % n, H).group(1))
props = dict(door_leaves=dv('B3_NLEAVES'), hidden_walls=dv('B3_NHIDDEN'), cameras=dv('B3_NCAMS'), alarms=dv('B3_NALARMS'), gratings=dv('B3_NGRATES'),
             bolts=dv('B3_NBOLTS'), lockdoor_records=dv('B3_NBOLTS'))
props['props_total'] = sum(v for k, v in props.items() if k != 'lockdoor_records')
props['per_difficulty'] = {d: props['props_total'] for d in ('agent', 'secret_agent', '00_agent', '007')}
# ---- outdoor / cold rooms (Main v28.1, item a): live room ids of kB3Rooms. outdoor = open sky; cold = cold light tone /
# iced / cold store (for breath fog, sound, shiver idles - Main's choice)
outdoor = [dict(room=k, room_id=r['id'], name=r.get('de', k)) for k, r in rooms.items() if r.get('outdoor')]
cold = []
for k, r in rooms.items():
    why = 'outdoor (snow basin)' if r.get('outdoor') else {'cold': 'cold tone (intake air from the basin)', 'cool': 'cool tone (gradient from the basin)',
          'cool2': 'cool tone (gradient from the basin, 2nd step)'}.get(r.get('tone')) or ('cold store (Kühlraum, interior)' if r['kind'] == 'store' and k == 'M3' else None)
    if not why and k == 'W2': why = 'cold spot: north wall under the intake tower (idle anchor W2_coldcorner), interior'   # NPC v8.2
    if why: cold.append(dict(room=k, room_id=r['id'], name=r.get('de', k), shaft=bool(r.get('shaft')), why=why))
S3 = D['meta'].get('s3k', {})
fans = [dict(fan, id='C', kind='fan C (floor grille, D2c)')] + ([dict(S3['fan'], id='S3K_intake', kind='intake hood fan (S3K station)',
        note='rotor part rotor:S3K_intake, animated by kB3Rotors like fan C; slow')] if 'fan' in S3 else [])
_smk = next((e for e in json.load(open(HERE/'build'/'setup.json'))['named'] if e['name'] == 'S3_smoker'), None)
smoker_spot = S3.get('smoker_spot')
if smoker_spot and _smk: smoker_spot['guard'].update(pos=list(_smk['pos']), look=list(_smk['look']))   # live from setup.json
# v8.3: free wall at the W1_locker anchor (Main builds niche + door prop himself; nothing here is built or moved)
_lkf = next(f for f in D['meta']['fixtures'] if f['kind'] == 'lockers' and f['room'] == 'W1'); _w1 = rooms['W1']; _w1r = _w1['rects'][0]
_WX = _w1r[1]; _BG_CM = 1/0.53931433          # 1 BG = 1.854 cm
_wt = collections.defaultdict(list); _boxes = {}
for t in D['infos']['W1']['mesh'].t:
    xs = [v[0] for v in t['v']]; ys = [v[1] for v in t['v']]; zs = [v[2] for v in t['v']]; tx = K.tex_of(t['st'])
    if max(abs(x - _WX) for x in xs) < 0.6 and abs(t['n'][0] + 1) < 0.01: _wt[tx].append((min(ys), max(ys)))
    elif min(xs) >= _WX - 16 and max(xs) <= _WX + 0.1 and abs(t['n'][0]) > 0.5 and min(ys) < _w1['y'] + 30: _wt[('plinth', tx)].append((min(xs), max(ys)))
    elif tx == 1383 and min(xs) >= _WX - 16 and max(xs) <= _WX + 0.1: _wt[('cove', tx)].append((min(xs), min(ys)))
    elif min(xs) >= _lkf['c'] - _lkf['depth'] - 0.1 and max(xs) <= _lkf['c'] + 0.1 and _lkf['a'][0] - 1 <= min(zs) and max(zs) <= _lkf['a'][1] + 1:
        b = _boxes.setdefault(tx, [1e9, -1e9, 1e9, -1e9]); b[0] = min(b[0], min(zs)); b[1] = max(b[1], max(zs)); b[2] = min(b[2], min(ys)); b[3] = max(b[3], max(ys))
_wall_tex = sorted(k for k in _wt if isinstance(k, int)); _main_tex = max(_wall_tex, key=lambda k: max(b - a for a, b in _wt[k]))
_wy0 = min(a for a, b in _wt[_main_tex]); _wy1 = max(b for a, b in _wt[_main_tex])
_pl = [v for k, v in _wt.items() if not isinstance(k, int) and k[0] == 'plinth']; _cv = [v for k, v in _wt.items() if not isinstance(k, int) and k[0] == 'cove']; _plx = min(x for v in _pl for x, _ in v); _ply = max(y for v in _pl for _, y in v)
_anc = next(e for e in json.load(open(HERE/'build'/'setup.json'))['named'] if e['name'] == 'W1_locker')
_lb = sorted((tuple(round(float(c), 1) for c in b), tx) for tx, b in _boxes.items())
_door = min((b for b, tx in _lb), key=lambda b: abs((b[0] + b[1])/2 - _anc['pos'][2]))   # box the anchor faces
_south = max((b for b, tx in _lb if b[1] <= _door[0]), key=lambda b: b[1], default=None)
_ROOT_X = -1566.0; _DW = _lkf['door_w']; _hz = _door[0]
def _hinge(xh, ang=95.0):
    a = math.radians(ang); tip = (xh - _DW*math.sin(a), _hz + _DW*math.cos(a))
    hit = _south and xh > _lkf['c'] - _lkf['depth'] + 0.5      # leaf runs along the neighbour box's side face only when the hinge sits inside the box depth
    gap = (_hz - _DW*math.sin(math.radians(ang - 90)) - _south[1]) if hit and ang > 90 else None
    amax = 90 + math.degrees(math.asin(min(1.0, (_hz - _south[1])/_DW))) if hit else 180.0
    rz = _anc['pos'][2]; dr = math.dist((_ROOT_X, rz), (xh, _hz)); ar = math.degrees(math.atan2(xh - _ROOT_X, rz - _hz))
    return dict(hinge=[xh, _hz], tip_at_95=[round(tip[0], 2), round(tip[1], 2)], leaf_south_of_hinge_at_95=round(_DW*math.cos(a)*-1, 2),
                gap_to_south_obstacle_at_95=None if gap is None else round(gap, 2), max_open_deg_before_south_obstacle=round(amax, 1),
                root_dist_to_hinge=round(dr, 1), root_angle_from_closed=round(ar, 1), leaf_sweeps_root=bool(dr < _DW and 0 <= ar <= 95),
                fits_95=bool((gap is None or gap > 0) and not (dr < _DW and 0 <= ar <= 95)))
locker_wall = dict(
    anchor='W1_locker', anchor_pos=_anc['pos'], anchor_look=_anc['look'], room='W1', room_id=RID['W1'],
    wall_plane=dict(point=[_WX, _wy0, _anc['pos'][2]], normal_into_room=[-1.0, 0.0, 0.0]),
    wall_z=[_w1r[2], _w1r[3]], wall_width=_w1r[3] - _w1r[2], floor_y=_w1['y'], ceiling_y=_w1['y'] + _w1['h'],
    wall_flat_y=[_wy0, _wy1], wall_flat_h=_wy1 - _wy0,
    plinth=dict(front_x=_plx, top_y=_ply, depth=round(_WX - _plx, 1), note='sloped skirting from x=%.0f to the wall, below y %.0f' % (_plx, _ply)),
    cove=dict(y=[min(y for v in _cv for _, y in v), _w1['y'] + _w1['h']], front_x=min(x for v in _cv for x, _ in v), note='sloped light cove at the top of the wall'),
    wall_free_h=round(min(y for v in _cv for _, y in v) - _ply, 1), wall_free_y=[_ply, min(y for v in _cv for _, y in v)],
    texture_ids=dict(wall=_main_tex, stripe=[k for k in _wall_tex if k != _main_tex], plinth=sorted(k[1] for k in _wt if not isinstance(k, int) and k[0] == 'plinth'),
                     cove=1383, locker_boxes={str(tx): b for b, tx in _lb}),
    stock_locker_boxes=[dict(z=[b[0], b[1]], y=[b[2], b[3]], tex=tx) for b, tx in _lb],
    locker_front_x=_lkf['c'] - _lkf['depth'], locker_depth=_lkf['depth'], door_w=_DW,
    free_wall_z=[[_w1r[2], _lb[0][0][0]], [_lb[-1][0][1], _w1r[3]]],
    free_wall_widths=[round(_lb[0][0][0] - _w1r[2], 1), round(_w1r[3] - _lb[-1][0][1], 1)],
    depth_behind_wall='unbounded: no room/duct geometry at y %.0f..%.0f for x > %.0f until O1 (x 874); niche needs its own back/side faces' % (_w1['y'], _w1['y'] + _w1['h'], _WX),
    niche_min_depth=dict(cm=14, bg=round(14/_BG_CM, 2)),
    root_x=_ROOT_X, root_to_wall=round(_WX - _ROOT_X, 1), root_to_locker_front=round(_lkf['c'] - _lkf['depth'] - _ROOT_X, 1),
    hinge_95=dict(note='hinge on the south edge (-z, right of the guard), leaf 34 opens outward to -x and swings south; door = stock box in front of the anchor z %.0f..%.0f' % (_door[0], _door[1]),
                  at_wall_plane=_hinge(_WX), at_stock_locker_front=_hinge(_lkf['c'] - _lkf['depth'])),
    bg_to_cm=round(_BG_CM, 4))
out = dict(note=__doc__, scale_world_per_bg=round(1/0.53931433, 6),
           grate_normal_convention='ceiling gratings: normal (0,-1,0) = points down into room_below (normal_into); wall gratings: horizontal, '
                                   'from the room into the duct room (normal_into). center = middle of the opening (ceiling: between ceiling_y and shaft_floor_y).',
           outdoor_rooms=outdoor, cold_rooms=cold, grates=grates, lamps=lamps, alarm_tint=alarm, monitors=mon, floor_material=floor,
           fan=fan, fans=fans, steam_vents=S3.get('steam_vents', []), smoker_spot=smoker_spot, warm_zones=S3.get('warm_zones', []),
           s3k_station={k: v for k, v in S3.items() if k not in ('fan', 'steam_vents', 'smoker_spot', 'warm_zones')}, locker_wall=locker_wall, idle_anchors=idle, cover_pads=cover, shafts=shafts, props=props,
           renamed=dict(B1_sniper='B1_maptable'), plan_pad_moves=SJ.get('planmoved', {}))
json.dump(out, open(HERE/'docs'/'b3_meta.json', 'w'), indent=1, ensure_ascii=False)
print('b3_meta.json: %d grates, %d lamps, %d monitors, %d idle, %d cover, props %s' % (len(grates), len(lamps), len(mon), len(idle), len(cover), props['per_difficulty']))
