# Generator Raum 19 – Integration für Main (Stand 2: Laufzeitcode vorgebaut)

Status: `port/src/port_gen19.c` ist im Klon vorgebaut, kompiliert und offline getestet. **Nirgends eingebaut:** bg.c, lv.c und CMake sind unverändert, `train_wt` ist unberührt, das Spiel wurde nie gestartet.
Klon: `/workspace/designer_wt`, Branch `designer-gen19` (lokal committet, Push-URL deaktiviert). Einbau laut Main nach dem v14-Install und v15 (Caverns).

## Bounding Box und Kranzone (Welt, BG-Einheiten) – unverändert
- **Neuer Generator: X −1570,0..−1002,0 · Y 0,0..360,0 · Z −1450,0..−1214,0.** Gilt für alle Teile und alle Posen. Der Körper reicht bis Y 190, darüber nur der Abgasschacht in die Decke.
- **Kranzone: X −1587..−868 · Y 0..280 · Z −1622..−1500.** Sie besteht aus:
  - Träger X −1577..−878 / Y 265..280 / Z −1566..−1556
  - Katze X −1080..−1058 / Y 238..270 / Z −1572..−1550
  - Haken bis Y 167
  - zusätzlich ±10 in X und ±50 in Z für Lasten
- Der Generator hält 50,0 Abstand zur Zone (Test C2). Die Zone deckt die Fahrt der Katze in X über die ganze Trägerlänge und das Seil in Y bis zum Boden ab, so wie Main es plant.

## Dateien
| Datei | Inhalt |
|---|---|
| `port/src/port_gen19.c` | Spiel-Anbindung: Hook, VtxSeg, Tick, Sound, Einschläge, HQ-Registrierung |
| `port/src/port_gen19.h` | Prototypen |
| `port/src/port_gen19_core.h` | spielunabhängiger Kern: Posen (= motion.py), DL-Patch, Tail-Prüfung, Snapshot-Ring. Wird vom Spielcode und vom Offline-Test gleich benutzt |
| `port/src/port_gen19_geo.h` | generiert. sha256 `fed96f0f195adf89aabe40dff5ad6386a8194808bea676d56584d99a77124b57`. Neu: `kG19Origin`, `G19_SNAP_*`-Layout, Teileparameter als exakte `f64` |
| `port/tools/control_gen19/` | `generate.py`, `checks.py` (31 Prüfungen), `test_gen19.c` + `test_gen19.py` (36 Prüfungen), `compile_check.sh`, `test.sh` (alles) |

Keine der Dateien berührt `port_controlpatch*`.

## Was Main einbauen muss (5 Stellen)
1. **bg.c, `bgLoadRoomPrimaryGdl`**, direkt nach dem Train-Block mit `portTrainRoomGdl`:
   ```c
   { extern s32 portGen19RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);
     expanded_size = portGen19RoomGdl(roomnum, dst, allocsize, expanded_size); }
   ```
2. **bg.c, beide `gSPSegment(SPSEGMENT_BG_VTX, ...)`-Stellen** (ca. Zeile 3967 und 4018):
   `portControlVtxSeg(room_index, portGen19VtxSeg(room_index, portTrainVtxSeg(room_index, g_BgRoomInfo[room_index].vertices)))` (plus `extern`).
3. **lv.c**, neben `portControlTick();` (ca. Zeile 1979): `{ extern void portGen19Tick(void); portGen19Tick(); }`.
4. **lightfixture.c** (optional, empfohlen), dort wo `portRoomCacheRoomFreed(room)` nach einer Licht-Änderung steht: `portGen19RoomEdited(room);`. Ohne diesen Aufruf findet der rollierende Vergleich die Änderung innerhalb von 64 Frames (~1 s) trotzdem.
5. **CMakeLists.txt**: `port/src/port_gen19.c` zu den Port-Quellen.

`portGen19LevelReset()` aus `lvlStageLoad` aufzurufen ist optional. Die Hooks merken einen neuen Level selbst über `lvlGetCurrentStageToLoad()`.

## Wie es läuft
- **Load (Hook):** Er greift nur in Control (LEVELID 23) bei Raum 19. Die Prüfungen sind fail closed; schlägt eine fehl, bleibt der Raum stock und es gibt eine Log-Zeile:
  - live Vertex-Zahl ist 2210
  - FNV-1a der Stock-Liste bis G_ENDDL ist `0xf669fc04`
  - Platz reicht: beim ersten Laden `2·neu + Reserve ≤ allocsize`, beim Reload mit gecachter Raumgröße `neu + 0x20 ≤ allocsize`
  - Beim Reload wird nur gepatcht, wenn das vorige Laden in diesem Stage auch gepatcht war, damit die Liste nicht über eine Stock-Größe hinaus wächst.
  - Die Snapshots (4 × 426 432 B, `portAllocHigh`, einmal pro Prozess) müssen vorhanden sein.
  - Die Liste wird 4176 → 42 944 B groß. Bis G_ENDDL ist sie byte-gleich stock (Walker, Kugeln und `bgBuildRoomVtxBounds` sehen nur stock), dahinter `G_DL(seg14+379472)`, `G_ENDDL`, der relozierte Tail und die alte Polsterung.
  - Log: `control_gen19: room 19 gdl: +11779 tris matrix tail after the end (list … -> … bytes, alloc …)`.
- **Erster Draw nach dem Load:** Der konvertierte Tail wird gesucht und geprüft:
  - nur G_VTX im Generator-Block
  - 16 G_MTX/G_POPMTX paarweise und in Reihenfolge
  - kein G_DL, kein Branch, nicht größer als die Kapazität

  Ist er nicht in Ordnung, bleibt die Stock-Optik und es gibt eine Log-Zeile. Danach werden alle Slots neu aufgebaut.
- **Pro Frame:** Nur die 13 bewegten Matrizen werden geschrieben, die Lampenfarben nur beim Umschalten. Außerdem wird 1/64 der Raum-Vertices mit einer Schattenkopie verglichen; geänderte Stücke werden nachkopiert, und der Kollaps bleibt erhalten.
- **Kollaps:** Bewegen sich die alten Block-Vertices (Koordinaten ≠ `kG19Old`), gilt Stock-Optik bis zum nächsten Reload (Log-Zeile).
- **HQ** (`portHqModeRegister("control_gen19", LEVELID_CONTROL, …)`) steuert nur die Optik:
  - HQ aus: Stock-Vertices und ein Tail aus sofortigem G_ENDDL
  - HQ an: Generator
  - Umschalten ist live ohne Reload; der Callback ruft `portRoomCacheRoomFreed(19)`.
  - Wichtig: Wenn der Hook gegriffen hat, liefert VtxSeg immer einen Slot, auch bei HQ aus. Das `G_DL(seg14+…)` darf nie in den Raum-Puffer zeigen.
- **Sound: nicht an HQ gekoppelt.**
  - Er läuft in beiden Modi, sobald Raum 19 als Stock-Raum erkannt ist (das hängt nicht vom Speicher und nicht von der Optik ab).
  - Bedingung: Bond in Raum 19, 14, 18 oder 76, nicht tot, keine Zwischensequenz, Uhr nicht offen.
  - IDs 246 (Gain 0,42) und 60 (Gain 0,30, Pitch 0,78). near/far ist in BG-Einheiten angegeben und wird ×`get_room_data_float2()` umgerechnet.
  - Die Bank wird einmal pro Stage geprüft: gehaltene Loops, sonst still.
  - Logs: `control_gen19: sound: 246 on …` und `control_gen19: sound 246 off (…)`.
- **Einschläge:** Einschläge in den alten Bauteil-Boxen werden nur bei sichtbarem Generator gelöscht, und nur wenn die Raumposition `kG19Origin` entspricht.
- **Room-Cache:** Mit sichtbarem Generator lädt die Liste Matrizen, wird also uncacheable und läuft über den Interpreter wie Raum 93 (Standard ist room_cache 0).

## Bytes pro Frame (gemessen im Offline-Test, 600 Frames, 4er-Ring)
| | vorher (Entwurf 1) | jetzt |
|---|---|---|
| geschrieben pro Frame | **426 432 B** (ganzer Slot) | **Mittel 900 B, Maximum 1 342 B** (13 Matrizen = 832 B, plus 255 B je Lampenwechsel und Slot) |
| gelesen pro Frame | 426 432 B | ca. 1,1 KB (rollierender Vergleich, 2 × 560 B), plus 832 B Matrix-Eingabe |
| einmalig je Load / HQ-Wechsel / Licht-Edit, pro Slot | – | 75 654 B (Raum-Vertices 35 360, Matrizen 1 024, Tail 38 760) |
| einmalig pro Prozess | – | 4 × 343 088 B Generator-Vertices (statisch) |

Ohne Render-Thread gibt es einen Slot. Der zweite Aufruf im selben Frame (XLU-Pass) schreibt nichts, solange sich die Zeit nicht geändert hat.

## Was Main im Spiel testen sollte
- Log-Zeilen: Hook, Snapshots bereit, „draws the new generator“, Sound on/off.
- HQ an/aus live in Raum 19.
- Reload von Raum 19: raus über die Portale 14/18/76 und zurück; erwartet wird ein zweites `gdl:` mit `alloc` ≈ der vorigen Gesamtgröße.
- Render-Thread an/aus (tickhz ≠ 60): Rotoren laufen gleichmäßig.
- Licht in Raum 19 ausschießen: Farbe übernommen, kein Wiederauftauchen des alten Blocks.
- Kugeln auf das Gehäuse.
- Kran-Animation.

## Risiken / offen
- **Reload-Platzregel:** Sie folgt der Stock-Logik (`cur_room_totalsize`), konnte aber ohne Spiel nicht live geprüft werden. Wenn das Log beim Reload „no room“ zeigt, ist der Raum stock, nicht kaputt.
- **Konvertierung:** `texLoadFromGdl` und `bgApplyDynamicCCRMLUT` konvertieren bzw. ändern den Tail im Spiel. Der Offline-Test hat die Konvertierung nur als Byte-Swap nachgebildet. Die Tail-Prüfung akzeptiert jede Konvertierung ohne Branch; das ist dieselbe Annahme wie bei v13 Raum 93, wo es funktioniert.
- **Kugeln** gehen durch Teile, die über den alten Block hinausragen (Kühlrohre bis 29 Einheiten). Alles liegt in der Stan-Hülle.
- **Leistung:** etwa 12 600 Tris in Raum 19; einmal im Frame-Log prüfen.
