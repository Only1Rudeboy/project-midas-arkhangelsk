"""Bunker 3 docs from the generated setup data: docs/TUEREN.md (door frames, door props, keys) and
docs/STEALTH_BUNKER3.md (cameras, alarms, coverage, dark zones, routes, objectives, shafts, guards).
Inputs build/setup.json (setupgen.py), build/stealth.json (stealth.py), build/bunker3.pkl."""
import json, pickle, math, collections
from pathlib import Path
HERE = Path(__file__).parent; OUT = HERE/'docs'
J = json.load(open(HERE/'build'/'setup.json')); ST = json.load(open(HERE/'build'/'stealth.json'))
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb')); rooms = D['rooms']
SCALE = J['scale']
MODEL = {136: 'PROP_SEV_DOOR3', 138: 'PROP_SEV_DOOR4_WIND', 139: 'PROP_SEV_TRISLIDE', 140: 'PROP_SEV_DOOR_V1', 169: 'PROP_SEVDOORMETSLIDE',
         182: 'PROP_DOORPRISON1', 293: 'PROP_SAFEDOOR'}
DT = {0: 'Schiebetür', 1: 'Dreiteilig (flexi 1)', 2: 'Dreiteilig (flexi 2)', 3: 'Dreiteilig (flexi 3)', 4: 'Rolltor (vertikal)', 5: 'Drehtür'}
def nm(k): return k if str(k).startswith('stock') or k not in rooms else '%s %s' % (k, rooms[k]['en'])
def v3(v): return '(%s)' % ', '.join('%g' % round(x, 1) for x in v)
# ====================================================================== TUEREN.md
fr = J['frames']; doors = [f for f in fr if f['kind'] == 'door']; grates = [f for f in fr if f['kind'] == 'grate']
L = ['# Bunker 3 – Türen (Entwurf offline, NICHT im Spiel getestet)', '',
     'Generiert von `port/tools/bunker3/docgen_setup.py` aus `build/setup.json` (setupgen.py). Maschinenlesbar: `tueren.json`.',
     'Einheiten: BG = Setup-Rohwerte; Welt = BG / %.8f (= BG × %.7f). Mitte = Rahmenmitte (Boden + Höhe/2).' % (SCALE, 1/SCALE), '',
     '## Zusammenfassung', '',
     '* **%d Türrahmen** (%d in Stock-Wänden, %d interne) + **%d Lüftungsgitter-Öffnungen** (%d Schachträume) + **%d versteckte Wände** (Abschnitt unten).' % (len(doors), sum(1 for f in doors if f['stock_wall']), len(doors) - sum(1 for f in doors if f['stock_wall']), len(grates), len({g['a'] if rooms[g['a']].get('shaft') else g['b'] for g in grates}), len(J['hidden'])),
     '* Türrahmen 120 × 138 BG = exakt die Stock-Doppeltür von Bunker 2 (2 Flügel à 60 × 138). Prop-Kürzung (docs/door_cut_plan.md): '
     '**%d Rahmen auf einen Flügel** (Öffnung 60 × 138, Rest Wand), **%d Durchgänge ohne Flügel**; zusammen **%d Türflügel** (= Props).' % (
        sum(1 for f in doors if f.get('n_leaves', 2) == 1), sum(1 for f in doors if f.get('n_leaves', 2) == 0), sum(len(f['leaves']) for f in doors)),
     '* Türmodell überall: Stock-Paar `PROP_SEV_DOOR4_WIND` (Props 46/47 als Vorlage, live kopiert): Schiebetür, verlinkt ±1, Flags 0x40000000, '
     'maxFrac 0.8, Speed 1638, Auto-Zu 300 Frames, Sound 3 – Stock-Verhalten, **kein Schlüssel**, alle Schwierigkeitsgrade.',
     '* Gitter: Stock-Lüftungsgitter `PROP_HATCHSEVX` (Severnaya-Familie, siehe STEALTH_BUNKER3.md), nur Solo.', '',
     '## Stock-Tür-Props in Bunker 2 (ROM-Setup, live konvertiert)', '',
     '| Modell (obj) | Typ | Anzahl | Flügelbreite | Höhe | Dicke | verlinkt | Einsatz in Bunker 3 |', '|---|---|---|---|---|---|---|---|']
for d in J['stock_doors']:
    use = '%d Türflügel in %d Rahmen' % (sum(len(f['leaves']) for f in doors), sum(1 for f in doors if f['leaves'])) if d['obj'] == 138 else ('Vorschlag Zellentüren (Schlüssel)' if d['obj'] == 182 else '–')
    L.append('| %s (%d) | %s | %d | %d | %d | %d | %d | %s |' % (MODEL.get(d['obj'], d['obj']), d['obj'], DT.get(d['doorType'], d['doorType']), d['n'], d['leafW'], d['H'], d['T'], d['linked'], use))
L += ['', '## Rahmen', '', '| ID | Raum A | Raum B | Mitte BG | Mitte Welt | B × H | Normale (A→B) | Modell | Stock-Wand |', '|---|---|---|---|---|---|---|---|---|']
for f in fr:
    L.append('| %s | %s | %s | %s | %s | %g × %g | %s | %s | %s |' % (f['id'], nm(f['a']), nm(f['b']), v3(f['center_bg']), v3(f['center_world']), f['width'], f['height'],
             v3(f['normal']), {2: 'Doppeltür 138 ×2', 1: 'Einzeltür 138 ×1 (gekürzt)', 0: 'Durchgang (gekürzt)'}[f.get('n_leaves', 2)] if f['kind'] == 'door' else 'Gitter HATCHSEVX', 'ja' if f['stock_wall'] else ''))
L += ['', '## Schlüsseltüren (Vorschlag, nicht gesetzt – keyflags bleiben 0)', '',
      'Laufzeit-Türen sind bewusst schlüssellos (Stock-Verhalten, nichts kann den Spieler einsperren). Vorschlag für Main / NPC-Bot:', '',
      '| Bereich | Rahmen | Vorschlag |', '|---|---|---|']
by = collections.defaultdict(list)
for f in fr:
    if f.get('key_suggestion'): by[f['key_suggestion']].append(f['id'])
for k, ids in by.items(): L.append('| %s | %s | %s |' % (k.split(':')[0], ', '.join(ids), k.split(':', 1)[1].strip()))
L += ['', 'Die Lüftungsschächte bleiben als schlüsselfreie Umgehung offen – damit hat jedes verschlossene Ziel einen zweiten Weg (Gitter je Raum: STEALTH_BUNKER3.md).',
      '', '## Lüftungsgitter (%d, `PROP_HATCHSEVX`, schießbar, nur Solo)' % len(grates), '',
      'Öffnung 120 × 100 BG (2,23 × 1,85 m) in der Schachtwand, Gitter-Prop deckt die ganze Öffnung; Schacht 110 BG hoch, Wand/Decke Textur 1164, Boden 619. '
      'Keine Waypoints im Schacht. Der echte Walker kommt durch jede Öffnung (Harness).', '',
      '| Gitter | Schacht | Raum | Mitte BG | Boden BG | Ebene |', '|---|---|---|---|---|---|']
for g in grates:
    sh, ot = (g['a'], g['b']) if rooms[g['a']].get('shaft') else (g['b'], g['a'])
    L.append('| %s | %s | %s | %s | %g | %s |' % (g['id'], nm(sh), nm(ot), v3(g['center_bg']), g['floor_bg'], rooms[sh]['layer']))
L += ['', '## Versteckte Wände (%d, Stock-Schiebewand `PROP_ARCHSECDOOR1`, obj 297)' % len(J['hidden']), '',
      'Öffnung 120 × 138 BG ohne Rahmen; die Wand ist **ein** Flügel auf dem Stock-Schiebetür-Record (Vorlage = Props 46/47, live kopiert), '
      'unverlinkt (linkedDoorOffset 0), Bounding-Box = ganze Öffnung, schlüssellos, alle Schwierigkeitsgrade. Die Wirtswand ist beidseitig '
      'wie das Paneel bemalt (Textur 1474 unten / 1469 oben), damit die Fläche nicht auffällt. Bond schiebt sie mit der Aktionstaste auf '
      '(maxFrac 0.8 ⇒ 96 BG lichte Breite). Keine Waypoints hindurch (Wachen benutzen sie nicht). Walker-Test durch die offene Wand: setupgen + Harness.', '',
      '| ID | Raum A | Raum B | Ebene | Mitte BG | Flügel-Pad BG | Schieberichtung | Grund | Walker |', '|---|---|---|---|---|---|---|---|---|']
for h in J['hidden']:
    L.append('| %s | %s | %s | %s = %g | %s | %s | %s | %s | %s |' % (h['id'], nm(h['a']), nm(h['b']), h['axis'], h['c'], v3(h['center']), v3(h['pos']), v3(h['up']), h['why_de'], 'ok' if h['walk'] else 'FEHLT'))
FM = json.load(open(OUT/'frame_ids_bc9b224.json'))['map']
L += ['', '## Rahmen-IDs: Stand bc9b224 → jetzt', '',
      'Durch das Zusammenlegen von G8a/G8b zu **G8** und den Wegfall der Tür K5/U5a (dort läuft jetzt der Schacht X1) haben sich die '
      'Nummern ab T36 verschoben; die Gitter sind neu durchnummeriert. Wer IDs aus dem NPC-Plan v2 (bc9b224) benutzt, bitte umschlüsseln '
      '(maschinenlesbar: `frame_ids_bc9b224.json`). Getter per Name sind davon nicht betroffen.', '',
      '| bc9b224 | jetzt | Räume |', '|---|---|---|']
for m in FM:
    if m['old'] != m['new']: L.append('| %s | %s | %s / %s |' % (m['old'], m['new'] or '– (entfallen/zusammengelegt)', m['a'], m['b']))
_seen = {m['new'] for m in FM}
for f in fr:
    if f['id'] not in _seen: L.append('| – (neu) | %s | %s / %s |' % (f['id'], f['a'], f['b']))
(OUT/'TUEREN.md').write_text('\n'.join(L) + '\n')
# ====================================================================== STEALTH_BUNKER3.md
RS = ST['roomstat']; cams = ST['cams']; alarms = ST['alarms']
CAMBY = collections.defaultdict(list); ALBY = collections.defaultdict(list)
for c in cams: CAMBY[c['room']].append(c['id'])
for a in alarms: ALBY[a['room']].append(a['id'])
def boxs(bs): return '; '.join('x %g..%g, z %g..%g' % (b['x'][0], b['x'][1], b['z'][0], b['z'][1]) for b in bs) or '–'
ROUTES = ST['routes']
RT_BY = collections.defaultdict(list)
for oid, rr in ROUTES.items():
    for i, r in enumerate(rr):
        for k in r[0]: RT_BY[k].append('%s/%d' % (oid, i + 1))
L = ['# Bunker 3 – Stealth (nur Solo-Story, nie Multiplayer) – Entwurf offline, NICHT im Spiel getestet', '',
     'Generiert von `docgen_setup.py` aus `build/stealth.json` (stealth.py) und `build/setup.json`. Ein Bild: `stealth_overview.png` '
     '(Kamera-Abdeckung + Stealth-Routen, beschriftet „Entwurf offline, NICHT im Spiel“). Alles andere steht in Tabellen.', '',
     '## Regeln, nach denen gerechnet wurde (Engine-Code, nicht geschätzt)', '',
     '* Kamera (propobj.c, CCTV-Tick): Basisrichtung = Montage → Look-Pad, Schwenk zwischen unkD0 und unkCC = **±30°** (Stock-Bunker-2-Kamera, '
     'Vorlage live gesucht: Rohwert 0x1555/−0x1555), Sichtkegel **±45°** um die aktuelle Richtung, **keine Reichweitengrenze** (unkE8 = −100), '
     'Sichtlinie = `stanTestLineUnobstructed` (2D über den Boden). Abgedeckt = irgendwann im Schwenk sichtbar (±75°).',
     '* Raster 25 BG, Abdeckung = Anteil der Bodenzellen. Dunkelzone = gebackene Bodenvertex-Helligkeit < 0.25.',
     '* Gezählt werden nur **unsere** Kameras/Alarme: `portBunker3StealthCount(PROPDEF_CCTV|PROPDEF_ALARM, &zerstört)` liest live über die '
     'angehängten Setup-Records – keine fest verdrahteten Zahlen.', '',
     '## Kameras (%d, Stock-CCTV obj 24, Vorlage live kopiert)' % len(cams), '',
     '| ID | Raum | Montage BG (x, y, z) | Blick auf (x, z) | Gierwinkel | Abdeckung Raum |', '|---|---|---|---|---|---|']
for c in cams:
    L.append('| %s | %s | %s | (%g, %g) | %.0f° | %.0f %% |' % (c['id'], nm(c['room']), v3(c['mount']), c['look'][0], c['look'][2], c['yaw'], 100 * RS[c['room']]['cov']))
L += ['', '## Alarmanlagen (%d, `PROP_ALARM2` als Wandalarm wie Bunker 1, Bunker 2 hat keine)' % len(alarms), '',
      '| ID | Raum | Position BG | Wandnormale | Zweck |', '|---|---|---|---|---|']
WHY = {'W1': 'Wachstube (Wachposten)', 'Z3': 'Wachraum Zellentrakt', 'B1': 'Kommandobunker', 'A1': 'Waffenkammer', 'M7': 'Wachposten Mannschaftstrakt',
       'G2': 'Schaltwarte', 'L3': 'Lüftersteuerung', 'Y1b': 'Wachposten Tiefstollen'}
for a in alarms: L.append('| %s | %s | %s | %s | %s |' % (a['id'], nm(a['room']), v3(a['pos']), v3(a['up']), WHY.get(a['room'], '')))
L += ['', '## Pro Raum: Kameras, Abdeckungslücken, Alarme, Dunkelzonen, Routen', '',
      'Nur Räume mit Kamera, Alarm, Dunkelzone oder Zielroute. Lücken = größte unbeobachtete Flächen (BG-Rechtecke).', '',
      '| Raum | Ebene | Kameras | Abdeckung | Lücken (unbeobachtet) | Alarme | Dunkel | Dunkelzonen | Routen |', '|---|---|---|---|---|---|---|---|---|']
for k, r in rooms.items():
    s = RS.get(k)
    if not s: continue
    if not (CAMBY[k] or ALBY[k] or s['darkzones'] or RT_BY[k]): continue
    L.append('| %s | %s | %s | %s | %s | %s | %.0f %% | %s | %s |' % (nm(k), r['layer'], ', '.join(CAMBY[k]) or ('(%s)' % ', '.join(s['cams']) if s['cams'] else '–'),
             '%.0f %%' % (100 * s['cov']) if s['cams'] else '0 %', boxs(s['gaps']) if s['cams'] else 'ganzer Raum', ', '.join(ALBY[k]) or '–',
             100 * s['dark'], boxs(s['darkzones']), ', '.join(dict.fromkeys(RT_BY[k])) or '–'))
L += ['', 'Kameras in Klammern: sehen von einem offenen Nachbarraum herein.', '',
      '## Ziele (max. 10, nach Schwierigkeit)', '', '| ID | Ziel (DE) | Objective (EN, im Spiel) | Raum | Agent | Secret Agent | 00 Agent | 007 |', '|---|---|---|---|---|---|---|---|']
for oid, de, en, k, dif in ST['obj']:
    L.append('| %s | %s | %s | %s | %s | %s | %s | %s |' % (oid, de, en, nm(k) if k else '–', *('✔' if x in dif else '' for x in ('a', 'sa', '00', '007'))))
L += ['', '* Agent 4 Ziele, Secret Agent 6, 00 Agent 8, 007 alle 9.',
      '* O1/O2 zählen live `portBunker3StealthCount` (alle unsere Kameras bzw. Alarme zerstört). O3 = Engine-Alarm nie ausgelöst (Main/NPC-Bot).', '',
      '## Routen zu jedem Ziel (je 2, Raumfolge; Route 2 = Stealth-Route mit wenig Kamera-Abdeckung)', '', '| Ziel | Route | Räume | Türen/Gitter |', '|---|---|---|---|']
for oid, rr in ROUTES.items():
    for i, r in enumerate(rr):
        L.append('| %s | %d%s | %s | %s |' % (oid, i + 1, ' (Stealth)' if i else ' (direkt)', ' → '.join(r[0]), ', '.join(r[1])))
NAMED = {e['name']: e for e in J['named']}
NLEAF = sum(len(f['leaves']) for f in doors)
GR = {g['id']: g for g in ST['grates']}
def cm(bg): return '%.0f cm' % (bg / SCALE)
def mm(bg): return '%.1f m' % (bg / SCALE / 100)
L += ['', '## Lüftungsschächte und Gitter', '',
      'Schächte sind **kein** Teil des Wachen-Wegnetzes: keine Waypoints darin, keine Links hinein (Harness prüft: 0 Waypoints in den Schachträumen). '
      'Schacht 110 BG (2,04 m) hoch, Öffnung 120 × 100 BG – Bond passt aufrecht hindurch (GoldenEye hat kein Kriechen); keine Schachtdecke liegt über der '
      'Decke des Stock-Raums, aus dem der Flügel abgeht (checks.py „ceiling“). Jede Öffnung hat ein schießbares Gitter `PROP_HATCHSEVX`; '
      'der echte Walker kommt durch jede Öffnung (Harness, %d Öffnungen).' % len(ST['grates']), '',
      '### Schachtnetz', '',
      'Ein Schachtraum je Ebene; er zerfällt in getrennte Teilstücke (die Gänge der Ebene trennen sie). Netztest: Flutfüllung über den Schachtboden '
      '(stealth.py) **und** über die echte Stan im Harness – jedes Teilstück verbindet mindestens 2 Öffnungen, kein Sackgassen-Schacht.', '',
      '| Schacht | Teil | Öffnungen | verbindet |', '|---|---|---|---|']
for e in ST['shaftnet']:
    L.append('| %s | %d | %s | %s |' % (nm(e['shaft']), e['part'], ', '.join(e['openings']), ' ↔ '.join(e['rooms'])))
L += ['', '### Öffnungen (Kamerablick = eine unserer Kameras sieht den Boden bis 80 BG vor der Öffnung)', '',
      '| Gitter | Schacht | Raum | Position BG | Nächster Wachen-Waypoint | Abstand | Nächster Wachposten (Name) | Abstand | Im Kamerablick | Kameras |', '|---|---|---|---|---|---|---|---|---|---|']
for e in ST['shaftexit']:
    g = GR[e['grate']]; sh = g['b'] if rooms[g['b']].get('shaft') else g['a']
    L.append('| %s | %s | %s | %s | %s (#%d) | %.0f | %s | %s | **%s** | %s |' % (e['grate'], sh, nm(e['room']), v3(g['pos']), e['wpname'], e['wp'], e['dist'],
             e['guard'] or '–', '%.0f' % e['guard_dist'] if e['guard'] else '–', 'ja' if e['seen'] else 'nein', ', '.join(e['cams']) or '–'))
OBJR = {o[3] for o in ST['obj'] if o[3]}; CAMR = {c['room'] for c in cams}; ALR = {a['room'] for a in alarms}
GRR = collections.defaultdict(list)
for e in ST['shaftexit']: GRR[e['room']].append(e)
WC = [k for k, r in rooms.items() if r['kind'] == 'wc' and 'Dusch' not in r['de']]
GUARDR = sorted({e['room'] for e in J['named'] if e['role'] in ('post', 'guard') and not rooms[e['room']].get('shaft')} & {k for k in rooms if rooms[k]['kind'] not in ('ustair',)})
L += ['', '### Pflichträume mit Gitter (Zielräume, Kamera-/Alarmräume, Wachräume, WCs)', '',
      '| Raum | Grund | Gitter | davon im toten Winkel |', '|---|---|---|---|']
for k in rooms:
    why = [w for w, S_ in (('Ziel', OBJR), ('Kamera', CAMR), ('Alarm', ALR), ('WC', set(WC))) if k in S_]
    if 'Wach' in rooms[k]['de']: why.append('Wachraum')
    if not why: continue
    ex = GRR.get(k, [])
    L.append('| %s | %s | %s | %s |' % (nm(k), ', '.join(why), ', '.join(e['grate'] for e in ex) or '**keins**', ', '.join(e['grate'] for e in ex if not e['seen']) or '–'))
L += ['', 'Ausnahme O1 Ostgang: ein Gang (kein Raum), seine Kamera %s überwacht den Gang' % ', '.join(CAMBY['O1']) + '; O2 selbst hat 3 Gitter. '
      'Ein eigenes Gitter in O1 bräuchte ein weiteres Portal – das Portal-Budget ist mit 123/123 erschöpft. K3 Duschraum zählt nicht als WC; er liegt direkt an K2 (WC, Gitter).',
      '', '**Jeder Zielraum hat mindestens einen Schachtausgang im toten Winkel** (stealth.py bricht sonst ab).', '',
      '### Texturen (Vorgabe: keine Facility-Texturen)', '',
      '* Schächte: Wand/Decke 1164, Boden 619 – Bunker 2s eigene Lüftungskanal-Texturen, keine Zierleisten/Lampen, Grundlicht 0.10 (dunkel).',
      '* Gitter: Facility hat **kein** Gitter-Prop. Das Stock-Lüftungsgitter ist `PROP_HATCHSEVX` aus Severnaya (eigene Textur) ⇒ passt ohne Retexturierung.']
# ---------------------------------------------------------------- hidden walls
L += ['', '## Versteckte Wände (%d)' % len(J['hidden']), '',
      'Stock-Schiebewand `PROP_ARCHSECDOOR1` (Archives) auf einer bemalten Wirtswand (1474/1469), Details in TUEREN.md. Keine Waypoints hindurch; '
      'Wachen kennen sie nicht. Walker-Test durch die geöffnete Wand: setupgen (Laufweg-Prüfung) + Harness (echter Walker).', '',
      '| ID | zwischen | Grund (Spielwelt) | Spielerischer Nutzen | Getter |', '|---|---|---|---|---|']
USE = {'H01': 'einziger Türweg ins Sonderarchiv A5 (Geheimziel); zweiter Weg nur über Schacht', 'H02': 'Abkürzung Waffenkammer A2 → Lagerhalle A3 an der Kamera vorbei',
       'H03': 'Labyrinth G8 → Kraftwerkshalle G1 hinter den Generatoren, umgeht die Tür T65'}
for h in J['hidden']:
    L.append('| %s | %s ↔ %s | %s | %s | `portBunker3PadByName("%s")`, `portBunker3HiddenPad(%d)` |' % (h['id'], nm(h['a']), nm(h['b']), h['why_de'], USE.get(h['id'], ''), h['id'], int(h['id'][1:]) - 1))
# ---------------------------------------------------------------- alarm rules
L += ['', '## Alarm-Regeln (Rudi; Logik bei Main / NPC-Bot)', '',
      '* **Alarmtafel (PROP_ALARM2) zerschießen/abschalten stoppt nur den Ton** – der Alarm bleibt ausgelöst (Engine-Zustand), O3 ist trotzdem verloren.',
      '* **Alarm vor dem Öffnen der Zelle**: der Gefangene lebt, es kommen Zusatzwachen vor die Zelle (Pads `Z1_alarm1`–`Z1_alarm4`), **O3 ist verloren**. Die Zelle bleibt erreichbar (Deckung `Z1_cover1`).',
      '* **Alarm während der Flucht** (Zelle offen, Gefangener unterwegs): **der Gefangene ist tot, O7 ist verloren.**',
      '* **O7 zählt nur, wenn der Gefangene S1 lebend erreicht** (`S1_exit` = `O7_route33`, Raum `portBunker3RoomByKey("S1")`).',
      '* O7 gibt es ab **Secret Agent** (auf Agent nicht). Die Logik (Zustände, Spawns, Tod, Zielauswertung) gehört dem NPC-Bot bzw. Main – wir liefern Pads, Räume, Getter.']
# ---------------------------------------------------------------- O7 route
RT = [NAMED[n] for n in J['route']]
L += ['', '## O7 Fluchtroute Z1 → S1 (%d Pads, %.0f BG = %s)' % (len(RT), J['route_len'], mm(J['route_len'])), '',
      'Nur Türen und Treppen (keine Schächte, keine versteckten Wände). Walker-Test mit Sprint-Radius 24 BG: setupgen (Laufweg mit 24 BG seitlichem Abstand) '
      'und Harness (echter Walker auf der Mittellinie **und** ±24 BG parallel, alle Segmente). Kein Knick über 90°, keine Engstelle unter 48 BG + Wandabstand. '
      'Getter: `portBunker3PadByName("O7_routeNN")`, Ziel zusätzlich `S1_exit`.', '',
      '| # | Pad | Raum | Position BG | Knick | Hinweis |', '|---|---|---|---|---|---|']
for e in RT:
    L.append('| %d | %s%s | %s | %s | %.0f° | %s |' % (e['seq'], e['name'], ' (= S1_exit)' if e['alias'] else '', e['room'], v3(e['pos']), e['turn'], e['note']))
L += ['', 'Wachposten an der Route (≤ 250 BG, gleiche Ebene, %d): %s.' % (len(J['route_posts']), ', '.join(J['route_posts']))]
RG = J['ring']
L += ['', '### LD9: Umzingelungs-Ring entlang der Route (offline)', '',
      'Je Route-Pad 4 Ringpunkte in 140 cm (75,5 BG) Abstand, 24 BG Bodenfreiheit, freie Sicht auf den Pad (Rotation 0°/45° probiert). '
      '**%d von %d** Route-Pads haben alle 4 Ringpunkte; die übrigen liegen in Gängen/Treppen (zu schmal für einen Ring) – dort nur die 3 Hinterhalt-Abschnitte benutzen.' % (sum(1 for r in RG if r['ok'] == 4), len(RG)), '',
      '| Pad | Raum | Ringpunkte frei | Rotation |', '|---|---|---|---|']
for r in RG: L.append('| %s | %s | %d/4 | %d° |' % (r['name'], r['room'], r['ok'], r['rot']))
ZP = HERE/'build'/'zange.json'
if ZP.exists():
    Z = json.load(open(ZP))
    L += ['', '### Zange O7_route18–22 und O7_route31–33 (NPC-Plan v3: zwei Wachen nebeneinander)', '',
          'Gemessen von `zange.py`: begehbare Stan-Breite quer zur Route (kleinerer Querschnitt aus An- und Abfahrtsrichtung; Boden des Raums und über offene '
          'Durchgänge verbundener Räume, nicht durch Türen). Die Stan-Kacheln halten schon Wand- und Einbauabstand. Bedarf: ≥ 120 cm = %.1f BG. '
          'Paar-Standpunkte: ±45 cm quer zur Route (Mittenabstand 90 cm = 2 × 30 cm Radius + 30 cm), dazu je 24 BG Bodenfreiheit (Frage 8 im Plan v3).' % Z['need_bg'], '',
          '| Pad | Raum | Zange | Breite | links / rechts BG | Paar-Standpunkte BG | Rest-Freiheit | passt | Ausweich-Pad |', '|---|---|---|---|---|---|---|---|---|']
    for r in Z['rows']:
        L.append('| `%s` | %s | %s | %.0f BG = %d cm | %d / %d | %s, %s | %.1f BG | %s | %s |' % (r['name'], r['room'], 'ja' if r['zange'] else 'Nachbar', r['width_bg'], r['width_cm'],
                 r['left_bg'], r['right_bg'], v3(r['pair'][0]), v3(r['pair'][1]), r['pair_clear_bg'], 'ja' if r['fits'] else '**nein**',
                 ('%s (%.0f BG weiter, %d cm)' % (v3(r['alt']['pos']), r['alt']['dist_bg'], r['alt']['width_cm'])) if r.get('alt') else '–'))
    L += ['', 'T1-Pads 17/20 liegen auf den Treppenläufen (150 BG breit): nebeneinander ja, aber auf Stufen; die Podest-Pads 18/19 sind eben.']
# ---------------------------------------------------------------- ambush
L += ['', '## Hinterhalt-Abschnitte (%d) – SURRENDER_KNEEL (Anim-ID 48)' % len(J['ambush']), '',
      'Je Abschnitt: Kniepunkt (= Umzingelungspunkt), Brems-Ansatzpunkt 140 cm (75,5 BG) davor in Laufrichtung, die gerade Strecke davor ist eben und frei '
      '(Walker mit Sprint-Radius, Höhenunterschied < 1 BG), 4 Wachen-Pads im Kreis 2–3 m (108–162 BG) mit freier Sicht (Kopfhöhe → Kniehöhe 100 cm) auf den Kniepunkt, '
      'eine ebene Fläche für eine Timed Mine (Radius 30 BG) und ein Rettungs-Sichtpunkt hinter einem Schachtgitter. '
      'Sicht vom Sichtpunkt (Augenhöhe 80 BG über dem Schachtboden, 12 BG hinter dem Gitter) in **Kopf- (92 BG) und Brusthöhe (70 BG)** auf alle 4 Pads und den Gefangenen, '
      'Kniepunkt zusätzlich in **Kniehöhe 100 cm (53,9 BG)**, alles ≤ 15 m (809 BG). 3D-LOS über Raum- und Öffnungsboxen, Einbauten blockieren.', '',
      '**Bond vom Pad aus unsichtbar:** jede Sichtlinie Pad → Sichtpunkt läuft durch genau das eine Gitter zwischen Schacht und Raum (setupgen prüft: '
      'keine zweite Öffnung zwischen den beiden Räumen). Die Engine-Sicht der Wachen (`chraction.c` `chrCanSeeBond`: `stanTestLineUnobstructed` mit `CDTYPE_OBJS`) '
      'wird vom intakten Gitter-Prop blockiert; zusätzlich ist der Schacht dunkel (Helligkeit unten). Wird das Gitter zerschossen, ist Bond sichtbar.', '']
for a in J['ambush']:
    ks, vs = a['vis']['kneel'], a['vis']['guards']
    L += ['### %s – %s (%s)' % (a['id'], a['where'], nm(a['room'])), '',
          '| Pad | Position BG | Getter-Name | Prüfung |', '|---|---|---|---|',
          '| Kniepunkt | %s | `%s` | Sicht vom Sichtpunkt: Knie %s / Brust %s / Kopf %s |' % (v3(a['kneel_pos']), a['kneel'], *('ja' if ks[h] else 'NEIN' for h in ('53.931433', '70.0', '92.0'))),
          '| Brems-Ansatz | %s | `%s` | 75,5 BG vor dem Kniepunkt, gerade Anlaufstrecke %.0f BG (%s), Höhenunterschied %.1f BG |' % (v3(a['brake_pos']), a['brake'], a['run_bg'], mm(a['run_bg']), a['brake_dy'])]
    for g_, r_, an_, v_ in zip(a['guards'], a['guard_r'], a['guard_vp_angle'], vs):
        L.append('| Wache | %s | `%s` | Radius %.0f BG (%s), Blick auf den Kniepunkt; vom Sichtpunkt Kopf %s / Brust %s |' % (v3(NAMED[g_]['pos']), g_, r_, mm(r_), 'ja' if v_['92.0'] else 'NEIN', 'ja' if v_['70.0'] else 'NEIN'))
    L += ['| Timed Mine | %s | `%s` | ebene Fläche Radius 30 BG |' % (v3(NAMED[a['mine']]['pos']), a['mine']),
          '| Rettungs-Sichtpunkt | %s | `%s` | hinter Gitter %s, max. Abstand %.0f BG (%s), Helligkeit %.2f |' % (v3(a['view_pos']), a['view'], a['grate'], a['view_dist_max'], mm(a['view_dist_max']), a['view_lum']),
          '', 'Posten im Raum: %s.' % ', '.join(a['room_posts']), '']
# ---------------------------------------------------------------- Z1 alarm squad
L += ['## Z1-Alarmtrupp (LD6) – Alarm vor dem Öffnen der Zelle', '',
      'Vier Posten-Pads vor der Gefangenenzelle (Zelle 3 West, Z1), erreichbar über Y1a (Tür T69 Y1a/Z1). Blickrichtung auf den Zugangsgang bzw. die Zelle und das nächste Gitter. '
      'Deckungspunkt `%s` (hinter der Kiste an der Gangkreuzung, erreichbar über Y1a) hat 3D-LOS in Kopf- und Brusthöhe auf alle vier – ein einzelnes Gitter sieht nicht alle vier.' % J['z1cover'], '',
      '| Pad | Stufe ab | Position BG | Blick | Hinweis | LOS vom Deckungspunkt (Kopf/Brust) | Abstand |', '|---|---|---|---|---|---|---|']
LV = {'SA': 'Secret Agent', '00': '00 Agent', '007': '007'}
for n in J['reinforce']:
    e = NAMED[n]
    L.append('| `%s` | %s | %s | %s | %s | %s/%s | %.0f BG |' % (n, LV.get(e['level'], e['level']), v3(e['pos']), v3(e['look']), e['note'], 'ja' if e['vis_head'] else 'NEIN', 'ja' if e['vis_chest'] else 'NEIN', e['vp_dist']))
e = NAMED[J['z1cover']]
L += ['| `%s` | – | %s | %s | %s | – | – |' % (J['z1cover'], v3(e['pos']), v3(e['look']), e['note']), '',
      '**Gefangener:** `Z1_objective1` liegt jetzt in **Zelle 3 West** (%s) – das ist die Zelle mit dem Schachtgitter X3/Z1; '
      'der NPC-Plan v2 nennt noch (-1125, 470). Bitte den NPC-Bot informieren.' % v3(NAMED['Z1_objective1']['pos']) if 'Z1_objective1' in NAMED else '', '']
# ---------------------------------------------------------------- spawn
L += ['## Spawn-Pads (LD7)', '', '| Pad | Raum | Position BG | Blick | Hinweis |', '|---|---|---|---|---|']
for n in J['spawn']:
    e = NAMED[n]; L.append('| `%s` | %s | %s | %s | %s |' % (n, nm(e['room']), v3(e['pos']), v3(e['look']), e['note']))
L += ['', 'Keine Kamera in den Treppenhäusern ⇒ Spawn außer Sicht (setupgen prüft).', '']
# ---------------------------------------------------------------- NPC tables
POSTROLES = ('guard', 'sniper', 'mg', 'post', 'patrol', 'sleeper', 'ambush')
BYR = collections.defaultdict(lambda: collections.defaultdict(list))
for e in J['named']:
    if e['role'] in POSTROLES: BYR[e['room']][e['role']].append(e['name'])
npost = sum(len(v) for r in BYR.values() for v in r.values())
L += ['## NPC-Tabellen: Wachposten, Scharfschützen, MG-Stellungen (Vorschlag, Logik beim NPC-Bot)', '',
      'Alle Pads benannt, mit Raum und Blickrichtung (`look`), Getter `portBunker3PadByName(name)`, Daten in `bunker3_names.json` (Feld `look`). '
      'Wie alle Bunker-3-Änderungen auf **allen** Schwierigkeitsgraden vorhanden; welche Pads besetzt werden, entscheidet der NPC-Bot je Stufe.', '',
      '* Figuren laut Plan: Agent 20, Secret Agent 34, 00 Agent 48, 007 69. Posten-Pads gesamt: **%d** (dazu %d Alarmtrupp-, %d Hinterhalt-, %d Spawn-Pads) ⇒ auch auf 007 freie Auswahl.' % (npost, len(J['reinforce']), 4 * len(J['ambush']), len(J['spawn'])),
      '* `{Raum}_guardN`: Raumposten (Ecken, Türseiten, Mitte), 30 BG Bodenfreiheit, ≥ 30 BG auseinander, nie auf einem Ziel-Pad, Blick in den Raum.',
      '* `{Raum}_sniper1`: längste freie Sichtachse des Raums (Abstand in der Notiz); `O2_gallery` erhöht (+501 BG), `B1_sniper` kniend.',
      '* `{Raum}_mgN`: MG-Stellung an Engstellen (vor Türen), Deckung hinter Einbauten; 3 gebaute MG-Nester (2 Kisten, 56 BG hoch): G1, B1, L1.',
      '* Geometrie-Props: Pads sind **keine** Props. Bunker 3 hängt %d Props an (%d Türflügel + %d versteckte Wände + %d Kameras + %d Alarme + %d Gitter) – Rest von MAX_PROPS 600 bleibt für Figuren/Waffen.' % (NLEAF + len(J['hidden']) + len(cams) + len(alarms) + len(GR), NLEAF, len(J['hidden']), len(cams), len(alarms), len(GR)), '',
      '| Raum | Wachposten | Scharfschütze | MG | Waypoint-Posten / Patrouille |', '|---|---|---|---|---|']
for k in rooms:
    r = BYR.get(k)
    if not r: continue
    L.append('| %s | %s | %s | %s | %s |' % (nm(k), ', '.join(r['guard']) or '–', ', '.join(r['sniper']) or '–', ', '.join(r['mg']) or '–', ', '.join(r['post'] + r['patrol'] + r['sleeper'] + r['ambush']) or '–'))
L += ['', '### Scharfschützen-Posten', '', '| Pad | Raum | Position BG | Blick | erhöht | Sichtachse | Hinweis |', '|---|---|---|---|---|---|---|']
for e in J['named']:
    if e['role'] == 'sniper': L.append('| `%s` | %s | %s | %s | %s | %s | %s |' % (e['name'], e['room'], v3(e['pos']), v3(e['look']), 'ja' if e.get('raised') else 'nein', '%s BG (%s m)' % (e['sight_bg'], e['sight_m']) if e.get('sight_bg') else '–', e['note']))
L += ['', '### MG-Stellungen', '', '| Pad | Raum | Position BG | Blick | Engstelle | Deckung | Nest gebaut |', '|---|---|---|---|---|---|---|']
for e in J['named']:
    if e['role'] == 'mg': L.append('| `%s` | %s | %s | %s | %s (%.0f BG) | %s | %s |' % (e['name'], e['room'], v3(e['pos']), v3(e['look']), e.get('frame', '–'), e.get('door_dist', 0), 'ja' if e.get('cover') else 'nein', 'ja' if e.get('built') else 'nein'))
# ---------------------------------------------------------------- seats + bunks
L += ['', '## Sitzliste (Sitz-Pads für den Animation Bot)', '',
      'Pad auf der Sitzfläche, Blick weg von der (gedachten) Lehne: am Tisch zum Tisch, sonst zur freien Fläche. Soll-Sitzhöhe 45 cm ±5; '
      'Abweichungen > 5 cm sind markiert (Bettkanten/Kojen – dort sitzt man auf der Liegefläche). '
      '32-cm-Prüfung: 17,3 BG begehbarer Boden geradeaus ab Sitzvorderkante (setupgen-Walker mit 8 BG Seitenabstand, Harness: echter Walker für alle nicht markierten). '
      'Getter `portBunker3PadByName(name)` / `portBunker3SitPad(i)`.', '',
      '| Name | Raum | Typ | Pad BG | Sitzhöhe | Abweichung | Blick | 32 cm frei | Markiert |', '|---|---|---|---|---|---|---|---|---|']
for e in J['seats']:
    L.append('| `%s` | %s | %s | %s | %d BG = %.1f cm | %+.1f cm | %s | %s | %s |' % (e['name'], e['room'], e['type'], v3(e['pos']), e['seat_bg'], e['seat_cm'], e['dev_cm'], v3(e['look']), 'ja' if e['front_ok'] else 'NEIN', '**±5 cm überschritten**' if e['flag'] else ''))
L += ['', 'G2 Schaltwarte, G5 Rechenzentrum, G6 Fernmeldezentrale: **keine Sitzmöbel** in der Geometrie (G2/G6: Konsolen + Pult `desk` 50 BG hoch ohne Hocker, '
      'G5: Serverreihen) ⇒ dort keine Sitz-Pads. Pads ohne Möbel würden in der Luft sitzen; für Sitzende dort müsste erst ein Hocker (Geometrie, kein Prop) an das Pult.']
L += ['', '%d Sitze, %d markiert, alle 32-cm-Prüfungen bestanden: %s.' % (len(J['seats']), sum(1 for e in J['seats'] if e['flag']), 'ja' if all(e['front_ok'] for e in J['seats']) else 'NEIN'),
      '', '## Kojenliste (Liegen in der Koje, Animation Bot)', '',
      'Pad auf der Liegefläche (Mitte), Kopfrichtung = `head`, Aufstehfläche neben der Koje (Walker: 24 BG frei, setupgen; Harness: Boden dort). '
      'Getter `portBunker3PadByName("{Raum}_bunkN")` / `portBunker3SitPad(B3_NSEATS + i)`.', '',
      '| Name | Raum | Typ | Pad BG | Liegefläche | Kopfrichtung | Aufstehen (Seite, Punkt BG) | Walker |', '|---|---|---|---|---|---|---|---|']
for e in J['bunks']:
    L.append('| `%s` | %s | %s | %s | %d BG = %.1f cm | %s | %s %s | %s |' % (e['name'], e['room'], e['type'], v3(e['pos']), e['top_bg'], e['top_cm'], v3(e['head']), e['standup_side'], v3(e['standup_pos']), 'ok' if e['standup_ok'] else 'NEIN'))
L += ['', 'Obere Kojen: Aufstehfläche = Boden neben dem Bett (Absteigen über die Bettkante).', '']
(OUT/'STEALTH_BUNKER3.md').write_text('\n'.join(L) + '\n')
print('wrote docs/TUEREN.md, docs/STEALTH_BUNKER3.md')
