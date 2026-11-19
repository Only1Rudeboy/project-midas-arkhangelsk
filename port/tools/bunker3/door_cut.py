"""Bunker 3 door cuts for the prop budget (MAX_PROPS 600): only door leaves are cut (1 leaf = 1 prop).

  python3 door_cut.py plan              docs/door_cut_plan.{md,json} from the UNCUT generator output (prioritised list)
  python3 door_cut.py apply N           apply the first N plan entries  -> door_cut_active.json, regenerate everything
  python3 door_cut.py apply --props P   apply the shortest plan prefix that saves >= P props
  python3 door_cut.py apply 0           no cuts (removes door_cut_active.json), regenerate

Regenerate = build.py, stealth.py (runs setupgen.py), emit.py (header), checks.py, zange.py, docgen_setup.py, stealthmap.py.
Then port/tools/bunker3/test.sh <rom> must be green (header reproducible, walker through every door gap).
Kinds of cut (order of the plan): (a) 'remove' a purely decorative door in a transit room (opening stays as a doorway
with its frame), (b) 'single' a double door in a side corridor -> one stock leaf in a 60 opening, the other half is
wall of the host room (same textures as the wall, no gap), later steps 'remove_rest' take the last leaf of a singled door.
Never cut: O7 route doors (O7_route01-33), objective rooms (L3 G2 G5 Z1 B1 S1 + every camera / alarm room in tier 1),
shaft exits (door <= 200 BG from a grating of the same room), NPC patrol doors (NPC plan v2/v3), stock-wall entrances."""
import json, math, sys, subprocess, collections
from pathlib import Path
HERE = Path(__file__).parent; DOCS = HERE/'docs'; ACTIVE = HERE/'door_cut_active.json'
PLAN_JSON = DOCS/'door_cut_plan.json'; PLAN_MD = DOCS/'door_cut_plan.md'
SCALE = 0.53931433

# hand-picked (a) removals in tier 1: purely decorative doors between transit rooms, with the reason the room stays logical
REMOVE_A = {
    'T23': 'Mitteltür im Zentralstollen: U5a und U5b sind ein durchgehender Gang, die Tür teilt ihn nur optisch',
    'T12': 'obere Treppenhaustür O3 → Galerie O2: das Treppenhaus ist Durchgangsraum; die untere Tür T13 (Posten O2_post1) bleibt',
    'T64': 'Labyrinth G8 → Verbindungsgang G10: Übergang zwischen zwei Durchgangsräumen, G10 bleibt über T63/G9 abgeschlossen',
    'T50': 'Treppenhaus T2 → Nordstollen U2: Treppen-Durchgang; die zweite Treppentür T51 (T2/V1) bleibt'}
# NPC plan v3 (new numbering) and v2 (bc9b224 numbering, mapped) door mentions + patrol room pairs
NPC_V3 = 'T04 T05 T13 T27 T29 T42 T43 T47 T53 T56 T65 T66 T68 T69 T70 T71 T72 T73 T74 T75 T76 T77'.split()
NPC_V2_OLD = 'T04 T05 T13 T27 T33 T67 T69 T70 T75 T76 T78'.split()
NPC_PAIRS = [{'O1', 'O2'}, {'K1', 'K4'}, {'G1', 'G3'}, {'T4', 'Y1a'}, {'Y1a', 'Z1'}, {'T3', 'Y1b'}, {'Y1b', 'Y1a'}, {'L1', 'L2'}]
OBJ_FIXED = {'L3', 'G2', 'G5', 'Z1', 'B1', 'S1'}

def load():
    S = json.load(open(HERE/'build'/'setup.json')); ST = json.load(open(HERE/'build'/'stealth.json'))
    return S, ST

def protect(f, S, ST, RP, FM):
    why = []
    c = f['center_bg']; ax = 0 if f['plane'].startswith('x') else 2; o = 2 - ax
    for a, b in zip(RP, RP[1:]):
        if (a[ax] - c[ax]) * (b[ax] - c[ax]) <= 0 and a[ax] != b[ax]:
            t = (c[ax] - a[ax]) / (b[ax] - a[ax])
            if abs(a[o] + t*(b[o]-a[o]) - c[o]) < f['width']/2 + 30 and abs(a[1] + t*(b[1]-a[1]) - f['floor_bg']) < 150: why.append('O7-Route'); break
    obj = OBJ_FIXED | {x[3] for x in ST['obj'] if x[3]}
    if {f['a'], f['b']} & obj: why.append('Zielraum')
    if any(math.dist(c, g['pos']) < 200 and {g['a'], g['b']} & {f['a'], f['b']} for g in ST['grates']): why.append('Schachtausgang')
    v2 = {FM.get(t, t) for t in NPC_V2_OLD}
    if f['id'] in NPC_V3 or f['id'] in v2 or {f['a'], f['b']} in NPC_PAIRS: why.append('NPC-Patrouille')
    if f['stock_wall']: why.append('Stock-Eingang')
    return why

def impact(f, kind, S, ST):
    cams = {c['id']: c for c in ST['cams']}
    inroom = [c['id'] for c in ST['cams'] if c['room'] in (f['a'], f['b'])]
    near = [cell for k in (f['a'], f['b']) for cell in ST['cells'].get(k, []) if math.hypot(cell[0]-f['center_bg'][0], cell[2]-f['center_bg'][2]) <= 60 and abs(cell[1]-f['floor_bg']) < 40]
    seen = sum(1 for cell in near if cell[3]); lum = sum(cell[4] for cell in near) / max(1, len(near))
    posts = [e for e in S['named'] if e['role'] in ('guard', 'post', 'patrol', 'mg', 'sniper') and e['room'] in (f['a'], f['b']) and e.get('pos')]
    gp = min(posts, key=lambda e: math.dist(e['pos'], f['center_bg'])) if posts else None
    cam = 'Tür im Kamerablick (%s)' % ', '.join(inroom) if seen else ('nicht im Kamerablick' + (' (Kamera im Raum: %s)' % ', '.join(inroom) if inroom else ''))
    post = 'nächster Posten %s (%.0f BG)' % (gp['name'], math.dist(gp['pos'], f['center_bg'])) if gp else 'kein Posten in den Räumen'
    if kind in ('remove', 'remove_rest'):
        sight = 'Sicht: Durchblick %s↔%s dauerhaft offen (geschlossene Türen blocken die Wachen-Sicht, chrCanSeeBond CDTYPE_DOORS – entfällt hier)' % (f['a'], f['b'])
        noise = 'Lärm: kein Türgeräusch mehr; Hören der Wachen unverändert (chr.c:3944, nur Abstand zum Schuss)'
    else:
        sight = 'Sicht: Öffnung 60 statt 120 BG, offen 48 statt 96 BG Lücke – schmalerer Durchblick; geschlossen unverändert'
        noise = 'Lärm: 1 Flügel statt 2 (gleicher Stock-Sound); Hören unverändert (chr.c:3944)'
    flow = 'Durchgang: Bond (Radius 30) und Wache (20) passen durch 48 BG = 89 cm, eine Figur zur Zeit' if kind == 'single' else 'Durchgang frei'
    return dict(text='; '.join((sight, cam, post, 'Helligkeit %.2f' % lum, noise, flow)), cam_seen=bool(seen), cams_in_rooms=inroom, lum=round(lum, 2),
                nearest_post=gp['name'] if gp else None)

def plan():
    if ACTIVE.exists(): raise SystemExit('door_cut.py plan: needs the uncut generator output (run "apply 0" first)')
    S, ST = load()
    FM = {m['old']: m['new'] for m in json.load(open(DOCS/'frame_ids_bc9b224.json'))['map']}
    N = {e['name']: e for e in S['named']}; RP = [N[n]['pos'] for n in S['route']]
    doors = [f for f in S['frames'] if f['kind'] == 'door']
    camal = {c['room'] for c in ST['cams']} | {a['room'] for a in ST['alarms']}
    alarm = {a['room'] for a in ST['alarms']}
    T1, T2 = [], []
    for f in doors:
        w = protect(f, S, ST, RP, FM)
        if w: continue
        if {f['a'], f['b']} & camal:
            if {f['a'], f['b']} & alarm: continue          # alarm rooms: never
            T2.append(f)                                      # camera room (not objective / alarm): tier 2, needs Rudi's OK
        else: T1.append(f)
    steps = []
    def add(f, kind, tier, why):
        steps.append(dict(id=f['id'], lidx=f['lidx'], a=f['a'], b=f['b'], kind=kind, saves={'remove': 2, 'single': 1, 'remove_rest': 1}[kind],
                          tier=tier, why=why, **{'impact': impact(f, kind, S, ST)}))
    for f in T1:
        if f['id'] in REMOVE_A: add(f, 'remove', 1, REMOVE_A[f['id']])
    for f in T1:
        if f['id'] not in REMOVE_A: add(f, 'single', 1, 'Nebenraum/Nebenflur %s–%s: Doppel → Einzeltür' % (f['a'], f['b']))
    for f in T2: add(f, 'single', 2, 'Kameraraum (kein Ziel/Alarm): Doppel → Einzeltür – nur mit Rudis Freigabe')
    for f in T1:
        if f['id'] not in REMOVE_A: add(f, 'remove_rest', 3, 'letzter Flügel der Einzeltür (Durchgang 60 BG) – Kahlschlag-Stufe, nur mit Freigabe')
    for f in T2: add(f, 'remove_rest', 3, 'letzter Flügel (Kameraraum) – Kahlschlag-Stufe, nur mit Freigabe')
    cum = 0
    for i, s in enumerate(steps): cum += s['saves']; s['n'] = i + 1; s['cum'] = cum
    prot = collections.Counter(w for f in doors for w in protect(f, S, ST, RP, FM))
    json.dump(dict(note='Bunker 3 Türkürzung: Einträge in dieser Reihenfolge abschneiden (door_cut.py apply N | --props P). Rahmen-IDs = aktuelle Nummerierung (TUEREN.md).',
                   leaves_uncut=sum(len(f['leaves']) for f in doors), doors=len(doors), protected=len(doors) - len(T1) - len(T2), steps=steps),
              open(PLAN_JSON, 'w'), indent=1, ensure_ascii=False)
    L = ['# Bunker 3 – Türkürzung für das Prop-Budget (Plan, priorisiert)', '',
         'Generiert von `port/tools/bunker3/door_cut.py plan` aus dem ungekürzten Stand (77 Rahmen, %d Türflügel). Maschinenlesbar: `door_cut_plan.json`.' % sum(len(f['leaves']) for f in doors),
         'Gekürzt werden **nur Türflügel** (1 Flügel = 1 Prop). Liste von oben abschneiden: `python3 door_cut.py apply N` oder `apply --props P`, danach `test.sh`.', '',
         '## Regeln', '',
         '* **Nie gekürzt** (%d Rahmen): Türen auf der O7-Route (`O7_route01`–`33`), an Zielräumen (L3, G2, G5, Z1, B1, S1 + alle Ziele aus STEALTH_BUNKER3.md), '
         'an Alarmräumen, an Schachtausgängen (Gitter ≤ 200 BG im selben Raum), Patrouillentüren laut NPC-Plan v2/v3, Stock-Eingänge. '
         'Zählung der Schutzgründe: %s.' % (len(doors) - len(T1) - len(T2), ', '.join('%s %d' % kv for kv in prot.most_common())),
         '* **Stufe 1** (frei): (a) reine Deko-Türen in Durchgangsräumen ersatzlos (Öffnung bleibt als Durchgang mit Rahmen), dann (b) Doppel → Einzeltür in Nebenräumen/Nebenfluren.',
         '* **Stufe 2** (Kameraräume ohne Ziel-/Alarmfunktion, z. B. Gänge mit Kamera): nur Doppel → Einzel, **nur mit Rudis Freigabe** – die Kameras zählen für O1.',
         '* **Stufe 3**: den letzten Flügel einer Einzeltür entfernen (Kahlschlag) – nur, wenn alles andere nicht reicht.',
         '* Einzeltür: die 120er-Öffnung wird mittig auf 60 BG verengt, je 30 BG Wand mit der Wandtextur des Raums (1474/1469-Bemalung nur bei versteckten Wänden), '
         'der eine Stock-Flügel (Vorlage 46, unverlinkt) füllt die Öffnung genau; offen 48 BG (89 cm) Lücke – Bond (Kollisionsradius 30 Welt) und Wachen (20) passen.',
         '* Lärm: Wachen hören in GoldenEye nur Schüsse und nur nach Abstand (chr.c:3944) – Türen dämpfen nichts; Kürzen ändert nur das Türgeräusch.', '',
         '## Liste', '',
         '| # | Tür | Räume | Stufe | Art | spart | Σ | Grund | Auswirkung Stealth / Sicht / Lärm |', '|---|---|---|---|---|---|---|---|---|']
    ART = {'remove': '(a) Tür entfernen (Durchgang)', 'single': '(b) Doppel → Einzel', 'remove_rest': 'letzten Flügel entfernen'}
    for s in steps:
        L.append('| %d | %s | %s / %s | %d | %s | %d | %d | %s | %s |' % (s['n'], s['id'], s['a'], s['b'], s['tier'], ART[s['kind']], s['saves'], s['cum'], s['why'], s['impact']['text']))
    t1 = max([s['cum'] for s in steps if s['tier'] == 1] or [0]); t2 = max([s['cum'] for s in steps if s['tier'] <= 2] or [0])
    L += ['', '**Potenzial gesamt: %d Props** (Stufe 1 bis Σ %d, mit Stufe 2 bis Σ %d, Stufe 3 bis Σ %d). Jede Zahl bis %d ist per Abschneiden erreichbar '
          '(Schritte zu 1 oder 2 Props; eine ungerade Zahl innerhalb der (a)-Einträge: einen Eintrag weiter gehen).' % (steps[-1]['cum'], t1, t2, steps[-1]['cum'], steps[-1]['cum'])]
    PLAN_MD.write_text('\n'.join(L) + '\n')
    print('plan: %d steps, potential %d props (tier 1: %d, tier <=2: %d)' % (len(steps), steps[-1]['cum'], t1, t2))

def apply(n=None, props=None):
    P = json.load(open(PLAN_JSON))['steps']
    if props is not None:
        n = next((s['n'] for s in P if s['cum'] >= props), None)
        if n is None: raise SystemExit('plan saves only %d props' % P[-1]['cum'])
    sel = P[:n]
    state = collections.OrderedDict()
    for s in sel:
        st = state.setdefault(s['lidx'], dict(lidx=s['lidx'], id=s['id'], a=s['a'], b=s['b'], leaves=2, narrow=False, state='', steps=[]))
        if s['kind'] == 'remove': st.update(leaves=0, narrow=False, state='Durchgang')
        elif s['kind'] == 'single': st.update(leaves=1, narrow=True, state='Einzeltür')
        else: assert st['leaves'] == 1; st.update(leaves=0, state='Durchgang (60)')
        st['steps'].append(s['n'])
    if not sel:
        if ACTIVE.exists(): ACTIVE.unlink()
    else:
        json.dump(dict(note='generated by door_cut.py apply: first %d entries of docs/door_cut_plan.json' % n, n=n, saves=sel[-1]['cum'], doors=list(state.values())),
                  open(ACTIVE, 'w'), indent=1, ensure_ascii=False)
    print('apply: %d entries, %d props saved, %d doors touched' % (len(sel), sel[-1]['cum'] if sel else 0, len(state)))
    for cmd in ('build.py', 'stealth.py', 'emit.py', 'checks.py', 'zange.py', 'docgen_setup.py', 'stealthmap.py'):
        r = subprocess.run([sys.executable, cmd], cwd=HERE, capture_output=True, text=True)
        tail = (r.stdout + r.stderr).strip().splitlines()[-1:] or ['']
        print('  %-16s %s' % (cmd, tail[0]))
        if r.returncode: raise SystemExit('%s failed:\n%s' % (cmd, (r.stdout + r.stderr)[-3000:]))

if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['plan']: plan()
    elif a[:1] == ['apply'] and a[1:2] == ['--props']: apply(props=int(a[2]))
    elif a[:1] == ['apply'] and len(a) == 2: apply(n=int(a[1]))
    else: raise SystemExit(__doc__)
