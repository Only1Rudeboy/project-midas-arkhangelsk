"""stan name of the laser plate's tile (v0.2.1: a STOCK Dam tile of the ledge, room 59; arkgen.py emits ARK_PLATE_STAN)."""
import re
from pathlib import Path
def plate_name():
    h = (Path(__file__).resolve().parents[2] / 'src/port_ark_geo.h').read_text()
    return re.search(r'#define ARK_PLATE_STAN "([^"]+)"', h).group(1)
