"""surbunk P3: check the merged setup (sbsetup.build) for dangling / colliding references. Prints ISSUES n."""
import struct, collections, sys
import sbsetup as ss
M = ss.build(); X = ss.parse(M); D = M
iss = []
def bad(*a): iss.append(' '.join(str(x) for x in a))
S, B = ss.setup('S'), ss.setup('B')
NP, NBP, NW, NG = len(X['pads']), len(X['bpads']), len(X['wp']), len(X['wg'])
if NP != len(S['pads']) + len(B['pads']) + len(ss.XPADS) or NBP != len(S['bpads']) + len(B['bpads']): bad('pad counts', NP, NBP)
def padok(p): return 0 <= p < NP or p == 9000 or 10000 <= p < 10000 + NBP
for k, w in enumerate(X['wp']):
    if not 0 <= w['pad'] < NP: bad('wp pad', k, w['pad'])
    if not 0 <= w['group'] < NG: bad('wp group', k)
    for n in w['nb']:
        if not 0 <= n < NW or k not in X['wp'][n]['nb']: bad('wp link not mutual', k, n)
for g, G in enumerate(X['wg']):
    for n in G['nb']:
        if not 0 <= n < NG or g not in X['wg'][n]['nb']: bad('wg link', g, n)
        elif not any(m in X['wg'][n]['wps'] for w in G['wps'] for m in X['wp'][w]['nb']): bad('wg link without wp link', g, n)
    for w in G['wps']:
        if X['wp'][w]['group'] != g: bad('wg member group', g, w)
if sorted(w for G in X['wg'] for w in G['wps']) != list(range(NW)): bad('wp not in exactly one group')
pids = [P['id'] for P in X['paths']]
if len(set(pids)) != len(pids): bad('path ids', pids)
for P in X['paths']:
    for w in P['wps']:
        if not 0 <= w < NW: bad('path wp', P['id'], w)
# propdefs
chrs, tags, objs, objn, flagsS, flagsB = collections.Counter(), {}, set(), [], set(), set()
for p in X['pd']:
    o, t = p['off'], p['type']
    if t in ss.OBJTYPES: objs.add(p['i'])
nS = len(S['pd']) - 1
for p in X['pd']:
    o, t = p['off'], p['type']
    if t == 9:
        cn, pad, body, ai = struct.unpack_from('>HHHH', D, o + 4); chrs[cn] += 1
        if not padok(pad): bad('guard pad', p['i'], pad)
    if t == 22:
        tid, rel = struct.unpack_from('>Hh', D, o + 4)
        if tid in tags: bad('tag dup', tid)
        tags[tid] = p['i'] + rel
        if p['i'] + rel not in objs and X['pd'][p['i'] + rel]['type'] != 46: bad('tag target not object', tid, p['i'] + rel)
    if t == 23: objn.append(ss.u32(D, o + 4))
    if t in (26, 27): (flagsS if p['i'] < nS else flagsB).add(ss.u32(D, o + 4))
    if t in ss.OBJTYPES:
        pad = struct.unpack_from('>h', D, o + 6)[0]; fl = ss.u32(D, o + 8)
        if not fl & 0xC000 and pad >= 0:
            if t == 1 and not pad < NBP: bad('door pad', p['i'], pad)
            if t != 1 and not padok(pad): bad('obj pad', p['i'], pad)
if objn != list(range(9)): bad('objective numbers', objn)
for c, n in chrs.items():
    if n > 1: bad('chrnum dup', c)
# AI
ids = collections.Counter(a['id'] for a in X['ai'])
setchr = set()
for a in X['ai']:
    for o, op, n, v in ss.aiwalk(D, a['list']):
        if n == 'SetMyChrNum': setchr.add(v[0][3])
known = set(chrs) | setchr
OBJBF = ('SetObjectiveBitfield', 'UnsetObjectiveBitfield', 'IFObjectiveBitfieldHas')
for a in X['ai']:
    isB = a['id'] in ss.AI_MAP.values() and a['list'] >= len(S['D'])
    for o, op, n, v in ss.aiwalk(D, a['list']):
        for p, w, q, x in v:
            if p in ('PAD', 'PAD_PRESET') and not padok(x): bad('ai pad', hex(a['id']), n, x)
            if p in ('CHR_NUM', 'CHR_NUM_TARGET') and x < 0xf0 and x not in known: bad('ai chr', hex(a['id']), n, x)
            if p == 'OBJECT_TAG' and x not in tags: bad('ai tag', hex(a['id']), n, x)
            if p == 'PATH_NUM' and x not in pids: bad('ai path', hex(a['id']), x)
            if p == 'AI_LIST_ID' and x > 0x400 and x not in ids: bad('ai list', hex(a['id']), n, hex(x))
            if p == 'OBJ_NUM' and not 0 <= x < 9: bad('ai obj', x)
            if p in ('BITFIELD', 'BITS') and n in OBJBF: (flagsB if isB else flagsS).add(x)
if any(a & b for a in flagsS for b in flagsB): bad('stage flag collision', sorted(flagsS), sorted(flagsB))
dup = [hex(i) for i, n in ids.items() if n > 1 and i != 0x100a]
if dup: bad('ai id dup', dup)
for k, x in enumerate(X['intro']): pass
print('merged %d bytes fnv 0x%08x: pads %d bpads %d wp %d wg %d paths %d ai %d propdefs %d intro %d chrs %d tags %d' % (
    len(M), ss.fnv(M), NP, NBP, NW, NG, len(X['paths']), len(X['ai']), len(X['pd']), len(X['intro']), len(chrs), len(tags)))
for s in iss[:60]: print('  ', s)
print('ISSUES', len(iss))
