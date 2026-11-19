#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Translation v2 generator (Grok Bot, 2026-11-09).

Input : v10_extract.json (EN from assets/obseg/text/*E.c, DE from v10
        port/src/port_lang_de.c, port string pairs g_LangTr)
        de_v2_ovr.py (hand-written v2 German, keyed "Bank.idx")
Output: port_lang_de.c (same layout as v10) + check_report.txt

Rules
 1. start from v10 DE; arrays get the EN length (fills Ltitle 287-301,
    Llen 137-149, Lmisc 68)
 2. terminology normalisation (names as in the game, GoldenEye, Safe, ...)
 3. v2 overrides
 4. lower-case watch duplicates are re-derived from their upper-case
    sibling (acronyms kept); objectives get the EN-style 4-space wrap
 5. subtitle continuation lines get an indent that lines up like EN
 6. checks: Latin-1 only, trailing newline like EN, line widths (Jost
    advance widths) against the widest EN line of the same kind
"""
import json, re, sys, difflib, os
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from de_v2_ovr import OVR, TR_OVR, TR_DROP
from fontTools.ttLib import TTFont

D = json.load(open(os.path.join(HERE, 'v10_extract.json')))
BANKS = D['banks']
TRAIN_EN = {('Ltra', 45): "Locked. You need the heli wagon key.\n",
            ('Ltra', 46): "Heli wagon key\n",
            ('Ltra', 47): "Picked up the heli wagon key.\n",
            ('Larec', 45): "destroy air ventilation units\n",   # control_v14 objective (port_controlpatch.c portControlLang)
            ('Larec', 46): "Natalya: James, I can't breathe! I have\n           to get to the lift!\n"}   # control_v16: air out (portControlLang)

# ---------------------------------------------------------------- widths
_f = TTFont(os.environ.get('JOST_TTF', os.path.join(HERE, 'font', 'Jost.ttf')))  # Jost (OFL), Google Fonts
_cmap = _f.getBestCmap(); _hm = _f['hmtx'].metrics
def width(s, upper=False):
    if upper: s = s.upper().replace('ß', 'SS')
    w = 0
    for ch in s:
        g = _cmap.get(ord(ch))
        w += _hm[g][0] if g else 600
    return w

# ---------------------------------------------------------------- terms
TERMS = [
    (r'Urumows', 'Ourumovs'), (r'Urumow', 'Ourumov'), (r'urumows', 'ourumovs'), (r'urumow', 'ourumov'),
    (r'Mischkin', 'Mishkin'), (r'mischkin', 'mishkin'),
    (r'Grischenko', 'Grishenko'), (r'grischenko', 'grishenko'),
    (r'Arkadi\b', 'Arkady'), (r'arkadi\b', 'arkady'),
    (r'Sewernaja', 'Severnaya'), (r'sewernaja', 'severnaya'),
    (r'Fjodorowna', 'Fyodorovna'), (r'fjodorowna', 'fyodorovna'),
    (r'Goldeneye', 'GoldenEye'),
    (r'Tresor', 'Safe'), (r'tresor', 'safe'),
    (r'Verdecktes Modem', 'Getarntes Modem'), (r'verdecktes Modem', 'getarntes Modem'), (r'verdecktes modem', 'getarntes modem'),
    (r'verdeckten Modem', 'getarnten Modem'), (r'verdeckten modem', 'getarnten modem'),
    (r'Blackbox', 'Flugschreiber'), (r'blackbox', 'flugschreiber'),
]
def norm(s):
    for a, b in TERMS: s = re.sub(a, b, s)
    s = s.replace('Safeschlüssel', 'Safe-Schlüssel').replace('safeschlüssel', 'safe-schlüssel')
    return s

KEEP_CAPS = re.compile(r"^(?:[A-Z0-9]{2,}|[A-Z]|UdSSR)$")
def lower_de(s):
    def tok(m):
        t = m.group(0)
        return t if KEEP_CAPS.match(t) and re.search('[A-Z]', t) else t.lower()
    return re.sub(r"[A-Za-zÄÖÜäöüß0-9]+", tok, s)

def is_lower_style(en):
    if not en: return False
    toks = re.findall(r"[A-Za-z][A-Za-z0-9']*", en)
    if len(toks) < 1 or not re.search('[a-z]', en): return False
    caps = [t for t in toks if re.search('[A-Z]', t) and not KEEP_CAPS.match(t)]
    first = re.search('[A-Za-z]', en).group(0)
    return first.islower() and len(caps) <= max(0, len(toks) // 15)
def flat(s): return re.sub(r'\s+', ' ', s or '').strip().lower()

SPEAKER = re.compile(r"^([A-Za-zÄÖÜäöüß. \-]{2,20}): ")
def lead(s): return len(s) - len(s.lstrip(' '))

def reindent(en, de):
    """subtitle: give DE continuation lines the EN-like indent"""
    el = en.split('\n'); dl = de.split('\n')
    ind = [lead(x) for x in el[1:] if x.strip()]
    if not ind or max(ind) == 0: return de
    em = SPEAKER.match(el[0]); dm = SPEAKER.match(dl[0])
    base = max(set(ind), key=ind.count)
    if em and dm:
        sp = width(' ')
        base = max(0, round(base + (width(dm.group(1) + ': ') - width(em.group(1) + ': ')) / sp))
    out = [dl[0]]
    for x in dl[1:]:
        out.append(x if not x.strip() else ' ' * base + x.lstrip(' '))
    return '\n'.join(out)

def reflow_sub(en, de, maxw):
    """re-wrap a subtitle whose lines are wider than maxw (EN max)"""
    tail = de[len(de.rstrip('\n')):]
    ls = [x.strip() for x in de.rstrip('\n').split('\n')]
    body = ''
    for x in ls:
        if not body: body = x
        elif body.endswith('-') and x[:1].islower(): body = body[:-1] + x
        elif body.endswith('-'): body += x
        else: body += ' ' + x
    probe = reindent(en, 'X\nX')
    ind = lead(probe.split('\n')[1])
    parts = re.findall(r'\S+?-(?=[A-ZÄÖÜa-zäöü]{3})|\S+\s*', body)
    lines = []; cur = ''
    for w in parts:
        pre = ' ' * ind if lines else ''
        cand = cur + w
        if cur and width(pre + cand.rstrip()) > maxw:
            lines.append(cur.rstrip()); cur = w
        else: cur = cand
    lines.append(cur.rstrip())
    return ('\n' + ' ' * ind).join(lines) + tail

def wrap_obj(text, maxw):
    """4-space continuation wrap (watch objectives), measured upper-case"""
    body = text.rstrip('\n'); tail = text[len(body):]
    words = body.replace('\n', ' ').split(); lines = []; cur = ''
    for w in words:
        cand = (cur + ' ' + w).strip()
        pre = '' if not lines else '    '
        if cur and width(pre + cand, True) > maxw:
            lines.append(cur); cur = w
        else: cur = cand
    lines.append(cur)
    return '\n    '.join(lines) + tail

# ---------------------------------------------------------------- build
W_obj = max(width(l, True) for v in BANKS.values() for s in v['en'] if s and '\n    ' in s and len(s) < 80 for l in s.split('\n'))
W_SUB = max(width(l) for v in BANKS.values() for s in v['en'] if s and SPEAKER.match(s) for l in s.split('\n'))
out = {}; report = []; used = set(); DERIVED = []
for name, b in BANKS.items():
    en = list(b['en']); de = list(b['de'])
    if not de and not any(k.startswith(name + '.') for k in OVR): out[name] = None; continue
    for (bn, i), s in TRAIN_EN.items():
        if bn == name and en[i] is None: en[i] = s
    de += [None] * (len(en) - len(de))
    de = [norm(x) if x else x for x in de]
    ovr_idx = set()
    for k, v in OVR.items():
        bn, i = k.split('.'); i = int(i)
        if bn != name: continue
        de[i] = v; ovr_idx.add(i); used.add(k)
    # lower-case duplicates
    for j, e in enumerate(en):
        if j in ovr_idx or not is_lower_style(e) or de[j] is None: continue
        cands = [i for i, x in enumerate(en) if x and i != j and not is_lower_style(x) and de[i]]
        best = None
        for i in cands:
            if flat(en[i]) == flat(e): best = i; break
        if best is None:
            sc = [(difflib.SequenceMatcher(None, flat(en[i]), flat(e)).ratio(), i) for i in cands]
            sc = [x for x in sc if x[0] >= (0.8 if len(e) > 200 else 0.9)]
            if sc: best = max(sc)[1]
        if best is None: continue
        src = lower_de(de[best].replace('\n    ', ' ') if '\n    ' in (de[best] or '') else de[best])
        if len(src) < 100 and ('\n    ' in e or (W_obj and '\n' not in src.rstrip('\n') and width(src.rstrip('\n'), True) > W_obj and not src.rstrip().endswith('.'))):
            src = wrap_obj(src, W_obj if W_obj else 10**9)
        de[j] = src
        DERIVED.append('%s.%d<-%d' % (name, j, best))
    # subtitles indent + trailing newline
    for i, e in enumerate(en):
        if not de[i] or not e: continue
        if SPEAKER.match(e) or ('\n ' in e):
            if '\n    ' in e and is_lower_style(e): pass
            else: de[i] = reindent(e, de[i])
        if SPEAKER.match(e) and any(width(l) > W_SUB for l in de[i].split('\n')):
            de[i] = reflow_sub(e, de[i], W_SUB)
        if e.endswith('\n') and not de[i].endswith('\n'): de[i] += '\n'
        if not e.endswith('\n') and de[i].endswith('\n'): de[i] = de[i].rstrip('\n')
    out[name] = (b['bank'], de, en)
missing = [k for k in OVR if k not in used]
if missing: sys.exit('unused overrides: %r' % missing)

# ---------------------------------------------------------------- checks
W_sub = max(width(l) for n, v in out.items() if v for s in v[2] if s and SPEAKER.match(s) for l in s.split('\n'))
bad = []
USE = json.load(open(os.path.join(HERE, 'setup_text_use.json')))
BRIEF = {n: {flat(x) for x in v[2][:4] if x} for n, v in out.items() if v}
for n, v in out.items():
    if not v: continue
    _, de, en = v
    for i, s in enumerate(de):
        if s is None: continue
        try: s.encode('latin-1')
        except UnicodeEncodeError as ex: bad.append('NON-LATIN1 %s.%d %r' % (n, i, s)); continue
        for ch in '–—„“”‚‘’…':
            if ch in s: bad.append('BAD CHAR %r %s.%d' % (ch, n, i))
        e = en[i] or ''
        if e and SPEAKER.match(e) and '\n' in e.rstrip('\n') or (e and SPEAKER.match(e)):
            for l in s.split('\n'):
                if width(l) > W_sub * 1.0:
                    bad.append('SUB WIDE %s.%d %.0f%% %r' % (n, i, 100.0 * width(l) / W_sub, l))
        if e and i >= 4 and flat(e) not in BRIEF[n]:
            k = '%s.%d' % (n, i)
            top = USE.get(k) == ['top'] or (k not in USE and SPEAKER.match(e))
            lim = 150 if top else 100
            if len(e.encode('latin-1')) > lim: lim = 10**9
            if s.rstrip('\n').count('\n') > max(3, e.rstrip('\n').count('\n')):
                bad.append('MANY LINES %s.%d %r' % (n, i, s))
            if len(s.encode('latin-1')) > lim:
                bad.append('TOO LONG %s.%d %d>%d bytes %r' % (n, i, len(s.encode('latin-1')), lim, s))
        if e is None and s is not None and (n, i) not in TRAIN_EN:
            report.append('NOTE DE without EN %s.%d %r' % (n, i, s))
        if e and s is None: pass
tr = {}
for e, d in D['tr']: tr[e] = d
for e, d in TR_OVR.items(): tr[e] = d
for e in TR_DROP: tr.pop(e, None)
# v9: level/mission names stay English - no port pair may hit one (portTrText
# folds case and ignores a trailing newline), no bank text may translate one.
LEVELNAMES = {x.strip().lower() for x in BANKS['Ltitle']['en'][120:184] if x} - {'random'}
for e in tr:
    if e.strip().lower() in LEVELNAMES: bad.append('LEVEL NAME TRANSLATED (port pair) %r' % e)
for n, v in out.items():
    if not v: continue
    for i, (s_, e_) in enumerate(zip(v[1], v[2])):
        if s_ is not None and e_ and s_ != e_ and (e_.strip().lower() in LEVELNAMES or e_.strip().lower() == 'part'):
            bad.append('LEVEL NAME TRANSLATED %s.%d %r -> %r' % (n, i, e_, s_))
tr = {e: norm(d) for e, d in tr.items()}

# ---------------------------------------------------------------- emit
def cstr(s):
    o = []
    for ch in s:
        c = ord(ch)
        if ch == '\n': o.append('\\n')
        elif ch == '"': o.append('\\"')
        elif ch == '\\': o.append('\\\\')
        elif c < 0x20 or c > 0x7e: o.append('\\%03o' % c)
        else: o.append(ch)
    return '"' + ''.join(o) + '"'
L = ['/* GENERATED by /workspace/ge/lang_v2/gen_de_v2.py (translation v2,',
     ' * based on v10) - do not edit; edit de_v2_ovr.py and regenerate */',
     '#include <ultra64.h>', '']
order = sorted(BANKS, key=lambda n: BANKS[n]['bank'])
nbank = 45; tab = ['NULL'] * nbank; cnt = ['0'] * nbank
for n in order:
    v = out.get(n)
    if not v: continue
    bk, de, en = v
    L.append('static const char *const sDe_%s[%d] = {' % (n, len(de)))
    for i, s in enumerate(de):
        L.append('    /* %d */ %s,' % (i, cstr(s) if s is not None else 'NULL'))
    L.append('};')
    tab[bk] = 'sDe_' + n; cnt[bk] = str(len(de))
L.append('const char *const *const g_LangDeBanks[%d] = {' % nbank)
L += ['    %s,' % t for t in tab]; L.append('};')
L.append('const u16 g_LangDeCounts[%d] = {' % nbank)
L += ['    %s,' % c for c in cnt]; L.append('};')
L.append('const char *const g_LangTr[][2] = {')
for e, d in tr.items(): L.append('    { %s, %s },' % (cstr(e), cstr(d)))
L.append('};')
L.append('const s32 g_LangTrCount = (s32) (sizeof(g_LangTr) / sizeof(g_LangTr[0]));')
dst = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'port_lang_de.c')
open(dst, 'w', encoding='latin-1', newline='\n').write('\n'.join(L) + '\n')

# completeness
tot = filled = nulls = 0
for n, v in out.items():
    if not v: continue
    _, de, en = v
    for i, e in enumerate(en):
        if e is None: continue
        tot += 1
        if de[i] is None: nulls += 1; report.append('EN-ONLY %s.%d %r' % (n, i, e))
        else: filled += 1
rep = ['W_sub=%d W_obj=%d derived-lowercase=%d' % (W_sub, W_obj, len(DERIVED)), 'EN entries %d, DE %d, EN kept (deliberate NULL) %d' % (tot, filled, nulls),
       'port pairs %d' % len(tr), 'overrides %d' % len(OVR), ''] + bad + [''] + report
open(os.path.join(HERE, 'check_report.txt'), 'w', encoding='utf-8').write('\n'.join(rep) + '\n')
print('\n'.join(rep[:5])); print('problems:', len(bad))
for x in bad: print(x)
