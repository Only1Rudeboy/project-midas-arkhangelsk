# Control v8 — Lüftungsraum (Raum 93): Licht, Details, Schatten, Leben

Basis: control_v7 (Commit 87de0cc, EXE 01579940…). Maschine, Türen, Wachen
Chr 34/35, Teleport `control_wachstube`, Stan/Kollision und Raum 85 bleiben wie
in v7 (Stan: 38 Kacheln, 76 interne Links, 6 Brücken – unverändert).

## Licht und Details (Geometrie, nur Raum 93)
- **Deckenlampe** über dem Gerät: Gehäuse + 2 Abhängestangen, Leuchtfläche mit
  der Stock-Control-Lampentextur 0x567 (wie Räume 80/84). Weißes, ruhiges Licht,
  kein Flackern, keine Farbe.
- **Details:** Rohrschellen (je 2 pro Kanal, genietet) + Querstrebe zur Decke,
  Kabelkanal vom Bedienfeld zum Sockel mit Stopfbuchse, Warnstreifen (Stock-
  Textur 0x44C) rund um den Sockel, Abluftgitter (0x305) an der Nordwand.
- **Gebackene Vertex-Schatten:** Lichtabfall der Lampe mit weichen Schatten
  (5 Samples, Verdecker: Gerät, Sockel, Kanäle, Strebe), Kontaktschatten unter
  und hinter dem Gerät, unter Kanälen/Schellen, in Wand-Boden- und Deckenkanten.
  Grundton wie Raum 85 (Faktor 0.94 ohne Licht), dezent.

## Leben im Raum
- **Ventilatoren drehen sich** langsam (60°/s, Rotor-UVs zur Laufzeit) und in
  Raum 93 läuft ein leises Lüftungsbrummen (ENGINE_ROOM_SFX, 40 %, nur wenn Bond
  in 93 ist). Alle Schwierigkeitsgrade.
- **007: Bedienfeld anschießen** → Lüftung aus: Ventilatoren laufen in 3 s aus,
  Brummen stoppt, Bedienfeld-Lampen dunkel, kurzer Alarm (5 s; ein schon
  laufender Alarm wird nicht verkürzt). Auf Agent/SA/00A ist das Panel nur Deko.
- **007: Körperpanzer** (Klon des Stock-Control-Panzers) in der SW-Ecke von 93,
  weg von Tür, Laufwegen und Teleportpunkten. Keine Kollisionsänderung.
- **007: dritter Soldat** bei Alarm (jeder Alarm): Standard-Control-Soldat
  (Vorlage Chr 10: Body 0, AI 2, Health 10, Reaction 100, MP5K) erscheint in
  Raum 85 vor der Blast Door (Pad 236, nie direkt neben Bond), die Tür öffnet,
  er läuft hindurch nach 93 (Pad 237). Einmal pro Durchgang.
- **Sentry Gun startet eingefahren** in einem Deckenschacht (90 × 88, 100 hoch)
  über ihrem v7-Platz: inaktiv (Zieldistanz < 0 → sieht Bond nicht, feuert
  nicht), Lauf diagonal geparkt, damit nichts durch die Felsdecke ragt. Bei
  Alarm (Panel-Alarm oder normaler Control-Alarm) fährt sie in 2 s weich herunter
  und wird dann aktiv. Alle Schwierigkeitsgrade.

## Technik / Sicherheit
- Alles weiterhin über Runtime-Hooks (`port_controlpatch.c`); ROM-Daten
  unverändert. Neue Hooks: `portControlBgHit` (chrprop.c, Treffer auf BG),
  größerer Scratch für die synthetische Raum-DL (bg.c, 32 KB; Raum 93 = 8.8 KB).
- Neue Pads 235–237 mit echtem Floor-Finder geprüft (236 in Raum 85).
- Runtime fail-closed: Rotor-/Panel-Vertices werden vor jedem Schreiben gegen
  die erwarteten Koordinaten geprüft; nach einem Raum-Reload neu angewendet.
- Alle v5–v7-Schutzmechanismen bleiben (141 Portale live, Scale-Erhalt,
  Floor-Preflight, Rollback, ehrliche Logs). Train und andere Level unverändert.
