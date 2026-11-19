"""NPC bot Bunker 3 guard plan v8 (WACHEN_BUNKER3_PLAN_v8.md), the rows as data.
Source: plan v7 (= v3 rows E with the v4 W1 start group, v5 S3_smoker, v6/v7 B1 rifle guard) mapped onto the
live designer data of ef70147 (port_bunker3_geo.h / bunker3_names.json): door waypoints renumbered (-2/-3),
B1_sniper -> B1_maptable, G5 pads re-lettered (rows keep their v3 places: path2->path4, path1->path3, path3->path5).
v8.2 (designer 69a3545): anonymous Room_pathN waypoints are named by place via at(room, x, z) (resolved live;
the designer renumbers them with every room-graph change), so the rows keep their v3 places without a manual remap.
Every name here is checked live by check_v8.py (exists, room, waynet, look, path). Nothing guessed.
Fields: level, room key, type, from (A/S/00/007), pad, behaviour, route (PATROL loop / FLEE target),
stop (route index) + sec, face (+away), alarm (Melder A0x, 0 none), body (override), alt (BUNK stand pad),
prio (plan 3.3 cut order, 99 never), note, ext (v8: idle kind, pair, anchors (route node, anchor, idle), stopAll s, hold)."""
ORD = {'A': 0, 'S': 1, '00': 2, '007': 3}
STUFEN = ['Agent', 'Secret Agent', '00 Agent', '007']
COST = {'STD': 3, 'MAN': 2, 'ELI': 2, 'OFF': 3, 'HVY': 3, 'SNP': 2, 'BOS': 3, 'ZIV': 1}   # chr + weapon + hat (v3 method)
PRISONER = dict(pad='Z1_objective1', room='Z1', cost=1)   # all difficulties, O7 only from SA
def R(lv, room, typ, ab, pad, beh, route=(), stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='', ext=None):
    return dict(level=lv, room=room, type=typ, ab=ab, diff=ORD[ab], pad=pad, beh=beh, route=list(route), stop=stop, sec=sec, face=face,
                away=away, alarm=alarm, body=body, alt=alt, prio=prio, note=note, ext=ext or {})
import b3live as _L
def at(room, x, z, tol=1.0):
    """v8.2: anonymous waypoints (Room_pathN) are renumbered and re-lettered by the designer whenever a room graph
    changes (ef70147, 69a3545: G5_path3/4/5 -> G5_path1/2/3, G5_path4/5 gone). A row that stands on or walks over
    one names it by its place (room key + x/z in BG) and gets the live name of the one waypoint there (<= tol BG).
    Missing or ambiguous -> the run fails (nothing guessed). Named pads (posts, doors, hubs, guards) stay by name."""
    rid = _L.ROOMID[room]
    hit = [i for i, w in enumerate(_L.WP) if w['room'] == rid and ((w['p'][0] - x) ** 2 + (w['p'][2] - z) ** 2) ** 0.5 <= tol]
    if len(hit) != 1 or hit[0] not in _L.WPNAME: raise SystemExit('verteilung_v8 FAIL: no unique named waypoint at %s (%g, %g): %s' % (room, x, z, hit))
    return _L.WPNAME[hit[0]]
ROWS = [
R('E0', 'W1', 'OFF', 'A', 'W1_talk1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=1, body=None, alt=None, prio=99, note='Melder A01, Gespraech mit W1_talk2, Blick Nord (T02 im Ruecken); gibt Feuer (67)', ext={'idle': 'talk', 'pair': 'W1_talk2', 'lighter': ('W1_talk2', 'W1_lightgive_taker')}),
R('E0', 'W1', 'STD', 'A', 'W1_talk2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Gespraech mit W1_talk1 (Zuhoerer), Blick Sued', ext={'idle': 'listen', 'pair': 'W1_talk1'}),
R('E0', 'W1', 'STD', 'A', 'W1_round1', 'PATROL', route=['W1_round1', 'W1_round2', 'W1_round3', 'W1_round4'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Rechteck-Runde, Halt an jedem Punkt (Blick = Pad-look)', ext={'stopAll': 3, 'anchors': [('W1_round2', 'W1_locker', 'locker'), ('W1_round3', 'W2_coldcorner', 'cold')]}),
R('E0', 'O1', 'STD', 'S', 'O1_patrol1', 'PATROL', route=['O1_patrol1', 'O2_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Patrouille O1 ↔ O2'),
R('E0', 'O2', 'STD', '007', 'O2_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='Posten Hallenboden, dreht T27/T13'),
R('E0', 'O2', 'STD', '007', 'O2_gallery', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=1, note='Galeriewache (+501 BG) mit Gewehr, kein Sniper (Rudi: keine Sniper im Bunker)'),
R('E-1', 'K1', 'MAN', 'A', 'K1_bunk1', 'BUNK', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt='K1_sleeper1', prio=99, note='liegt in der Koje (Anim ANIMEXT_BUNK_LIE, Platzhalter ab 52); Rückfall: steht an K1_sleeper1'),
R('E-1', 'K1', 'MAN', 'S', 'K1_bunk3', 'BUNK', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt='K1_sleeper2', prio=9, note='wie oben'),
R('E-1', 'K1', 'MAN', '007', 'K1_bunk5', 'BUNK', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt='K1_sleeper3', prio=4, note='wie oben'),
R('E-1', 'K1', 'MAN', 'S', 'K1_hub', 'PATROL', route=['K1_hub', 'K4_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=9, note='geht K1 ↔ K4 (Spind); vor K1 strecken/gaehnen (K1_front)', ext={'anchors': [('K4_hub', 'K1_front', 'k1_front')]}),
R('E-1', 'K1', 'MAN', 'S', 'K1_guard1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='v8.6 Schichtwechsel 7.5 (Main 12.11.): Raumposten in der Ecke ab SA, weckt einen K1-Schlaefer (78 / 53) und legt sich in die freie Koje (77 -> 52); der Geweckte uebernimmt diesen Posten. Gate B3GD_SHIFT_CHANGE aus: steht hier Wache', ext={'shift': 'relief'}),
R('E-1', 'K5', 'ZIV', '00', 'K5_hub', 'FLEE', route=['K4_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body='BODY_Scientist_2_Female', alt=None, prio=7, note='Sanitäterin (Body 28), flieht nach K4'),
R('E-1', 'K6', 'STD', 'A', 'K6_hub', 'PATROL', route=['K6_hub', 'K6_T19', 'K6_west', 'K6_T35'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Patrouille Regal-Labyrinth K6'),
R('E-1', 'K6', 'STD', '007', 'K6_west', 'PATROL', route=['K6_west', 'K6_T19', 'K6_hub', 'K6_T35'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='2. Patrouille gegenläufig'),
R('E-1', 'M1', 'MAN', 'A', 'M1_seat1', 'SIT', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='isst sitzend (43)'),
R('E-1', 'M1', 'MAN', '00', 'M1_seat6', 'SIT', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=6, note='isst sitzend (43), gegenüber'),
R('E-1', 'M1', 'MAN', '007', 'M1_seat3', 'SIT', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=4, note='isst sitzend (43)'),
R('E-1', 'M1', 'STD', 'S', at('M1', -1680, 1510), 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Aufsicht an der Ausgabe'),
R('E-1', 'M2', 'ZIV', 'A', 'M2_civilian1', 'FLEE', route=['M3_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Koch'),
R('E-1', 'M6', 'MAN', '00', 'M6_seat1', 'SIT', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=6, note='Karten, sitzt (43)'),
R('E-1', 'M7', 'OFF', 'A', 'M7_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=6, body=None, alt=None, prio=99, note='Funker, Melder A06, Blick live vom Pad (c2b0a5b: vom M7-Ausstieg weg, SO)'),
R('E-1', 'A1', 'STD', 'A', 'A1_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=5, body=None, alt=None, prio=99, note='Posten, Melder A05'),
R('E-1', 'A1', 'HVY', '00', 'A1_mg2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='MG-Stellung (Deckung) vor T47 A3/A1, Rücken zu G13; v8.3.2 Pad 14 BG zurück (570, 640), PAD_MOVES'),
R('E-1', 'A3', 'STD', 'S', 'A3_guard2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Raumposten NO-Ecke, Blick in die Halle'),
R('E-1', 'A3', 'STD', '007', 'A3_guard4', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='Raumposten NW-Ecke (an der O7-Route)'),
R('E-1', 'A3', 'ELI', '007', 'A3_hub', 'PATROL', route=['A3_hub', 'A3_T20', 'A3_T45', 'A3_T22'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=2, note='Sucher (läuft Lärmpunkte ab)'),
R('E-1', 'U6b', 'STD', 'A', 'U6b_P06', 'PATROL', route=['U6b_P06', 'U6b_T27'], stop=1, sec=3, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Patrouille U6b, 3 s Halt am Ostende'),
R('E-1', 'U6b', 'STD', '007', 'U6b_hub', 'PATROL', route=['U6b_hub', 'U6b_T27', 'U6b_P06'], stop=1, sec=3, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='2. Patrouille versetzt'),
R('E-1', 'U5a', 'STD', '007', 'U5a_hub', 'PATROL', route=['U5a_P05', 'U5a_hub', 'U5a_P03', 'U5a_hub'], stop=1, sec=4, face='U5a_T21', away=1, alarm=0, body=None, alt=None, prio=5, note='eine Patrouille auf der Stealth-Achse, 4 s Halt'),
R('E-1', 'U2', 'STD', 'S', 'U2_hub', 'PATROL', route=['U2_hub', 'U2_P08', 'U2_hub', 'U2_P01'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Patrouille U2 Ost–West'),
R('E-1', 'L1', 'ZIV', 'A', at('L1', 760, 1643), 'CIV', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Techniker (Body 35) an den Filterbänken'),
R('E-1', 'L1', 'STD', 'S', 'L1_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Posten, 4 s Blick in L2 (Tür T42)'),
R('E-1', 'L3', 'OFF', 'A', 'L3_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=8, body=None, alt=None, prio=99, note='Melder A08 (Ziel O4), Blick nach Westen zu T29/T43, G12 im Rücken (1,4 m)'),
R('E-2', 'V1', 'STD', 'S', 'V1_hub', 'PATROL', route=['V1_hub', 'V1_P09', 'V1_P11'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Patrouille V1'),
R('E-2', 'V1', 'ELI', '007', at('V1', 95, 2350), 'PATROL', route=[at('V1', 95, 2350), at('V1', 135, 2310), 'V2_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=2, note='Sucher V1/V2'),
R('E-2', 'V2', 'STD', 'A', 'V2_hub', 'PATROL', route=['V2_hub', 'V2_P10'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Patrouille V2 kurz'),
R('E-2', 'G1', 'STD', 'A', 'G1_patrol1', 'PATROL', route=['G1_patrol1', 'G3_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Patrouille G1 ↔ G3'),
R('E-2', 'G1', 'STD', '007', 'G1_patrol2', 'PATROL', route=['G1_patrol2', 'G1_west1', 'G1_west2'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='Runde Westteil am Boden: G1_patrol2 → G1_west1 → G1_west2'),
R('E-2', 'G1', 'HVY', '00', 'G1_mg1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='MG-Nest (gebaut) vor T65 T3/G1'),
R('E-2', 'G1', 'HVY', '007', 'G1_mg2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='MG-Stellung vor T53 V2/G1'),
R('E-2', 'G1', 'ZIV', '00', at('G1', 527, 470), 'CIV', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=7, note='Techniker am Generator (steht)'),
R('E-2', 'G2', 'OFF', '00', 'G2_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=7, body=None, alt=None, prio=99, note='Melder A07 (Ziel O5), Blick nach Westen/Süden, G16 im Rücken'),
R('E-2', 'G2', 'ZIV', '007', at('G2', 1143, 480), 'CIV', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='Techniker an der Konsole, steht (kein Sitz-Pad in G2)'),
R('E-2', 'G5', 'OFF', 'A', 'G5_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=10, body=None, alt=None, prio=99, note='Operator/Melder A10 (Ziel O6)'),
R('E-2', 'G5', 'ZIV', 'A', at('G5', -885, 1860), 'CIV', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body='BODY_Scientist_2_Female', alt=None, prio=99, note='Wissenschaftlerin (Body 28) am Rechner, steht (kein Sitz-Pad in G5)'),
R('E-2', 'G5', 'ZIV', '007', at('G5', -805, 1860), 'CIV', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='Wissenschaftler (Body 35), steht'),
R('E-2', 'G5', 'ELI', '00', at('G5', -565, 1860), 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Speznas-Posten Rechenzentrum'),
R('E-2', 'G6', 'OFF', '00', 'G6_hub', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Fernmelder, steht, ruft per Funk (Stimme 8 m)'),
R('E-2', 'G7', 'STD', 'S', 'G7_hub', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Posten Pumpenhaus'),
R('E-2', 'G8', 'STD', '00', 'G8a_patrol1', 'PATROL', route=['G8a_patrol1', at('G8', -1495, 830), at('G8', -1495, 1190)], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Patrouille Labyrinth West'),
R('E-2', 'G8', 'STD', '007', 'G8a_patrol2', 'PATROL', route=['G8a_patrol2', 'G8_hub'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='2. Patrouille West, Südende'),
R('E-2', 'G8', 'STD', '007', at('G8', -535, 1030), 'PATROL', route=[at('G8', -535, 1030), at('G8', -615, 1230), at('G8', -815, 1313), at('G8', -615, 1230)], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=3, note='Patrouille gegenläufig Ost (G8_path3 ↔ G8_path5); Werkbank G9', ext={'anchors': [(at('G8', -815, 1313), 'G9_workbench', 'workbench')]}),
R('E-2', 'G8', 'ELI', '007', 'G8b_ambush1', 'AMBUSH', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=2, note='Hinterhalt in der Sackgasse, reagiert erst ≤ 4 m oder Lärm'),
R('E-3', 'Y1a', 'STD', '007', 'Y1a_hub', 'PATROL', route=['Y1a_hub', 'Y1a_P12'], stop=0, sec=4, face='Y1a_T67', away=0, alarm=0, body=None, alt=None, prio=5, note='Patrouille Y1a, 4 s Halt mit Blick auf T69'),
R('E-3', 'Y1b', 'OFF', '00', 'Y1b_A09', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=9, body=None, alt=None, prio=99, note='Melder A09'),
R('E-3', 'Y1b', 'STD', 'A', 'Y1b_hub', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Posten Blick West'),
R('E-3', 'Z3', 'STD', 'A', 'Z3_post1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=2, body=None, alt=None, prio=99, note='Posten, Melder A02 (Schlüssel ab S), Blick nach Süden zu T70/T75, G19 im Rücken'),
R('E-3', 'Z3', 'STD', 'S', 'Z3_post2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='2. Posten, Blick nach Süden'),
R('E-3', 'Z1', 'STD', 'S', 'Z1_hub', 'PATROL', route=['Z1_hub', 'Z1_T72', 'Z1_hub', 'Z1_T73'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Patrouille Z1 T75 ↔ T74 (an Zelle 3 West vorbei)'),
R('E-3', 'Z2', 'OFF', 'S', 'Z2_seat1', 'SIT', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Verhör-Offizier sitzt am Tisch (43)'),
R('E-3', 'Z2', 'STD', '00', at('Z2', -1145, 973), 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Wache an Tür T74'),
R('E-3', 'A4', 'ELI', '007', 'A4_hub', 'PATROL', route=['A4_hub', at('A4', -105, 60), 'A4_T70'], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=2, note='Sucher im dunklen Archiv'),
R('E-3', 'D1', 'STD', 'A', 'D1_hub', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Posten Dekontamination, Blick nach Osten (G29 liegt im Kamerablick C18)'),
R('E-3', 'D1', 'HVY', '007', 'D1_east', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='Schwere Wache vor B1 (Tür T77)'),
R('E-3', 'B1', 'BOS', 'A', 'B1_officer1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Kommandant (Boss), Schutzweste'),
R('E-3', 'B1', 'STD', 'A', 'B1_guard1', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=99, note='Posten A04, Rücken zu G30 (1,6 m)'),
R('E-3', 'B1', 'STD', 'S', 'B1_post2', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=10, note='Posten A03'),
R('E-3', 'B1', 'ELI', '00', 'B1_wp_north', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Leibwache, Blick zur Tür T77 (nicht auf G31)'),
R('E-3', 'B1', 'ELI', '007', at('B1', 385, 730), 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=5, note='Leibwache 2, Blick zur Tür T77'),
R('E-3', 'B1', 'STD', '00', 'B1_maptable', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Gewehrwache am Kartentisch (kein Sniper), Blick B1_T75; Klemmbrett', ext={'idle': 'clipboard'}),
R('S3', 'S3K', 'STD', '00', 'S3_smoker', 'POST', route=[], stop=-1, sec=0, face=None, away=0, alarm=0, body=None, alt=None, prio=8, note='Raucher am Ansaugturm, bleibt im Kessel (S3K-Waynet-Insel, 9f7280a)', ext={'idle': 'smoke', 'hold': 1}),
]
# v8.3.2 (Main order 12.11., designer c2b0a5b INTEGRATION.md): pads moved at RUNTIME by the NPC hook (b3gdAppend), not
# in the designer data: A1_grate_exit (445, 530) is 152 BG (floor) from A1_mg2 / A1_guard1; these spots give >= 165 BG.
# pad -> (x, z) in BG, same room, y = the designer pad's. check_v832 checks floor, clearance, waynet, exit distance.
# A1_guard1 has no NPC row (no guard stands there in any difficulty); moved anyway so the pad matches the audit spot.
PAD_MOVES = {'A1_mg2': (570.0, 640.0), 'A1_guard1': (281.0, 555.0)}
# v8.4: FLASHLIGHT_UP 70 (Animation Bot bacf6ff, README anim_b3aim / portAnimExtLightRay f0): torch lens at
# (-248, 1464, 163) raw chr-local (10 raw = 1 cm; +X his right, +Z facing), beam (-0.002, 0.819, 0.573) = 55 deg up.
# The generator puts the lamp guard of a CEILING grate where the f0 beam meets the grate centre (horizontal reach =
# (grate y - floor y - lens y) / tan(elev) + lens forward). check_v84 re-reads the live ray table of the anim repo.
LAMP_UP = dict(lens_cm=(-24.8, 146.4, 16.3), dir=(-0.002, 0.819, 0.573), bg_per_m=53.93)
def active(d): return [r for r in ROWS if r['diff'] <= d]
def props(d): return sum(COST[r['type']] for r in active(d)) + PRISONER['cost']
def figures(d): return len(active(d)) + 1
