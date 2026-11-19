# control_v1 – Control-Wachstube (auf Train v4ah / cbd1cfa)

## Änderung

Westlich des Control-Starts (Raum 91) liegt die neue Wachstube (Raum 93).
Eine neue, bedienbare Blast-Doppeltür ist an die **schräge** Westwand angepasst.
Felsmaterialien und Beleuchtungscharakter stammen aus dem Startbereich.
Die ursprünglichen Türen 181/182 und ihr Weg über Portal 139 bleiben unverändert.
Zwei normale Pads sind vorbereitet; **keine neuen Wachen, Intros oder KI**.
Raum 94 ist ausdrücklich noch nicht enthalten. Die Nordwand von 93 endet flach
bei Z=-492 für einen möglichen späteren Anschluss.

## IDs und Geometrie (rohe GE-Weltmaße)

- Raum 93: X ca. -2128 bis -1987, Y 0..119, Z -621..-492.
  Ostwand folgt der realen Westwand von 91, nicht der Entwurfsebene X=-1994.
- Neues Portal: Laufzeittabellenindex **148**, Räume **91/93**. In den
  C-Assets wird kein `portal_141`-Symbol angelegt; 141 war nur der nächste
  freie Entwurfssymbolname. Symbolnummer und Tabellenindex nicht verwechseln.
- Portalpunkte vor dem normalen BG-Order-Pass:
  (-1992.7105263,113,-593), (-1988.1666667,113,-519),
  (-1988.1666667,0,-519), (-1992.7105263,0,-593).
- Mittelpunkt: (-1990.4385965,56.5,-556). Türanker bleiben wie beim Original
  ungefähr auf Y=13; sie sind um das Portal gedrehte Klone der Originalpads.
- Props **293/294**, Modell **144**; Boundpads **197/198**, Link-Offsets +1/-1.
  Alle sonstigen Türparameter stammen unverändert von Props 181/182 und
  Boundpads 163/164 (inklusive des entsperrten Bedienverhaltens).
- Normale Pads **231/232**: (-2080,0,-556), Blick (1,0,0), und
  (-2060,0,-600), Blick (0.5,0,0.87). Laufzeitpositionsskalierung wie beim Spiel.
- Neue Stan-Tiles: **0x5df000..0x5df007**, Raum 93. Die zwei alten
  Westgrenz-Tiles behalten IDs; pro Tile wird nur ein Grenzpunkt eingefügt.
  Öffnungskanten: (-1993,0,-593) -> (-1990,0,-552) -> (-1988,0,-519).
  Kollisionskoordinaten sind ganzzahlig, Portalwerte Float.
- Die alte Slotnummer 92 ist im BG nur der Endoffset-Datensatz. Nach dem
  Lesen der Originalgrößen bleibt sie leer; Raum 93 erhöht g_MaxNumRooms auf 94.

## Laufzeit-Einhängung

`port/src/port_controlpatch.c` und `port/include/port_controlpatch.h`:

1. `portControlLevelBegin` bereitet eine Kopie des gepackten Stan vor; nur
   `LEVELID_CONTROL=23`. Alle alten Tilelinks werden auf neue Offsets abgebildet.
2. `portControlBgReady` prüft Originalraum-/Portalzahlen, aktiviert Stan, hängt
   Raum 93 und Portal 148 vor Bounds-/Sichtbarkeitsinitialisierung ein.
3. `portControlRoomData` liefert synthetische Vertex-/Primary-DL-Buffers für
   91/93 in den normalen BG-Streaming-Lader. Raum 91 behält seine originale
   Secondary-DL. Nur 7 Westwand-/Leisten-Dreiecke werden durch ausgeschnittene
   Teile ersetzt; alle anderen alten Dreiecke bleiben byte-identisch.
   Native Texturexpansion nutzt getrennten Scratch, auch bei gecachten Reloads.
4. `portControlSetup` kopiert Setupdaten nach Skalierung und vor Propzählung;
   hängt ausschließlich zwei Türen und zwei leere Pads an. Originalsetup,
   Pfade, AI-Listen und Spawn-Intros werden nicht verändert.
5. `portControlMemaExtra` reserviert für Control 1 MiB zusätzlichen Raumheap.

Hooks in `src/game/bg.c`, `src/game/prop.c`, `src/boss.c`.
Train-Hooks und `port_trainpatch.c` bleiben unverändert. Kein ROM-Patching,
keine Asset-C-Änderungen; funktioniert mit `GE_ROMDATA_FALLBACK=OFF`.

Die reproduzierbaren Meshdaten entstehen mit
`python3 port/tools/control_v1/generate.py` aus den drei auditierten Binärdateien.
Keine zusätzliche Texturdatei ist für diese Version nötig.

## Prüfungen ohne Spielstart

- `port/tools/control_v1/test.sh`: eigenständiger 32-Bit-Test, **nicht** das
  Spiel. Originales gepacktes Stan-Fixture, echte Stan-Suche und Tile-Walks;
  20 Stageneuladungen; beide Öffnungshälften hinein/zurück; Wand außerhalb
  der Öffnung gesperrt; Original-Props/Pads byte-identisch; keine neuen NPCs;
  Portal-Baseline-Fehler bleibt geschlossen; Train bleibt ausgenommen.
- `python3 port/tools/control_v1/test_geometry.py`: Offline-Meshprüfung;
  56 Strahlen durch die Öffnung frei, Wand/Kopfsteg außen geschlossen,
  alle anderen Originaldreiecke unverändert; nur Originalmaterialien.
- Release-Crossbuild mit dem bestehenden MinGW-Buildverzeichnis.

Es gibt **noch keinen visuellen oder spielerischen Laufzeittest**. Das Spiel
wird vom Agenten nicht gestartet. Türanimation, Cave-Look, Sichtbarkeit und
Kollision am installierten Build müssen deshalb von Rudi geprüft werden.

## Rudi: bitte testen

1. Control betreten, nach Westen schauen.
2. Neue Blast-Doppeltür öffnen.
3. Felsoptik/Licht mit dem Start vergleichen.
4. Wachstube betreten und wieder herausgehen, auch an beiden Türhälften.
5. Die ursprünglichen zwei Türen führen unverändert in denselben Bereich.
6. Es gibt noch keine zusätzlichen NPCs.

## Installation

Nur nach ausdrücklicher Freigabe: `install.ps1` im selben Tools-Verzeichnis.
Das Skript bricht ab, wenn ProjectMidas läuft oder der installierte Hash nicht
zur v4ah-Baseline passt. Es sichert EXE und INI vor dem Austausch, ändert die
INI nicht, verifiziert SHA256, archiviert unter `D:\GoldenAi\ge_control\v1`
und räumt erst nach erfolgreicher Verifikation seine gexfer-Kopien auf.
Niemals Spielstart, CloudAgent oder Push.
