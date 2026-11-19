# Control – Raum 19: Generator-Neubau (Design, Stand Entwurf)

Status: **Entwurf, Offline-Daten und vorgebauter Laufzeitcode (port_gen19.c), NICHT eingebaut.** Nichts davon ist in `train_wt` oder im Spiel. Das Spiel wurde nie gestartet.
Generator/Daten: `/workspace/designer_wt/port/tools/control_gen19/` (Branch `designer-gen19`, nicht committet, Push deaktiviert).
Header: `/workspace/designer_wt/port/src/port_gen19_geo.h` (sha256 `fed96f0f195adf89aabe40dff5ad6386a8194808bea676d56584d99a77124b57`, reproduzierbar). Laufzeit: `port_gen19.c` + `port_gen19_core.h`.

## 1. Was der Block im Original ist (Daten)
Level Control (LEVELID 23, BG `bg_arec_all_p`, Stan `Tbg_arec_all_p_stanZ`, Setup `UsetupcontrolZ`). Raum-19-Streams aus den Asset-C-Dateien, byte-gleich mit dem ROM-BG geprüft (Point-Table, Pri- und Sec-DL).

| | Wert |
|---|---|
| Raum-19-Ursprung | (−1233, 180, −1316) |
| Raum 19 stock | 2210 Vertices, Pri 1155 Tris (DL 4176 B, G_ENDDL @4160), Sec 102 Tris |
| Raum-19-AABB (BG) | X −1789..−677, Y 0..360, Z −1759..−873 |
| Portale | 14 (14↔19), 19 (18↔19), 124 (76↔19) |
| Alter Block | **390 Tris (386 Pri + 4 Sec), 727 Vertices**, kein Vertex mit anderen Dreiecken geteilt |
| Alter Block AABB | X −1572..−1002, Y 0..360 (Säule bis Decke, Körper ≤ 188), Z −1450..−1217 |
| Kollisionshülle (Stan-Loch) | Polygon X −1572..−975, Z −1429..−1201 (Spieler kann nicht hinein) |

Bestandteile (aus der Geometrie): Grundplatte (Tex 1168), schräger Ansaugbogen (1158), Turbinengehäuse (Sockel 0..48 + Fase bis 58, Haube mit Profil ±74,5@58 / ±62,5@103 / ±23,5@131 um Z −1333,5, drei Rippenpakete), Kupplung, Schaltschrank mit Kühlrippen auf N, runder Lüftungstextur 1461 und Schild 606 auf O, zwei U-Bänder mit Warnstreifen (Sec, 1381), Gitter-Säule (400) zur Decke.

**Interpretation (meine Deutung, nicht belegt):** ein Turbogenerator-Satz. Dampf-/Ansaugrohr → Turbine mit Kühlrippen → Kupplung → Generator-/Erregerschrank mit Lüftern → Abgas-/Kabelschacht.

Hinweis: Rudis Screenshots (f9bc…, cebf…, 1a6d….png) lagen **nicht** im Attachment-Ordner. Verglichen habe ich mit eigenen Stock-Renders (`survey_*.png`). Sie passen zur Beschreibung: Rippengehäuse, Ansaugbogen, Deckenträger, rote „17“-Wand, Treppe/Geländer.

## 2. Konzept neu
Gleiche Grundfläche, gleiche Lesart, nur echt modelliert (keine flachen Texturen für Rohre/Lüfter):
- **Ansaugstrang (W):** echtes Rundrohr r 14 vom Boden hoch, 90°-Torusbogen (r 22, 15°-Schritte) in die Turbine. Bodenflansch, Absperrventil mit Spindel und Handrad, Einlassflansch r 19,5, Rohrsattel mit Schelle (X −1490), Grundplatte mit Schrauben.
- **Stellzylinder + Hebel:** Hydraulikzylinder neben dem Ventil, Kolbenstange bewegt sich, ein Hebel am Ventil folgt kinematisch gekoppelt.
- **Turbinengehäuse:** Sockel nach Stock-Umriss mit eingelassenen Paneelen, Haube als geglättetes Stock-Profil (Chaikin ×3), Teilfugenflansche mit Schrauben, 9 Kühlrippen (3 je Stock-Rippenfeld), Inspektionsdeckel oben, zwei Manometer am Sockel (S).
- **Kupplung:** Lagerböcke, **Schwungrad** r 26 mit 6 Speichen und gelb-schwarzen Wuchtstreifen, Welle r 4,6, Kupplungsflansch mit Schrauben.
- **Generatorschrank:** Körper 1 Einheit innerhalb der Stock-Fläche, Sockelrahmen, Deckkappe. **5 runde Lüfter mit Kanal, Gitter (3 Ringe + 12 Speichen), Streben, Motor und verdrehten Blättern:** N1/N2 (R 27), S1/S2 (R 27), O (R 33, 7 Blätter). Zwei U-Bänder mit Warnlack, Bedienpanel (857) und HV-Schild (606) auf O, drei Zeigerinstrumente auf O.
- **Warnleuchten:** 2 rote Rundumleuchten auf dem Schrank, abwechselnd blinkend.
- **Abgasschacht:** Rundrohr r 17 (statt Gitter-Säule) Y 186..360 mit 3 Flanschen, geht wie die Stock-Säule in die Decke.
- **Kühlwasserleitungen:** 2 Rohre r 4,5 (Y 66/80) vom Schrank an der N-Seite entlang nach W, dann zum Boden, mit Flanschen und Sattelschellen.

Ansichten (nur interne Prüfbilder): `preview_p1..p7_*.png`, `check_o_{top,south,north,east,west}.png`, `check_plan_top_south.png` (Draufsicht + Südansicht mit Stan-Hülle grün, Stock-Block blau, Kranzone orange).

## 3. Bewegliche Teile
Winkel werden aus der realen Tickzeit integriert (`g_GlobalTimerDelta/60`, fraktional), wie in v13.

| Teil | Art | Achse / Pivot (Welt) | Geschwindigkeit |
|---|---|---|---|
| fanN1/N2_rotor | Rotation | Z, Naben (−1145 / −1060, 98, −1242,6) | 240°/s |
| fanS1/S2_rotor | Rotation | −Z, Naben (−1145 / −1060, 98, −1430,4) | 240°/s |
| fanE_rotor | Rotation | X, Nabe (−1010,6, 104, −1336,5) | 180°/s |
| flywheel | Rotation | X, (−1206, 42, −1336,5) | 90°/s |
| piston | Translation Y | Stange am Zylinder (−1505, ·, −1312) | ±2,5, Periode 4 s |
| lever | gekoppelte Rotation | Z um (−1535, 39, −1312), Arm 30 | asin(Hub/30) |
| needle1–3 | Pendeln | X, O-Seite Z −1412, Y 52/92/132 | Basis 35/−20/10°, Amp 4/1,2/4°, 0,7/0,93/1,16 Hz + Unruhe |
| needle4–5 | Pendeln | −Z, Sockel S | ±3°, 0,55/0,85 Hz |
| lampA/lampB | Farbblinken | (−1180/−1030, 181, −1336,5) | 1 Hz, gegenphasig, an (255,40,30) / aus (70,14,12) |

Die genauen Pivots in raumlokalen Koordinaten stehen in `kG19Part` im Header. Die Rotoren drehen starr um die exakte Nabe (Test C5).

## 4. Budget alt / neu
| | alt | neu |
|---|---|---|
| Dreiecke | 390 | 11 779 (statisch 9082, Schwungrad 768, Rotoren 300–336 je, Hebel 92, Lampen 2×60, Kolben 56, Zeiger 5×25) |
| Vertices | 727 | 21 443 (im Snapshot, 1/16-Raster, s16) |
| Tail-DL | – | 38 760 B (Kapazität 46 960), 16 Matrizen |
| Snapshot je Slot | – | 426 432 B (×4 Ring = ~1,7 MB, portAllocHigh) |
| geschrieben pro Frame | – | im Mittel 900 B (13 Matrizen und Lampenwechsel). Statisches wird nur bei Load, HQ-Wechsel oder Licht-Edit geschrieben (siehe Integration) |

Zum Vergleich: die Raum-93-Lüfter (v13) waren 3330 Tris. Der Raum hat dann ca. 12 600 Tris statt 1257. Für den PC ist das unkritisch, aber Main sollte es einmal im Frame-Log prüfen. Kopiert wird pro Frame nicht mehr der ganze Slot (426 KB), sondern nur noch die bewegten Matrizen.

## 5. Texturen
Nur vorhandene Control-Texturen: 1158 Haube, 1166 Rippe, 1164 Paneel, 1163 Streifen, 1162 Rost, 1009 Stahl, 1279 dunkel, 1168 Platte, 606 Schild, 857 Panel, 315 Zifferblatt. Die Materialzustände (Combiner/Geometriemodus) werden aus den Pri-State-Kommandos von Raum 19 übernommen. Keine neuen HD-Texturen nötig. HQ-Registrierung erfolgt trotzdem für den ganzen Umbau (siehe Integration).

## 6. Ersatz-Methode (Laufzeit, ROM unverändert)
- Alle Stock-Dreiecke und -Vertices bleiben in Raum 19. Kugeln, Deckung, Einschläge, Lichter und Stan sind unverändert. Gameplay bleibt gleich.
- Ein DL-Hook nach `bgDecompress` hängt hinter das live G_ENDDL ein `G_DL(seg14 + TAIL_OFF)`, ein G_ENDDL und den Tail. Vorher prüft er die Größe, die ENDDL-Position, FNV-1a `0xf669fc04` der Stock-DL und die Vertex-Zahl 2210 (live gelesen). Passt etwas nicht, bleibt alles stock (fail closed). Für BG-Walker und Kugeln ist der Tail unsichtbar (hinter ENDDL), wie in v13.
- Ein Snapshot-Ring (4 Slots) für Segment 14 enthält [Raum-Vertices][Generator-Vertices][16 Matrizen][Tail-Kopie]. Alles Statische wird einmal beim Load geschrieben, pro Frame nur die Matrizen der bewegten Teile. Darin werden die 727 alten Vertices auf einen Punkt kollabiert, damit ihre 390 Dreiecke degeneriert und unsichtbar sind. Vorher werden ihre Koordinaten gegen `kG19Old` geprüft (fail closed).
- Bei HQ aus wird der Snapshot ohne Kollaps erzeugt und der Tail ist ein sofortiges G_ENDDL, also Original-Optik.
- Einschläge in den alten Bauteil-Boxen (`kG19OldBox`) werden verworfen, weil der Proxy unsichtbar ist.

## 7. Sound (aus dem ROM, sfx.ctl, Spiel-ID N = SGI-Sound N−1)
| Rolle | ID | Typ | Gain | Pitch | near / far | Position (Welt) |
|---|---|---|---|---|---|---|
| Generatorbrummen | 246 `MAGNETIC_HUM_SFX` | gehaltener Loop (decay −1), ADPCM 3736 | 0,42 | 1,00 | 250 / 1300 | (−1102, 100, −1336,5) Schrank |
| Turbinenlauf | 60 `ENGINE_ROOM_SFX` | gehaltener Loop, ADPCM 4266 | 0,30 | 0,78 (tiefer) | 180 / 950 | (−1340, 90, −1333,5) Turbine |

Abspielen wie der v8-Hum bzw. die v12-Sounds: `sndPlaySfx(g_musicSfxBufferPtr, id, &state)`. Lautstärke über `sub_GAME_7F053894(&pos, near, far) * gain`, dazu `portSndApplyPan`, `AL_SNDP_VOL_EVT` jeden Tick und einen Pitch-Event für 0,78. Der Sound läuft, solange Bond in Raum 19 oder einem Nachbarraum (14/18/76) ist. Bei Pause, Tod oder Levelende wird er gestoppt. Log: `control_gen19: sound: start/stop …`. **Nicht an HQ gekoppelt** (Vorgabe Main): Das Brummen läuft in beiden Modi, wie die Lüfter in Raum 93. HQ steuert nur die Optik.

## 8. Kran (Vorgabe Main) – frei gehalten
Aus der Geometrie: Träger (Tex 0x60b/0x3f4) X −1577..−878, Y 265..280, Z −1566..−1556; Laufkatze X −1080..−1058, Y 238..270, Z −1572..−1550; Haken/Seil X −1074..−1064, Y 167..238, Z −1564..−1558.
**Kranzone** (Träger + Katze + Haken über die ganze Fahrbahn, Boden bis Trägeroberkante, ±50 für hängende Kisten): **X −1587..−868, Y 0..280, Z −1622..−1500.** Der neue Generator hält **50,0** Abstand zur Zone (100,0 zur nackten Fahrbahn) – Test C2. Der Kran selbst wird nicht verändert. Main fährt die Katze in X entlang des Trägers und das Seil in Y; beides liegt in der Zone.

## 9. Bounding Box neu (Welt)
**X −1570,0..−1002,0 · Y 0,0..360,0 · Z −1450,0..−1214,0.** Der Körper reicht bis Y 190, darüber nur der Abgasschacht bis zur Decke wie die Stock-Säule.
