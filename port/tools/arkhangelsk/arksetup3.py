"""Arkhangelsk v0.3: the FULL merged setup - Dam, Facility and Runway with their own guards, AI lists, paths,
objects, doors (locks kept), objectives, stage flags and texts, chained D -> F -> R in one mission.

Built at runtime from the stock setups (raw N64 bytes, FNV-checked) like the v0.2 walkthrough setup; this tool
writes the recipe (port/src/port_ark_setup3.h) as a list of OPS - copy a range of a stock file (with checked
splices), literal bytes (records / arrays this tool lays out), the pads / bound pads / strings that the C
builder computes itself (same code as the walkthrough) - and builds the very same image for its length + FNV.
No ROM content goes into the source besides the checked old values of the splices and the remapped
navigation tables (waypoint / group / path records and their neighbour arrays: index numbers + offsets).

Remaps (per source level, D stays stock):
  pads       F + nD, R + nD + nF (bound pads likewise, + the Train hatch block behind)
  chrs       F + 0x40 (0x40..0x8F), R + 0x90 (0x90..0xB6); special ids >= 0xF0 kept
  tags       F + 20, R + 66          paths  F + 8, R + 15         objectives  F + 4, R + 9 (13 in all)
  AI lists   F 0x401+i -> 0x415+i, 0x1000+i -> 0x1008+i; R 0x401+i -> 0x43d+i, 0x1000+i -> 0x1017+i
  stage flags  F keeps its 14 bits; D 8..13 -> 18..23; R 8..12 -> 24..28
  keys       one byte: F stock (bits 1 2 3 7); D 0x80 -> 0x10; R 0x80 -> 0x20, 0x01 -> 0x40 (doors, key items, Door(Un)SetLock)
Section chaining (no stock level end in between):
  Dam bungee list 0x1004 -> objective flag (bungee) when Bond lands on the ledge (the hatch's room), nothing else
  Facility exit list 0x1006 -> objective flag (escape) when Bond is in Runway's start hut, nothing else
  Runway intro swirl list 0x1009 -> idle (Dam's intro runs)
  Runway's hut door wings (R propdefs 121 / 122): not loaded (the Facility exit door is the hut door)
  Facility / Runway WATCH_TEXT (briefing pages): emptied (the merged briefing is patched at runtime)
Runway's plane end (list 0x1008, all 13 objectives) is the mission end."""
import sys, struct, math
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / 'surbunk')); sys.path.insert(0, str(HERE))
import sbrom, sbsetup as S
import arksetup as W            # the walkthrough tool: sources, pad transforms, names, Train hatch block
import arkgeo as A
P = W.P; L3 = 'DFR'
D_ = {k: P[k]['D'] for k in 'DFRT'}
u32 = S.u32
def s16(D, o): return struct.unpack_from('>h', D, o)[0]
def u16(D, o): return struct.unpack_from('>H', D, o)[0]
NP, NB = W.NP, W.NB
NW = {k: len(P[k]['wp']) for k in L3}; NG = {k: len(P[k]['wg']) for k in L3}
WBASE = {'D': 0, 'F': NW['D'], 'R': NW['D'] + NW['F']}
GBASE = {'D': 0, 'F': NG['D'], 'R': NG['D'] + NG['F']}
PBASE, BBASE = W.PBASE, W.BBASE
CHR_OFS = {'D': 0, 'F': 0x40, 'R': 0x90}
TAG_OFS = {'D': 0, 'F': 20, 'R': 66}
PATH_OFS = {'D': 0, 'F': 8, 'R': 15}
OBJ_OFS = {'D': 0, 'F': 4, 'R': 9}
KEYMAP = {'D': {7: 4}, 'F': {1: 1, 2: 2, 3: 3, 7: 7}, 'R': {7: 5, 0: 6}}   # lock / key bits are one byte (DoorSetLock)
FLAGMAP = {'D': {b: b + 10 for b in range(8, 14)}, 'F': {}, 'R': {b: b + 16 for b in range(8, 13)}}
def aimap(lv, x):
    if lv == 'D' or x < 0x400: return x
    if lv == 'F': return 0x415 + x - 0x401 if x < 0x1000 else 0x1008 + x - 0x1000
    return 0x43d + x - 0x401 if x < 0x1000 else 0x1017 + x - 0x1000
def flags(lv, v):
    out = 0
    for b in range(32):
        if v >> b & 1:
            nb = FLAGMAP[lv].get(b, b)
            if lv != 'F': assert b in FLAGMAP[lv], (lv, hex(v))
            out |= 1 << nb
    return out
def keys(lv, v):
    out = 0
    for b in range(32):
        if v >> b & 1: assert b in KEYMAP[lv], (lv, hex(v)); out |= 1 << KEYMAP[lv][b]
    return out
def pad(lv, p):
    if p == 0xffff or (9000 <= p < 10000): return p
    if p >= 10000: return 10000 + BBASE[lv] + (p - 10000)
    assert p < NP[lv], (lv, p)
    return p + PBASE[lv]
def chr_(lv, c):
    if c >= 0xf0: return c
    n = c + CHR_OFS[lv]; assert n < 0xf0, (lv, c)
    return n
# ------------------------------------------------------------------ splices: (src, off, old, new)
SP = []
def sp(lv, off, old, new): SP.append((lv, off, bytes(old), bytes(new)))
def w16(lv, off, new): sp(lv, off, D_[lv][off:off + 2], struct.pack('>H', new & 0xffff))
def w32(lv, off, new): sp(lv, off, D_[lv][off:off + 4], struct.pack('>I', new & 0xffffffff))
OBJT = S.OBJTYPES | {13, 19, 45}
DROP = {('R', 121), ('R', 122)}
for lv in L3:
    D = D_[lv]
    for p in P[lv]['pd']:
        o, t, i = p['off'], p['type'], p['i']; n = 4 * p['words']
        if t == 35:
            if lv != 'D': sp(lv, o, D[o:o + n], b'\0\0\0\0')
            continue
        if lv == 'D':                                       # Dam: pads / chrs / tags stock; flags and keys remapped
            if t in (26, 27): w32(lv, o + 4, flags(lv, u32(D, o + 4)))
            if t == 1 and u32(D, o + 0x9c): w32(lv, o + 0x9c, keys(lv, u32(D, o + 0x9c)))
            if t == 4: w32(lv, o + 0x80, keys(lv, u32(D, o + 0x80)))
            if t not in (39,): continue
        if t == 9:
            cn, pd_, body, ai, pre, cp = struct.unpack_from('>HHHHHH', D, o + 4)
            w16(lv, o + 4, chr_(lv, cn)); w16(lv, o + 6, pad(lv, pd_))
            if ai >= 0x400: w16(lv, o + 10, aimap(lv, ai))
            if pre != 0xffff: w16(lv, o + 12, pad(lv, pre))
            if cp != 0xffff: w16(lv, o + 14, chr_(lv, cp))
            continue
        if t == 18: w32(lv, o + 4, chr_(lv, u32(D, o + 4))); continue
        if t == 22: w16(lv, o + 4, u16(D, o + 4) + TAG_OFS[lv]); continue
        if t == 23: w32(lv, o + 4, u32(D, o + 4) + OBJ_OFS[lv]); continue
        if t in (25, 28, 29, 30): w32(lv, o + 4, u32(D, o + 4) + TAG_OFS[lv]); continue
        if t in (26, 27): w32(lv, o + 4, flags(lv, u32(D, o + 4))); continue
        if t == 32: w32(lv, o + 4, pad(lv, u32(D, o + 4))); continue
        if t == 46:
            cp = s32 = struct.unpack_from('>i', D, o + 24)[0]
            pos = [struct.unpack_from('>i', D, o + 4 + 4 * k)[0] / 100.0 for k in range(3)]
            q = A.TF(pos) if lv == 'F' else A.TR(pos)
            for k in range(3): w32(lv, o + 4 + 4 * k, int(math.floor(q[k] * 100 + 0.5)))
            w32(lv, o + 24, pad(lv, cp)); continue
        if t in OBJT and t != 19:
            pd_ = s16(D, o + 6); fl = u32(D, o + 8)
            if lv != 'D':
                if fl & 0x4000: w16(lv, o + 6, chr_(lv, pd_ & 0xffff))
                elif fl & 0x8000: pass
                elif t == 1: w16(lv, o + 6, pd_ + BBASE[lv])
                elif pd_ >= 0: w16(lv, o + 6, pad(lv, pd_ & 0xffff))
                if t == 1 and u32(D, o + 0x9c): w32(lv, o + 0x9c, keys(lv, u32(D, o + 0x9c)))
                if t == 4: w32(lv, o + 0x80, keys(lv, u32(D, o + 0x80)))
                if t == 6: w32(lv, o + 0x80, pad(lv, u32(D, o + 0x80)))
                if t == 13: w32(lv, o + 0x80, pad(lv, u32(D, o + 0x80)))
                if (lv, i) in DROP: w32(lv, o + 12, u32(D, o + 12) | 0xf0)
            if t in (39, 40) and 0x400 <= u32(D, o + 0x80) < 0x2000: w32(lv, o + 0x80, aimap(lv, u32(D, o + 0x80)))
            continue
        if lv == 'D': continue
        assert t in (14, 17, 19, 24, 31, 34, 37, 38, 44, 48), (lv, i, t)
# ---- AI lists
C = lambda n: S.C_(n)
OBJBF = ('SetObjectiveBitfield', 'UnsetObjectiveBitfield', 'IFObjectiveBitfieldHas')
def ai_lists(lv): return [a for a in P[lv]['ai']]
REPLACE = {}
for lv in L3:
    D = D_[lv]; seenl = set()
    for a in P[lv]['ai']:
        if a['list'] in seenl: continue
        seenl.add(a['list'])
        if (lv, a['id']) in ((('D', 0x1004)), ('F', 0x1006), ('R', 0x1009)): continue    # replaced lists (REPLACE)
        for o, op, n, v in S.aiwalk(D, a['list']):
            for k, (p, w, q, x) in enumerate(v):
                new = x
                if p in ('PAD', 'PAD_PRESET'): new = pad(lv, x)
                elif p in ('CHR_NUM', 'CHR_NUM_TARGET'): new = chr_(lv, x)
                elif p == 'OBJECT_TAG': new = x + TAG_OFS[lv]
                elif p == 'PATH_NUM': new = x + PATH_OFS[lv]
                elif p == 'AI_LIST_ID': new = aimap(lv, x)
                elif p in ('BITFIELD', 'BITS') and n in OBJBF: new = flags(lv, x)
                elif p == 'LOCK_FLAG': new = keys(lv, x)
                elif p == 'TARGET':
                    bf = v[k - 1][3]
                    if bf & 4: new = chr_(lv, x)
                    elif bf & 8: new = pad(lv, x)
                elif p == 'Y_POS': assert lv == 'D' and a['id'] == 0x1004
                if new != x:
                    assert new < (1 << (8 * w)), (lv, n, p, x, new)
                    sp(lv, q, D[q:q + w], new.to_bytes(w, 'big'))
def lst(*parts):
    b = bytearray()
    for x in parts: b += bytes(x) if not isinstance(x, int) else bytes([x])
    return bytes(b)
H16 = lambda v: struct.pack('>H', v); H32 = lambda v: struct.pack('>I', v)
HATCH_BP = 10000 + W.TBMAP[W.T_HATCH]
R_START = pad('R', 53)
# Dam bungee: the objective once Bond is down on the ledge (stock: the platform room + a forced fall + level end)
REPLACE[('D', 0x1004)] = lst(C('Label'), 3, C('Yield'), C('IFBondInRoomWithPad'), H16(HATCH_BP), 7, C('GotoFirst'), 3,
                             C('Label'), 7, C('SetObjectiveBitfield'), H32(flags('D', 0x1000)),
                             C('Label'), 10, C('Yield'), C('GotoFirst'), 10, C('EndList'))
# Facility exit: the escape objective once Bond is in Runway's start hut (stock: room 69 + fade + level end)
REPLACE[('F', 0x1006)] = lst(C('Label'), 3, C('Yield'), C('IFBondInRoomWithPad'), H16(R_START), 7, C('GotoFirst'), 3,
                             C('Label'), 7, C('SetObjectiveBitfield'), H32(flags('F', 0x8000)),
                             C('Label'), 10, C('Yield'), C('GotoFirst'), 10, C('EndList'))
IDLE = lst(C('Label'), 10, C('Yield'), C('GotoFirst'), 10, C('EndList'))
REPLACE[('R', 0x1009)] = IDLE
# ------------------------------------------------------------------ the image as OPS
def al4(b): return b + b'\0' * (-len(b) % 4)
SPS = sorted(SP, key=lambda s: ('DFRT'.index(s[0]), s[1], len(s[2]) > 0))
for a, b in zip(SPS, SPS[1:]):
    if a[0] == b[0]: assert a[1] + len(a[2]) <= b[1], (a[:2], b[:2])
def copy_spliced(lv, start, end):
    D = D_[lv]; out = bytearray(); o = start
    for s in SPS:
        if s[0] != lv or not (start <= s[1] < end): continue
        out += D[o:s[1]]; assert D[s[1]:s[1] + len(s[2])] == s[2]; out += s[3]; o = s[1] + len(s[2])
    return bytes(out + D[o:end])
# the Train hatch block: walkthrough patches -> splices on T
for src, o, words, patches, what in W.ENTRIES:
    if src != 3: continue
    for w, v in patches: SPS.append(('T', o + 4 * w, D_['T'][o + 4 * w:o + 4 * w + 4], struct.pack('>I', v)))
SPS.sort(key=lambda s: ('DFRT'.index(s[0]), s[1], len(s[2]) > 0))
OPS = []; IMG = bytearray(); FIX = []
def lit(b):
    b = bytes(b); OPS.append(('lit', b)); IMG.extend(b)
def copy(lv, start, end):
    OPS.append(('copy', 'DFRT'.index(lv), start, end)); IMG.extend(copy_spliced(lv, start, end))
def here(): return len(IMG)
hdr = {}
lit(bytes(40))
# pads / bound pads: the walkthrough's records (computed by the C builder too)
def padrecs(bound):
    out = bytearray()
    for lv in L3:
        D = D_[lv]
        for p in P[lv]['bpads' if bound else 'pads']:
            r = W_pad(lv, D, p['off'], bound, len(IMG) + len(out)); out += r
    if bound:
        for b in W.TB: out += W_pad('T', D_['T'], P['T']['bpads'][b]['off'], 2 if b == W.TB[0] else True, len(IMG) + len(out))
    return bytes(out)
def W_pad(lv, D, o, bound, at):
    bef = W.bef; pf = W.pf
    if lv == 'D': r = bytearray(D[o:o + (68 if bound else 44)])
    else:
        q = W.padT(lv, (bef(D, o), bef(D, o + 4), bef(D, o + 8)))
        r = bytearray(pf(q[0]) + pf(q[1]) + pf(q[2]))
        for v in range(2): r += pf(bef(D, o + 12 + 12 * v)) + pf(bef(D, o + 16 + 12 * v)) + pf(bef(D, o + 20 + 12 * v))
        r += bytes(8)
        if bound == 2 and lv == 'T':
            up = [bef(D, o + 12 + 4 * k) for k in range(3)]; lk = [bef(D, o + 24 + 4 * k) for k in range(3)]
            sd = [up[1] * lk[2] - up[2] * lk[1], up[2] * lk[0] - up[0] * lk[2], up[0] * lk[1] - up[1] * lk[0]]
            SW = (A.TRA_SX, A.TRA_SY, A.TRA_SZ)
            f = [math.sqrt(sum((ax[k] * SW[k]) ** 2 for k in range(3))) for ax in (sd, up, lk)]
            r += b''.join(pf(bef(D, o + 44 + 4 * i) * f[i // 2]) for i in range(6))
        elif bound: r += b''.join(pf(bef(D, o + 44 + 4 * i) * W.SCALE[lv]) for i in range(6))
    struct.pack_into('>I', r, 36, 0); struct.pack_into('>I', r, 40, 0)
    FIX.append((at + 36, W.rename(lv, S.cstr(D, u32(D, o + 36)))))
    return bytes(r)
hdr['pads'] = here(); b = padrecs(False); OPS.append(('pads',)); IMG.extend(b); lit(bytes(44))
hdr['bpads'] = here(); b = padrecs(True); OPS.append(('bpads',)); IMG.extend(b); lit(bytes(68))
# waypoints / groups / paths: records now, their arrays after the AI lists (offsets known: everything is static)
ARR = []          # (patch offset in IMG, [s32])
hdr['wp'] = here(); rec = bytearray()
for lv in L3:
    for w in P[lv]['wp']:
        ARR.append((here() + len(rec) + 4, [x + WBASE[lv] for x in w['nb']]))
        rec += struct.pack('>iiii', pad(lv, w['pad']) if lv != 'D' else w['pad'], 0, w['group'] + GBASE[lv], w['w3'])
lit(rec + struct.pack('>iiii', -1, 0, 0, 0))
hdr['wg'] = here(); rec = bytearray()
for lv in L3:
    for g in P[lv]['wg']:
        at = here() + len(rec)
        ARR.append((at, [x + GBASE[lv] for x in g['nb']])); ARR.append((at + 4, [x + WBASE[lv] for x in g['wps']]))
        rec += struct.pack('>iii', 0, 0, g['w2'])
lit(rec + bytes(12))
hdr['paths'] = here(); rec = bytearray()
for lv in L3:
    for pth in P[lv]['paths']:
        ARR.append((here() + len(rec), [x + WBASE[lv] for x in pth['wps']]))
        rec += struct.pack('>iBBH', 0, pth['id'] + PATH_OFS[lv], pth['loop'], pth['len'])
lit(rec + bytes(8))
# AI table: entries now, lists after (list pointers patched once their place is known)
hdr['ai'] = here(); AIL = []; rec = bytearray()
for lv in L3:
    for a in P[lv]['ai']:
        AIL.append((here() + len(rec), lv, a)); rec += struct.pack('>II', 0, aimap(lv, a['id']))
lit(rec + bytes(8))
# propdefs: D, F, R (spliced, without their END), the Train hatch block, END
hdr['pd'] = here(); PDSRC = []
for lv in L3:
    copy(lv, P[lv]['h']['pd'], P[lv]['pd_end'] - 4); PDSRC += ['DFR'.index(lv)] * (len(P[lv]['pd']) - 1)
T_PD0 = len(PDSRC)
tpd = [p for p in P['T']['pd'] if p['i'] in W.T_PD]
assert [p['i'] for p in tpd] == W.T_PD and all(a['off'] + 4 * a['words'] == b['off'] for a, b in zip(tpd, tpd[1:]))
copy('T', tpd[0]['off'], tpd[-1]['off'] + 4 * tpd[-1]['words']); PDSRC += [3] * len(tpd)
lit(struct.pack('>I', 48))
# intro: Dam's minus its END, + the walkthrough's plate tool records (whatever arksetup.py / port_ark_setup.c give:
# v0.2.10 the watch laser + 300, v0.2.11 the Piton Gun + 1000 - one definition, so the branches merge), END.
# The C builder copies them from its walkthrough image; the image FNV is taken with them zeroed.
def start_tools():
    wi = W.build(); o = struct.unpack_from('>I', wi, 8)[0] + P['D']['intro'][-1]['off'] - P['D']['h']['intro']; s0 = o
    while wi[o + 3] != 9: o += 4 * (3, 4, 4, 8, 2, 2, 10, 3, 2, 1)[wi[o + 3]]
    return bytes(wi[s0:o])
TOOL = start_tools(); assert TOOL and len(TOOL) % 4 == 0 and len(TOOL) <= 64
hdr['intro'] = here()
copy('D', P['D']['h']['intro'], P['D']['intro'][-1]['off'])
TOOL_AT = here(); OPS.append(('tool',)); IMG.extend(bytes(len(TOOL)))
lit(struct.pack('>I', 9))
# AI lists (same stock list offset -> one copy)
done = {}
for at, lv, a in AIL:
    key = (lv, a['list'])
    if key not in done:
        done[key] = here()
        if (lv, a['id']) in REPLACE: lit(al4(REPLACE[(lv, a['id'])]))
        else:
            end = [o for o, op, n, v in S.aiwalk(D_[lv], a['list'])][-1] + 1
            b = copy_spliced(lv, a['list'], end); copy(lv, a['list'], end)
            if len(b) % 4: lit(bytes(-len(b) % 4))
    struct.pack_into('>I', IMG, at, done[key])
# arrays
for at, L in ARR:
    struct.pack_into('>I', IMG, at, here()); lit(b''.join(struct.pack('>i', x) for x in L) + struct.pack('>i', -1))
# strings (pooled in first-use order, computed by the C builder) + pad to 4
seen = {}; spool = bytearray(); base = here()
for at, s in FIX:
    if s not in seen: seen[s] = base + len(spool); spool += s.encode('latin1') + b'\0'
    struct.pack_into('>I', IMG, at, seen[s])
OPS.append(('strings',)); IMG.extend(spool)
if len(IMG) % 4: lit(bytes(-len(IMG) % 4))
for k, n in enumerate(S.H): struct.pack_into('>I', IMG, 4 * k, hdr.get(n, 0))
# the pointer fields written above live inside LIT ops: rebuild the LIT ops from the final IMG
pos = 0; OPS2 = []
for op in OPS:
    if op[0] == 'lit': n = len(op[1]); OPS2.append(('lit', bytes(IMG[pos:pos + n]))); pos += n
    elif op[0] == 'copy': n = len(copy_spliced('DFRT'[op[1]], op[2], op[3])); OPS2.append(op); pos += n
    elif op[0] == 'pads': n = sum(44 for lv in L3 for _ in P[lv]['pads']); OPS2.append(op); pos += n
    elif op[0] == 'bpads': n = sum(68 for lv in L3 for _ in P[lv]['bpads']) + 68 * len(W.TB); OPS2.append(op); pos += n
    elif op[0] == 'strings': n = len(spool); OPS2.append(op); pos += n
    elif op[0] == 'tool': n = len(TOOL); OPS2.append(op); pos += n
assert pos == len(IMG)
OPS = OPS2
IMG = bytes(IMG)
IMGFULL = IMG[:TOOL_AT] + TOOL + IMG[TOOL_AT + len(TOOL):]   # the image as the game gets it
NPD = len(PDSRC)
def pdindex(lv, i): return {'D': 0, 'F': len(P['D']['pd']) - 1, 'R': len(P['D']['pd']) + len(P['F']['pd']) - 2}[lv] + i
HATCH_PD = T_PD0
EXIT = [pdindex('F', 57), pdindex('F', 58)]
AIRCRAFT = [pdindex('R', p['i']) for p in P['R']['pd'] if p['type'] == 40]
NG = {lv: sum(1 for p in P[lv]['pd'] if p['type'] == 9) for lv in L3}
# the Facility / Runway start loadouts (intro ITEM / AMMO, normal play), credited when Bond arrives in that part
ARRIVE = []
for lv, L in (('F', 2), ('R', 3)):
    for e in P[lv]['intro']:
        o = e['off']
        if e['type'] == 1 and struct.unpack_from('>i', D_[lv], o + 12)[0] == 0: ARRIVE.append((L, 1) + struct.unpack_from('>ii', D_[lv], o + 4))
        if e['type'] == 2 and struct.unpack_from('>i', D_[lv], o + 12)[0] == 0: ARRIVE.append((L, 2) + struct.unpack_from('>ii', D_[lv], o + 4))
if __name__ == '__main__':
    out = ['/* port_ark_setup3.h - GENERATED by port/tools/arkhangelsk/arksetup3.py; do not edit. Arkhangelsk v0.3: the full',
           ' * merged setup (Dam + Facility + Runway with guards, AI, objectives, doors) as build ops on the stock setups. */',
           '#pragma once']
    ops = []; blob = bytearray()
    for op in OPS:
        if op[0] == 'lit': ops.append('{1,0,%du,%du}' % (len(blob), len(op[1]))); blob += op[1]
        elif op[0] == 'copy': ops.append('{0,%d,%du,%du}' % (op[1], op[2], op[3]))
        elif op[0] == 'tool': ops.append('{5,0,%du,%du}' % (TOOL_AT, len(TOOL)))
        else: ops.append('{%d,0,0u,0u}' % {'pads': 2, 'bpads': 3, 'strings': 4}[op[0]])
    spl = []
    for lv, off, old, new in SPS:
        spl.append('{%d,%du,%d,%d,%du}' % ('DFRT'.index(lv), off, len(old), len(new), len(blob))); blob += old + new
    out += ['#ifdef ARKS3_TABLES   /* only port_ark_setup.c */', 'typedef struct { u8 kind, src; u32 a, b; } Arks3Op;   /* 0 copy src[a,b) spliced, 1 blob[a, +b), 2 pads, 3 bound pads, 4 strings, 5 the walkthrough plate tool records (at a, b bytes) */',
            '#define ARKS3_NOPS %d' % len(ops), 'static const Arks3Op kArks3Op[ARKS3_NOPS] = {%s};' % ','.join(ops),
            'typedef struct { u8 src; u32 off; u16 olen, nlen; u32 data; } Arks3Splice;',
            '#define ARKS3_NSPLICE %d' % len(spl), 'static const Arks3Splice kArks3Splice[ARKS3_NSPLICE] = {%s};' % ','.join(spl),
            '#define ARKS3_BLOB %d' % len(blob), 'static const u8 kArks3Blob[ARKS3_BLOB] = {%s};' % ','.join(map(str, blob)), '#endif',
            '#define ARKS3_M_LEN %du' % len(IMG), '#define ARKS3_M_FNV 0x%08xu   /* with the plate tool records (op 5) zeroed */' % W.fnv(IMG), '#define ARKS3_TOOL_AT %du' % TOOL_AT, '#define ARKS3_TOOL_LEN %d' % len(TOOL),
            '#define ARKS3_NPD %d' % NPD, '#define ARKS3_PD_F0 %d' % pdindex('F', 0), '#define ARKS3_PD_R0 %d' % pdindex('R', 0),
            '#define ARKS3_PD_T0 %d' % T_PD0, '#define ARKS3_HATCH_PD %d' % HATCH_PD,
            'static const s16 kArks3ExitDoors[2] = {%d,%d};' % tuple(EXIT), '#define ARKS3_AIRCRAFT_PD %d' % AIRCRAFT[0],
            '#define ARKS3_NOBJ 13', '#define ARKS3_NGUARD_D %d' % NG['D'], '#define ARKS3_NGUARD_F %d' % NG['F'], '#define ARKS3_NGUARD_R %d' % NG['R'], '#define ARKS3_CHR_F 0x%x' % CHR_OFS['F'], '#define ARKS3_CHR_R 0x%x' % CHR_OFS['R'],
            '#define ARKS3_FLAG_BUNGEE 0x%08xu' % flags('D', 0x1000), '#define ARKS3_FLAG_ESCAPE 0x%08xu' % flags('F', 0x8000),
            'typedef struct { u8 lv, kind; s16 a, b; } Arks3Arrive;   /* lv 2 Facility / 3 Runway; kind 1 item (right, left), 2 ammo (type, amount) */',
            '#define ARKS3_NARRIVE %d' % len(ARRIVE), 'static const Arks3Arrive kArks3Arrive[ARKS3_NARRIVE] = {%s};' % ','.join('{%d,%d,%d,%d}' % a for a in ARRIVE),
            '#define ARKS3_AI_F_X 0x%x   /* Facility list 0x417: 006 meets Bond, plays the X music slot */' % aimap('F', 0x417)]
    (ROOT / 'port/src/port_ark_setup3.h').write_text('\n'.join(out) + '\n')
    (HERE / 'build').mkdir(exist_ok=True); (HERE / 'build' / 'ark_setup3.bin').write_bytes(IMGFULL)
    print('v0.3 merged setup', len(IMG), 'bytes fnv %08x' % W.fnv(IMG), 'ops', len(ops), 'splices', len(spl), 'blob', len(blob),
          'propdefs', NPD, 'hatch', HATCH_PD, 'exit', EXIT, 'aircraft', AIRCRAFT, 'ai lists', len(AIL))
