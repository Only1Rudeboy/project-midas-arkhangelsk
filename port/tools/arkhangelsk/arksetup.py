"""Arkhangelsk v0.2 walkthrough setup: ONE setup built at runtime from the stock Dam / Facility / Runway setups (+ the
Train floor hatch), straight from the ROM (raw N64 bytes, FNV-checked). Walkthrough = level geometry only: doors (all
unlocked), props, glass, monitors, the aircraft; NO guards, AI lists, objectives, collectables, radio. Bond spawns at
Dam's start (Dam intro kept: swirl + start loadout) and gets the Piton Gun (Grapple Laser, item 36) + a full charge (1000) for the laser plate (v0.2.11; was the watch laser + 300).
This tool writes the recipe (port/src/port_ark_setup.h: which records, which patches) and builds the very same image
the C builder (port_ark_setup.c) makes, for its length + FNV. No ROM bytes are written into the build."""
import sys, struct, re, math
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / 'surbunk'))
import sbrom, sbsetup as S
import arkgeo as A
NAMES = {'D': 'UsetupdamZ', 'F': 'UsetuparkZ', 'R': 'UsetuprunZ', 'T': 'UsetuptraZ'}
SRC = {'D': 0, 'F': 1, 'R': 2, 'T': 3}
P = {k: S.parse(sbrom.file(v + '.bin')) for k, v in NAMES.items()}
def fnv(b):
    h = 0x811c9dc5
    for x in b: h = ((h ^ x) * 0x01000193) & 0xffffffff
    return h
KEEP = {1, 3, 5, 10, 11, 36, 39, 40, 42, 47}   # DOOR PROP ALARM MONITOR MULTI_MONITOR GAS VEHICLE AIRCRAFT GLASS TINTED_GLASS
T_HATCH, T_BOLTS = 167, list(range(129, 153))
T_PD = list(range(371, 412))                    # door 371, 20 x (bolt prop, lock door)
# pad bases in the merged lists
NP = {k: len(P[k]['pads']) for k in 'DFR'}; NB = {k: len(P[k]['bpads']) for k in 'DFR'}
PBASE = {'D': 0, 'F': NP['D'], 'R': NP['D'] + NP['F']}
BBASE = {'D': 0, 'F': NB['D'], 'R': NB['D'] + NB['F'], 'T': NB['D'] + NB['F'] + NB['R']}
TB = [T_HATCH] + T_BOLTS
TBMAP = {b: BBASE['T'] + i for i, b in enumerate(TB)}
NPAD = sum(NP.values()); NBPAD = BBASE['T'] + len(TB)
def u32(D, o): return struct.unpack_from('>I', D, o)[0]
# ---------------------------------------------------------------- propdef recipe
ENTRIES = []     # (src, off, words, [(word, value)])
for lv in 'DFR':
    pd = P[lv]['pd']; D = P[lv]['D']
    keep = [p for p in pd if p['type'] in KEEP]
    newidx = {}
    base = sum(1 for e in ENTRIES)
    for j, p in enumerate(keep): newidx[p['i']] = base + j
    for p in keep:
        o = p['off']; w1 = u32(D, o + 4); pad = w1 & 0xffff; patches = []
        if p['type'] == 1:
            np_ = pad + BBASE[lv]
            lo = struct.unpack_from('>i', D, o + 0x80)[0]
            tgt = p['i'] + lo if lo else None
            nlo = (newidx[tgt] - newidx[p['i']]) if tgt is not None and tgt in newidx else 0
            patches += [(32, nlo & 0xffffffff), (39, 0)]               # linked door, keyflags 0 = unlocked
        elif pad == 0xffff: np_ = pad
        elif pad >= 10000: np_ = 10000 + pad - 10000 + BBASE[lv]
        else: np_ = pad + PBASE[lv]
        assert np_ <= 0xffff and (p['type'] == 1 or np_ == 0xffff or (np_ < 10000) == (pad < 10000))
        patches.insert(0, (1, (w1 & 0xffff0000) | np_))
        ENTRIES.append((SRC[lv], o, p['words'], patches, '%s %d %s' % (lv, p['i'], S.PDNAME[p['type']])))
# the Train floor hatch: door + 20 bolts with their lock-door records (relative offsets kept: copied as one block)
DT = P['T']['D']
for p in P['T']['pd']:
    if p['i'] not in T_PD: continue
    o = p['off']; patches = []
    if p['type'] in (1, 3):
        w1 = u32(DT, o + 4); pad = w1 & 0xffff
        np_ = TBMAP[pad] if p['type'] == 1 else 10000 + TBMAP[pad - 10000]
        patches.append((1, (w1 & 0xffff0000) | np_))
        if p['type'] == 1: patches.append((39, 0))
    ENTRIES.append((3, o, p['words'], patches, 'T %d %s' % (p['i'], S.PDNAME[p['type']])))
# ---------------------------------------------------------------- the image (mirror of port_ark_setup.c build())
def pf(v): return struct.pack('>f', v)
def bef(D, o): return struct.unpack_from('>f', D, o)[0]
def padT(lv, p):
    x, y, z = p
    if lv == 'F': return A.TF((x, y, z))
    if lv == 'R': return A.TR((x, y, z))
    if lv == 'T': return (CXo + A.TRA_SX * (x - A.TRA_C[0]), A.PT + A.HATCH_LIFT + A.TRA_SY * (y - A.TRA_C[1]), CZo + A.TRA_SZ * (z - A.TRA_C[2]))
    return (x, y, z)
CXo, CZo = (A.S1X0 + A.S1X1) / 2, (A.S1Z0 + A.S1Z1) / 2
SCALE = {'F': A.fa, 'R': A.fr, 'T': A.TRA_S}
PLATE_NAME = None
def rename(lv, name):
    if lv == 'T': return PLATE_NAME
    m = re.match(r'p(\d+)([a-z]\d?)$', name)
    if lv == 'D' or not m: return name
    n = int(m.group(1)) + (16384 if lv == 'R' else 0)
    return 'q%d%s' % (n, m.group(2))
def build():
    img = bytearray(40); strings = []; fix = []
    def put(b): img.extend(b)
    def padrec(lv, D, o, bound):
        if lv == 'D':
            r = bytearray(D[o:o + (68 if bound else 44)])
        else:
            q = padT(lv, (bef(D, o), bef(D, o + 4), bef(D, o + 8)))
            r = bytearray(pf(q[0]) + pf(q[1]) + pf(q[2]))
            for v in range(2):
                a, b, c = bef(D, o + 12 + 12 * v), bef(D, o + 16 + 12 * v), bef(D, o + 20 + 12 * v)
                r += pf(a) + pf(b) + pf(c)
            r += bytes(8)
            if bound == 2 and lv == 'T':
                up = [bef(D, o + 12 + 4 * k) for k in range(3)]; lk = [bef(D, o + 24 + 4 * k) for k in range(3)]
                sd = [up[1] * lk[2] - up[2] * lk[1], up[2] * lk[0] - up[0] * lk[2], up[0] * lk[1] - up[1] * lk[0]]
                SW = (A.TRA_SX, A.TRA_SY, A.TRA_SZ)
                f = [math.sqrt(sum((ax[k] * SW[k]) ** 2 for k in range(3))) for ax in (sd, up, lk)]
                r += b''.join(pf(bef(D, o + 44 + 4 * i) * f[i // 2]) for i in range(6))
            elif bound: r += b''.join(pf(bef(D, o + 44 + 4 * i) * SCALE[lv]) for i in range(6))
        struct.pack_into('>I', r, 36, 0); struct.pack_into('>I', r, 40, 0)
        fix.append((len(img) + 36, rename(lv, S.cstr(D, u32(D, o + 36)))))
        put(r)
    pads0 = len(img)
    for lv in 'DFR':
        D = P[lv]['D']
        for p in P[lv]['pads']: padrec(lv, D, p['off'], False)
    put(bytes(44))
    bpads0 = len(img)
    for lv in 'DFR':
        D = P[lv]['D']
        for p in P[lv]['bpads']: padrec(lv, D, p['off'], True)
    for b in TB: padrec('T', DT, P['T']['bpads'][b]['off'], 2 if b == TB[0] else True)
    put(bytes(68))
    wp0 = len(img); put(struct.pack('>iiii', -1, 0, 0, 0))
    wg0 = len(img); put(bytes(12))
    pa0 = len(img); put(bytes(8))
    ai0 = len(img); put(bytes(8))
    pd0 = len(img)
    for src, o, words, patches, _ in ENTRIES:
        D = P['DFRT'[src]]['D']; r = bytearray(D[o:o + 4 * words])
        for w, v in patches: struct.pack_into('>I', r, 4 * w, v)
        put(r)
    put(struct.pack('>I', 48))
    in0 = len(img); DD = P['D']['D']
    it = P['D']['intro']; e = it[-1]['off']; assert it[-1]['type'] == 9
    put(DD[P['D']['h']['intro']:e])
    put(struct.pack('>IiiI', 1, 36, -1, 0)); put(struct.pack('>IIII', 2, 18, 1000, 0)); put(struct.pack('>I', 9))  # v0.2.11: Piton Gun + full charge (was watch laser 23 + 300)
    seen = {}
    for at, s in fix:
        if s not in seen: seen[s] = len(img); put(s.encode('latin1') + b'\0')
        struct.pack_into('>I', img, at, seen[s])
    while len(img) % 4: img.append(0)
    struct.pack_into('>10I', img, 0, wp0, wg0, in0, pd0, pa0, ai0, pads0, bpads0, 0, 0)
    return bytes(img)
import arkgen_ids
PLATE_NAME = arkgen_ids.plate_name()
IMG = build()
if __name__ == '__main__':
    o = ['/* port_ark_setup.h - GENERATED by port/tools/arkhangelsk/arksetup.py; do not edit. Arkhangelsk v0.2 walkthrough',
         ' * setup recipe: the stock setups (checked by FNV) and which of their records the merged setup takes (no ROM bytes). */',
         '#pragma once']
    for k in 'DFRT':
        o.append('#define ARKS_%s_LEN %du' % (k, len(sbrom.file(NAMES[k] + '.bin'))))
        o.append('#define ARKS_%s_FNV 0x%08xu' % (k, fnv(sbrom.file(NAMES[k] + '.bin'))))
    o.append('static const char *const kArksName[4] = {"%s"};' % '","'.join(NAMES[k] for k in 'DFRT'))
    o += ['#define ARKS_NP_D %d' % NP['D'], '#define ARKS_NP_F %d' % NP['F'], '#define ARKS_NP_R %d' % NP['R'],
          '#define ARKS_NB_D %d' % NB['D'], '#define ARKS_NB_F %d' % NB['F'], '#define ARKS_NB_R %d' % NB['R'],
          '#define ARKS_NPAD %d' % NPAD, '#define ARKS_NBPAD %d' % NBPAD, '#define ARKS_PLATE_NAME "%s"' % PLATE_NAME,
          '#define ARKS_M_LEN %du' % len(IMG), '#define ARKS_M_FNV 0x%08xu' % fnv(IMG),
          '#define ARKS_HATCH_BPAD %d   /* merged bound pad of the hatch */' % TBMAP[T_HATCH]]
    o.append('static const u16 kArksTBpad[%d] = {%s};   /* Train bound pads taken: the hatch, its 24 bolt pads */' % (len(TB), ','.join(map(str, TB))))
    np_ = sum(len(e[3]) for e in ENTRIES)
    o.append('typedef struct { u8 src, np; u16 words; u32 off; u16 p0; } ArksPd;')
    o.append('#define ARKS_NPD %d' % len(ENTRIES))
    o.append('static const ArksPd kArksPd[ARKS_NPD] = {')
    k = 0; patch = []
    for src, off, words, patches, what in ENTRIES:
        o.append('  {%d,%d,%d,%du,%d},   /* %s */' % (src, len(patches), words, off, k, what)); k += len(patches); patch += patches
    o.append('};')
    o.append('static const struct { u8 w; u32 v; } kArksPatch[%d] = {%s};' % (len(patch), ','.join('{%d,0x%08xu}' % (w, v) for w, v in patch)))
    hatch = [i for i, e in enumerate(ENTRIES) if e[4].startswith('T 371')][0]
    o.append('#define ARKS_HATCH_PD %d   /* merged propdef index of the hatch door */' % hatch)
    f57 = [i for i, e in enumerate(ENTRIES) if e[4] in ('F 57 DOOR', 'F 58 DOOR')]
    o.append('static const s16 kArksExitDoors[2] = {%s};   /* Facility doors 57 / 58 (merged propdef index) */' % ','.join(map(str, f57 + [-1] * (2 - len(f57)))))
    ac = [i for i, e in enumerate(ENTRIES) if e[4].endswith('AIRCRAFT')]
    o.append('#define ARKS_AIRCRAFT_PD %d' % (ac[0] if ac else -1))
    (ROOT / 'port/src/port_ark_setup.h').write_text('\n'.join(o) + '\n')
    print('merged setup', len(IMG), 'bytes fnv %08x' % fnv(IMG), 'propdefs', len(ENTRIES), 'patches', np_, 'pads', NPAD, 'bpads', NBPAD, 'exit doors', f57, 'aircraft', ac, 'hatch', hatch)
    open(HERE / 'build' / 'ark_setup.bin', 'wb').write(IMG)
