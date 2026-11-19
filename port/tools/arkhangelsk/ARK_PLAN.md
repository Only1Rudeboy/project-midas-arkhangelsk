# Arkhangelsk (Dam + Facility + Runway, eine native 3D-Karte) – PLAN P1, 18.11.2026 08:1x
Kein Build, keine Installation, kein Spielstart. Worktree /workspace/ge/ark_wt, Branch `arkhangelsk` (von 161ce47 = surbunk_v44-Stand).
Nur lokal, nie push, keine Cloud, ROM nie verändert, nur Runtime-Hooks im Port-Code. Muster: SurBunk native (NATIVE_PLAN/NOTES).
Geometrie/Lage: STACK_PLAN.md (gleicher Ordner). Messwerkzeug: port/tools/arkhangelsk/{ark_measure,ark_pads,ark_stack}.py.
Arkhangelsk ist vom Team unabhängig geplant: Main baut alles selbst; Team-Lieferungen (team/*) sind optionale Upgrades.

## 0. Urteil: machbar – ja (kein harter Blocker)
Gleiche Technik wie SurBunk: Host-Stage Dam (stock), Facility + Runway aus ihren ROM-Dateien zur Laufzeit gelesen, transformiert (T_F/T_R),
plus generierte Verbindungsstücke. Nötig sind 4 Engine-Limit-Anhebungen im Port-Code (Räume, Portale, Ziele, ggf. Props/Texture-Cache).
Fallback, falls P0-Audit scheitert: Runtime-Stage-Swap wie SurBunk v4 (Wechsel jeweils im Schacht, schwarz, ohne Ladebild).

## 1. Zahlen (gemessen, ROM)
| | Dam | Facility | Runway | Summe (+neu) | Limit heute | SurBunk zum Vergleich |
|---|---|---|---|---|---|---|
| levelscale / visibility | 0.23364 / 0.2 | 1.20648 / 1.0 | 0.08957 / 1.0 | Host Dam | – | 0.454 / 0.539 |
| BG-Räume | 136 | 77 | 17 | 230 (+~12 = 242) | MAXROOMCOUNT 150, firststaninroom[139]; Raum-ID u8 (0xFF Ende) -> max 254 | 68 |
| Portale | 194 | 109 | 27 | 330 (+~16 = 346) | **PORTMAX 255** | 131 |
| Stan-Tiles (Bytes) | 2755 (89 KB) | 2599 (84 KB) | 495 (16 KB) | 5849 (189 KB) | Link u16·8 = 512 KB ✓ | 3308 |
| BG-Datei / entpackt | 197 / 417 KB | 201 / 474 KB | 42 / 97 KB | 440 / 988 KB | Streaming, mema | 175 KB komp. |
| Max lokale Vertex (Host-auth) | 4706 | 400 | 1497 | s16 ✓ | 32767 | 460 |
| BG-Texturen (distinct) | 74 | 82 | 68 | 190 Union, max 26/Raum | g_TexCacheItems[150] | 93 |
| Pads / pad3d | 368 / 96 | 312 / 136 | 177 / 13 | 857 / 245 | <10000 ✓ | 406 / 192 |
| Waypoints / AI-Listen | 23 / 28 | 22 / 55 | 3 / 22 | 105 Listen | ✓ | 66 |
| Guards (chr-IDs) | 36 (0..47) | 65 (0..67) | 10 (20..30) | 111 | chrnum < 0xF0 ✓ mit Remap | 33 |
| propDef-Records | 329 | 524 | 140 | 993 (Objekte ~750) | MAX_PROPS 1024 (knapp) | ~440 |
| Türen | 18 | 46 | 6 | 70 | ✓ | 33 |
| Ziele (00A) | 4 | 5 | 4 | **13** | **OBJECTIVES_MAX 10** | 9 |
| Stage-Flags (objective_bitfield) | 6 | 14 | 5 | 25 von 32 | ✓ mit Remap | 2×16 |
| Musik (main / x) | M_DAM / M_WIND | M_FACILITY / M_FACILITYX | M_RUNWAY / M_RUNWAYPLANE | Wechsel je Zone | | |
| Fog far / near (live) | 15000 / 3333 | 5000 / 0 (+ALT 1000) | 15000 / 6000 | Env-Wechsel je Zone | | 1 Env |
| Stage-ID / Brief | LEVELID_DAM / UbriefdamZ | LEVELID_FACILITY / UbriefarkZ | LEVELID_RUNWAY / UbriefrunZ | Slot Dam | | |
Schlüsselpunkte (stock): Dam-Start Pad 33; Bungee Pad 330 (ai_24: Bond im Raum von Pad 330 -> Ziel-Flag, Fall, Ende);
Facility-Start Pad 167 (Vent Raum 13); Facility-Ende ai_47 (Pads 309/135, Endraum 69, Doppeltür 57/58 = pad3d 133/134);
Runway-Start Pad 53 (Raum 1); Flugzeug pad3d 2 (Aircraft-Prop 101), Ende über Flugzeug-Aktivierung (ai, exit_level).

## 2. Engine-Limits – was zu tun ist (P0, alles Port-Code)
1. Räume: MAXROOMCOUNT -> 255, firststaninroom[139] -> [255], alle 9 MAXROOMCOUNT-Nutzer + u8-Raumlisten prüfen (0xFF-Terminator: max ID 254).
   Belegung: Dam 1..136 (stock-IDs bleiben), Facility 137..213, Runway 214..230, neu 231..~242. Reserve 12.
2. Portale: PORTMAX 255 -> 512. Audit u8-Portalnummern (specialportalarray ist pro Level und u8 – Dam-Einträge bleiben gültig,
   weil Dam-Portale vorne bleiben; Facility/Runway-Specials ggf. als u16-Liste im Port nachbilden), D_800442FC/D_800443C4/portalStatuses mitziehen.
3. Ziele: OBJECTIVES_MAX 10 -> 16 (Watch-Menü-Liste, v4.4-Ziel-HUD, Debrief, Speicherstand-Bits prüfen). Alternative (Entscheidung Rudi): auf 10 kürzen.
4. MAX_PROPS 1024 -> 1536 und g_TexCacheItems 150 -> 256 vorsorglich (Peak messen; Schichten sind nie gleichzeitig sichtbar).
5. mema +8 MB (wie SurBunk +3 MB).

## 3. Umsetzung (wie SurBunk, pro Teil)
- **Dam** (Host, stock): Startpunkt, Ziele, Wachen unverändert. ai_24 (Stock-Bungee mit Abblende/Ende) wird ersetzt: spielbarer Bungee
  (Kamera-Fahrt + Seil, 2-3 Nachschwinger) bis zur Plattform am Dammfuß (Achse A); Bungee-Ziel bei der Landung erledigt.
- **Plattform + Laser-Platte** (neu, Achse A): Train-Bodenluke 1:1 (STACK_PLAN §7): PROP_HATCHDOOR/DOORTYPE_FALLAWAY + 20 PROP_HATCHBOLT
  + LockDoor; Watch-Laser (Item 23, Ammo Typ 24 × 300). Platte fällt, Schacht 1 offen.
- **Schacht 1** (neu, 24 237 live): Abseilfahrt (Seil-Rendering aus SurBunk-Rappel v4.1), ~8 s, Ende im Vent-Kanal Raum 13 (Deckenöffnung, Geometrie-Edit
  wie B28-Cap bei SurBunk). Facility-Stock-Intro (Bond im Vent) entfällt; Facility-Startwaffen werden beim Ankommen gutgeschrieben (Entscheidung).
- **Facility**: komplett, T_F (Rotation 0). Ende ai_47 (Abblende/Level-Ende) ersetzt: Doppeltür 57/58 -> Raum 69 -> neue Tür in der Fernwand
  (z -6651) -> kurzer Gang -> Aufzugskopf (Achse B). Facility-Ziele müssen vorher erledigt sein? (Entscheidung, Vorschlag: Tür nur offen, wenn Facility-Pflichtziele erledigt).
- **Schacht 2** (neu, 25 048 live): Lastenaufzug-Fahrt (Kabine als Modell, Bond-Position skriptgeführt, Blick frei), ~10 s.
- **Runway**: komplett, T_R (Rotation 180 um B). Aufzugsfuß -> Öffnung in der Rückwand von Raum 1 -> Stock-Startpunkt. Runway-Stock-Intro
  entfällt; Missionsende stock am Flugzeug (Flucht im Flugzeug) – Abschluss erst wenn alle 13 (bzw. pro Schwierigkeit) Ziele erledigt.
- **Setup-Merge** (3-fach, sbsetup-Muster): Dam ganz, Facility angehängt (pads +368, pad3d +96, chrs +0x40, Flags remap), Runway
  (pads +680, pad3d +232, chrs +0x90 -> 0xA4..0xAE, Flags remap). Flag-Remap: Facility behält ihre 14 Bits; Dam 6 Bits -> 0..5;
  Runway 5 Bits -> 6,7,10,11,12; frei bleiben 13,14,15,18,19,24,31 (eigener Zustand im Port-Code, nicht in Flags). AI-Walker über alle
  105 Listen (fail closed), Texte LDAM+LARK+LRUN, Cutscene-Kameras durch T. Ziele a..m (13), M/Q-Funk + Ziel-HUD (v4.4-Code).
- **Laufzeit-Zonen** (Raumbereich/Bond-y): Musik (M_DAM -> M_FACILITY -> M_RUNWAY), Fog/Sky-Env (Dam -> Facility -> Runway), visibility je Raum
  (0.2/1/1, SurBunk-Hook), levelscale-abhängige Konstante (unknownfloat/levelscale) je Zone. Wechsel nur in den Schächten (unsichtbar).
- **Missionsauswahl**: neuer Eintrag "Arkhangelsk", gemeinsames Briefing (aus drei Briefs, Englisch), neues Vorschaubild, alle Schwierigkeiten, nur 1 Spieler.
- **Inventar/Munition**: durchgehend; Ankunfts-Gutschrift der Facility/Runway-Startwaffen (Entscheidung).

## 4. Phasen und Aufwand (Sitzung = langer Arbeitsblock)
| Phase | Inhalt | Aufwand |
|---|---|---|
| P0 | Limits anheben + Audit (Räume/Portale/Ziele/Props/TexCache), Tools: Extraktion+T_F/T_R für Räume/Stan/Portale/Pads, Überlapp-/Lückenprüfung, Präzisions-Check Facility | 2 |
| P1 | Geometrie-Generator: Plattform+Plattensitz, Schacht 1, Deckenöffnung Raum 13, Gang+Aufzugskopf, Schacht 2, Ankunft Raum 1; Stan, Portale, Verifier; Fly-Cam | 3-4 |
| P2 | Runtime: drei BG-Quellen (Dam stock, Facility/Runway gestreamt + T), Stan-Zusammenbau, Raumtabelle, Preflight/fail closed, Zonen (Env/Musik/Vis) | 2-3 |
| P3 | Setup-Merge 3-fach + AI-Walker (Facility 55 Listen!), 13 Ziele, Texte, Flags, Türen/Schlösser, Cutscenes | 3-4 |
| P4 | Gameplay: spielbarer Bungee, Laser-Platte, Abseilfahrt, Facility-Ausgangstür, Aufzugsfahrt, Runway-Ende, M/Q-Funk, Ziel-HUD | 3-4 |
| P5 | Missionsauswahl-Eintrag, Briefing, Vorschaubild, englische Texte | 1 |
| P6 | Tests bis 0 Fehler auf 007 (+ Regression stock Dam/Facility/Runway, SurBunk), Windows-Build, Staging, Installation durch Main | 2-3 |
Gesamt **≈ 16-22 Sitzungen**. Reihenfolge so, dass jede Phase einzeln testbar ist (P2 = begehbar mit Teleport, P3 = Wachen/Ziele, P4 = Übergänge).

## 5. Risiken (hoch -> niedrig)
1. AI-Remap 3-fach (Facility 55 Listen, Scientist-/006-Logik, Runway-Flugzeug/Panzer) – ein falscher Bezug = kaputtes Ziel. Hoch. Walker fail closed + Ziel-Tests je Schwierigkeit.
2. Portal-Limit 255 -> 512 (u8-Stellen im bg.c). Mittel-hoch. P0-Audit zuerst; scheitert es -> Fallback Stage-Swap.
3. Raum-IDs 242 von 254 (wenig Reserve). Mittel. Notfalls unsichtbare Dam-Kulissenräume zusammenlegen.
4. Facility-Präzision: Host-Einheit = 4.28 live; 38 von 9 325 Facility-Vertices (0,4 %) fallen beim Runden zusammen, max. Fehler ±2.1 live.
   Mittel. Option B: Facility-Räume mit eigener Skalenmatrix zeichnen (Vertices stock, nur Stan gerundet) – in P0 entscheiden.
5. Env/Fog/Sky-Umschaltung je Zone (SurBunk hatte nur eine) – neu. Mittel. Wechsel im Schacht, nie im Blick.
6. Ziele 13 > 10: Watch-Menü/HUD/Debrief/Speicherbits. Mittel.
7. Props/Texture-Cache Peak. Niedrig-mittel (messen).
8. Lange Schächte (24-25 k live) – Fahrten skriptgeführt, nie freier Fall (kein Fallschaden in GE, aber 7 s Sturz wirkt falsch). Niedrig.
9. Aufwand/Tokens hoch (16-22 Sitzungen). SurBunk/v4-Muster bleibt Fallback.

## 6. Offene Entscheidungen für Rudi
1. Schichtabstand 20 000 live (Empfehlung) – Schächte damit 24-25 k live (Fahrten 8-10 s). Kleiner geht technisch auch (Portale trennen schon).
2. Symmetrie: zwei Achsen A (Bungee/Platte/Vent) und B (Ausgang/Runway-Start) – oder eine Achse mit 9 110-live-Rückgang (~45 s)?
3. Bungee 7,3° schräg (Empfehlung) oder Kragarm-Sprungbrett an der Krone für exakt senkrecht?
4. Watch-Laser ab Missionsstart oder per Q-Funk nach der Landung?
5. Schacht 1: Abseilen (Empfehlung) / Schacht 2: Lastenaufzug (Empfehlung) – oder beide gleich?
6. Facility-Ausgangstür erst nach erledigten Facility-Zielen offen?
7. Ziele: auf 16 anheben (alle 13 behalten, Empfehlung) oder auf 10 kürzen?
8. Facility/Runway-Startwaffen beim Ankommen gutschreiben (Empfehlung) oder nur Mitgebrachtes?
9. Rückweg erlaubt (Runway -> Facility -> Dam)? Vorschlag: nein (Schächte nur abwärts, wie SurBunk-Schacht).
10. Go für ≈ 16-22 Sitzungen.

## 7. Team (optional, Main baut ohne sie)
team/{level,animation,npc,sound}/INTEGRATION.md: Koordinaten, IDs, Timings, Formate. Lieferungen werden erst nach Rudis OK eingebaut.
Sound hat geliefert (team/sound, nicht eingebaut): echte Y-Grenzen stehen in STACK_PLAN §8 / team/sound/INTEGRATION.md.
