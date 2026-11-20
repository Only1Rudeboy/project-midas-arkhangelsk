"""Arkhangelsk v0.3: check the merged setup image (build/ark_setup3.bin) - every reference points at something."""
import sys, struct, collections
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'surbunk')); sys.path.insert(0, str(HERE))
import sbsetup as S
import arksetup3 as M
D = M.IMGFULL; X = S.parse(D); bad = []
def err(*a): bad.append(' '.join(map(str, a)))
NPAD, NBP = len(X['pads']), len(X['bpads'])
print('pads', NPAD, 'bpads', NBP, 'wp', len(X['wp']), 'wg', len(X['wg']), 'paths', len(X['paths']), 'ai', len(X['ai']), 'pd', len(X['pd']) - 1, 'intro', len(X['intro']))
def okpad(p, what):
    if p == 0xffff or 9000 <= p < 10000: return
    if p >= 10000:
        if p - 10000 >= NBP: err('bpad', p, what)
    elif p >= NPAD: err('pad', p, what)
chrs = set(); tags = collections.Counter(); objs = []; aiids = {a['id'] for a in X['ai']}; pathids = {p['id'] for p in X['paths']}
flagsets = collections.defaultdict(set); keyuse = collections.defaultdict(set)
def lvof(i): return 'D' if i < M.ARKS3_PD_F0 else 'F' if i < M.ARKS3_PD_R0 else 'R' if i < M.T_PD0 else 'T'
M.ARKS3_PD_F0 = M.pdindex('F', 0); M.ARKS3_PD_R0 = M.pdindex('R', 0)
for p in X['pd']:
    o, t, i = p['off'], p['type'], p['i']; lv = lvof(i)
    if t == 9:
        cn, pd_, body, ai, pre, cp = struct.unpack_from('>HHHHHH', D, o + 4)
        if cn in chrs: err('dup chr', hex(cn))
        chrs.add(cn); okpad(pd_, 'guard %d' % i)
        if ai >= 0x400 and ai not in aiids: err('guard ai', hex(ai))
        if pre != 0xffff: okpad(pre, 'preset')
    if t == 22: tags[struct.unpack_from('>H', D, o + 4)[0]] += 1
    if t == 23: objs.append(S.u32(D, o + 4))
    if t in (26, 27): flagsets[lv].add(S.u32(D, o + 4))
    if t in S.OBJTYPES:
        pd_ = struct.unpack_from('>h', D, o + 6)[0]; fl = S.u32(D, o + 8)
        if not fl & 0xc000 and pd_ >= 0: okpad(pd_ + (10000 if t == 1 else 0), 'obj %d type %d' % (i, t))
        if t == 1 and S.u32(D, o + 0x9c): keyuse[lv].add(S.u32(D, o + 0x9c))
dup = [k for k, v in tags.items() if v > 1]
if dup: err('dup tags', dup)
if sorted(objs) != list(range(13)): err('objectives', objs)
specials = set(range(0xf0, 0x100))
for a in X['ai']:
    for o, op, n, v in S.aiwalk(D, a['list']):
        for k, (p, w, q, x) in enumerate(v):
            if p in ('PAD', 'PAD_PRESET'): okpad(x, '%s in %x' % (n, a['id']))
            elif p == 'AI_LIST_ID' and x >= 0x400 and x not in aiids: err('ai ref', hex(x), 'in', hex(a['id']))
            elif p == 'OBJECT_TAG' and x not in tags and n not in ('CameraSwitch',): err('tag', x, n, 'in', hex(a['id']))
            elif p == 'PATH_NUM' and x not in pathids: err('path', x, 'in', hex(a['id']))
            elif p in ('BITFIELD', 'BITS') and n in M.OBJBF:
                i_ = a['id']; lv = 'D' if i_ < 0x415 or 0x1000 <= i_ < 0x1008 else 'F' if i_ < 0x43d or 0x1008 <= i_ < 0x1017 else 'R'
                flagsets[lv].add(x)
for lv in 'DFR':
    m = 0
    for f in flagsets[lv]: m |= f
    flagsets[lv] = m
print('stage flags', {k: hex(v) for k, v in flagsets.items()})
if flagsets['D'] & flagsets['F'] or flagsets['D'] & flagsets['R'] or flagsets['F'] & flagsets['R']: err('flag overlap')
cams = [struct.unpack_from('>H', D, p['off'] + 4)[0] for p in X['pd'] if p['type'] == 22]
for w in X['wp']:
    okpad(w['pad'], 'wp')
    for x in w['nb']:
        if x >= len(X['wp']): err('wp nb', x)
for g in X['wg']:
    for x in g['wps']:
        if x >= len(X['wp']): err('wg wp', x)
print('chrs', len(chrs), 'max', hex(max(chrs)), 'tags', len(tags), 'objectives', sorted(objs), 'door keys', {k: sorted(map(hex, v)) for k, v in keyuse.items()})
print('issues', len(bad))
for b in bad[:40]: print(' ', b)
sys.exit(1 if bad else 0)
