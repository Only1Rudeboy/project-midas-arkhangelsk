"""stan names of generated tiles (port_ark.c: id 0x5B0000 + k): 'p23296' + letter (k >> 3) + digit (k & 7)."""
import re
from pathlib import Path
def plate_name():
    h = (Path(__file__).resolve().parents[2] / 'src/port_ark_geo.h').read_text()
    k = int(re.search(r'#define ARK_T_PLATE (\d+)', h).group(1))
    return 'p%d%s%s' % (0x5B00, chr(97 + (k >> 3)), str(k & 7) if k & 7 else '')
