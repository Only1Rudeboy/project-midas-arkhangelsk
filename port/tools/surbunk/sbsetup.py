"""surbunk P3: stock setup files straight from the ROM (N64 big-endian image, file offsets) - parse + helpers."""
import struct, re, functools, math
from pathlib import Path
import sbrom
ROOT = Path(__file__).resolve().parents[3]
NAME = {'S': 'UsetupsevxZ.bin', 'B': 'UsetupsevbunkerZ.bin'}
H = ['wp', 'wg', 'intro', 'pd', 'paths', 'ai', 'pads', 'bpads', 'pn', 'bpn']

@functools.lru_cache(None)
def kinds():
    t = (ROOT / 'port/generated/setup_kinds.h').read_text()
    def tab(name):
        blk = t.split(name, 1)[1].split('};', 1)[0]
        return [int(m.group(1)) for m in re.finditer(r'\{\s*(\d+),\s*\{', blk)]
    return tab('kSetupPropdefKinds[SETUP_PROPDEF_TYPES] = {'), tab('kSetupIntroKinds[SETUP_INTRO_TYPES] = {')

def u32(D, o): return struct.unpack_from('>I', D, o)[0]
def s32(D, o): return struct.unpack_from('>i', D, o)[0]
def f32(D, o): return struct.unpack_from('>f', D, o)[0]
def cstr(D, o): e = D.index(b'\0', o); return D[o:e].decode('latin1')
def slist(D, o):
    out = []
    while True:
        v = s32(D, o); o += 4
        if v < 0: return out
        out.append(v)

@functools.lru_cache(None)
def setup(lv): return parse(sbrom.file(NAME[lv]))

def parse(D):
    h = dict(zip(H, struct.unpack_from('>10I', D, 0)))
    S = dict(D=D, h=h)
    def padlist(o, size):
        out = []
        while True:
            w = struct.unpack_from('>%df' % (size // 4), D, o); pl = u32(D, o + 36)
            if pl == 0: return out, o
            out.append(dict(off=o, pos=w[0:3], up=w[3:6], look=w[6:9], plink=pl, name=cstr(D, pl), bbox=w[11:17] if size == 68 else None))
            o += size
    S['pads'], S['pads_end'] = padlist(h['pads'], 44)
    S['bpads'], S['bpads_end'] = padlist(h['bpads'], 68)
    o = h['wp']; S['wp'] = []
    while s32(D, o) >= 0:
        S['wp'].append(dict(off=o, pad=s32(D, o), nb=slist(D, u32(D, o + 4)), nboff=u32(D, o + 4), group=s32(D, o + 8), w3=s32(D, o + 12))); o += 16
    S['wp_end'] = o
    o = h['wg']; S['wg'] = []
    while u32(D, o):
        S['wg'].append(dict(off=o, nb=slist(D, u32(D, o)), wps=slist(D, u32(D, o + 4)), w2=s32(D, o + 8))); o += 12
    S['wg_end'] = o
    o = h['paths']; S['paths'] = []
    while u32(D, o):
        S['paths'].append(dict(off=o, wps=slist(D, u32(D, o)), id=D[o + 4], loop=D[o + 5], len=struct.unpack_from('>H', D, o + 6)[0])); o += 8
    S['paths_end'] = o
    o = h['ai']; S['ai'] = []
    while u32(D, o):
        S['ai'].append(dict(off=o, list=u32(D, o), id=u32(D, o + 4))); o += 8
    S['ai_end'] = o
    pk, ik = kinds()
    o = h['pd']; S['pd'] = []; i = 0
    while True:
        t = D[o + 3]; n = pk[t]
        S['pd'].append(dict(i=i, off=o, type=t, words=n)); o += 4 * n; i += 1
        if t == 48: break
    S['pd_end'] = o
    o = h['intro']; S['intro'] = []
    while True:
        t = D[o + 3]; n = ik[t]; S['intro'].append(dict(off=o, type=t, words=n)); o += 4 * n
        if t == 9: break
    S['intro_end'] = o
    return S

PDNAME = ['NOTHING', 'DOOR', 'DOOR_SCALE', 'PROP', 'KEY', 'ALARM', 'CCTV', 'MAGAZINE', 'COLLECTABLE', 'GUARD', 'MONITOR', 'MULTI_MONITOR',
          'RACK', 'AUTOGUN', 'LINK', 'DEBRIS', 'UNK16', 'HAT', 'GUARD_ATTRIBUTE', 'SWITCH', 'AMMO', 'ARMOUR', 'TAG', 'OBJ_START', 'OBJ_END',
          'OBJ_DESTROY', 'OBJ_COMPLETE', 'OBJ_FAIL', 'OBJ_COLLECT', 'OBJ_DEPOSIT', 'OBJ_PHOTO', 'OBJ_NULL', 'OBJ_ENTER_ROOM',
          'OBJ_DEPOSIT_ROOM', 'OBJ_COPY_ITEM', 'WATCH_TEXT', 'GAS', 'RENAME', 'LOCK_DOOR', 'VEHICLE', 'AIRCRAFT', 'UNK41', 'GLASS', 'SAFE',
          'SAFE_ITEM', 'TANK', 'CAMERAPOS', 'TINTED_GLASS', 'END']
OBJTYPES = {1, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 17, 20, 21, 36, 39, 40, 41, 42, 43, 45, 47}   # ObjectRecord header (obj/pad at +4/+6, flags +8, flags2 +12)

@functools.lru_cache(None)
def aicmds():
    """[(name, [(kind, param)])] in opcode order, parsed from src/aicommands.def (kind = byte width)."""
    t = (ROOT / 'src/aicommands.def').read_text()
    t = re.sub(r'/\*.*?\*/', lambda m: '' if 'NONE' not in m.group(0) else '', t, flags=re.S)
    t = t.replace('\\\n', ' ')
    out = []; cur = None
    W = {'BYTE': 1, 'DBYTE': 2, 'TBYTE': 3, 'QBYTE': 4}
    for line in t.split('\n'):
        m = re.match(r'\s*#define\s+CMDNAME\s+(\w+)', line)
        if m: cur = [m.group(1), None]; out.append(cur); continue
        m = re.match(r'\s*#define\s+PARAMS\b(.*)', line)
        if m and cur is not None and cur[1] is None:
            cur[1] = [(W[a], b) for a, b in re.findall(r'\b(Q?D?T?BYTE)\s*\(\s*(\w+)\s*\)', m.group(1))]
    return [(n, p or []) for n, p in out]

def aiwalk(D, o):
    """yield (offset, opcode, name, [(param, width, value_offset, value)]) until EndList (inclusive)."""
    C = aicmds()
    while True:
        op = D[o]; name, ps = C[op]
        if name == 'PRINT':
            e = D.index(b'\0', o + 1); yield o, op, name, []; o = e + 1; continue
        q = o + 1; vals = []
        for w, p in ps:
            vals.append((p, w, q, int.from_bytes(D[q:q + w], 'big'))); q += w
        yield o, op, name, vals
        if name == 'EndList': return
        o = q

def aidump(lv, aid):
    S = setup(lv); D = S['D']; a = [x for x in S['ai'] if x['id'] == aid][0]; out = []
    for o, op, n, v in aiwalk(D, a['list']):
        out.append('%s(%s)' % (n, ','.join('%s=%d' % (p[:6], x) if p not in ('LABEL', 'GOTOLABEL', 'ID') else str(x) for p, w, q, x in v)))
    return out

def packid(name):
    m = re.match(r'([pq])(\d+)([a-z])(\d?)$', name)
    if not m: return None
    return ((('pq'.index(m.group(1))) << 15 | int(m.group(2))) << 8) | (ord(m.group(3)) - 97) << 3 | int(m.group(4) or 0)

def padroom(lv, p):
    """stock room of pad p (>=10000 bound) via its stan tile name (None when the name matches no tile)."""
    import sbdata
    S = setup(lv); q = S['bpads'][p - 10000] if p >= 10000 else S['pads'][p]
    tn = {t['name']: t['room'] for t in sbdata.stan(lv)}
    return tn.get(packid(q['name']))

SC = 0.45445713 / 0.53931433
def T(p):
    import math
    x, y, z = p
    r = lambda v: math.floor(v + 0.5)
    return (3100 - SC * (x + 748), -451 + SC * (y - 590), -2479 - SC * (z - 1250))

TUS = (0.048, -71.241, -442.341); TUB = (-0.048, 123.772, -881.917); TUK = 1.023936
def E(p):
    """Bunker authored -> Surface authored through the entrance-tunnel fit (Bunker 1-4/30 == Surface 36-39/15/22)."""
    x, y, z = p
    return (TUS[0] - (x - TUB[0]) / TUK, TUS[1] + (y - TUB[1]) / TUK, TUS[2] - (z - TUB[2]) / TUK)

# ============================================================================ P3: the merged setup (Surface + Bunker)
DROP_E = (2, 3, 4, 30)          # Bunker rooms whose pads map through the entrance fit E (tunnel / outside == Surface 36-39/15/22)
CHR_OFS, TAG_OFS, OBJ_OFS, PATH_OFS, FLAG_SHIFT, KEY_SHIFT = 0x40, 16, 4, 16, 16, 4
AI_MAP = {**{0x401 + i: 0x425 + i for i in range(13)}, **{0x1000 + i: 0x100b + i for i in range(6)}}
PI65535 = 205884                # CAMERAPOS theta += pi (R180), stored as int radians * 65535
SURF_TAG_DOOR185 = 3
HELI_DIST = 40                  # exit: Bond within this many decimetres of the helipad pad (set after the box view)

def fnv(b):
    h = 0x811c9dc5
    for c in b: h = ((h ^ c) * 0x01000193) & 0xffffffff
    return h

def bpad_mode(i, bound=False):
    return 'E' if padroom('B', (10000 + i) if bound else i) in DROP_E else 'T'

def mapE(v): return E(v)
def remap_pad(p):
    S = setup('S')
    if p >= 10000: return 10000 + len(S['bpads']) + (p - 10000)
    if p >= 9000: return p
    return len(S['pads']) + p
def remap_chr(c):
    if c < 0x40: return c + CHR_OFS
    assert c >= 0xf0, c
    return c

def splices():
    """[(file, off, old bytes, new bytes)] - every semantic edit of the two stock files, sorted per file"""
    out = []
    S, B = setup('S'), setup('B'); DS, DB = S['D'], B['D']
    def sp(f, off, old, new): out.append((f, off, bytes(old), bytes(new)))
    def w16(f, D, off, new): sp(f, off, D[off:off + 2], struct.pack('>H', new & 0xffff))
    def w32(f, D, off, new): sp(f, off, D[off:off + 4], struct.pack('>I', new & 0xffffffff))
    # ---- Surface
    d185 = S['pd'][185]['off']; assert S['pd'][185]['type'] == 1 and u32(DS, d185 + 0x9c) == 0x80
    w32('S', DS, d185 + 0x9c, 0)                                # door 185 (tunnel mouth): no key needed
    xl = [a for a in S['ai'] if a['id'] == 0x1009][0]           # the Surface shaft exit (room S34 is gone):
    assert any(n == 'IFBondInRoomWithPad' and v[0][3] == 46 for o, op, n, v in aiwalk(DS, xl['list'])), 'surface exit list changed'
    nl = bytes([C_('Label'), 3, C_('Yield'), C_('IFBondInRoomWithPad')]) + struct.pack('>H', remap_pad(KPAD_LAND)) \
       + bytes([7, C_('GotoFirst'), 3, C_('Label'), 7, C_('SetObjectiveBitfield')]) + struct.pack('>I', 0x8000) \
       + bytes([C_('Label'), 10, C_('Yield'), C_('GotoFirst'), 10, C_('EndList')])
    assert len(nl) == 22                                        # objective d ("drop") once Bond is down at the shaft bottom
    sp('S', xl['list'], DS[xl['list']:xl['list'] + len(nl)], nl)
    # ---- Bunker propdefs
    keep_text = set()
    for p in B['pd']:
        o, t = p['off'], p['type']; n = 4 * p['words']
        if t == 35: sp('B', o, DB[o:o + n], b'\0\0\0\0'); continue          # WATCH_TEXT: Surface's briefing stays
        if t == 9:
            cn, pad, body, ai, pre, cp = struct.unpack_from('>HHHHHH', DB, o + 4)
            w16('B', DB, o + 4, remap_chr(cn)); w16('B', DB, o + 6, remap_pad(pad))
            if ai in AI_MAP: w16('B', DB, o + 10, AI_MAP[ai])
            if pre != 0xffff: w16('B', DB, o + 12, remap_pad(pre))
            if cp != 0xffff: w16('B', DB, o + 14, remap_chr(cp))
            continue
        if t == 18: w32('B', DB, o + 4, remap_chr(u32(DB, o + 4))); continue
        if t == 22: w16('B', DB, o + 4, struct.unpack_from('>H', DB, o + 4)[0] + TAG_OFS); continue
        if t == 23: w32('B', DB, o + 4, u32(DB, o + 4) + OBJ_OFS); continue
        if t in (25, 28, 29, 30): w32('B', DB, o + 4, u32(DB, o + 4) + TAG_OFS); continue
        if t in (26, 27): w32('B', DB, o + 4, u32(DB, o + 4) << FLAG_SHIFT); continue
        if t == 46:
            pad = s32(DB, o + 24); pos = [s32(DB, o + 4 + 4 * k) / 100.0 for k in range(3)]
            q = (E if bpad_mode(pad) == 'E' else T)(pos)
            for k in range(3): w32('B', DB, o + 4 + 4 * k, int(math.floor(q[k] * 100 + 0.5)))
            w32('B', DB, o + 16, s32(DB, o + 16) + PI65535); w32('B', DB, o + 24, remap_pad(pad)); continue
        if t in OBJTYPES:
            pad = struct.unpack_from('>h', DB, o + 6)[0]; fl = u32(DB, o + 8)
            if fl & 0x4000: w16('B', DB, o + 6, remap_chr(pad))
            elif fl & 0x8000: pass
            elif t == 1: w16('B', DB, o + 6, pad + len(S['bpads']))
            elif pad >= 0: w16("B", DB, o + 6, remap_pad(pad))     # < 0: relative (inside the previous object)
            if t == 1:
                if u32(DB, o + 0x9c): w32('B', DB, o + 0x9c, u32(DB, o + 0x9c) << KEY_SHIFT)
                if pad == 6: w32('B', DB, o + 12, u32(DB, o + 12) | 0xf0)       # door 117 == Surface door 185 (E): not loaded
            if t == 4: w32('B', DB, o + 0x80, u32(DB, o + 0x80) << KEY_SHIFT)
            if t == 6: w32('B', DB, o + 0x80, remap_pad(s32(DB, o + 0x80)))
            continue
        assert t in (14, 17, 24, 31, 34, 37, 38, 44, 48), (p['i'], t)        # nothing to remap (relative refs / no refs)
    # ---- Bunker AI
    OBJBF = ('SetObjectiveBitfield', 'UnsetObjectiveBitfield', 'IFObjectiveBitfieldHas')
    for a in B['ai']:
        for o, op, n, v in aiwalk(DB, a['list']):
            for p, w, q, x in v:
                new = x
                if p in ('PAD', 'PAD_PRESET'): new = remap_pad(x)
                elif p in ('CHR_NUM', 'CHR_NUM_TARGET'): new = remap_chr(x)
                elif p == 'OBJECT_TAG': new = SURF_TAG_DOOR185 if (n == 'DoorOpenInstant' and x == 8) else x + TAG_OFS
                elif p == 'PATH_NUM': new = x + PATH_OFS
                elif p == 'AI_LIST_ID': new = AI_MAP.get(x, x); assert x <= 0x400 or x in AI_MAP, hex(x)
                elif p == 'OBJ_NUM': new = x + OBJ_OFS
                elif p in ('BITFIELD', 'BITS') and n in OBJBF: new = x << FLAG_SHIFT
                elif p == 'TARGET': assert v[0][3] == 1, (n, v)
                if new != x: sp('B', q, D_(DB, q, w), new.to_bytes(w, 'big'))
    # the Bunker exit: only after Bond was in the Bunker, and at the helipad instead of its own room 30
    xl = [a for a in B['ai'] if a['id'] == 0x1003][0]
    land, b6 = KPAD_LAND, 98
    gate = bytes([C_('Label'), 40, C_('Yield'), C_('IFBondInRoomWithPad')]) + struct.pack('>H', remap_pad(land)) + bytes([41]) \
         + bytes([C_('IFBondInRoomWithPad')]) + struct.pack('>H', remap_pad(b6)) + bytes([41, C_('GotoFirst'), 40, C_('Label'), 41])
    sp('B', xl['list'], b'', gate)
    for o, op, n, v in aiwalk(DB, xl['list']):
        if n == 'IFBondInRoomWithPad' and v[0][3] == 100:
            new = bytes([C_('IFBondDistanceToPadLessThanDecimeter')]) + struct.pack('>HH', HELI_DIST, remap_pad(KPAD_HELI)) + bytes([v[1][3]])
            out[:] = [s for s in out if not (s[0] == 'B' and o <= s[1] < o + 4)]
            sp('B', o, DB[o:o + 4], new); break
    else: raise SystemExit('bunker exit list changed')
    out.sort(key=lambda s: (s[0], s[1], len(s[2]) > 0))
    for f in 'SB':
        L = [s for s in out if s[0] == f]
        for a, b in zip(L, L[1:]): assert a[1] + len(a[2]) <= b[1], (a, b)
    for s in out:
        if s[0] == 'S': assert len(s[2]) == len(s[3])
    return out

def D_(D, q, w): return D[q:q + w]
def C_(name): return [n for n, p in aicmds()].index(name)
KPAD_LAND = 102  # Bunker pad 102 (room 29, the shaft bottom: stock Bunker 1 start)
KPAD_HELI = 99     # Bunker pad 99 (room 30, E-mapped onto the helipad)

# extra pads / waypoints in the connector (Surface authored; y = floor + 29 like Bunker's pads)
XPADS = [(2470.0, -919.0, -1132.0), (0.0, -163.0, -1132.0)]     # v2: the run's middle line (band -1188..-1077)
XPADS.append((1100.0, -406.0, -1132.0))                          # v2.1: the sentry gun on the run's ceiling (ceiling -387 there, v3 stairs)
# v2.1 (Rudi 2026-11-17): a ceiling sentry gun (the stock autogun model 0x62 of Control / Bunker 2) in the run, facing
# east down the ramp at Bond coming from the blast door; hit points / range / turn speed like the stock Bunker 2 guns.
# The only autogun of the merged level (Surface / Bunker 1 have none): the runtime finds it by its type
def xobj_words(nP):
    pad = nP + len(XPADS) - 1                                     # the last extra pad
    aim = nP                                                      # the first extra pad: the run's east end (2470 -1132)
    w = [0] * 54
    w[0] = 0x0100000d; w[1] = (0x62 << 16) | pad; w[2] = 0x00000004   # extrascale 1.0, type 13 autogun; model 0x62; in air upside-down
    w[29] = 0x02bc0000                                            # capacity 700: destroyed after the damage taken exceeds it (3 rifle/pistol hits at 250)
    w[32] = aim; w[34] = 0x00020000; w[35] = 0xfffe0000             # target pad; yaw limits +-2 rad
    w[41] = 0x000000da; w[42] = 0x00140000                        # turn speed (Bunker 2), aim distance 20 (x100), like Control
    return w
def xobj_bytes(nP): return b''.join(struct.pack('>I', x) for x in xobj_words(nP))
DOOR_BPADS, DOOR_DZ = range(6), -47.0   # v2: the blast door (Bunker bound pads 0..5) onto the vestibule entrance (z -1219), see sbgen     # X1: corner at the Bunker end (CE), X2: corner at Surface 36
def graph_edits():
    """(wp overrides {merged wp: [nb]}, group overrides {merged g: (nb, wps)}, extra wps [(pad, group)])"""
    S, B = setup('S'), setup('B'); NW, NG, NP = len(S['wp']), len(S['wg']), len(S['pads'])
    X1, X2 = NW + len(B['wp']), NW + len(B['wp']) + 1
    b = lambda k: NW + k
    nb = {}
    def get(w):
        if w in nb: return nb[w]
        if w < NW: return list(S['wp'][w]['nb'])
        if w < X1: return [b(x) for x in B['wp'][w - NW]['nb']]
        return []
    def link(a, c): nb[a] = [x for x in get(a) if x != c] + [c]; nb[c] = [x for x in get(c) if x != a] + [a]
    def unlink(a, c): nb[a] = [x for x in get(a) if x != c]; nb[c] = [x for x in get(c) if x != a]
    unlink(b(3), b(5)); unlink(b(36), b(5))        # B6 -- tunnel (now through the connector)
    link(b(3), X1); link(b(36), X1); link(X1, X2); link(X2, b(5))
    link(b(5), 1); link(b(4), 0)                    # Bunker's tunnel waypoints (E) <-> Surface's tunnel 36 / 39
    g = {NG + 0: ([NG + x for x in B['wg'][0]['nb']] + [0], [b(x) for x in B['wg'][0]['wps']] + [X1, X2]),
         0: (list(S['wg'][0]['nb']) + [NG + 0], list(S['wg'][0]['wps']))}
    xw = [(NP + len(B['pads']) + 0, NG + 0), (NP + len(B['pads']) + 1, NG + 0)]
    return nb, g, xw

def al4(b): return b + b'\0' * (-len(b) % 4)

def copy_spliced(D, f, start, end, SP):
    out = bytearray(); o = start
    for s in SP:
        if s[0] != f or not (start <= s[1] < end or (s[1] == start and not s[2])): continue
        out += D[o:s[1]]; assert D[s[1]:s[1] + len(s[2])] == s[2], s
        out += s[3]; o = s[1] + len(s[2])
    out += D[o:end]
    return bytes(out)

def f32b(v): return struct.pack('>f', v)

def build():
    S, B = setup('S'), setup('B'); DS, DB = S['D'], B['D']; SP = splices()
    NP, NBP, NW, NG = len(S['pads']), len(S['bpads']), len(S['wp']), len(S['wg'])
    base = bytearray(copy_spliced(DS, 'S', 0, len(DS), SP)); assert len(base) == len(DS)
    out = bytearray(al4(bytes(base)))
    strings = []                                     # (patch offset in out, bytes)
    def here(): return len(out)
    def emit(b): o = len(out); out.extend(al4(b)); return o
    hdr = {}
    def padrec(p, mode, bound):
        m = (E if mode == 'E' else T)
        pos = m(p['pos'])
        if bound and p.get('_i') in DOOR_BPADS and mode == 'T': pos = (pos[0], pos[1], pos[2] + DOOR_DZ)
        w = [*pos, -p['up'][0], p['up'][1], -p['up'][2], -p['look'][0], p['look'][1], -p['look'][2]]
        r = b''.join(f32b(v) for v in w) + b'\0\0\0\0' + b'\0\0\0\0'
        if bound:
            k = SC if mode == 'T' else 1.0 / TUK
            r += b''.join(f32b(v * k) for v in p['bbox'])
        return r
    # pads
    hdr['pads'] = here()
    out += base[S['h']['pads']:S['pads_end']]
    names = []
    for i, p in enumerate(B['pads']):
        names.append((here() + 36, p['name'].encode() + b'\0')); out += padrec(p, bpad_mode(i), False)
    ref = B['pads'][98]
    for x in XPADS:
        names.append((here() + 36, b'\0'))
        out += b''.join(f32b(v) for v in x) + b''.join(f32b(v) for v in (-ref['up'][0], ref['up'][1], -ref['up'][2], -ref['look'][0], ref['look'][1], -ref['look'][2])) + b'\0' * 8
    out += base[S['pads_end']:S['pads_end'] + 44]
    # bound pads
    hdr['bpads'] = here()
    out += base[S['h']['bpads']:S['bpads_end']]
    for i, p in enumerate(B['bpads']):
        names.append((here() + 36, p['name'].encode() + b'\0')); out += padrec(dict(p, _i=i), bpad_mode(i, True), True)
    out += base[S['bpads_end']:S['bpads_end'] + 68]
    # waypoints / groups / paths: records first, arrays after (patched in)
    nb, gov, xw = graph_edits(); arrays = []          # (patch offset, [s32])
    hdr['wp'] = here()
    for k, w in enumerate(S['wp']):
        r = bytearray(base[w['off']:w['off'] + 16])
        if k in nb: arrays.append((here() + 4, nb[k]))
        out += r
    for k, w in enumerate(B['wp']):
        m = NW + k
        out += struct.pack('>iiii', remap_pad(w['pad']), 0, w['group'] + NG, 0)
        arrays.append((here() - 12, nb.get(m, [NW + x for x in w['nb']])))
    for pad, g in xw:
        m = (here() - hdr['wp']) // 16
        out += struct.pack('>iiii', pad, 0, g, 0); arrays.append((here() - 12, nb[m]))
    out += base[S['wp_end']:S['wp_end'] + 16]
    hdr['wg'] = here()
    for g, G in enumerate(S['wg']):
        out += base[G['off']:G['off'] + 12]
        if g in gov: arrays.append((here() - 12, gov[g][0])); arrays.append((here() - 8, gov[g][1]))
    for g, G in enumerate(B['wg']):
        m = NG + g; n_, w_ = gov.get(m, ([NG + x for x in G['nb']], [NW + x for x in G['wps']]))
        out += struct.pack('>iii', 0, 0, 0); arrays.append((here() - 12, n_)); arrays.append((here() - 8, w_))
    out += base[S['wg_end']:S['wg_end'] + 12]
    hdr['paths'] = here()
    out += base[S['h']['paths']:S['paths_end']]
    for P in B['paths']:
        out += struct.pack('>iBBH', 0, P['id'] + PATH_OFS, P['loop'], P['len']); arrays.append((here() - 8, [NW + x for x in P['wps']]))
    out += base[S['paths_end']:S['paths_end'] + 8]
    # AI lists: Surface's stay where they are, Bunker's are copied (spliced) behind
    hdr['ai'] = here()
    out += base[S['h']['ai']:S['ai_end']]
    blists = []
    for a in B['ai']:
        for o, op, n, v in aiwalk(DB, a['list']): end = o + 1
        blists.append((here() + 0, copy_spliced(DB, 'B', a['list'], end, SP)))
        out += struct.pack('>II', 0, AI_MAP[a['id']])
    out += base[S['ai_end']:S['ai_end'] + 8]
    for po, b in blists: struct.pack_into('>I', out, po, here()); out += al4(b)
    # propdefs: Surface's (without END) + Bunker's (spliced, with END)
    hdr['pd'] = here()
    out += base[S['h']['pd']:S['pd_end'] - 4]
    out += al4(copy_spliced(DB, 'B', B['h']['pd'], B['pd_end'] - 4, SP))
    out += xobj_bytes(NP + len(B['pads']))                        # v2.1: the sentry gun (before Bunker's END)
    out += DB[B['pd_end'] - 4:B['pd_end']]
    # intro: Surface's + Bunker's own normal-play items (not demo sets, not what Surface gives already)
    hdr['intro'] = here()
    out += base[S['h']['intro']:S['intro_end'] - 4]
    have = {(i['type'], s32(DS, i['off'] + 4)) for i in S['intro'] if i['type'] in (1, 2) and s32(DS, i['off'] + 4 * (3 if i['type'] == 1 else 3)) == 0}
    for i in B['intro']:
        if i['type'] in (1, 2) and s32(DB, i['off'] + 12) == 0 and (i['type'], s32(DB, i['off'] + 4)) not in have:
            out += DB[i['off']:i['off'] + 4 * i['words']]
    out += base[S['intro_end'] - 4:S['intro_end']]
    # strings, arrays
    for po, b in names: struct.pack_into('>I', out, po, here()); out += al4(b)
    for po, L in arrays: struct.pack_into('>I', out, po, here()); out += b''.join(struct.pack('>i', x) for x in L) + struct.pack('>i', -1)
    for k, n in enumerate(H): struct.pack_into('>I', out, 4 * k, hdr.get(n, 0))
    return bytes(out)

def emit(path):
    S, B = setup('S'), setup('B'); SP = splices(); M = build(); nb, gov, xw = graph_edits()
    L = ['/* generated by port/tools/surbunk/sbsetup.py - SurBunk native merged setup recipe (no ROM bytes besides the',
         ' * checked old values of the edits). Do not edit. */', '#pragma once',
         '#define SBS_S_LEN %d' % len(S['D']), '#define SBS_S_FNV 0x%08xu' % fnv(S['D']),
         '#define SBS_B_LEN %d' % len(B['D']), '#define SBS_B_FNV 0x%08xu' % fnv(B['D']),
         '#define SBS_M_LEN %d' % len(M), '#define SBS_M_FNV 0x%08xu' % fnv(M),
         '#define SBS_PATH_OFS %d' % PATH_OFS, '#define SBS_S_NPAD %d' % len(S['pads']), '#define SBS_S_NPD %d' % len([q for q in S['pd'] if q['type'] != 48]), '#define SBS_S_NBPAD %d' % len(S['bpads']), '#define SBS_AI_ENDLIST %d' % C_('EndList'), '#define SBS_DOOR_NBPAD %d' % len(DOOR_BPADS), '#define SBS_DOOR_DZ (%.1f)' % DOOR_DZ]
    blob = bytearray(); rows = []
    for f, off, old, new in SP:
        rows.append('{%d,%d,%d,%d,%d}' % (f == 'B', off, len(old), len(new), len(blob))); blob += old + new
    L.append('static const struct { u8 b; u32 off; u16 olen, nlen; u32 data; } kSbsSplice[%d] = {%s};' % (len(rows), ','.join(rows)))
    L.append('static const u8 kSbsBlob[%d] = {%s};' % (len(blob), ','.join(str(x) for x in blob)))
    pm = [1 if bpad_mode(i) == 'E' else 0 for i in range(len(B['pads']))]
    bm = [1 if bpad_mode(i, True) == 'E' else 0 for i in range(len(B['bpads']))]
    L.append('static const u8 kSbsPadE[%d] = {%s};' % (len(pm), ','.join(map(str, pm))))
    L.append('static const u8 kSbsBPadE[%d] = {%s};' % (len(bm), ','.join(map(str, bm))))
    pr = [padroom('B', i) or 0 for i in range(len(B['pads']))]
    br = [padroom('B', 10000 + i) or 0 for i in range(len(B['bpads']))]
    orm = []
    for q in B['pd']:
        r = 0
        if q['type'] in OBJTYPES:
            pad, fl = struct.unpack_from('>H', B['D'], q['off'] + 6)[0], u32(B['D'], q['off'] + 8)
            if not (fl & 0xC000) and pad < 0x8000:
                r = padroom('B', 10000 + pad) if q['type'] == 1 else padroom('B', pad) if pad < 10000 or pad >= 10000 else 0
        orm.append(r or 0)
    L.append('static const u8 kSbsPdRoom[%d] = {%s};   /* stock Bunker room of each Bunker object (0 = carried / inside / none) */' % (len(orm), ','.join(map(str, orm))))
    L.append('static const u8 kSbsPadRoom[%d] = {%s};   /* stock Bunker room of each Bunker pad */' % (len(pr), ','.join(map(str, pr))))
    L.append('static const u8 kSbsBPadRoom[%d] = {%s};' % (len(br), ','.join(map(str, br))))
    L.append('static const f32 kSbsXPad[%d][3] = {%s};' % (len(XPADS), ','.join('{%.1ff,%.1ff,%.1ff}' % x for x in XPADS)))
    L.append('#define SBS_XPAD_REF 98')
    L.append('static const u32 kSbsXObj[54] = {%s};   /* the sentry gun; word 1 low half and word 32: + the merged pad base */' % ','.join('0x%08xu' % x for x in xobj_words(0)))
    flat = []
    for w in sorted(nb): flat += [w, len(nb[w])] + nb[w]
    L.append('static const s16 kSbsWpOv[%d] = {%s};   /* merged wp, n, neighbours... */' % (len(flat), ','.join(map(str, flat))))
    flat = []
    for g in sorted(gov): flat += [g, len(gov[g][0])] + gov[g][0] + [len(gov[g][1])] + gov[g][1]
    L.append('static const s16 kSbsWgOv[%d] = {%s};   /* merged group, n, nb..., m, wps... */' % (len(flat), ','.join(map(str, flat))))
    L.append('static const s16 kSbsXWp[%d][2] = {%s};   /* extra waypoints: pad, group */' % (len(xw), ','.join('{%d,%d}' % x for x in xw)))
    L.append('static const u16 kSbsAiId[%d] = {%s};   /* Bunker list i -> merged id */' % (len(B['ai']), ','.join('0x%x' % AI_MAP[a['id']] for a in B['ai'])))
    have = {(i['type'], s32(S['D'], i['off'] + 4)) for i in S['intro'] if i['type'] in (1, 2) and s32(S['D'], i['off'] + 12) == 0}
    ins = [i['off'] for i in B['intro'] if i['type'] in (1, 2) and s32(B['D'], i['off'] + 12) == 0 and (i['type'], s32(B['D'], i['off'] + 4)) not in have]
    L.append('static const u32 kSbsIntro[%d] = {%s};   /* Bunker intro records appended (offsets) */' % (len(ins), ','.join(map(str, ins))))
    Path(path).write_text('\n'.join(L) + '\n')
    print('wrote', path, len(SP), 'splices', len(blob), 'blob bytes, merged fnv 0x%08x' % fnv(M))

if __name__ == '__main__':
    import sys
    if len(sys.argv) > 2 and sys.argv[1] == '--emit': emit(sys.argv[2])
