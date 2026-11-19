#!/usr/bin/env python3
"""v27.1: every byte of Bunker 3's objective and briefing texts (EN/DE, port_bunker3_game.c)
has a glyph in both Midas font10 files (zurich = menus/briefing, gothic = watch). With font10
off (GE_FONT10=0 / files missing) the ROM fonts are used: not checked here."""
import re, struct, sys, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../..')
FONTS = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/v10/overlay/Data/Fonts/midas'
def codes(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'MF10', path
    n = struct.unpack('<H', d[16:18])[0]
    if n > 400: n = struct.unpack('>H', d[16:18])[0]
    return {d[18 + i * 14] for i in range(n)}, n
def cstr(lit):
    out = bytearray(); i = 0
    while i < len(lit):
        ch = lit[i]
        if ch == '\\':
            m = re.match(r'[0-7]{1,3}', lit[i + 1:])
            if m: out.append(int(m.group(0), 8)); i += 1 + len(m.group(0)); continue
            out.append({'n': 10, '"': 34, '\\': 92}[lit[i + 1]]); i += 2; continue
        out += ch.encode('latin-1'); i += 1
    return bytes(out)
src = open(os.path.join(ROOT, 'port/src/port_bunker3_game.c'), encoding='latin-1').read()
texts = {}
for arr in ('kObjEn', 'kObjDe', 'kBriefEn', 'kBriefDe'):
    m = re.search(r'%s\[[^\]]*\] = \{(.*?)\};' % arr, src, re.S)
    assert m, arr
    texts[arr] = b''.join(cstr(x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1)))
fail = 0
for f in ('zurich.mf10', 'gothic.mf10'):
    cs, n = codes(os.path.join(FONTS, f))
    for arr, b in texts.items():
        miss = sorted({c for c in b if c not in cs and c not in (10, 32)})
        non = sorted({c for c in b if c >= 0x80})
        print('%s %-9s %4d bytes, non-ASCII %s: %s' % (f, arr, len(b), ' '.join('%02X' % c for c in non) or '-', 'ok' if not miss else 'MISSING ' + ' '.join('%02X' % c for c in miss)))
        fail |= bool(miss)
    print('%s: %d glyphs, umlauts %s' % (f, n, ' '.join('%02X' % c for c in (0xC4, 0xD6, 0xDC, 0xE4, 0xF6, 0xFC) if c in cs)))
print('font_check: %s' % ('FAIL' if fail else 'PASS (umlauts render with font10; keep the Latin-1 escapes)'))
sys.exit(1 if fail else 0)
