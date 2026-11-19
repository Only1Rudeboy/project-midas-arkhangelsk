# Bunker 3 – Integration für Main (Entwurf, NICHT im Spiel getestet)

Branch `designer-bunker3` (Worktree `/workspace/designer_b3`). Neue Dateien:
`port/src/port_bunker3.c`, `port/src/port_bunker3.h`, `port/src/port_bunker3_geo.h` (generiert),
`port/tools/bunker3/*`. **Keine** bestehende Main-Datei wurde geändert – die Aufrufe unten
fehlen noch. Solange sie fehlen, ist Bunker 3 tot (nur kompiliert, wird nie aufgerufen).
`port/src/*.c` wird von CMake gegloppt, d. h. `port_bunker3.c` wird automatisch mitgebaut.

## Aufrufstellen (alle `#ifndef TARGET_N64`)

| Datei / Stelle | Einfügen |
|---|---|
| `src/game/bg.c` load_bg_file, direkt nach `portControlLevelBegin(levelid, (void *)gptr_stan);` (~Z. 1112) | `portBunker3LevelBegin(levelid, (void *)gptr_stan);` |
| `src/game/bg.c` direkt nach `portControlBgReady();` (~Z. 1285, vor `initializeRoomData()`) | `portBunker3BgReady();` |
| `src/game/bg.c` bgLoadRoomVtxData (~Z. 3010) | `if (portControlRoomData(roomnum, 0, dst, len, &result) \|\| portBunker3RoomData(roomnum, 0, dst, len, &result)) {` |
| `src/game/bg.c` bgLoadRoomPrimaryGdl (~Z. 3118) | `if (portControlRoomData(roomnum, 1, dst, allocsize, &expanded_size) \|\| portBunker3RoomData(roomnum, 1, dst, allocsize, &expanded_size)) {` (gleiche `controlPrimary`/`controlScratch`-Logik; alle neuen DLs ≤ 5,3 KB < 32 KB) |
| `src/game/bg.c` nach `result = portTrainRoomVtx(...)` (~Z. 3083) | `result = portBunker3RoomVtx(roomnum, dst, len, result);` |
| `src/game/bg.c` nach `expanded_size = portTrainRoomGdl(...)` (~Z. 3153) | `expanded_size = portBunker3RoomGdl(roomnum, dst, allocsize, expanded_size);` |
| `src/game/bg.c` nach `expanded_size = portTrainRoomSecGdl(...)` (~Z. 3258) | `expanded_size = portBunker3RoomSecGdl(roomnum, dst, expanded_size);` |
| `src/boss.c` neben `portControlMemaExtra` (~Z. 484) | `g_CurentMaMallocValue += portBunker3MemaExtra(g_StageNum);` (+3 MB nur Bunker-2-Stage **und** Flag 1) |
| `src/game/lv.c` neben `portControlTick()` (~Z. 1979) | `{ extern void portBunker3Tick(void); portBunker3Tick(); }` |
| `src/game/prop.c` proplvreset2, direkt nach `portControlSetup();` (~Z. 2227, vor `portCavernsSetup()`) | `{ extern void portBunker3Setup(void); portBunker3Setup(); }` |
| `CMakeLists.txt` `ge_warncheck` | `port/src/port_bunker3.c` in die Liste aufnehmen |

Reihenfolge der Post-Hooks: Train zuerst, Bunker 3 danach (Train patcht nur Train-Räume).

## Bunker 3 = eigenes Level, Schalter `portBunker3Active()`

Bunker 3 ist eine **eigene Mission** mit eigenem Eintrag im Mission-Select-Menü und benutzt die
Stage-Dateien von Bunker 2 (`bg_sevb_all_p`, `Tbg_sevb_all_p_stanZ`, `UsetupsevbZ`, `LEVELID_BUNKER2`).
**Bunker 2 bleibt komplett Stock.** Dafür gibt es in `port_bunker3.c` (deklariert in `port_bunker3.h`):

| Funktion | Wer ruft | Wirkung |
|---|---|---|
| `void portBunker3SetActive(int on)` | **nur Main**: `1` beim Start über den neuen Platz „Bunker 3“, `0` bei jedem anderen Start (Bunker 2, alle anderen Missionen, MP, Konsole `bunker2`, Neustart aus einem anderen Level) | setzt ein internes Flag, Standard **0** |
| `int portBunker3Active(void)` | Main, Animation Bot, NPC-Bot (nur lesen) | 1 = die laufende Mission ist Bunker 3 |

Die Definition liefert port_bunker3 selbst (keine zweite Definition in Main). Main muss das Flag
**vor** `load_bg_file` (also vor `portBunker3LevelBegin`) und vor `boss.c`-MemaExtra setzen und darf es
während des Levels nicht ändern.

Alle Hooks hängen am Flag: `LevelBegin` (nur `LEVELID_BUNKER2 && portBunker3Active()`),
`MemaExtra` (+3 MB nur dann), `BgReady`, `Setup`; `RoomData`/`RoomVtx`/`RoomGdl`/`RoomSecGdl`/`Tick`
arbeiten nur, wenn die Erweiterung in diesem Level live wurde (geht nur mit Flag 1).
**Flag 0 ⇒ Bunker 2 bytegleich Stock** – Harness-Test „flag 0“: Stan-Datei (45 216 Bytes),
`firststaninroom`, Raumtabelle, 75 Portale, `g_BgRoomInfo`, alle 68 Stock-Raum-Streams durch die
Vertex-/DL-Hooks, das komplette Setup (Pads, Bound-Pads, Waypoints, Hallen, Propdefs) bytegleich,
kein neuer Raum ausgeliefert, kein Zusatzspeicher. Flag 1 ⇒ alle übrigen Tests (Bunker 3 komplett).
Die frühere Umgebungsvariable `GE_BUNKER3` gibt es nicht mehr; `GE_BUNKER3_FANS=0` bleibt (nur Lüfter).

### Was Main für den neuen Menüeintrag braucht

1. **Eintrag in `mission_folder_setup_entries[]`** (`src/game/front.c`): `type = MISSION_PART`,
   `stage_id = LEVELID_BUNKER2` (gleiche Stage-Dateien, Nebel, Musik `M_BUNKER2`, Speicherprofil aus
   `boss.c`), eigene `mission_num` (heute 0..19, `SP_LEVEL_MAX` = 20 ⇒ neuer Platz 20; Speicherstand,
   Bestzeiten und Freischaltung entscheidet Main), Briefing vorerst `UbriefsevbZ` oder ein Port-Text.
2. **Name englisch**: Levelname **„Bunker 3“**, Missionsname **„Severnaya – Bunker 3“** (Ordner-/Icon-Text).
   Der ROM-Textbestand hat nur „Bunker“ (`TITLE_STR_126_BUNK`) – der neue Text muss als Port-String kommen.
3. **Start**: beim Start über diesen Eintrag `portBunker3SetActive(1)`, sonst überall `portBunker3SetActive(0)`.
4. **Nur Solo**: der Eintrag erscheint nur in der Solo-Missionsauswahl; im MP (`LEVELID_BUNKER2_MP`) bleibt
   das Flag 0.
5. **Ziele** nach Schwierigkeit (von Rudi bestätigt): Agent 4, Secret Agent 6, 00 Agent 8, 007 alle 9 –
   Liste mit englischen Texten in `STEALTH_BUNKER3.md` („Ziele“). Ziele setzt Main/NPC-Bot, der Hook nicht;
   Zähler für Kamera-/Alarmziele: `portBunker3StealthCount()`.
6. **Alles andere gilt auf allen Schwierigkeitsgraden**: Türen, Kameras, Alarme, Schächte, Gitter,
   versteckte Wände. Der Hook löscht in jedem angehängten Record die „nicht laden auf Agent/Secret/00/007“-Bits
   (`flags2 & 0xF0`, prop.c `1 << (difficulty + 4)`); Harness prüft alle 4 Stufen.

## Verhalten / Fail-closed

* LevelBegin: gepackte Stan-Kopie = Stock-Kacheln + Splitpunkte auf 5 Stock-Türkanten (Räume
  60, 7, 8) + 1914 neue Kacheln; jede Stock-Kante muss exakt einmal mit den erwarteten
  Koordinaten gefunden werden und unverlinkt sein, sonst Stock.
* BgReady prüft live: g_MaxNumRooms == 69, Slot 69 = Stock-Endrecord, Slot 70 leer,
  Portal-Terminator n (ROM: 75) + 123 < PORTMAX, Skala (Stan×Pad ≈ 1). Dann Stan tauschen,
  68 Probe-Punkte durch den echten `stanFindTileBelowPos`; ein Fehler ⇒ Stock-Stan zurück,
  BG unverändert.
* Stock-Räume 60/7/8: Patch nur wenn FNV-1a über Vertex-Tabelle (Host-Order), Primär- und
  Sekundär-DL (BE) exakt den ROM-Werten entsprechen und jede zu maskierende TRI-Stelle ein
  G_TRI4/G_TRI1 ist. Sonst bleibt der Raum Stock (dann fehlt nur das Türloch, Stan-Brücke
  existiert trotzdem – siehe offene Punkte).
* Lüfter: Ruhepose + Winkel (kein Aufsummieren von Rundungsfehlern), jeder Rotor-Vertex wird
  vor dem Schreiben gegen die eigene Schattenkopie geprüft, Batch-Bounds werden auf die
  ganze Rotorscheibe erweitert, danach `portRoomCacheRoomFreed(room)`.

## Was Main ändern / entscheiden muss

1. **Render-Thread-Race** (Lehre control_v13): Rotoren schreiben Vertices in-place im
   Game-Thread. Für ruckelfreie Rotoren sollte Main die Snapshot-Technik
   (`portControlVtxSeg`) generalisieren oder die Matrix-Tail-Technik (v13) für Bunker 3
   freigeben. Bis dahin: `GE_BUNKER3_FANS=0` als Rückfall.
2. **Raumslot-Verwaltung generalisieren**: Control (Slot 93) und Bunker 3 (70..137) haben je
   eine eigene Kopie der Raumtabelle und der Portalliste. Vorschlag: ein gemeinsamer
   `portBgAppendRooms(first, n, records, portals)` in einem Main-Modul; Grenzen:
   `firststaninroom[139]`/`g_StanRoomBounds[139]` ⇒ Raum-ID ≤ 138, MAXROOMCOUNT 150,
   PORTMAX 200 (Bunker 3: 75 + 123 = 198), MAXPORTALSPERROOM 20.
3. Sekundär-DL von Raum 60 wird per Post-Hook maskiert (2 Streifen-Dreiecke an der Türöffnung),
   die Reststücke werden in der Primär-DL mit dem Stock-Sekundärzustand gezeichnet.
4. Setup: Türen, Waypoints, Kameras, Alarme und Gitter setzt jetzt `portBunker3Setup()` (siehe unten);
   Gegner/Objekte kommen weiterhin vom NPC-Bot (Pads-Vorschlag `pads.json`, Wachen-Vorschlag in STEALTH_BUNKER3.md).
5. Bunker 2 hat 1 BG-Visibility-Command – unklar, ob es die neuen Räume beeinflusst
   (bisher nur offline geprüft: Portalgraph, Stan, Streams).

## Tests (offline, kein Spielstart)

`port/tools/bunker3/test.sh /pfad/zur/rom.z64` – extrahiert die unveränderten ROM-Dateien,
regeneriert den Header (muss bytegleich sein), `checks.py` (0 FAILS), mingw-i686 und
gcc -m32 mit `-Wall -Wextra -Werror`, dann Harness in O0/O2/ASan+UBSan:
Stan/BG live, 121 Stock-Pads auf derselben Kachel + echter Pad-Binder, alle 68 Räume per
Stan-Links von Stock-Pad 0 erreichbar, echter Walker durch alle 6 Stock-Türkanten, 68 Raum-Streams
(DL-Walker), 3 Stock-Patches gegen ROM-Hashes, Rotoren/Hum, Fail-closed-Fälle
(Skala, Raumzahl, kaputter Boden ⇒ Rollback, anderes Level, verschobene Stock-Kante,
manipulierter Stream, manipulierter Rotor).

## Setup-Hook `portBunker3Setup()` (Türen, Wegnetz, Stealth-Props)

Läuft in `proplvreset2` direkt nach `portControlSetup()` (nur mit `portBunker3Active()`) – dann sind Stock-Pads/Bound-Pads promoted,
skaliert und gebunden, Waypoints/Hallen promoted, und noch kein Objekt erzeugt. Nur wenn die BG-/Stan-
Erweiterung live ist (`portBunker3Live()`). Er baut Kopien der Setup-Tabellen: Stock-Records zuerst und
**bytegleich**, unsere angehängt, dann werden die Zeiger in `g_CurrentSetup` umgehängt.

| Was | Wo | Bedingung |
|---|---|---|
| 77 Türrahmen mit Stock-Türen `PROP_SEV_DOOR4_WIND` (134 Flügel: 61 Paare 46/47 live kopiert + 16 gekürzt – 12 Einzelflügel (Vorlage 46, unverlinkt, 60er-Öffnung), 4 Durchgänge ohne Flügel; schlüssellos) | jeder Türrahmen | alle Schwierigkeitsgrade; im MP-Setup (`Ump_setupsevbZ`: 0 Waypoints) schlägt die Stock-Link-Prüfung fehl ⇒ dort bleibt alles Stock (Harness-Fall) |
| 347 Waypoint-Pads, 66 Hallen; je ein Pad auf jeder Türseite, Netz pro Raum, 6 Links ins Stock-Netz an den 3 Eingängen | Pads/Waypoints/Hallen angehängt | wie Türen; **keine** Waypoints in den 5 Schachträumen |
| 18 Kameras (Stock-CCTV, Vorlage = Bunker-2-Kamera mit ±30°), 18 Look-Pads | angehängt | nur `getPlayerCount() == 1`, alle Schwierigkeitsgrade |
| 10 Alarme `PROP_ALARM2` (PROPDEF_ALARM wie Bunker 1) | angehängt | nur Solo, alle Schwierigkeitsgrade |
| 31 Lüftungsgitter `PROP_HATCHSEVX` (StandardProp, Bound-Pad = Öffnung, Flags 0x10 Fit + 0x100 Kollision, 1000 HP, schießbar) | angehängt | nur Solo, alle Schwierigkeitsgrade |
| 3 versteckte Wände `PROP_ARCHSECDOOR1` (obj 297, ein unverlinkter Flügel auf dem Stock-Schiebetür-Record, Bound-Pad = Öffnung) | angehängt | alle Schwierigkeitsgrade, auch MP (Geometrie: ohne Wand wäre die Öffnung offen) |
| 289 benannte Pads (Ziele, Wachposten, Scharfschützen, MG, Alarmtrupp, Spawn, O7-Route, Hinterhalte), 69 Sitz-/Kojen-Pads | Pads angehängt (keine Props) | wie Türen |

**Prop-Bilanz (MAX_PROPS 600):** Bunker 3 hängt **196** Props an (134 Türflügel + 3 versteckte Wände + 18 Kameras + 10 Alarme +
31 Gitter; 30b8d99: 216, bc9b224: 192). Die 20 Props kommen aus der Türkürzung (`docs/door_cut_plan.md`, erste 16 Einträge,
`door_cut_active.json`; ändern: `python3 port/tools/bunker3/door_cut.py apply N` bzw. `apply --props P`, dann `test.sh`).
Im Header: `B3_NLEAVES` (Türflügel), `kB3Doors[i].nleaf` (2/1/0). Pads und Namen sind keine Props. Die 3 MG-Nester sind Raumgeometrie (Kisten im BG), kein Prop.
Der Rest bleibt für Figuren, Waffen und Objekte des NPC-Bots.

Fail-closed (Setup bleibt komplett Stock, nichts halb): Tabellen fehlen, Zähler über Kapazität, keine
Stock-Doppeltür-Vorlage mit passender Flügel-BBox, keine ±30°-Kameravorlage (Solo), ein Stock-Link-Waypoint
hat andere Pad-ID/Position/Halle als im Generator, ein neues Pad/Bound-Pad findet keinen Boden in seinem Raum.

API für Ziele (Main / NPC-Bot): `s32 portBunker3StealthCount(s32 type, s32 *destroyed)` – Anzahl unserer
`PROPDEF_CCTV`- bzw. `PROPDEF_ALARM`-Records, live gezählt, `*destroyed` = davon zerstört
(`objGetDestroyedLevel != 0`); 0 wenn nicht live. `portBunker3SetupLive()` meldet, ob der Hook griff.

Was Main noch tun / entscheiden muss:

1. Den einen Aufruf in `prop.c` einfügen (Tabelle oben). Reihenfolge: nach `portControlSetup()`.
2. **Gitter im Spiel prüfen**: `PROP_HATCHSEVX` ist in Surface eine Tür (FALLAWAY); als StandardProp auf
   einem Bound-Pad ist Skalierung/Ausrichtung (up = entlang der Wand, look = +Y wie die Türflügel) und das
   Verhalten nach Zerstörung (Kollision weg?) offline nicht prüfbar. Rückfall, falls es nach dem Abschuss
   blockiert: als Tür-Record mit `doorType` FALLAWAY wie in Surface (dann „aufschießen/aufstoßen“).
3. Gitter-Textur: das Modell bringt seine eigene Severnaya-Textur mit (keine Facility-Textur). Ein
   Laufzeit-Retexturieren eines Modells ist nicht sauber fail-closed (gemeinsam genutzte Modelldaten),
   daher bewusst nicht gemacht.
4. Kameras: Montage-Pad up = waagrecht Richtung Ziel, look = +Y (Stock-Kameras: Wandnormale). Ausrichtung
   des Modells im Spiel prüfen.
5. Schlüsseltüren (Zellentrakt, Kommandobunker, Waffenkammer) sind nur Vorschläge (TUEREN.md).

Tests dazu (Harness, O0/O2/ASan+UBSan): Stock-Pads/Bound-Pads/Propdefs/Waypoint-Nachbarn bytegleich;
156 Flügel = Vorlage, verlinkt, auf dem Boden; geschlossene Flügel füllen den Rahmen, offen 96 BG Lücke,
Verbindung der Türseiten-Pads läuft durch die Lücke; **echtes** `init_path_table_links` (hängt bei
jedem Fehler – Timeout), alle 710 Waypoint-Links mit dem echten Walker gelaufen, echtes
`waypointFindRoute` von Stock-Waypoint 0 zu allen 325 (jeder Schritt ein Link), 156 Türseiten-Pads durch
ihre Tür verbunden, 0 Waypoints in Schächten; echter Walker durch alle 8 Gitteröffnungen, Schachtböden
(jetzt 31) – jedes Schacht-Teilstück verbindet ≥ 2 Öffnungen; echter Walker durch die 3 versteckten Wände;
Sitz-Pads: 32 cm freier Boden vor jedem nicht markierten Sitz (echter Walker), Kojen: Aufstehboden; O7-Route: alle 32 Segmente
mit dem echten Walker auf der Mittellinie und ±24 BG (Sprint-Breite); Namen → Live-IDs inkl. Sitz/Koje/versteckte Wand; Zähler live (1 zerstörte Kamera ⇒ 1); MP ⇒ nur Türen/Wegnetz; Fail-closed:
verschobenes Stock-Link-Pad, fehlende Türvorlage. `test.sh` dumpt zusätzlich das ROM-Setup neu und
vergleicht es mit `sevb_setup.json` (Generator-Eingabe).

## Namen, Getter und Räume für NPC-Bot / Animation Bot / Main

Alle Namen stehen in `docs/bunker3_names.json` (Feld `kind`: 0 Waypoint, 1 Pad, 2 Kamera, 3 Alarm, 4 Gitter, 5 Sitz, 6 versteckte Wand, 7 Koje;
`look` = Blickrichtung, dazu `seats`, `bunks`, `ambush`, `route`, `reinforce`). Getter (alle live, −1 wenn nicht live):

| Getter | liefert | Beispiele |
|---|---|---|
| `portBunker3PadByName(name)` | Pad-ID (Bound-Pads: 10000 + Index) | `O2_gallery`, `K6_west`, `M1_seat3`, `D1_east`, `B1_sniper`, `T4_spawn`, `T3_spawn`, `Z1_alarm1`–`4`, `Z1_cover1`, `O7_route01`–`33`, `S1_exit`, `O7_amb1_kneel`, `O7_amb1_brake`, `O7_amb1_guard1`, `O7_amb1_mine`, `O7_amb1_view`, `K1_bunk1`, `H01` |
| `portBunker3WaypointByName(name)` | Waypoint-ID | `K6_west`, `D1_east`, `B1_post1` |
| `portBunker3SitPad(i)` | Sitz (i < B3_NSEATS) bzw. Koje (B3_NSEATS + j) | Sitzliste / Kojenliste in STEALTH_BUNKER3.md |
| `portBunker3HiddenPad(i)` | 10000 + Bound-Pad der versteckten Wand | H01 = 0 |
| `portBunker3RoomByKey(key)` | BG-Raum-ID eines Bunker-3-Raums | `portBunker3RoomByKey("S1")` (O7-Ziel), `"Z1"` |

**Rahmen-IDs** haben sich gegenüber bc9b224 verschoben (G8-Zusammenlegung, Tür K5/U5a entfallen) – Tabelle in TUEREN.md.
Die Namen sind stabil; bitte Getter per Name statt fester IDs benutzen.

## Spiellogik – gehört dem NPC-Bot bzw. Main (wir liefern nur Pads, Räume, Getter)

* **O7 (Gefangener)** gibt es ab Secret Agent (nicht auf Agent). O7 zählt nur, wenn der Gefangene **S1 lebend erreicht**
  (Pad `S1_exit`, Raum `portBunker3RoomByKey("S1")`). Route `O7_route01`–`33` nur über Türen und Treppen; 3 Hinterhalt-Abschnitte
  mit Kniepunkt (SURRENDER_KNEEL, Anim-ID 48), Brems-Ansatzpunkt 140 cm davor, 4 Wachen, Timed-Mine-Fläche, Rettungs-Sichtpunkt.
* **Alarm während der Flucht ⇒ der Gefangene ist tot, O7 verloren.**
* **Alarm vor dem Öffnen der Zelle ⇒ der Gefangene lebt, Zusatzwachen auf `Z1_alarm1`–`Z1_alarm4` (ab SA/SA/00/007), O3 verloren.**
  Deckungspunkt `Z1_cover1` sieht alle vier (die Zelle bleibt erreichbar).
* **Alarmtafel zerstören/abschalten stoppt nur den Ton** – der Alarm bleibt ausgelöst (O3 bleibt verloren, O7-Regeln gelten weiter).
* Figurenzahlen laut NPC-Plan v2: Agent 20, Secret Agent 34, 00 Agent 48, 007 69 – genug benannte Posten-Pads siehe STEALTH_BUNKER3.md.

## Stock-Wachen von Bunker 2 und ai_25 (Abstimmung: Main)

Main schaltet die Stock-Wachen von Bunker 2 und `ai_25` im Bunker-3-Modus **selbst** ab (in seinem Teil von `portBunker3Setup()`).
Von uns gibt es dafür **keinen** Code und keine zweite Spawn-Unterdrückung; `portBunker3Setup()` lässt alle Stock-Records bytegleich.
Vorschlag (nur Hinweis): Abfrage über `portBunker3Active()`; der Schalter `portBunker3Active()/portBunker3SetActive()` bleibt in `port_bunker3.c`.

## v8.2-Nachtrag (12.11., für Main v28.3 / NPC-Bot / Animation Bot)

Offline erzeugt und geprüft (checks, stealth, audit, test.sh), **nicht im Spiel getestet**.

* **Ausstiegsgitter, Bodenabstand (x/z) zu Posten/Wachen/MG im Raum darunter** (audit.py misst jetzt 2D, Schwelle 150 BG für alle,
  Ziel 165 für M7/A1):
  * `M7_grate_exit` (-1125, 2100) → **(-1272, 2270)**, NW-Ecke des Funkraums, 168 BG zu `M7_post1`. Schacht D1d/D1e/D1f läuft jetzt auf x -1272.
  * `A1_grate_exit` (450, 700) → **(445, 530)**, Südgang hinter dem Kistenstapel, Stich `D2g` jetzt nach Westen (von D2e bei z 530),
    D2e auf x 500. **152 BG** zu `A1_guard1`/`A1_mg2` – das Maximum in A1, solange die Wachen-Pads bleiben. Für 165 müsste der NPC-Bot
    z. B. `A1_guard1` (295, 555) → (281, 555) und `A1_mg2` (558, 632) → (570, 640) setzen (audit: WARN, kein FAIL).
  * `D6_grate_y` (-1825, 700) → **(-1825, 900)**, zwischen den Y2-Lampen, 243 BG zu `Y2_guard2` (vorher 46).
  * Bolzen ziehen mit (je 4), Fallhöhen unverändert (M7 257 BG, A1 267 BG, D6_grate_y 197 BG), Raumlampen unverändert.
* **Wachen-Pads bleiben** (`PIN_69A3545`): `A1_post1`, `M7_guard2`, `Y2_guard2` auf ihren 69a3545-Positionen (M7_guard2 3 BG off-edge-Regel).
  Gewandert (Wegpunkte, Index gleich): `M7_hub`, `M7_path1`, `A1_hub`; Pickup `Y2_secret1` 3,5 BG. `M7_post1` blickt jetzt vom Gitter weg.
* **Stabile NPC-Stehplatznamen**: 17 Alias-Zeilen `<Raum>_npc<n>` auf den anonymen Pfad-Wegpunkten (Index und Primärname bleiben),
  setupgen bricht ab, wenn ein Platz sich um > 1 BG verschiebt.
* **L1_grate_obs**: Daten bleiben a = L1, b = D2i (wie alle Gitter); Mains Fix ca5b207 (Bolzen-/Flügelseite aus bondRoom) ist in
  `port_bunker3.c` + Harness übernommen. Audit prüft: jeder Wandgitter-Bolzen liegt im Raum auf Bonds Seite.
* **Gepinnt (Audit FAIL bei Abweichung)**: `B1_maptable`, `G9_workbench`, `W1_locker`, `W2_coldcorner`, `K1_front`, `S3_smoker`,
  `S3_rope_top`, `S3_rope_foot`, `S3_start` (Position und Blick).
* `cold_rooms` enthält jetzt W2 (kalte Ecke `W2_coldcorner`).

### v8.3: Nehmer-Pad für Anim 67/68 und W1-Spindwand

- Geber live: `W1_talk1` (Raum W1), Pos (−1590, 93, 700), Blick (0, 0, 1).
- Lokaler Rahmen des Gebers: +z = Blick, +x = (Blick.z, 0, −Blick.x) = (1, 0, 0).
  Nehmer = Geber + (−6.47)·(1,0,0) + 33.44·(0,0,1) = **(−1596.47, 93, 733.44)**.
  Blick = −Geber-Blick = **(0, 0, −1)** (180° gedreht). Der exakte Richtungsvektor zum Geber wäre (0.19, 0, −0.982).
- Name **`W1_lightgive_taker`**, Rolle idle. Boden W1 y 93, freier Radius 40 BG, keine Verschiebung nötig.
  Abstände: 34 BG zu W1_talk1, 47 BG zu W1_talk2.
- b3_meta `locker_wall` (aus der Geometrie berechnet, nichts gebaut oder verschoben):
  - Wandebene: Punkt (−1510, 116, 831.8), Normale (−1, 0, 0) in den Raum.
    Wand z 600..874 (274 breit), Boden y 93, Decke y 251.
  - Glatte Wand y 116..239 (123 BG hoch). Darunter Sockel-Schräge bis x −1525 (15 tief).
    Darüber Licht-Hohlkehle y 239..251 bis x −1521.
  - Textur-IDs: Wand 315, Streifen 1483 (y 154..162), Sockel 315, Kehle 1383.
    Stock-Spindboxen: 296 (z 771..805) und 857 (z 807..841). Beide x −1543..−1509, y 93..218.
  - Freie Wand: z 600..771 (171 breit) und z 841..874 (33 breit).
    Vor dem Anker steht Spindbox 857.
  - Tiefe hinter der Wand: unbegrenzt. Auf y 93..251 gibt es keine Raum- oder Duct-Geometrie bei x > −1510 (nächster Raum O1 bei x 874).
    Die Nische braucht eigene Rück- und Seitenflächen. Mindestens 14 cm = 7.55 BG (1 BG = 1.854 cm).
  - Root x −1566: 56.0 BG zur Wand, 23.0 BG zur Spindfront x −1543.
  - Scharnier Südkante z 807, Blatt 34, 95° nach −x auf:
    - Scharnier in der Wandebene x −1510: Das Blatt läuft an der Seitenfläche von Box 296 (z 805) entlang.
      Es fehlen 0.96 BG plus Blattdicke, möglich wären ca. 93.4°. Der Root ist frei (61 BG zum Scharnier).
    - Scharnier an der Spindfront x −1543: Nach Süden ist Platz.
      Die Blattbahn (Radius 34) überstreicht aber den Root: Abstand 33.8 bei 42.8° Öffnung.
    - Bei 95° passt also keine der beiden Varianten ohne Anpassung. Möglich wären:
      - Nische nach Norden versetzen,
      - Box 296 kürzen oder Scharnier ≥ 1 BG weiter nördlich,
      - Root weiter von der Front weg.

### v8.3.2-Nachtrag (NPC-Bot 32728fb)

- `M7_post1` blickt zur Tür `M7_T39`: (0.1414, 0, 0.9899), live aus der Türmitte (−1125, 2300) berechnet. Vorher (0.7559, 0, −0.6547).
  M7_grate_exit liegt bewusst hinter ihm, damit Bond von hinten herankommt. Position (−1145, −420, 2160) unverändert.
- `B3_cover_A1` (xpad 319, Index unverändert): (558.4, −420, 631.9) → **(406, −420, 645)**.
  - Neuer Blick (0.3212, 0, −0.947) auf `A1_grate_exit`.
  - Deckung hinter dem Kistenstapel (56 BG hoch), geduckt.
  - 164.1 BG von A1_mg2 in Laufzeitposition (570, 640), freier Radius 24 BG, Abstand ≥30 BG zu allen anderen Pads.
- A1_guard1 und A1_mg2 bleiben in names.json an der Designer-Stelle; der NPC-Bot verschiebt sie zur Laufzeit (kB3V8PadMoves).
  Die audit-WARN für A1 nennt jetzt den Laufzeitwert.

## Kessel/Ansaugstation (Detail-Pass, s3k_detail.py)

Offline gebaut und gerendert, **nicht im Spiel getestet**.

- Neue Felder in b3_meta:
  - `fans`: Lüfter C sowie `S3K_intake` (rotor:S3K_intake, Mitte (−1900, 486, 851), Achse z, R 33, 5 Blätter, hinter der Haubenjalousie, nicht hinter Bonds Gitter).
  - `steam_vents`: Abluftkamin (−1722, 457, 725), Richtung +y, r 10.
  - `smoker_spot`
  - `warm_zones`: `S3K_exhaust_warm`, Kreis Mitte (−1756, 735), r 66, y 340..496. Er deckt Kamin, Dampf, S3_smoker und die Kiste ab, damit Kälte-Logik generisch ausgeschlossen wird.
  - `s3k_station`: Lampe, Tür, Pilzkopf, Mast, Abluftkanal, Tauboden.
- `S3_smoker` ist unverändert: (−1790, 340, 740), Blick (0.34, 0, −0.94), pinned.
  - Die Kiste steht **hinter ihm**: Mitte (−1799.98, 362, 767.23), 34×44×34, Textur 1137.
  - Sie ist mit seinem Blick gedreht; eine Seite zeigt genau auf seinen Rücken, 12 BG Abstand.
  - Thermoskanne steht oben, zwei Kippen liegen vor seinen Füßen.
  - Die Kiste steht vor der (verschlossenen) Stationstür, 13 BG Luft zur Turmwand.
- Seil, Seilanker, S3_start, S3_rope_foot und alle Idle-Anker sind unverändert (audit PINNED). Pad-Indizes sind unverändert.
- Verschobene Wegpunkte (durch den Abstand der Festkörper, automatisch):
  - S3K_hub (−1895, 858) → (−1936, 916)
  - S3K_path5 (−1775, 855) → (−1816, 876)
- Dreiecke vorher → nachher: S3K 120 → 692, S3T 38 → 72, D0a 8 → 24, D0k 32 → 50, D0b 24 → 40. Summe 222 → 878 (×3.95).

## Kessel polish 12.11. (designer-b3-standalone, on f4f42dc + Main geom/emit merge a7aca66)
- Snow floor: drifts against the rock walls (24 BG, 55 BG reach) and the house/tower/spur (15 BG, 38 BG reach) plus a low ripple; walk area (stan + 3) <= 1.2 BG, keep-out zones, 30 BG round every S3K pad and the thawed disc flat; stan tiles from `s3k_detail.stan_poly()` (segmentize 60).
- Rock walls: 3 columns per face, ledges/facets, vertex AO; boulders at the wall foot (-1712,870), (-2100,760), (-2085,690) added.
- Station: compressor (-2040,975), pipe out of the north face (-1945, z 860), second intake head (-1975,985), mast (-1852,815), mushroom (-1940,826), ground cable draped over the drifts.
- Smoker crate unchanged in place/size/top (centre (-1799.98,362,767.23), 34x44x34, top 384, lean normal (0.344,0,-0.939), gap 12), thermos (-1792.9,384,774.08); warm_zones unchanged. New: crate texture 1137, steel lid band and corner battens, butts in the thawed disc.
- Waypoints re-placed by the generator (indices unchanged): S3K_hub 347 (-1936,916) -> (-1854,916), S3K_path5 348 (-1816,876) -> (-1974,916). All plain pads / pins unchanged.
