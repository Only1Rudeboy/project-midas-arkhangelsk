# Caverns – Flut-Entwurf für v26 (Level-Design-Daten)

Erzeugt von `port/tools/designer_flood/flut_design.py` aus dem Stock-ROM (Räume, Portale, stan, Pads live gelesen, Decken und Hohlräume per Strahlprobe auf die echten Raumdreiecke). Nichts ist im ROM geändert; alles hier ist Laufzeit-Hook-Datenmaterial für Main.

**Level:** Caverns (Solo/Story). v20 (`port/src/port_flood20.c`) zielt per Code eindeutig auf Caverns: Halle = Räume [13, 12], Schacht = Raum 16, Sperre auf Portal 11. Der Code prüft überall `LEVELID_CAVERNS` und läuft nur in 007/Solo. Mit „in control“ ist also diese Caverns-Mechanik gemeint; in Control gibt es keine Flut.

**Live gelesen:** 76 Portale, 65 Raum-Slots (63 geladen), 1436 stan-Kacheln, 370 Pads, 114 Bound-Pads, 25 Türen. Spawn-Pad 368 in Raum 62.

**Einheiten:** BG = autorierte Einheiten = stan-Rohkoordinaten. Welt (cm) = BG / 0.26824287, also 1 BG ≈ 3.728 cm. Koordinaten stehen als (x, y, z) in BG, Welt-cm in der JSON.

![Plan: Ankunftszeit je Kachel, Ausstiege, Stufe S1](flut_plan.png)

(`plan_png.py` erzeugt das Bild aus `flut_daten.json`.)

## 1. Das v20-Modell (kurz)

- Halle 12+13 (Beckenboden -930) füllt sich zuerst bis zur Schwelle -803, dann laufen Halle und Schacht 16 gemeinsam bis 106 hoch.
- Die Startseite bleibt trocken (Tür auf Portal 11 = 12|11 gesperrt). Darum „kommt das Wasser von unten“: Es steigt in der Halle gleichmäßig aus dem Boden.
- Auftrieb: Füße = Oberfläche + 6 − Augenhöhe; Luft 15 s, dann Ertrinken; je Raum ein durchscheinendes Oberflächengitter.

## 2. Quelle, Weg, Ziel

- **Spiralhöhle = Raum 16.** Ihr Boden windet sich 2.47-mal um die Mitte (stan y -813 … 131), offener Kern bis -860. Die Quelle sitzt am tiefsten Punkt der Spirale: (472, -860, 415), Welt (1760, -3206, 1547).

- **Lift = Raum 62** (Spawn-Raum, hinter Portal 0 mit PROP_SILO_LIFT_DOOR).

- **Fließweg (echte Portalkette, BFS):** 16 → [P14] 14 → [P13] 13 → [P12] 12 → [P11] 11 → [P10] 10 → [P9] 9 → [P8] 8 → [P7] 7 → [P6] 6 → [P5] 5 → [P4] 4 → [P3] 3 → [P2] 2 → [P1] 1 → [P0] 62

- **Endpegel -719 BG (Welt -2680 cm).** Der höchste Sattel auf dem Weg ist Portal 4 mit -722. Gewünscht wäre Sattel + 15 cm = -718.0; gedeckelt wird er von der Luft in Raum 10, die dort zum Atmen reichen muss. Hinter den Startraum fließt nichts ab (keine Öffnung eines Wegraums zu einem Nachbarraum unter dem Endpegel).

- **Füllen vor Überlaufen:** Jeder Raum steigt erst bis zur Schwelle des nächsten Portals, dann läuft er über, und zwar erst, nachdem die Wasserfront den Raum durchquert hat (1.5 m/s über die echte Strecke Eintritts→Austrittsportal). Der Überlauf ist durch ein freies Wehr mit der echten Portalbreite begrenzt. Hat ein unterer See die Schwelle erreicht, verschmilzt er mit dem oberen. Quellstärke 50.0 m³/s (v20-Hallenrate 20 cm/s × Beckenfläche); Gesamtvolumen 4790 m³.

## 3. Räume auf dem Weg

Zeiten in s ab Auslösung. „Ankunft“ = erstes Wasser im Raum; „über“ = Raum läuft ins nächste Portal über; t50/t95 = halbe bzw. 95 % Endtiefe. Höhen in BG (Welt-cm in der JSON). Steigrate in cm/s (Mittel bis t95 / Spitze über 5 s).

| # | Raum | von (Portal) | Schwelle ein | Boden | Ankunft | über (Portal, Schwelle) | t50 | t95 | max. Pegel | Tiefe cm | Luft cm | Steigen Ø/max | Weg m | Zustand |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 16 (Spirale) | – | – | -860 | 0.0 | 16.2 (P14, -803) | 21.0 | 48.0 | -719 | 526 | offen | 10.4 / 15.0 | 14.8 | schwimmen |
| 1 | 14 | 16 (P14) | -803 | -805 | 16.1 | 17.7 (P13, -805) | 41.5 | 221.5 | -719 | 321 | keine | 1.5 / 7.8 | 2.3 | Tauchstrecke |
| 2 | 13 | 14 (P13) | -805 | -930 | 17.7 | 28.6 (P12, -930) | 104.0 | 207.0 | -719 | 787 | keine | 3.9 / 6.1 | 16.2 | Tauchstrecke |
| 3 | 12 | 13 (P12) | -930 | -930 | 28.6 | 116.7 (P11, -805) | 104.5 | 207.0 | -719 | 787 | 45 | 4.2 / 7.4 | 16.1 | schwimmen |
| 4 | 11 | 12 (P11) | -805 | -805 | 116.8 | 118.3 (P10, -803) | 155.0 | 233.5 | -719 | 321 | keine | 2.6 / 5.4 | 2.3 | Tauchstrecke |
| 5 | 10 | 11 (P10) | -803 | -813 | 118.3 | 121.9 (P9, -813) | 165.0 | 231.0 | -719 | 350 | 25 | 3.0 / 5.6 | 5.5 | schwimmen |
| 6 | 9 | 10 (P9) | -813 | -813 | 122.0 | 134.6 (P8, -813) | 165.0 | 231.0 | -719 | 350 | 114 | 3.1 / 5.6 | 19.0 | schwimmen |
| 7 | 8 | 9 (P8) | -813 | -813 | 134.6 | 139.6 (P7, -813) | 165.0 | 231.0 | -719 | 350 | 128 | 3.5 / 6.8 | 7.5 | schwimmen |
| 8 | 7 | 8 (P7) | -813 | -813 | 139.6 | 157.1 (P6, -777) | 165.0 | 231.0 | -719 | 350 | 86 | 3.6 / 11.8 | 8.5 | schwimmen |
| 9 | 6 | 7 (P6) | -777 | -777 | 157.1 | 199.0 (P5, -733) | 180.0 | 245.0 | -719 | 216 | 250 | 2.3 / 5.4 | 8.2 | schwimmen |
| 10 | 5 | 6 (P5) | -733 | -733 | 198.9 | 243.8 (P4, -722) | 219.5 | 287.0 | -719 | 52 | 240 | 0.6 / 1.6 | 6.3 | waten (stehen) |
| 11 | 4 | 5 (P4) | -722 | -725 | 243.8 | 245.4 (P3, -725) | 444.0 | 539.0 | -719 | 22 | 171 | 0.1 / 0.5 | 2.3 | waten (stehen) |
| 12 | 3 | 4 (P3) | -725 | -733 | 245.3 | 249.8 (P2, -733) | 402.0 | 526.0 | -719 | 52 | 247 | 0.2 / 0.3 | 6.5 | waten (stehen) |
| 13 | 2 | 3 (P2) | -733 | -733 | 249.8 | 252.6 (P1, -733) | 402.0 | 526.0 | -719 | 52 | 251 | 0.2 / 0.9 | 4.2 | waten (stehen) |
| 14 | 1 | 2 (P1) | -733 | -733 | 252.6 | 255.9 (P0, -733) | 402.0 | 526.0 | -719 | 52 | 246 | 0.2 / 0.4 | 4.8 | waten (stehen) |
| 15 | 62 (Lift) | 1 (P0) | -733 | -733 | 255.8 | – | 402.0 | 526.0 | -719 | 52 | 190 | 0.2 / 0.3 | 0.0 | waten (stehen) |

Der Raum 16 hat keine Decke im Strahlbereich (offener Schacht). Die Pegelkurven je Raum stehen als Keyframes `[t, y]` in `flut_daten.json` (`rooms[].keyframes`, linear zu interpolieren, Fehler ≤ 0,5 BG). Damit kann Main v26 direkt treiben, ohne die Simulation nachzubauen. Wenn ein See auf den leeren Boden des nächsten Raums überläuft, sinkt er kurz um bis zu ~8 cm ab (9/10 bei 135 s). Das ist gewollt: Die Wasserfront läuft sichtbar weiter.

**So läuft es ab:** Zuerst füllt sich der Spiralkern (0–16 s), sichtbar von unten in der Spirale. Dann läuft er über P14/P13 und stürzt ab 18 s in das Hallenbecken (13, dann 12), das bis ~117 s auf die Laufstegkante -805 steigt. Ab 117 s schwappt es über P11 in den Gang 11/10 und läuft Raum für Raum zur Startseite: 9 (122 s), 8 (135 s), 7 (140 s), 6 (157 s), 5 (199 s), über den Sattel P4 in 4 (244 s) und durch 3, 2, 1 bis zum Lift (256 s). Vorn bleibt es flach (52 cm im Lift); die letzten 11 cm über dem Sattel laufen nur noch als Rinnsal über P4 und brauchen bis ~541 s. Wenn das zu träge ist: `params.time_scale` (z. B. 0,5) skaliert alle Zeiten.

### Portale auf dem Weg

| Portal | Räume | Schwelle | Sturz | Breite BG | erster Überlauf s | am Ende unter Wasser |
|---|---|---|---|---|---|---|
| P14 | 14|16 | -803 | -756 | 52 | 16.2 | ja (tauchen) |
| P13 | 13|14 | -805 | -754 | 58 | 17.7 | ja (tauchen) |
| P12 | 12|13 | -930 | -733 | 77 | 28.6 | ja (tauchen) |
| P11 | 11|12 | -805 | -754 | 59 | 116.7 | ja (tauchen) |
| P10 | 10|11 | -803 | -756 | 53 | 118.3 | ja (tauchen) |
| P9 | 9|10 | -813 | -692 | 388 | 121.9 | nein |
| P8 | 8|9 | -813 | -683 | 623 | 134.6 | nein |
| P7 | 7|8 | -813 | -733 | 121 | 139.6 | ja (tauchen) |
| P6 | 6|7 | -777 | -699 | 132 | 157.1 | nein |
| P5 | 5|6 | -733 | -652 | 146 | 199.0 | nein |
| P4 | 4|5 | -722 | -675 | 53 | 243.8 | nein |
| P3 | 3|4 | -725 | -673 | 59 | 245.4 | nein |
| P2 | 2|3 | -733 | -659 | 85 | 249.8 | nein |
| P1 | 1|2 | -733 | -659 | 85 | 252.6 | nein |
| P0 | 1|62 | -733 | -675 | 40 | 255.9 | nein |

**Türen auf dem Weg** (müssen für die Flut offen bleiben oder offen gehalten werden, sonst stoppt das Wasser dort):

- Setup-Objekt 248, PROP_DOOR_EYELID auf P4 (4|5), Bound-Pad 10089
- Setup-Objekt 250, PROP_DOOR_EYELID auf P10 (10|11), Bound-Pad 10090
- Setup-Objekt 252, PROP_DOOR_EYELID auf P14 (14|16), Bound-Pad 10091
- Setup-Objekt 266, PROP_DOOR_IRIS auf P3 (3|4), Bound-Pad 10098
- Setup-Objekt 268, PROP_DOOR_IRIS auf P11 (11|12), Bound-Pad 10099
- Setup-Objekt 270, PROP_DOOR_IRIS auf P13 (13|14), Bound-Pad 10100
- Setup-Objekt 283, PROP_SILO_LIFT_DOOR auf P0 (1|62), Bound-Pad 10107
- Setup-Objekt 284, PROP_SILO_LIFT_DOOR auf P0 (1|62), Bound-Pad 10108

Die v20-Sperre auf P11 muss in v26 entfallen, sonst erreicht das Wasser die Startseite nie.

## 4. Ausstiegsstellen

**Vorschlag maximale Ausstiegshöhe: 45 cm** (12.1 BG) von der Wasseroberfläche bis zur Kantenoberkante. Zum Vergleich: Schwimmtiefe der Füße 153 cm (41.0 BG), Stehhöhe mit Kopf 173 cm (46.4 BG). Eine Kante ist also erreichbar, sobald das Wasser höchstens 45 cm darunter steht, und sinnvoll, bis sie 153 cm unter der Oberfläche liegt (dann steht man einfach darauf).

„Standpunkt“ = wo Bond nach dem Ausstieg steht. „trocken bis“ = bis wann der Standpunkt trocken ist (– = bleibt bis zum Ende trocken). Wassertiefe am Ende jeweils am Standpunkt und am Pad (Endpegel -719 BG). Pads sind nie Tür-Bound-Pads, und jedes Pad gehört nur zu einem Ausstieg.

| ID | Art | Raum | Ausstieg BG | Standpunkt BG (Raum) | Kante/Richtung | Höhenunterschied | nutzbar (s) | trocken bis t | Wassertiefe Ende Standpunkt | Pad | trocken bis t (Pad) | Wassertiefe Ende am Pad |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| A1 | Ufer (trocken) | 16 | (538, -762, 75) | (312, -713, 107) (16) | Schwimmende an der Rampe, L 141 | 0 (Rampe) | 0 – Ende | – (bleibt trocken) | 0 cm | Pad 16 (27 BG) | – (bleibt trocken) | 0 cm |
| A2 | Stehufer (Watwasser) | 6 | (2074, -759, -428) | (1780, -723, -475) (5) | Schwimmende an der Rampe, L 107 | 0 (Rampe) | 157 – Ende | 236 s | 15 cm | nur Koordinate | – | – |
| A3 | Treppe (Stock) | 12 | (1508, -927, 374) | (1654, -808, 251) (12) | 14 Stufen | 0 (man läuft heraus) | 29 – 149 | 115 s | 332 cm | Pad 211 (32 BG) | 112 s | 350 cm |
| A4 | Treppe (Stock) | 13 | (1131, -927, 365) | (1072, -813, 237) (13) | 15 Stufen | 0 (man läuft heraus) | 18 – 143 | 112 s | 350 cm | Pad 205 (13 BG) | 112 s | 350 cm |
| A5 | Kante hochziehen | 12 | (1301, -813, 92) | (1306, -813, 83) (12) | L 70, nach (0.50, -0.86) | Kante -813 über Beckenboden -930 (117 BG); ab Pegel -825 ≤ 45 cm | 104 – 143 | 112 s | 350 cm | Pad 208 (24 BG) | 112 s | 350 cm |
| A6 | Kante hochziehen | 12 | (1651, -805, 246) | (1661, -805, 246) (12) | L 67, nach (1.00, 0.00) | Kante -805 über Beckenboden -930 (125 BG); ab Pegel -817 ≤ 45 cm | 109 – 152 | 117 s | 321 cm | nur Koordinate | – | – |
| A7 | Kante hochziehen | 13 | (1186, -813, 137) | (1179, -813, 130) (13) | L 138, nach (-0.70, -0.71) | Kante -813 über Beckenboden -930 (117 BG); ab Pegel -825 ≤ 45 cm | 104 – 142 | 112 s | 350 cm | Pad 202 (34 BG) | 112 s | 350 cm |
| A8 | Kante hochziehen | 13 | (943, -805, 398) | (933, -805, 398) (13) | L 101, nach (-1.00, 0.00) | Kante -805 über Beckenboden -930 (125 BG); ab Pegel -817 ≤ 45 cm | 108 – 152 | 117 s | 321 cm | nur Koordinate | – | – |
| A9 | neue Stufe S1 | 9 | (2006, -759, 109) | (2006, -759, 102) (9) | Fuß (2006, -813, 28) | 0 (Treppe) | 122 – Ende | 170 s | 149 cm | **neues Pad 370** (0 BG) | 170 s | 149 cm |

Die Becken-Ausstiege (Treppen, Kanten) sind nur während des Anstiegs Ausstiege; nach ~117 s sind sie überflutet. Im Endzustand bleiben das Ufer A1 in der Spirale (trocken), das Stehufer A2 (Schwimmen endet in Raum 6, danach Watwasser bis zum Lift) und die Stufe S1 (Stand mit Kopf über Wasser).

### Wirklich trockene Pads am Ende (Boden ≥ -719 BG)

- Nur in der Spirale (Raum 16): 39 Pads, das tiefste Pad 16 liegt 40 cm über dem Endpegel. Die Pads nahe dem Wasser sind: Pad 16 (+40 cm), Pad 228 (+99 cm), Pad 229 (+182 cm), Pad 230 (+247 cm), Pad 231 (+326 cm).

- **Startseite (Räume 6, 5, 4, 3, 2, 1, 62): kein trockener Boden.** Der höchste Boden liegt bei -722 BG, unter dem Endpegel; jedes Pad dort steht am Ende mindestens 52 cm im Wasser. Das ist zwingend: Damit Wasser über den Sattel P4 (-722) bis zum Lift läuft, muss der Pegel über dem Sattel liegen. Wachen stehen dort im Watwasser, und das geht, weil man erst ab 153 cm schwimmt.

- Gegenprüfung der vom NPC-Bot genannten Pads:

  - Pad 228 (Raum 16, Boden -692.3): trocken bis zum Ende ✔
  - Pad 193 (Raum 5, Boden -733.0): NICHT trocken: ab 199 s nass, am Ende 52 cm Wasser
  - Pad 368 (Raum 62, Boden -733.0): NICHT trocken: ab 256 s nass, am Ende 52 cm Wasser

**Endzustand (-719 BG):** Schwimmbare Strecken mit Luft zwischen Tauchstellen und Ausstiegen:

- Räume 16: 11.7 m
- Räume 12: 16.1 m
- Räume 10, 9, 8, 7, 6: 44.1 m

Regel: Keine Schwimmstrecke mit Luft länger als 15 m ohne Stand- oder Ausstiegspunkt.

## 5. Neue Stufe(n)

### S1 – Stufenblock in Raum 9 (Gang zwischen P9 und P8)

Grund: Die Strecke 10/9/8/7/6 ist im Endzustand 44.1 m lang und hat weder Kante noch Ufer (Boden überall -813, 350 cm unter Wasser). Der Block macht Raum 9 zum Rastpunkt mit Kopf über Wasser und ist während des Anstiegs eine Treppe aus dem Wasser.

- Stock-Rhythmus wie die Beckentreppen (live gemessen): Steigung 9 BG (34 cm), Auftritt 13.5 BG (50 cm), 6 Stufen, Lauf 81.0 BG, Tiefe 24 BG (89 cm).
- An der Wand bei x = 1994, Lauf entlang (0, 1), Block ragt nach (1, 0) in den Gang. Fuß (2006, -813, 28), oberste Stufe (2006, -759, 109) auf y = -759 (Welt -2830 cm). Augen stehen dort 10 cm über dem Endpegel.
- Texturen aus Raum 9, Display-Liste: Auftritte 0xf0 (Boden darunter), Setzstufen und Seiten 0x558 (Wand dahinter).
- Geometrie: 48 Vertices, 19 Quads (Auftritt, Vorderseite, Setzstufe je Stufe, Abschluss). Alles in `flut_daten.json → steps[0]`.

- Passprobe (echte Raumdreiecke und stan): footprint_on_room_floor ok, footprint_free_of_walls ok, headroom_on_top_step ok, passage_beside_free ok, no_pad_inside ok, away_from_portals_40 ok.

- **Lauffläche (stan), neu:** 10 Dreiecke in Raum 9: 2× rampe, 2× podest, 6× boden. Sie ersetzen die Stock-Bodenkacheln p605a2 (#1294), p605a1 (#1295), deren Fläche minus Grundfläche neu trianguliert ist (gleiche Außenkanten). Neue Namen p4689a1 … p4698a1; die Nummern sind live frei. Links: Rampe ↔ Boden an der Fußkante, Rampe ↔ Podest, sonst Wand. Nachbarn, die neu verlinkt werden müssen: p606a2: p605a1 → p4695a1; p604a1: p605a2 → p4696a1. Volle Daten: `steps[0].stan`.

- **Neues Pad 370** auf der obersten Stufe: pos (2006, -751, 102) (Welt (7478, -2799, 381)), up (0, 1, 0), look (1, 0, 0) in den Gang, plink `p4691a1` (Podest-Kachel). Der Abstand des Pads über dem Boden (8 BG) ist der Median der Stock-Pads. Trocken bis 170 s, am Ende steht es 149 cm unter Wasser: Eine trockene Stufe passt in Raum 9 nicht, weil die Decke (max. -688.5) über einem trockenen Podest keine Stehhöhe ließe. Als Ziel für Wachen taugt es also bis ~170 s.

Kein Block in Raum 12. Die Strecke dort ist mit 16.1 m knapp über der Regel, aber alle 27 geprüften Wandstücke scheitern an der Passprobe (Wand kürzer als der Lauf ×24, keine Kopffreiheit über der obersten Stufe ×3, Pad in der Grundfläche ×2, Grundfläche nicht auf ebenem Boden ×1). Im Endzustand gibt es dort nur 45 cm Luft. Die Halle bleibt Schwimmzone. Heraus kommt man vor ~152 s über die Laufstegkanten A5–A8, danach nur noch tauchend: über P11 → 11 (2.3 m tauchen) → 10 (Luftblase) → S1, oder über 13 → 14 (18.5 m tauchen) zur Spirale A1.

## 6. Für Main (v26)

- Quelle in Raum 16 an (472, -860, 415), kein gleichmäßiger Anstieg von unten mehr. Pegel je Raum aus `rooms[].keyframes`; sie sind konsistent mit Böden, Schwellen und Füllen-vor-Überlaufen (siehe `check_flut.py`).

- Tauchstellen im Endzustand: Räume 14, 13, 11 und die Portale P14, P13, P12, P11, P10, P7. Luftblase in Raum 10 nur 25 cm.

- Ausstieg: Kante greifbar, wenn Kante − Oberfläche ≤ 45 cm und über der Kante 46.4 BG Kopffreiheit sind. Die Kanten A5–A8 sind mit der Strahlprobe geprüft.

- Nach Änderung prüfen: `python3 port/tools/designer_flood/check_flut.py <dumpdir> <flut_daten.json>`.

