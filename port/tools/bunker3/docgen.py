"""Generated parts of the Bunker 3 docs (tables from build/, survey_sevb.json).
Writes docs/_rooms.md, docs/_stock.md, docs/_numbers.md; the hand-written docs include them."""
import json, pickle, collections
from pathlib import Path
HERE = Path(__file__).parent; OUT = HERE/'docs'; OUT.mkdir(exist_ok=True)
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb'))
C = json.load(open(HERE/'build'/'checks.json'))
E = json.load(open(HERE/'build'/'emit_stats.json'))
S = json.load(open(HERE/'survey_sevb.json'))
P = json.load(open(HERE/'pads.json'))
def tarea(P_):
    return abs(sum(P_[i][0]*P_[(i+1) % len(P_)][2] - P_[(i+1) % len(P_)][0]*P_[i][2] for i in range(len(P_))))/2
area = collections.Counter()
for t in D['tiles']: area[t.room] += tarea(t.pts)
FX = {'wc_row': 'WC-Kabinen', 'urinals': 'Urinale', 'sinks': 'Waschbecken', 'showers': 'Duschen', 'wallfan': 'Wandlüfter (dreht)',
      'bigfan': 'Großlüfter (dreht)', 'axialfan': 'Axiallüfter (dreht)', 'duct': 'Lüftungskanal', 'filters': 'Filterbänke', 'pipes': 'Rohre',
      'cabletrays': 'Kabeltrassen', 'generator': 'Generator', 'transformer': 'Trafo', 'catwalk': 'Laufsteg', 'pump': 'Pumpe', 'basin': 'Becken+Gitter',
      'serverrows': 'Rechnerreihen', 'workbench': 'Werkbank', 'lathe': 'Drehbank', 'maptable': 'Kartentisch', 'screens': 'Bildschirme',
      'cellbunks': 'Zellenpritschen', 'rubble': 'Geröll (Sackgasse)', 'bunks': 'Etagenbetten', 'lockers': 'Spinde', 'beds': 'Betten',
      'shelves': 'Regale', 'crates': 'Kisten', 'racks': 'Waffenständer', 'shelfmaze': 'Regal-Labyrinth', 'cratemaze': 'Kisten-Labyrinth',
      'messtables': 'Tischreihen', 'counter': 'Ausgabetheke', 'stoves': 'Herde+Haube', 'consoles': 'Konsolen', 'console': 'Konsole',
      'desk': 'Schreibtisch', 'f_table': 'Tisch', 'table': 'Tisch', 'chairpair': 'Stühle', 'bench': 'Bank', 'hazard': 'Warnmarkierung', 'warnsign': 'Warnschild'}
L = ['| ID | Key | Raum (DE) | Name (EN, im Spiel) | Ebene | Fläche (Stan) | Höhe | Tris | Ausstattung |', '|---|---|---|---|---|---|---|---|---|']
for k, r in D['rooms'].items():
    fx = ', '.join(dict.fromkeys(FX.get(f[0], f[0]) for f in r['fx'])) or '-'
    h = r['h'] if r['kind'] != 'ustair' else '%d→%d' % (D['stairs'][k]['ytop'], D['stairs'][k]['ybot'])
    L.append('| %d | %s | %s | %s | %s | %.0f | %s | %d | %s |' % (r['id'], k, r['de'], r['en'], r['layer'] or 'Treppe', area[k], h, E[k]['tris'], fx))
(OUT/'_rooms.md').write_text('\n'.join(L) + '\n')
L = ['| Raum | Ursprung | AABB min | AABB max | Tris pri+sec | Stan-Kacheln | Bodenfläche | Boden-Y | Haupttexturen |', '|---|---|---|---|---|---|---|---|---|']
for rn in sorted(S['rooms'], key=int):
    r = S['rooms'][rn]
    if not r.get('aabb'): continue
    st = r.get('stan') or {}
    L.append('| %s | %s | %s | %s | %d+%d | %s | %s | %s | %s |' % (rn, tuple(int(v) for v in r['origin']), tuple(int(v) for v in r['aabb'][0]), tuple(int(v) for v in r['aabb'][1]),
             r['ntri']['pri'], r['ntri'].get('sec', 0), st.get('tiles', '-'), '%.0f' % st['floor_area'] if st else '-', st.get('floor_y', '-'), ', '.join(str(t[0]) for t in r['tex'][:5])))
(OUT/'_stock.md').write_text('\n'.join(L) + '\n')
L = ['| Pad | Raum | Rolle | Position (BG) | Notiz |', '|---|---|---|---|---|']
for p in P: L.append('| %s | %s (%d) | %s | %s | %s |' % (p['name'], p['room'], p['room_id'], p['role'], tuple(p['pos']), p['note']))
(OUT/'_pads.md').write_text('\n'.join(L) + '\n')
json.dump(dict(area=C['area'], budget={k: v for k, v in C['budget'].items() if k != 'per_room'}, reach=C['reach'], ceiling=C['ceiling'], stan=C['stan'], overlap=C['overlap']),
          open(OUT/'_numbers.json', 'w'), indent=1, ensure_ascii=False)
print('ok')
