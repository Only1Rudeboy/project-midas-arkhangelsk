"""Bunker 3 layout (BG units = stan units; world = BG / 0.53931433).

Stock Bunker 2 interior: X -2140..930, Z -1340..2750, floors 0/70/81/93.
Layers (only X/Z and DOWN, never up):
  E0  same level as the stock rooms it opens from: West wing (floor 93, from
      room 60), East wing (floor 81, from room 7), South stair head (room 8)
  E-1 floor -420  Versorgungsebene (supply level)
  E-2 floor -840  Technikebene (technical level)
  E-3 floor -1260 Tiefebene (deep level)
Corridors copy the stock Bunker 2 section: 150 wall to wall, 158 high, 15-deep
sloped plinth (walkable 120 = door width), cove light strip, 120x138 doors with
19-deep frames. Rooms are unions of axis-aligned rectangles; doors sit on a
plane shared by both rooms (or on the stock wall for the 3 stock links).
"""
CW, CH, DW, DH = 150, 158, 120, 138
E0W, E0E, E0S, E1, E2, E3 = 93, 81, 81, 420*-1, -840, -1260

ROOMS = {}      # key -> dict
DOORS = []
STAIRS = {}
def room(key, de, en, layer, y, h, rects, kind='room', **kw):
    assert key not in ROOMS, key
    r = dict(key=key, de=de, en=en, layer=layer, y=y, h=h, rects=[tuple(map(float, q)) for q in rects], kind=kind,
             wall=kw.pop('wall', 315), floor=kw.pop('floor', 901), ceil=kw.pop('ceil', 257), fx=kw.pop('fx', []),
             lamps=kw.pop('lamps', 'auto'), amb=kw.pop('amb', None), galleries=kw.pop('galleries', []),
             stripe=kw.pop('stripe', True), plinth=kw.pop('plinth', True), cove=kw.pop('cove', True))
    r.update(kw); ROOMS[key] = r; return r
def door(a, b, axis, c, mid, w=DW, kind='door', y=None, h=None, grate=False):
    """Doorway between rooms a and b on the plane axis=c ('x' -> plane x=c, spans z; 'z' -> plane z=c, spans x).
    kind: 'door' (120x138, frame 295, a door model can be placed by setup), 'open' (passage, full section).
    grate=True: a vent-shaft opening (h high) closed by the stock shootable vent grating, no door, no waypoints."""
    DOORS.append(dict(a=a, b=b, axis=axis, c=float(c), lo=float(mid-w/2), hi=float(mid+w/2), kind=kind, y=y, lidx=len(DOORS), leaves=2))
    if h is not None: DOORS[-1]['h'] = float(h)
    if grate: DOORS[-1]['grate'] = True
def hidden(a, b, axis, c, mid, why_de, why_en, w=DW):
    """Hidden wall: a 120x138 opening without frame, closed by the stock GoldenEye moving wall
    (PROP_ARCHSECDOOR1, Archives), the host wall painted like the panel (1474 below / 1469 above the
    panel's mid line) on both sides. Bond slides it with the action button; no waypoints through it."""
    DOORS.append(dict(a=a, b=b, axis=axis, c=float(c), lo=float(mid-w/2), hi=float(mid+w/2), kind='hidden', y=None, why_de=why_de, why_en=why_en))
    for k in (a, b): ROOMS[k].setdefault('paint', []).append((axis, float(c)))
def stock_door(a, stock, axis, c, mid, stock_plane, y):
    """Doorway cut into a stock wall. c = our room's boundary plane (2 units off the stock wall so
    faces never coincide), stock_plane = stock stan edge (portal plane, as port_controlpatch)."""
    DOORS.append(dict(a=a, b='stock%d' % stock, stock=stock, axis=axis, c=float(c), lo=float(mid-DW/2), hi=float(mid+DW/2),
                      kind='door', y=y, stock_plane=float(stock_plane), lidx=len(DOORS), leaves=2))
def ustair(key, de, en, x0, zn, dirn, ytop, ybot, upper, lower, flat=40):
    """Two-flight dog-leg stair (stock step 11.6 x 19.3): strip A (x0..x0+150) runs away from the near
    end (z=zn) going down from ytop, 150-deep landing at the far end, strip B (x0+170..x0+320) returns
    to the near end at ybot. Doors: A top into `upper`, B bottom into `lower`, both at z=zn."""
    H = ytop - ybot; n = int(round(H/2/11.6)); rise = H/2/n; tread = 19.25
    run = n*tread; L = flat + run + 150
    z0, z1 = (zn, zn+dirn*L)
    rect = (x0, x0+320, min(z0, z1), max(z0, z1))
    STAIRS[key] = dict(x0=x0, zn=zn, dirn=dirn, ytop=ytop, ybot=ybot, n=n, rise=rise, tread=tread, run=run, L=L, flat=flat)
    room(key, de, en, None, ybot, None, [rect], kind='ustair', wall=315, ceil=257)
    door(key, upper, 'z', zn, x0+75, y=ytop)
    door(key, lower, 'z', zn, x0+245, y=ybot)

# =====================================================================  E0 West (floor 93, ceiling <= 251 = room 60)
room('W1', 'Wachstube West', 'West Guard Post', 'E0', E0W, CH, [(-1770, -1510, 600, 874)],
     fx=[('table', -1700, 720, 'x'), ('chairpair', -1700, 720), ('lockers', 'x', -1510+1, 770, 850), ('console', 'z', 600+1, -1765, -1685)])
stock_door('W1', 60, 'z', 874, -1640, 891, E0W)
room('W2', 'Westgang', 'West Corridor', 'E0', E0W, CH, [(-2260, -1770, 724, 874), (-2260, -2110, 200, 724)])
door('W1', 'W2', 'x', -1770, 799)
room('W3', 'Waschraum West', 'West Washroom', 'E0', E0W, CH, [(-2110, -1770, 360, 724)], kind='wc', wall=723, floor=719, ceil=257,
     fx=[('wc_row', 'z', 724, -2050, 3), ('sinks', 'x', -2110, 560, 2)])   # fixtures clear of every doorway
door('W2', 'W3', 'x', -2110, 470)
room('W4', 'Lüfterraum West', 'West Fan Room', 'E0', E0W, CH, [(-1770, -1450, 300, 600)], kind='vent',
     fx=[('wallfan', 'x', -1450, 450, 52), ('duct', 'z', 300, -1700, -1480, 40)])
door('W1', 'W4', 'z', 600, -1610)
door('W3', 'W4', 'x', -1770, 440)
ustair('W5', 'Treppenhaus West', 'West Stairwell', -2260, 200, -1, E0W, E1, 'W2', 'U1')

# =====================================================================  E0 East (floor 81, ceiling <= 278 = room 7)
room('O1', 'Ostgang', 'East Corridor', 'E0', E0E, CH, [(874, 1400, 815, 965)])
stock_door('O1', 7, 'x', 874, 890, 872, E0E)
room('O2', 'Lüftungshalle Ost', 'East Ventilation Hall', 'E0', E1, E0E+CH-E1, [(1400, 2000, 600, 1300)], kind='hall',
     galleries=[((1400, 1550, 600, 1300), E0E)], wall=296,
     fx=[('bigfan', 'x', 2000, 800, 230, -420+200), ('bigfan', 'x', 2000, 1100, 230, -420+200),
         ('duct', 'x', 2000, 700, 1200, 120, -100), ('pipes', 'z', 1300, 1740, 1980, -420)])
door('O1', 'O2', 'x', 1400, 890, y=E0E)
room('O4', 'Waschraum Ost', 'East Washroom', 'E0', E0E, CH, [(1000, 1300, 965, 1265)], kind='wc', wall=723, floor=719,
     fx=[('wc_row', 'z', 1265, 1000, 3), ('urinals', 'x', 1000, 965, 1), ('sinks', 'x', 1000, 1015, 2)])
door('O1', 'O4', 'z', 965, 1150)
ustair('O3', 'Treppenhaus Ost', 'East Stairwell', 1400, 600, -1, E0E, E1, 'O2', 'O2')

# =====================================================================  E0 South (room 8, floor 81, ceiling <= 278)
ustair('S1', 'Treppenhaus Süd', 'South Stairwell', 185, -577, -1, E0S, E1, 'stock8', 'U3b', flat=160)
DOORS[-2].update(b='stock8', stock=8, c=-577.0, stock_plane=-575.0)

# =====================================================================  E-1 Versorgungsebene (floor -420)
room('U1', 'Weststollen', 'West Gallery', 'E-1', E1, CH, [(-2090, -1940, 200, 2450)])
room('U2', 'Nordstollen', 'North Gallery', 'E-1', E1, CH, [(-1940, 500, 2300, 2450)])
door('U1', 'U2', 'x', -1940, 2375, w=CW, kind='open')
room('U3a', 'Südstollen West', 'South Gallery West', 'E-1', E1, CH, [(-1940, -700, -577, -427), (-1940, -1790, -427, 350)])
door('U1', 'U3a', 'x', -1940, 275)
room('U3b', 'Südstollen Ost', 'South Gallery East', 'E-1', E1, CH, [(-700, 520, -577, -427)])
door('U3a', 'U3b', 'x', -700, -502, w=CW, kind='open')
room('U5a', 'Mittelstollen Süd', 'Central Gallery South', 'E-1', E1, CH, [(-400, -250, -427, 1050)])
door('U3b', 'U5a', 'z', -427, -325, w=CW, kind='open')
room('U5b', 'Mittelstollen Nord', 'Central Gallery North', 'E-1', E1, CH, [(-400, -250, 1050, 2300)])
door('U5a', 'U5b', 'z', 1050, -325)
door('U5b', 'U2', 'z', 2300, -325, w=CW, kind='open')
room('U6a', 'Querstollen West', 'Cross Gallery West', 'E-1', E1, CH, [(-1940, -400, 900, 1050)])
door('U1', 'U6a', 'x', -1940, 975)
door('U6a', 'U5a', 'x', -400, 975, w=CW, kind='open')
room('U6b', 'Querstollen Ost', 'Cross Gallery East', 'E-1', E1, CH, [(-250, 1400, 900, 1050)])
door('U5a', 'U6b', 'x', -250, 975, w=CW, kind='open')
door('U6b', 'O2', 'x', 1400, 975, y=E1)
# --- SW block: quarters
room('K1', 'Mannschaftsquartier', 'Barracks', 'E-1', E1, 200, [(-1940, -1190, 400, 900)], kind='barracks',
     fx=[('bunks', 'z', 900, -1900, 4), ('bunks', 'z', 400, -1700, 3), ('lockers', 'x', -1190, 450, 640), ('table', -1560, 650, 'z')])
door('U1', 'K1', 'x', -1940, 660)
door('K1', 'U6a', 'z', 900, -1300)
room('K2', 'Waschraum & WC Unterkunft', 'Quarters Washroom', 'E-1', E1, 190, [(-1190, -700, 400, 900)], kind='wc', wall=723, floor=719,
     fx=[('wc_row', 'z', 900, -1150, 4), ('urinals', 'x', -700, 600, 3), ('sinks', 'x', -1190, 420, 3)])
door('K1', 'K2', 'x', -1190, 760)
door('K2', 'U6a', 'z', 900, -760)
room('K3', 'Duschraum', 'Showers', 'E-1', E1, 190, [(-1190, -850, 100, 400)], kind='wc', wall=723, floor=695,
     fx=[('showers', 'x', -1190, 130, 4)])
door('K2', 'K3', 'z', 400, -1020)
room('K4', 'Spindraum', 'Locker Room', 'E-1', E1, 190, [(-1790, -1190, 100, 400)], kind='locker',
     fx=[('lockers', 'z', 100, -1760, -1665), ('lockers', 'z', 100, -1515, -1300), ('lockers', 'z', 400, -1460, -1220), ('bench', -1500, 250, 'x')])
door('K4', 'K1', 'z', 400, -1600)
door('U3a', 'K4', 'x', -1790, 260)
room('K5', 'Sanitätsraum', 'Infirmary', 'E-1', E1, 190, [(-850, -550, 100, 400)], kind='infirmary',
     fx=[('beds', 'z', 100, -790, 2), ('cabinet', 'x', -850, 140, 240)])   # beds off the K2 doorway (z=400); east strip = vent duct
door('K2', 'K5', 'z', 400, -770)
room('K6', 'Vorratslager', 'Store Room', 'E-1', E1, 220, [(-1790, -400, -427, 100)], kind='store',
     fx=[('shelfmaze', -1790, -400, -427, 100, 7)])
door('U3a', 'K6', 'z', -427, -1440)
door('K6', 'U5a', 'x', -400, -190)
door('K6', 'K4', 'z', 100, -1590)
# --- NW block: mess
room('M1', 'Messe', 'Mess Hall', 'E-1', E1, 230, [(-1940, -1200, 1050, 1750)], kind='mess',
     fx=[('messtables', -1860, -1280, 1150, 1650, 3), ('counter', 'x', -1200, 1100, 1460)])
door('U6a', 'M1', 'z', 1050, -1540)
door('U1', 'M1', 'x', -1940, 1460)
room('M2', 'Küche', 'Kitchen', 'E-1', E1, 200, [(-1200, -750, 1250, 1750)], kind='kitchen',
     fx=[('stoves', 'z', 1750, -1160, -800), ('counter', 'z', 1250, -1150, -900), ('table', -975, 1480, 'x')])
door('M1', 'M2', 'x', -1200, 1690 - 130)
room('M3', 'Kühlraum', 'Cold Store', 'E-1', E1, 190, [(-750, -400, 1450, 1750)], kind='store', amb=0.10,
     fx=[('shelves', 'z', 1750, -720, -430), ('crates', -560, 1530, 2)])
door('M2', 'M3', 'x', -750, 1600)
room('M6', 'Aufenthaltsraum', 'Day Room', 'E-1', E1, 190, [(-1940, -1300, 1900, 2300)], kind='day',
     fx=[('table', -1620, 2100, 'x'), ('shelves', 'x', -1300, 1950, 2250), ('bench', -1800, 2100, 'z')])
door('M6', 'U2', 'z', 2300, -1640)
door('U1', 'M6', 'x', -1940, 2060)
room('M7', 'Funkraum Versorgung', 'Supply Radio Room', 'E-1', E1, 190, [(-1300, -950, 1950, 2300)], kind='radio', amb=0.14,
     fx=[('consoles', 'x', -950, 2000, 2250), ('desk', -1180, 2100)])
door('M7', 'U2', 'z', 2300, -1125)
# --- NE block: ventilation plant
room('L1', 'Lüftungszentrale', 'Ventilation Plant', 'E-1', E1, 320, [(300, 1300, 1300, 2100)], kind='vent', wall=296,
     fx=[('axialfan', 550, 1700, 'z', 150), ('axialfan', 1050, 1700, 'z', 150), ('duct', 'z', 2100, 400, 1200, 110, 150),
         ('filters', 'x', 1300, 1400, 1800), ('pipes', 'z', 1300, 350, 750, E1)])
room('L2', 'Filterkammer', 'Filter Chamber', 'E-1', E1, 200, [(300, 800, 1050, 1300)], kind='vent',
     fx=[('filters', 'z', 1050, 480, 750)])
door('U6b', 'L2', 'z', 1050, 400)
door('L2', 'L1', 'z', 1300, 550)
room('L3', 'Lüftersteuerung', 'Fan Control Room', 'E-1', E1, 200, [(800, 1300, 1050, 1300)], kind='radio',
     fx=[('consoles', 'z', 1050, 850, 1095)])
door('U6b', 'L3', 'z', 1050, 1180)
door('L3', 'L1', 'z', 1300, 1050)
room('L4', 'Abluftkanal', 'Exhaust Duct', 'E-1', E1, 130, [(350, 500, 2100, 2300)], kind='duct', wall=1164, floor=619, ceil=1164,
     stripe=False, cove=False, plinth=False, amb=0.12, lamps=[])
door('L1', 'L4', 'z', 2100, 425, w=CW, kind='open')
door('L4', 'U2', 'z', 2300, 425, w=CW, kind='open')
room('L5', 'Ersatzteillager', 'Spares Store', 'E-1', E1, 200, [(-250, 300, 1600, 2100)], kind='store',
     fx=[('shelves', 'z', 2100, -220, 270), ('crates', 0, 1750, 3)])
door('U5b', 'L5', 'x', -250, 1760)
door('L5', 'L1', 'x', 300, 1860)
# --- SE block: armoury + stores
room('A1', 'Waffenkammer', 'Armoury', 'E-1', E1, 190, [(200, 700, 500, 900)], kind='armoury',
     fx=[('racks', 'z', 900, 240, 375), ('racks', 'z', 900, 525, 615), ('crates', 450, 600, 2)])
door('A1', 'U6b', 'z', 900, 450)
room('A2', 'Munitionslager', 'Ammo Store', 'E-1', E1, 190, [(700, 1100, 500, 750)], kind='store', amb=0.12,
     fx=[('crates', 980, 590, 2), ('racks', 'z', 750, 900, 1060)])
door('A1', 'A2', 'x', 700, 600)
room('A3', 'Lagerhalle', 'Storage Hall', 'E-1', E1, 260, [(-250, 1100, -427, 500)], kind='store',
     fx=[('cratemaze', -250, 1100, -427, 500, 8, [(-250, 520, -427, 200), (520, 680, -427, -250)])])   # SW: open loading zone (O7 ambush 3)
door('U5a', 'A3', 'x', -250, 60)
door('U3b', 'A3', 'z', -427, 60)
door('A3', 'A1', 'z', 500, 360)
ustair('T1', 'Treppenhaus Mitte', 'Central Stairwell', -250, 1050, 1, E1, E2, 'U6b', 'V2')
ustair('T2', 'Treppenhaus Nord', 'North Stairwell', -1500, 2450, 1, E1, E2, 'U2', 'V1')

# =====================================================================  E-2 Technikebene (floor -840)
room('V1', 'Technikstollen', 'Technical Gallery', 'E-2', E2, CH, [(-2100, 250, 2300, 2450), (100, 250, 1050, 2300)])
room('V2', 'Kraftwerksgang', 'Power Gallery', 'E-2', E2, CH, [(-350, 1000, 900, 1050)])
door('V2', 'V1', 'z', 1050, 175, w=CW, kind='open')
room('G1', 'Kraftwerkshalle', 'Generator Hall', 'E-2', E2, 380, [(-250, 1000, -150, 900)], kind='hall', wall=296,
     fx=[('generator', 100, 150, 'x'), ('generator', 100, 550, 'x'), ('generator', 650, 350, 'x'),
         ('pipes', 'x', -250, -150, 300, E2), ('pipes', 'x', -250, 450, 850, E2), ('consoles', 'z', 900, 330, 520), ('catwalk', -250, 1000, 820, 900, E2+200)])
door('V2', 'G1', 'z', 900, 100)
door('V2', 'G1', 'z', 900, 800)
room('G2', 'Schaltwarte', 'Switch Room', 'E-2', E2, 200, [(1000, 1400, 300, 750)], kind='radio',
     fx=[('consoles', 'x', 1400, 350, 650), ('desk', 1150, 550)])
door('G1', 'G2', 'x', 1000, 560)
room('G3', 'Trafokammer', 'Transformer Room', 'E-2', E2, 240, [(1000, 1400, -200, 300)], kind='power', amb=0.14,
     fx=[('transformer', 1200, -50), ('transformer', 1200, 170), ('warnsign', 'x', 1000, 50)])
door('G2', 'G3', 'z', 300, 1200)
door('G1', 'G3', 'x', 1000, 110)
room('G4', 'Kabelschacht Ost', 'East Cable Shaft', 'E-2', E2, CH, [(1000, 1150, 900, 2000)], kind='duct', amb=0.10,
     fx=[('cabletrays', 'x', 1000, 1060, 1990), ('cabletrays', 'x', 1150, 1060, 1990)], deadend='z+')
door('V2', 'G4', 'x', 1000, 975, w=CW, kind='open')
room('G5', 'Rechenzentrum', 'Computer Room', 'E-2', E2, 200, [(-1200, -500, 1800, 2300)], kind='server', amb=0.13,
     fx=[('serverrows', -1200, -500, 1800, 2300, 4)])
door('G5', 'V1', 'z', 2300, -840)
room('G6', 'Fernmeldezentrale', 'Telecoms Centre', 'E-2', E2, 200, [(-500, 0, 1800, 2300)], kind='radio', amb=0.14,
     fx=[('consoles', 'z', 2300, -460, -225), ('desk', -250, 2000)])
door('G5', 'G6', 'x', -500, 1960)
door('G6', 'V1', 'z', 2300, -150)
room('G9', 'Werkstatt', 'Workshop', 'E-2', E2, 200, [(-1200, -500, 1500, 1800)], kind='workshop',
     fx=[('workbench', 'z', 1800, -975, -700), ('crates', -650, 1550, 2), ('lathe', -1100, 1640)])
door('G9', 'G5', 'z', 1800, -1050)
door('G8', 'G9', 'z', 1500, -875)
room('G10', 'Kabelgang West', 'West Cable Gallery', 'E-2', E2, CH, [(-1850, -1700, 1500, 2300)], kind='corridor', amb=0.10,
     fx=[('cabletrays', 'x', -1850, 1520, 2280)])
door('G8', 'G10', 'z', 1500, -1775)
door('G10', 'V1', 'z', 2300, -1775, w=CW, kind='open')
door('V2', 'G8', 'x', -350, 975)
room('G7', 'Pumpenhaus', 'Pump House', 'E-2', E2, 360, [(-2250, -1700, 2450, 2900)], kind='pump', wall=296,
     fx=[('pump', -2050, 2700), ('pump', -1850, 2700), ('basin', -2200, -1750, 2480, 2560), ('pipes', 'z', 2900, -2200, -1750, E2)])
door('V1', 'G7', 'z', 2450, -1900)
# maintenance maze: 11 x 11 blocks of 150 (tunnels 150 wide like the stock corridors)
MAZE = dict(x0=-2000, z0=-150, cell=150, n=11, seed=1997, split=6, h=CH)
room('G8', 'Wartungslabyrinth', 'Maintenance Maze', 'E-2', E2, CH, [], kind='maze', amb=0.10, cols=(0, 11))
ustair('T3', 'Treppenhaus Tief Ost', 'Deep East Stairwell', 300, -150, -1, E2, E3, 'G1', 'Y1b')
ustair('T4', 'Treppenhaus Tief West', 'Deep West Stairwell', -1850, -150, -1, E2, E3, 'G8', 'Y1a', flat=160)   # long landing: vent grating X3 in its east wall

# =====================================================================  E-3 Tiefebene (floor -1260)
room('Y1a', 'Tiefstollen West', 'Deep Gallery West', 'E-3', E3, CH, [(-1900, -500, -200, -50), (-1300, -700, -500, -200)])   # + Wachhalle vor dem Zellentrakt (O7 ambush 1)
room('Y1b', 'Tiefstollen Ost', 'Deep Gallery East', 'E-3', E3, CH, [(-500, 650, -200, -50), (650, 800, -200, 300)])
door('Y1a', 'Y1b', 'x', -500, -125, w=CW, kind='open')
room('Z1', 'Zellentrakt', 'Cell Block', 'E-3', E3, 190, [(-1450, -800, -50, 100), (-1200, -1050, 100, 900),
     (-1450, -1215, 150, 330), (-1215, -1200, 180, 300), (-1450, -1215, 380, 560), (-1215, -1200, 410, 530),
     (-1450, -1215, 610, 790), (-1215, -1200, 640, 760),
     (-1035, -800, 150, 330), (-1050, -1035, 180, 300), (-1035, -800, 380, 560), (-1050, -1035, 410, 530),
     (-1035, -800, 610, 790), (-1050, -1035, 640, 760)], kind='cells', amb=0.12,
     fx=[('cellbunks', (6,)), ('crates', -1010, 55, 1)])   # crate at the junction: Bond's cover over the Z1 alarm posts; west cell 3 (rect 6) has the X4 vent grating: its bunk along the south wall
door('Y1a', 'Z1', 'z', -50, -1125)
room('Z2', 'Verhörraum', 'Interrogation Room', 'E-3', E3, 190, [(-1300, -950, 900, 1150)], kind='interrogation', amb=0.08,
     fx=[('table', -1125, 1030, 'x'), ('chairpair', -1125, 1030)], lamps=[(-1125, 1030)])
door('Z1', 'Z2', 'z', 900, -1125)
room('Z3', 'Wachraum Zellen', 'Cell Guard Room', 'E-3', E3, 190, [(-1750, -1450, -50, 300)], kind='radio',
     fx=[('consoles', 'x', -1750, 0, 250), ('lockers', 'z', 300, -1730, -1640)])
door('Y1a', 'Z3', 'z', -50, -1600)
door('Z3', 'Z1', 'x', -1450, 25)
room('A4', 'Archiv', 'Archive', 'E-3', E3, 220, [(-500, 150, -50, 800)], kind='archive', amb=0.11,
     fx=[('shelfmaze', -500, 150, -50, 800, 8)])
door('Y1b', 'A4', 'z', -50, -140)
room('A5', 'Sonderarchiv', 'Restricted Archive', 'E-3', E3, 190, [(-250, 50, 800, 1000)], kind='archive', amb=0.07,
     fx=[('shelves', 'z', 1000, -230, -10), ('shelves', 'x', 50, 830, 960), ('desk', -170, 925)], lamps=[(-100, 900)])
room('D1', 'Dekontamination', 'Decontamination', 'E-3', E3, 190, [(300, 650, -50, 300)], kind='decon', wall=723, floor=695,
     fx=[('showers', 'x', 300, 130, 2), ('showers', 'x', 650, 0, 3), ('hazard',)])
door('Y1b', 'D1', 'z', -50, 475)
door('D1', 'Y1b', 'x', 650, 200)
room('B1', 'Kommandobunker', 'Command Bunker', 'E-3', E3, 260, [(150, 900, 300, 900)], kind='command', wall=296,
     fx=[('maptable', 525, 600), ('screens', 'z', 900, 250, 800), ('consoles', 'x', 150, 400, 850), ('consoles', 'x', 900, 550, 850)])
door('D1', 'B1', 'z', 300, 475)
room('Y2', 'Notstollen', 'Emergency Tunnel', 'E-3', E3, CH, [(-1900, -1750, -50, 1300), (-1750, -1300, 1150, 1300)], kind='corridor',
     amb=0.08, fx=[('rubble', -1450, 1225)], deadend='x+')
door('Y1a', 'Y2', 'z', -50, -1825)

def _shift_e3(dz=50):
    for k, r in ROOMS.items():
        if r['layer'] == 'E-3':
            r['rects'] = [(a, b, c+dz, d+dz) for a, b, c, d in r['rects']]
            r['fx'] = [_fxshift(f, dz) for f in r['fx']]
            if isinstance(r['lamps'], list): r['lamps'] = [(x, z+dz) for x, z in r['lamps']]
    for d in DOORS:
        ra, rb = ROOMS.get(d['a']), ROOMS.get(d['b'])
        if ra and ra['layer'] == 'E-3' and (rb is None or rb['layer'] == 'E-3'):
            if d['axis'] == 'z': d['c'] += dz
            else: d['lo'] += dz; d['hi'] += dz
_POS = {'mgnest', 'table', 'desk', 'chairpair', 'maptable', 'rubble', 'crates', 'pump', 'transformer', 'lathe', 'generator', 'axialfan', 'bench'}
_AREA = {'shelfmaze', 'cratemaze', 'messtables', 'serverrows', 'basin', 'catwalk'}
_COUNT = {'bunks', 'wc_row', 'urinals', 'sinks', 'showers', 'beds', 'wallfan', 'bigfan', 'warnsign'}
def _fxshift(f, dz):
    """Shift the z arguments of one fixture tuple (signatures in geom.FX.f_*)."""
    f = list(f); t = f[0]
    if t in _POS: f[2] += dz
    elif t in _AREA: f[3] += dz; f[4] += dz
    elif len(f) > 2 and f[1] in ('x', 'z'):
        if f[1] == 'z': f[2] += dz
        elif t in _COUNT: f[3] += dz
        else: f[3] += dz; f[4] += dz
    return tuple(f)
# =====================================================================  vent shaft network (stealth bypasses)
# One duct room per level (a network of 150/100 wide, 110 high crawl ducts at the floor level of the
# rooms it serves; never up). Every branch starts at a vent trunk: the fan rooms W4/O2/L1 or a duct
# fan (wall fan inside the duct, the exhaust collector of that block). Stock Bunker 2 duct textures
# (1164 walls/ceiling, 619 floor) like L4, unlit (only spill from the rooms). Every opening is a
# 120x100 hole closed by the stock shootable vent grating PROP_HATCHSEVX; no waypoints in a duct.
SH_H, GR_H = 110, 100
def shaft(key, de, en, layer, y, rects, fx=()):
    room(key, de, en, layer, y, SH_H, rects, kind='duct', wall=1164, floor=619, ceil=1164,
         stripe=False, cove=False, plinth=False, amb=0.10, lamps=[], shaft=True, fx=list(fx))
def grate(a, b, axis, c, mid, y=None): door(a, b, axis, c, mid, y=y, h=GR_H, grate=True)
# --- E0 West (floor 93): trunk W4 fan room -> guard post W1, washroom W3
shaft('XW', 'Lüftungsschacht West', 'West Vent Duct', 'E0', E0W,
      [(-1935, -1785, 150, 360), (-1935, -1300, 150, 300), (-1450, -1300, 300, 600), (-1510, -1360, 600, 800)])
grate('W4', 'XW', 'z', 300, -1530)
grate('W3', 'XW', 'z', 360, -1860)
grate('W1', 'XW', 'x', -1510, 680)
# --- E0 East (floor 81): trunk O2 (gallery) -> washroom O4
shaft('XE', 'Lüftungsschacht Ost', 'East Vent Duct', 'E0', E0E, [(1300, 1400, 965, 1265)])
grate('O4', 'XE', 'x', 1300, 1050)
grate('XE', 'O2', 'x', 1400, 1200, y=E0E)   # gallery level
# --- E-1 (floor -420): three branches
#  plant branch: trunk L1 / O2 -> fan control L3
#  armoury branch: trunk O2 -> U6b, A1, A3 -> S1 bottom vestibule
#  quarters branches: duct fans (exhaust collectors) -> U1, M1, M7 and K2, K6
shaft('X1', 'Lüftungsschächte Versorgung', 'Supply Level Vent Ducts', 'E-1', E1,
      [(1300, 1720, 1850, 2000), (1570, 1720, 1300, 1850), (1300, 1400, 1050, 1850),
       (700, 1400, 750, 900), (1100, 1250, -577, 750), (520, 1100, -577, -427), (505, 655, -760, -577),
       (-1940, -400, 1750, 1900), (-1200, -1050, 1900, 1950),
       (-700, -400, 400, 900), (-550, -400, 100, 400)],
      fx=[('wallfan', 'x', -400, 1825, 35), ('wallfan', 'x', -400, 650, 35)])
grate('L1', 'X1', 'x', 1300, 1925)
grate('X1', 'O2', 'z', 1300, 1645)
grate('L3', 'X1', 'x', 1300, 1130)
grate('X1', 'O2', 'x', 1400, 825)
grate('U6b', 'X1', 'z', 900, 1000)
grate('A1', 'X1', 'x', 700, 815)
grate('A3', 'X1', 'z', -427, 600)
grate('S1', 'X1', 'x', 505, -660)
grate('U1', 'X1', 'x', -1940, 1825)
grate('M1', 'X1', 'z', 1750, -1600)
grate('X1', 'M7', 'z', 1950, -1125)
grate('K2', 'X1', 'x', -700, 470)
grate('K6', 'X1', 'z', 100, -475)
# --- E-2 (floor -840): duct fans -> G1 / G2 and G5 / V1
shaft('X2', 'Lüftungsschächte Technik', 'Technical Level Vent Ducts', 'E-2', E2,
      [(1000, 1400, 750, 900), (-1350, -1200, 1500, 2300)],
      fx=[('wallfan', 'x', 1400, 825, 35), ('wallfan', 'z', 1500, -1275, 35)])
grate('G1', 'X2', 'x', 1000, 825)
grate('G2', 'X2', 'z', 750, 1320)
grate('X2', 'G5', 'x', -1200, 2000)
grate('X2', 'V1', 'z', 2300, -1275)
# --- E-3 (floor -1260, before the +50 shift): command duct, decon duct (fan), cell duct (fan)
shaft('X3', 'Lüftungsschächte Tiefebene', 'Deep Level Vent Ducts', 'E-3', E3,
      [(800, 1050, -25, 125), (900, 1050, 125, 500), (150, 300, -50, 300), (-1750, -1450, 300, 770),
       (-1530, -1380, -650, -200), (-1380, -1000, -650, -500)],
      fx=[('wallfan', 'z', -50, 225, 35), ('wallfan', 'x', -1450, 400, 35), ('wallfan', 'x', -1000, -575, 35)])
grate('Y1b', 'X3', 'x', 800, 50)
grate('X3', 'B1', 'x', 900, 420)
grate('X3', 'B1', 'z', 300, 225)
grate('X3', 'D1', 'x', 300, 40)
grate('Y2', 'X3', 'x', -1750, 695)
grate('X3', 'Z1', 'x', -1450, 700)
grate('Z3', 'X3', 'z', 300, -1545)
grate('T4', 'X3', 'x', -1530, -230)    # stair landing -> guard-hall duct (stair door: not shifted, post-shift z)
grate('X3', 'Y1a', 'z', -500, -1125)  # rescue viewpoint over O7 ambush 1 (Wachhalle)
# =====================================================================  MG nests: cover at choke points
def mgnest(room, other, mid, dist=200, lat=0):
    """Two stock crates (56 BG = 1 m high) side by side, `dist` inside `room` from its door to `other`
    (the door whose centre along the wall is `mid`), `lat` sideways: the MG gunner kneels behind them
    (setupgen: pad 40 BG further in, line of fire over the crates to the door)."""
    d = [d for d in DOORS if {d['a'], d['b']} == {room, other} and abs((d['lo']+d['hi'])/2 - mid) < 1][0]
    r = ROOMS[room]; q = r['rects']
    inside = lambda x, z: any(a <= x <= b and c <= z <= e for a, b, c, e in q)
    m = (d['lo']+d['hi'])/2
    for sg in (1, -1):
        x, z = (d['c'] + sg*dist, m + lat) if d['axis'] == 'x' else (m + lat, d['c'] + sg*dist)
        if inside(x, z): break
    else: raise SystemExit('mgnest %s/%s: not inside' % (room, other))
    r['fx'].append(('mgnest', x, z, d['axis'], other, mid))
mgnest('G1', 'T3', 375, 230, 210)
mgnest('B1', 'D1', 475, 220, 190)
mgnest('L1', 'L3', 1050, 200, 0)
# =====================================================================  hidden walls (3)
hidden('A4', 'A5', 'z', 800, -100, 'Sonderarchiv hinter dem letzten Regalgang: KGB-Akten, nur für den Kommandanten',
       'Restricted archive behind the last shelf aisle')
hidden('A2', 'A3', 'z', 500, 800, 'Abkürzung der Quartiermeister vom Munitionslager in die Lagerhalle (an Waffenkammer/Kamera C05 vorbei)',
       'Quartermasters\' shortcut from the ammo store into the storage hall')
hidden('G8', 'G1', 'x', -250, 375, 'Zugemauerter alter Wartungsdurchbruch vom Labyrinth in die Kraftwerkshalle (hinter den Rohren)',
       'Bricked-up maintenance breach from the maze into the generator hall')

_shift_e3()
# =====================================================================  door cuts (prop budget, see docs/door_cut_plan.md)
# door_cut_active.json (written by door_cut.py; absent = no cuts): per door (layout index `lidx`) the final state
#   'single': the 120 opening narrowed to one stock leaf (60, centred; the rest is wall of the host room)
#   'open':   no leaf; the opening stays (120, or 60 if it was singled first) as a plain doorway with its frame
import json as _json, pathlib as _pl, math
_CUT = _pl.Path(__file__).parent / 'door_cut_active.json'
CUTS = _json.loads(_CUT.read_text())['doors'] if _CUT.exists() else []
for _c in CUTS:
    _d = DOORS[_c['lidx']]
    assert _d['kind'] == 'door' and not _d.get('grate') and 'stock' not in _d and {_d['a'], _d['b']} == {_c['a'], _c['b']}, _c
    if _c['narrow']:
        _m = (_d['lo'] + _d['hi']) / 2; _d['lo'], _d['hi'] = _m - DW/4, _m + DW/4
    _d['leaves'] = _c['leaves']; _d['cut'] = _c['state']

# =====================================================================  STANDALONE (Option A, PLAN_B3_STANDALONE.md + Nachtrag 1/2)
# Bunker 3 is its own level on the Bunker 2 stage files: no stock room is used any more. Everything above
# stays as built (and door cuts keep their layout index), then this block
#  - closes the three seams to the stock rooms: T01 (W1 north wall) and T02 (O1 east end) become plain wall,
#    T03 (top of S1) leads into a small exit lock S0 (the O9 exit, Main moves the end trigger there);
#  - removes the old floor-level vent network (XW/XE/X1/X2/X3 and their 31 gratings);
#  - adds the snow basin S3K with the rope, the intake tower S3T and the eight Facility-style crawl shafts
#    (inner 43 x 58 BG, Bond is forced to crouch by stan special index 1) with 24 bolted gratings.
SHW, SHH = 43.0, 58.0          # Facility vent section in Bunker BG (80 x 107 cm), PLAN 6.1
SLAB = 7.0                     # ceiling slab between a room and a shaft running on it
STANDALONE = True
_OLD_SHAFTS = ('XW', 'XE', 'X1', 'X2', 'X3')
for _k in _OLD_SHAFTS: del ROOMS[_k]
DOORS[:] = [d for d in DOORS if d['a'] not in _OLD_SHAFTS and d['b'] not in _OLD_SHAFTS and d.get('stock') not in (60, 7)]
for _d in DOORS:
    if _d.get('stock') == 8:           # T03: S1 top -> exit lock S0
        _d['b'] = 'S0'; _d['c'] = -577.0
        for _x in ('stock', 'stock_plane'): _d.pop(_x, None)
room('S0', 'Ausgangsschleuse', 'Exit Lock', 'E0', E0S, CH, [(175, 345, -577, -417)], kind='room', lamps=[(260, -500)],
     fx=[('warnsign', 'z', -417, 260)])
assert not any(str(d['b']).startswith('stock') or d.get('stock') is not None for d in DOORS)

GRATES = []     # the 24 bolted gratings (setupgen: door record + 4 PROP_HATCHBOLT + 4 LockDoor each)
def duct(key, de, en, layer, y, rects, **kw):
    room(key, de, en, layer, y, SHH, rects, kind='duct', wall=671, floor=672, ceil=673, stripe=False, cove=False, plinth=False,
         amb=kw.pop('amb', 0.06), lamps=[], shaft=True, crouch=True, **kw)
def duct_ramp(key, de, en, layer, axis, a0, a1, y0, y1, mid):
    """Straight crawl ramp (43 wide, centre line `mid`) from a0 (floor y0) to a1 (floor y1) along `axis`."""
    lo, hi = mid - SHW/2, mid + SHW/2
    rect = (min(a0, a1), max(a0, a1), lo, hi) if axis == 'x' else (lo, hi, min(a0, a1), max(a0, a1))
    room(key, de, en, layer, min(y0, y1), SHH + abs(y1 - y0), [rect], kind='ramp', wall=671, floor=672, ceil=673, stripe=False,
         cove=False, plinth=False, amb=0.05, lamps=[], shaft=True, crouch=True, ramp=dict(axis=axis, a0=float(a0), a1=float(a1), y0=float(y0), y1=float(y1), lo=lo, hi=hi))
def ceil_y(k): r = ROOMS[k]; return r['y'] + r['h']
def cgrate(name, below, shaft, cx, cz, sx, sz, drop=None, role_de='', role_en=''):
    """Ceiling grating: opening sx (x) x sz (z) in the floor of `shaft` above room `below`. drop = side of the opening
    the drop ramp hangs from ('x-', 'x+', 'z-', 'z+': the edge Bond crawls over), None = observation only."""
    # bug review 12.11.: integer edges (snapped inwards). A .5 edge was rounded differently by the drop tile (round half
    # even) and the shaft stan (shapely precision grid): the z- drop exits M7/A1/L3/B1 had no stan link to their shaft
    rect = (float(math.ceil(cx - sx/2)), float(math.floor(cx + sx/2)), float(math.ceil(cz - sz/2)), float(math.floor(cz + sz/2)))
    sx, sz = rect[1] - rect[0], rect[3] - rect[2]
    yc, yf = ceil_y(below), ROOMS[shaft]['y']
    assert yf - yc >= SLAB - 1e-6, (name, yf, yc)
    g = dict(name=name, kind='ceil', a=below, b=shaft, rect=rect, yc=yc, yf=yf, drop=drop, w=sx, h=sz, role_de=role_de, role_en=role_en,
             pos=(cx, (yc + yf)/2, cz), normal=(0, -1, 0))
    GRATES.append(g)
    ROOMS[shaft].setdefault('floor_holes', []).append(dict(rect=rect, yc=yc, grate=name))
    ROOMS[below].setdefault('ceil_holes', []).append(dict(rect=rect, yf=yf, grate=name))
def wgrate(name, a, b, axis, c, mid, y, w=SHW, h=SHH, role_de='', role_en='', obs=False):
    """Wall grating between room a (where Bond comes from) and shaft b, opening w x h, bottom at y."""
    door(a, b, axis, c, mid, w=w, kind='grate', y=y, h=h, grate=True)
    d = DOORS[-1]; d['name'] = name
    nrm = None
    GRATES.append(dict(name=name, kind='wall', a=a, b=b, door=d, axis=axis, c=float(c), mid=float(mid), y=float(y), w=w, h=h, obs=obs,
                       role_de=role_de, role_en=role_en, pos=(c, y + h/2, mid) if axis == 'x' else (mid, y + h/2, c)))
def open_(a, b, axis, c, mid, w=SHW): door(a, b, axis, c, mid, w=w, kind='open')
def stair_t(key, strip, y):
    """Distance from the near end where the walk ramp of a strip passes height y."""
    S = STAIRS[key]; ymid = S['ytop'] - S['n']*S['rise']; F, run = S['flat'], S['run']
    return F + (S['ytop'] - y)/(S['ytop'] - ymid)*run if strip == 'A' else F + (y - S['ybot'])/(ymid - S['ybot'])*run
def stair_entry_z(key, strip, y):
    S = STAIRS[key]; return S['zn'] + S['dirn']*stair_t(key, strip, y)

H2 = SHW/2
def seg_rects(pts, start_exact=True, end_exact=False):
    """Axis-aligned crawl segments (43 wide) along a centre polyline. Segment i owns its end corner square;
    the first starts exactly on pts[0] (a wall plane), the last ends on pts[-1] (end_exact) or caps H2 past it."""
    out = []
    for i in range(len(pts) - 1):
        (x0, z0), (x1, z1) = pts[i], pts[i+1]
        assert (x0 == x1) != (z0 == z1), (pts[i], pts[i+1])
        last = i == len(pts) - 2
        if z0 == z1:
            d = 1 if x1 > x0 else -1
            a0 = x0 if (i == 0 and start_exact) else x0 + d*H2
            a1 = x1 if (last and end_exact) else x1 + d*H2
            out.append(dict(axis='x', d=d, rect=(min(a0, a1), max(a0, a1), z0 - H2, z0 + H2), L=abs(x1 - x0)))
        else:
            d = 1 if z1 > z0 else -1
            a0 = z0 if (i == 0 and start_exact) else z0 + d*H2
            a1 = z1 if (last and end_exact) else z1 + d*H2
            out.append(dict(axis='z', d=d, rect=(x0 - H2, x0 + H2, min(a0, a1), max(a0, a1)), L=abs(z1 - z0)))
    return out
SHAFTS = {}     # shaft id -> dict(rooms=[...], segs=[(key, length)], bends=n, length=BG)
def route(shaft, layer, y, pts, groups, names, end_exact=False, start_exact=True, tone=None):
    """Rooms along a crawl route: groups = number of segments per room, names = (key, de, en) per room.
    tone = per-room light tone ('cold', 'cool', None) for the cold gradient from the basin."""
    S = seg_rects(pts, start_exact, end_exact); assert sum(groups) == len(S), (shaft, groups, len(S))
    i = 0; keys = []
    for g, (key, de, en) in zip(groups, names):
        duct(key, de, en, layer, y, [s['rect'] for s in S[i:i+g]], tone=(tone or {}).get(key))
        if keys:      # passage at the start of this room's first segment
            s = S[i]; (x, z) = pts[i]
            if s['axis'] == 'x': open_(keys[-1], key, 'x', x + s['d']*H2, z)
            else: open_(keys[-1], key, 'z', z + s['d']*H2, x)
        keys.append(key); i += g
    sh = SHAFTS.setdefault(shaft, dict(rooms=[], length=0.0, bends=0, routes=[]))
    sh['rooms'] += keys; sh['length'] += sum(s['L'] for s in S); sh['bends'] += len(S) - 1; sh['routes'].append([list(p) for p in pts])
    return keys
def chamber(shaft, key, de, en, layer, y, rect, tone=None):
    duct(key, de, en, layer, y, [rect], amb=0.07, tone=tone)
    sh = SHAFTS.setdefault(shaft, dict(rooms=[], length=0.0, bends=0, routes=[])); sh['rooms'].append(key)
    sh['length'] += max(rect[1]-rect[0], rect[3]-rect[2]) - SHW
def ramp_room(shaft, key, de, en, layer, axis, a0, a1, y0, y1, mid):
    duct_ramp(key, de, en, layer, axis, a0, a1, y0, y1, mid)
    sh = SHAFTS.setdefault(shaft, dict(rooms=[], length=0.0, bends=0, routes=[])); sh['rooms'].append(key); sh['length'] += abs(a1 - a0)

# ---------------------------------------------------------------- S3K snow basin + S3T intake tower (N2.1-N2.3)
KESSEL = [(-2130, 660), (-1990, 620), (-1800, 640), (-1700, 720), (-1690, 900), (-1760, 1060), (-1960, 1080), (-2120, 960)]
K_FLOOR, K_CROWN = 340.0, 700.0
TOWER = (-1960.0, -1840.0, 720.0, 840.0)      # N2.3: 120 x 120, y 340..540 outside; the shaft inside runs down to 258
TOWER_IN = TOWER                              # thin plate walls: the grating sits in the north face, the duct mouth in the east face
TOWER_TOP = 540.0
# bug review 12.11.: the anchor sat 1066 = ~70 BG inside the leaning crown (floating); now on the rim (crown at x -1900: z ~1137, y ~692)
ROPE_TOP, ROPE_FOOT = (-1900.0, 692.0, 1131.0), (-1900.0, 340.0, 1058.0)
_kx0, _kx1 = min(p[0] for p in KESSEL), max(p[0] for p in KESSEL); _kz0, _kz1 = min(p[1] for p in KESSEL), max(p[1] for p in KESSEL)
# bookkeeping rects (door sides, stan clip): the basin bounding box minus the tower footprint; the real outline is KESSEL
room('S3K', 'Schneekessel (Surface 3)', 'Snow Basin (Surface 3)', 'S3', K_FLOOR, K_CROWN - K_FLOOR,
     [(_kx0, TOWER[0], _kz0, _kz1), (TOWER[1], _kx1, _kz0, _kz1), (TOWER[0], TOWER[1], _kz0, TOWER[2]), (TOWER[0], TOWER[1], TOWER[3], _kz1)],
     kind='kessel', wall=949, floor=1264, ceil=0, stripe=False, cove=False, plinth=False, lamps=[], amb=0.66, outdoor=True, poly=KESSEL)
room('S3T', 'Ansaugturm', 'Intake Tower', 'S3', 258.0, TOWER_TOP - 258.0, [TOWER_IN], kind='tower', wall=1164, floor=1265, ceil=619,
     stripe=False, cove=False, plinth=False, lamps=[], amb=0.2, tone='cold', shaft=True, crouch=False)
door('S3K', 'S3T', 'z', TOWER_IN[3], -1900.0, w=SHW, kind='grate', y=K_FLOOR, h=SHH, grate=True)
DOORS[-1]['name'] = 'S3_grate_tower'
GRATES.append(dict(name='S3_grate_tower', kind='wall', a='S3K', b='S3T', door=DOORS[-1], axis='z', c=TOWER[3], mid=-1900.0, y=K_FLOOR, w=SHW, h=SHH,
                   pos=(-1900.0, K_FLOOR + SHH/2, TOWER[3]), role_de='Einstieg Turm (Kessel-Seite, 82 BG Fall auf den Turmboden)',
                   role_en='tower entry (basin side, 82 BG drop to the tower floor)', obs=False, bond_side='S3K'))

# ---------------------------------------------------------------- D0 start shaft (N1.2/N2.3, kept straight: Main's intro cameras ride it)
Y_D0 = ceil_y('W1') + SLAB                    # 258
route('D0', 'E0', Y_D0, [(TOWER_IN[1], 780), (-1786, 780)], [1], [('D0a', 'Startschacht (vereist)', 'Start Duct (iced)')], end_exact=True, tone={'D0a': 'cold'})
open_('S3T', 'D0a', 'x', TOWER_IN[1], 780)
chamber('D0', 'D0k', 'Beobachtungskammer W1', 'W1 Observation Chamber', 'E0', Y_D0, (-1786, -1660, 647.5, 827.5), tone='cool')
open_('D0a', 'D0k', 'x', -1786, 780)
route('D0', 'E0', Y_D0, [(-1720, 647.5), (-1720, 520)], [1], [('D0b', 'Startschacht Südast', 'Start Duct South')], tone={'D0b': 'cool2'})
open_('D0k', 'D0b', 'z', 647.5, -1720)
cgrate('W1_grate_obs', 'W1', 'D0k', -1710, 737.5, 60, 75, None, 'Beobachtung W1 (Startgruppe)', 'W1 observation (start group)')
cgrate('W4_grate_exit', 'W4', 'D0b', -1720, 520, 40, 43, 'z+', 'Ausstieg W4 (Schneehaufen darunter)', 'W4 exit (snow drift below)')
ROOMS['W4']['fx'].append(('snowdrift', -1720, 520, 58, 46))

# ---------------------------------------------------------------- D1 quarters shaft: W5 stair -> step -> M1 observation (main) -> M7 exit (branch)
Y_D1 = ceil_y('M1') + SLAB                    # -183
Y_D1S = Y_D1 + 20                             # after the crawl step (-163)
z1 = round(stair_entry_z('W5', 'B', Y_D1))    # -231: entry where the strip-B walk ramp passes -183
route('D1', 'E-1', Y_D1, [(-1940, z1), (-1800, z1), (-1800, 120), (-1660, 120), (-1660, 440)], [2, 2],
      [('D1a', 'Quartierschacht Einstieg', 'Quarters Duct Entry'), ('D1b', 'Quartierschacht Spinde', 'Quarters Duct Lockers')], end_exact=True)
wgrate('D1_grate_in', 'W5', 'D1a', 'x', -1940, z1, Y_D1, role_de='Einstieg W5-Treppe', role_en='W5 stair entry')
ramp_room('D1', 'D1s', 'Quartierschacht Stufe', 'Quarters Duct Step', 'E-1', 'z', 440, 480, Y_D1, Y_D1S, -1660)
open_('D1b', 'D1s', 'z', 440, -1660)
route('D1', 'E-1', Y_D1S, [(-1660, 480), (-1660, 800), (-1600, 800), (-1600, 1020)], [3], [('D1c', 'Quartierschacht Nord', 'Quarters Duct North')], end_exact=True)
open_('D1s', 'D1c', 'z', 480, -1660); DOORS[-1]['y'] = Y_D1S
# M1 opening moved south (N2.6: z 1450) so W5 -> M1 stays under 1700 BG (Rudi 11.11.); Bond kneels at z 1042 looking +z
chamber('D1', 'D1k', 'Beobachtungskammer Messe', 'Mess Observation Chamber', 'E-1', Y_D1S, (-1690, -1510, 1020, 1160))
open_('D1c', 'D1k', 'z', 1020, -1600)
D1_MAIN = SHAFTS['D1']['length']
# NPC review v8.2 (12.11.): the exit moved from (-1125, 2100) (63 BG floor distance from M7_post1) into the dark NW corner of
# the radio room (~200 BG from the lamp): >= 165 BG (floor, x/z) from every guard / post / MG pad; the duct runs straight up x -1272
route('D1', 'E-1', Y_D1S, [(-1510, 1130), (-1380, 1130), (-1380, 1450), (-1272, 1450), (-1272, 1800), (-1272, 1990), (-1272, 2290)], [2, 2, 2],
      [('D1d', 'Quartierschacht Ost', 'Quarters Duct East'), ('D1e', 'Quartierschacht Küche', 'Quarters Duct Kitchen'),
       ('D1f', 'Quartierschacht Funkraum', 'Quarters Duct Radio Room')])
open_('D1k', 'D1d', 'x', -1510, 1130)
cgrate('M1_grate_obs', 'M1', 'D1k', -1600, 1100, 60, 60, None, 'Beobachtung Messe', 'mess hall observation')
cgrate('M7_grate_exit', 'M7', 'D1f', -1272, 2270, 40, 43, 'z-', 'Ausstieg Funkraum', 'radio room exit')

# ---------------------------------------------------------------- D2 weapons shaft: S1 -> amb3 -> A1 exit (stub) -> L3 exit (stub) -> L1 observation
Y_D2 = ceil_y('A3') + SLAB                    # -153
z2 = round(stair_entry_z('S1', 'A', Y_D2))    # -1133
route('D2', 'E-1', Y_D2, [(185, z2), (60, z2), (60, -800), (-170, -800), (-170, -397.5)], [2, 2],
      [('D2a', 'Waffenschacht Einstieg', 'Weapons Duct Entry'), ('D2b', 'Waffenschacht Süd', 'Weapons Duct South')], end_exact=True)
wgrate('D2_grate_in', 'S1', 'D2a', 'x', 185, z2, Y_D2, role_de='Einstieg S1-Treppe', role_en='S1 stair entry')
chamber('D2', 'D2', 'Kammer Hinterhalt 3', 'Ambush 3 Chamber', 'E-1', Y_D2, (-241, -85, -397.5, -217.5))   # N1.1: back wall 46 behind the edge
open_('D2b', 'D2', 'z', -397.5, -170)
D2_LEG1 = SHAFTS['D2']['length']
route('D2', 'E-1', Y_D2, [(-130, -217.5), (-130, 100), (200, 100), (200, 420), (500, 420), (500, 620), (760, 620), (760, 900), (1050, 900), (1050, 1060),
                          (980, 1060), (980, 1300)],
      [2, 2, 2, 2, 3], [('D2c', 'Waffenschacht Lager', 'Weapons Duct Store'), ('D2d', 'Waffenschacht Mitte', 'Weapons Duct Middle'),
                        ('D2e', 'Waffenschacht Waffenkammer', 'Weapons Duct Armoury'), ('D2f', 'Waffenschacht Ost', 'Weapons Duct East'),
                        ('D2i', 'Waffenschacht Lüftung', 'Weapons Duct Plant')], end_exact=True)
open_('D2', 'D2c', 'z', -217.5, -130)
# NPC review v8.2: D2e runs at x 500 (was 450); the armoury stub branches west off it at z 530 (was north at z 641.5), so the
# exit sits in the dim south aisle behind the crate stack and the main duct never passes over the opening
route('D2', 'E-1', Y_D2, [(478.5, 530), (420, 530)], [1], [('D2g', 'Stich Waffenkammer', 'Armoury Stub')])
open_('D2e', 'D2g', 'x', 478.5, 530)
route('D2', 'E-1', Y_D2, [(1050, 1081.5), (1050, 1200)], [1], [('D2h', 'Stich Lüftersteuerung', 'Fan Control Stub')])
open_('D2i', 'D2h', 'z', 1081.5, 1050)
cgrate('O7_amb3_grate', 'A3', 'D2', -150, -307.5, 90, 85, None, 'Überwachung Hinterhalt 3 (Ladezone)', 'ambush 3 watch (loading zone)')
# NPC review v8.2: the exit moved from (450, 700) (55 BG from A1_post1) to the end of the west stub D2g: 152 BG floor distance from
# A1_guard1 / A1_mg2, the maximum in A1 with the guard pads fixed (165 needs the NPC bot to shift one of the two, see report)
cgrate('A1_grate_exit', 'A1', 'D2g', 445, 530, 43, 40, 'x+', 'Ausstieg Waffenkammer', 'armoury exit')
cgrate('L3_grate_exit', 'L3', 'D2h', 1050, 1180, 40, 43, 'z-', 'Ausstieg Lüftersteuerung (O4)', 'fan control exit (O4)')
# NPC review 12.11.: a = room, b = shaft as every other grating (Bond's side stays D2i)
wgrate('L1_grate_obs', 'L1', 'D2i', 'z', 1300, 980, Y_D2, w=SHW, h=ceil_y('L1') - Y_D2 - 3, role_de='Beobachtung Lüftungszentrale (obere Südwand)',
       role_en='ventilation plant observation (upper south wall)', obs=True)
GRATES[-1]['bond_side'] = 'D2i'
# decorative fan vent (C): fixed grille in the D2c floor over the lit store A3 (main route), fan wheel in a collar under it (Main animates)
FANVENT = dict(shaft='D2c', below='A3', pos=(-130.0, 0.0, -40.0), r=17.0, collar=40.0)
ROOMS['D2c']['floor_cut'] = [(-150.0, -110.0, -60.0, -20.0)]
ROOMS['A3'].setdefault('ceil_cut', []).append((-150.0, -110.0, -60.0, -20.0))

# ---------------------------------------------------------------- D4a amb2 post: U5a east wall -> crawl ramp down -> chamber over G1 (floor -453)
Y_D4 = ceil_y('G1') + SLAB                    # -453
ramp_room('D4a', 'D4r', 'Rampe Hinterhalt 2', 'Ambush 2 Ramp', 'E-1', 'x', -250, -150, E1, Y_D4, 780)
route('D4a', 'E-2', Y_D4, [(-150, 780), (-95, 780)], [1], [('D4s', 'Schacht Hinterhalt 2', 'Ambush 2 Duct')], end_exact=True)
chamber('D4a', 'D4a', 'Kammer Hinterhalt 2', 'Ambush 2 Chamber', 'E-2', Y_D4, (-95, 65, 690, 870))
wgrate('D4a_grate_in', 'U5a', 'D4r', 'x', -250, 780, E1, role_de='Einstieg U5a (nur Hinterhalt-2-Posten)', role_en='U5a entry (ambush 2 post only)')
open_('D4r', 'D4s', 'x', -150, 780); DOORS[-1]['y'] = Y_D4
open_('D4s', 'D4a', 'x', -95, 780)
cgrate('O7_amb2_grate', 'G1', 'D4a', 10, 780, 70, 70, None, 'Überwachung Hinterhalt 2 (Kraftwerkshalle)', 'ambush 2 watch (generator hall)')

# ---------------------------------------------------------------- D4b T1 landing -> G2 observation (O5 photo), floor = T1 landing -630
YL = STAIRS['T1']['ytop'] - STAIRS['T1']['n']*STAIRS['T1']['rise']
zl = STAIRS['T1']['zn'] + STAIRS['T1']['dirn']*(STAIRS['T1']['L'] - 75)
route('D4b', 'E-2', YL, [(70, zl), (400, zl), (400, 1200), (750, 1200), (750, 960), (1100, 960), (1100, 700), (1200, 700), (1200, 600)], [2, 2, 4],
      [('D4b', 'Schaltwartenschacht', 'Switch Room Duct'), ('D4c', 'Schaltwartenschacht Mitte', 'Switch Room Duct Middle'),
       ('D4d', 'Schaltwartenschacht Ost', 'Switch Room Duct East')], end_exact=True)
chamber('D4b', 'D4k', 'Beobachtungskammer Schaltwarte', 'Switch Room Observation Chamber', 'E-2', YL, (1110, 1290, 450, 600))
open_('D4d', 'D4k', 'z', 600, 1200)
wgrate('D4b_grate_in', 'T1', 'D4b', 'x', 70, zl, YL, role_de='Einstieg T1-Podest', role_en='T1 landing entry')
cgrate('G2_grate_obs', 'G2', 'D4k', 1200, 520, 60, 60, None, 'Beobachtung Schaltwarte (O5 Foto)', 'switch room observation (O5 photo)')

# ---------------------------------------------------------------- D5 T2 landing -> G5 exit (O6), floor -630
zl5 = STAIRS['T2']['zn'] + STAIRS['T2']['dirn']*(STAIRS['T2']['L'] - 75)
# NPC review 12.11.: the exit moved from (-850, 2050) (63 BG from the operator post G5_post1) into the dark east aisle between
# server rows 3 and 4, half way between the lamp rows: >= 180 BG from every guard / MG / post pad
route('D5', 'E-2', YL, [(-1180, zl5), (-1060, zl5), (-1060, 2600), (-920, 2600), (-920, 2300), (-697, 2300), (-697, 2020)], [2, 2, 2],
      [('D5', 'Rechenzentrumsschacht', 'Computer Room Duct'), ('D5b', 'Rechenzentrumsschacht Mitte', 'Computer Room Duct Middle'),
       ('D5c', 'Rechenzentrumsschacht Süd', 'Computer Room Duct South')])
wgrate('D5_grate_in', 'T2', 'D5', 'x', -1180, zl5, YL, role_de='Einstieg T2-Podest', role_en='T2 landing entry')
cgrate('G5_grate_exit', 'G5', 'D5c', -697, 2040, 40, 43, 'z+', 'Ausstieg Rechenzentrum (O6)', 'computer room exit (O6)')

# ---------------------------------------------------------------- D6 cell shaft: T4 stair -> amb1 -> ramp -> Z1 a -> Z1 b -> Y2 escape (E-3)
Y_D6 = ceil_y('Y1a') + SLAB                   # -1095
Y_D6Z = ceil_y('Z1') + SLAB                   # -1063
z6 = round(stair_entry_z('T4', 'B', Y_D6))    # -582
route('D6', 'E-3', Y_D6, [(-1530, z6), (-1180, z6), (-1180, -496)], [2], [('D6a', 'Zellenschacht', 'Cell Duct')], end_exact=True)
wgrate('D6_grate_in', 'T4', 'D6a', 'x', -1530, z6, Y_D6, role_de='Einstieg T4-Treppe', role_en='T4 stair entry')
chamber('D6', 'D6', 'Kammer Hinterhalt 1', 'Ambush 1 Chamber', 'E-3', Y_D6, (-1270, -1090, -496, -310))
open_('D6a', 'D6', 'z', -496, -1180)
ramp_room('D6', 'D6r', 'Rampe Zellentrakt', 'Cell Block Ramp', 'E-3', 'z', -310, -250, Y_D6, Y_D6Z, -1150)
open_('D6', 'D6r', 'z', -310, -1150)
route('D6', 'E-3', Y_D6Z, [(-1150, -250), (-1150, -35)], [1], [('D6b', 'Zellenschacht Wachhalle', 'Cell Duct Guard Hall')], end_exact=True)
open_('D6r', 'D6b', 'z', -250, -1150); DOORS[-1]['y'] = Y_D6Z
chamber('D6', 'D6c', 'Kammer Zellenkreuzung', 'Cell Junction Chamber', 'E-3', Y_D6Z, (-1180, -994, -35, 145))
open_('D6b', 'D6c', 'z', -35, -1150)
route('D6', 'E-3', Y_D6Z, [(-1100, 145), (-1100, 380), (-1160, 380), (-1160, 549)], [3], [('D6e', 'Schacht Zellengang', 'Cell Corridor Duct')], end_exact=True)
open_('D6c', 'D6e', 'z', 145, -1100)
chamber('D6', 'D6d', 'Kammer Zellengang', 'Cell Corridor Chamber', 'E-3', Y_D6Z, (-1240, -1060, 549, 720))
open_('D6e', 'D6d', 'z', 549, -1160)
# NPC review v8.2: escape exit moved from z 700 (46 BG from Y2_guard2) to z 900 between the lamps (243 BG from the Y2 guards)
route('D6', 'E-3', Y_D6Z, [(-1240, 635), (-1480, 635), (-1480, 900), (-1825, 900)], [3], [('D6f', 'Fluchtschacht Notstollen', 'Emergency Tunnel Escape Duct')])
open_('D6d', 'D6f', 'x', -1240, 635)
# amb1 opening: N2.6 asks 120 x 135 at z -407.5, but Y1a's ceiling only reaches z -450 there -> 120 x 120 at z -390 (edge on the wall line)
cgrate('O7_amb1_grate', 'Y1a', 'D6', -1180, -390, 120, 120, None, 'Überwachung Hinterhalt 1 (Wachhalle)', 'ambush 1 watch (guard hall)')
cgrate('Z1_grate_a', 'Z1', 'D6c', -1100, 55, 120, 60, None, 'Überwachung Z1 Kreuzung', 'Z1 junction watch')
cgrate('Z1_grate_b', 'Z1', 'D6d', -1150, 647.5, 60, 105, None, 'Überwachung/Ausstieg Z1 Zellengang', 'Z1 cell corridor watch / exit')
# Y2 is 158 high (ceiling -1102): a wall grating at -1063 (N2.6) cannot exist -> ceiling grating, escape drop into the tunnel
cgrate('D6_grate_y', 'Y2', 'D6f', -1825, 900, 40, 43, 'x+', 'Fluchtausstieg Y2 Notstollen', 'Y2 emergency tunnel escape exit')

# ---------------------------------------------------------------- D7 command shaft: T3 stair -> B1 exit (floor -993)
Y_D7 = ceil_y('B1') + SLAB                    # -993
z7 = round(stair_entry_z('T3', 'A', Y_D7))    # -442
# NPC review 12.11.: the exit moved from (250, 420) (46 BG from the corner post B1_guard1, 51 from B1_post1) to the dim west
# wall strip beside the map table, between the lamp rows (stealth.py: 5 of 22 exit cells in camera view, before 30/31 at the
# first candidate (400, 860)): >= 165 BG from every guard / post / MG pad
route('D7', 'E-3', Y_D7, [(300, z7), (180, z7), (180, -100), (40, -100), (40, 250), (215, 250), (215, 630)], [2, 2, 2],
      [('D7a', 'Kommandoschacht', 'Command Duct'), ('D7b', 'Kommandoschacht Archiv', 'Command Duct Archive'), ('D7c', 'Kommandoschacht Bunker', 'Command Duct Bunker')])
wgrate('D7_grate_in', 'T3', 'D7a', 'x', 300, z7, Y_D7, role_de='Einstieg T3-Treppe', role_en='T3 stair entry')
# B1 exit: N2.6 (520, 650) lies over the map table (x 415..635, z 530..670) -> NPC review: west wall strip beside the table
cgrate('B1_grate_exit', 'B1', 'D7c', 215, 600, 40, 43, 'z-', 'Ausstieg Kommandobunker', 'command bunker exit')

assert len(GRATES) == 24, len(GRATES)
for g in GRATES:
    g.setdefault('bond_side', g['b'] if g['kind'] == 'ceil' else (g['b'] if ROOMS[g['b']].get('shaft') and g['name'] != 'S3_grate_tower' else g['a']))
    if g['kind'] == 'wall' and g['name'] not in ('S3_grate_tower', 'L1_grate_obs'): g['bond_side'] = g['a']   # entries: Bond comes from the stair/corridor
# N2.6 positions of the plan (for the deviation list in the report)
PLAN_GRATES = {'W1_grate_obs': (-1710, 737.5), 'W4_grate_exit': (-1720, 520), 'M1_grate_obs': (-1600, 1450), 'M7_grate_exit': (-1125, 2100),
               'O7_amb3_grate': (-150, -307.5), 'A1_grate_exit': (450, 700), 'L3_grate_exit': (1050, 1180), 'L1_grate_obs': (1060, 1300),
               'O7_amb2_grate': (10, 780), 'G2_grate_obs': (1200, 520), 'G5_grate_exit': (-850, 2050), 'O7_amb1_grate': (-1180, -407.5),
               'Z1_grate_a': (-1100, 55), 'Z1_grate_b': (-1150, 647.5), 'D6_grate_y': (-1750, 700), 'B1_grate_exit': (520, 650),
               'S3_grate_tower': (-1900, 840), 'D1_grate_in': (-1940, -234.6), 'D2_grate_in': (185, -1131), 'D4a_grate_in': (-250, 780),
               'D4b_grate_in': (70, 1511.5), 'D5_grate_in': (-1180, 2911.5), 'D6_grate_in': (-1530, -589.1), 'D7_grate_in': (300, -430.6)}
# lengths before (straight-leg plan of 428f0a1 + Nachtrag 2) for the report
SHAFT_LEN_BEFORE = {'D0': 330, 'D1': 1700, 'D2': 1700, 'D4a': 260, 'D4b': 2100, 'D5': 1250, 'D6': 1500, 'D7': 1180}   # plan N2.6 legs (D1/D2 'about 1700'), others from the straight N2.6 sketch
