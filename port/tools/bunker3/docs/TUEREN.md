# Bunker 3 – Türen (Entwurf offline, NICHT im Spiel getestet)

Generiert von `port/tools/bunker3/docgen_setup.py` aus `build/setup.json` (setupgen.py). Maschinenlesbar: `tueren.json`.
Einheiten: BG = Setup-Rohwerte; Welt = BG / 0.54000000 (= BG × 1.8518519). Mitte = Rahmenmitte (Boden + Höhe/2).

## Zusammenfassung

* **75 Türrahmen** (0 in Stock-Wänden, 75 interne) + **0 Lüftungsgitter-Öffnungen** (0 Schachträume) + **3 versteckte Wände** (Abschnitt unten).
* Türrahmen 120 × 138 BG = exakt die Stock-Doppeltür von Bunker 2 (2 Flügel à 60 × 138). Prop-Kürzung (docs/door_cut_plan.md): **12 Rahmen auf einen Flügel** (Öffnung 60 × 138, Rest Wand), **4 Durchgänge ohne Flügel**; zusammen **130 Türflügel** (= Props).
* Türmodell überall: Stock-Paar `PROP_SEV_DOOR4_WIND` (Props 46/47 als Vorlage, live kopiert): Schiebetür, verlinkt ±1, Flags 0x40000000, maxFrac 0.8, Speed 1638, Auto-Zu 300 Frames, Sound 3 – Stock-Verhalten, **kein Schlüssel**, alle Schwierigkeitsgrade.
* Gitter: Stock-Lüftungsgitter `PROP_HATCHSEVX` (Severnaya-Familie, siehe STEALTH_BUNKER3.md), nur Solo.

## Stock-Tür-Props in Bunker 2 (ROM-Setup, live konvertiert)

| Modell (obj) | Typ | Anzahl | Flügelbreite | Höhe | Dicke | verlinkt | Einsatz in Bunker 3 |
|---|---|---|---|---|---|---|---|
| PROP_SEV_DOOR4_WIND (138) | Schiebetür | 24 | 61 | 139 | 6 | 24 | 130 Türflügel in 71 Rahmen |
| PROP_SEV_DOOR3 (136) | Schiebetür | 2 | 60 | 139 | 5 | 2 | – |
| PROP_SEVDOORMETSLIDE (169) | Schiebetür | 1 | 38 | 104 | 8 | 0 | – |
| PROP_DOORPRISON1 (182) | Schiebetür | 2 | 51 | 131 | 4 | 0 | Vorschlag Zellentüren (Schlüssel) |
| PROP_SEV_DOOR_V1 (140) | Rolltor (vertikal) | 2 | 65 | 142 | 5 | 0 | – |
| PROP_SEV_TRISLIDE (139) | Dreiteilig (flexi 1) | 2 | 25 | 123 | 8 | 2 | – |
| PROP_SEV_TRISLIDE (139) | Dreiteilig (flexi 2) | 2 | 25 | 123 | 8 | 2 | – |
| PROP_SEV_TRISLIDE (139) | Dreiteilig (flexi 3) | 2 | 25 | 123 | 8 | 2 | – |
| PROP_SAFEDOOR (293) | Drehtür | 1 | 70 | 69 | 14 | 0 | – |

## Rahmen

| ID | Raum A | Raum B | Mitte BG | Mitte Welt | B × H | Normale (A→B) | Modell | Stock-Wand |
|---|---|---|---|---|---|---|---|---|
| T01 | W1 West Guard Post | W2 West Corridor | (-1770, 162, 799) | (-3281.9, 300.4, 1481.5) | 120 × 138 | (-1, 0, 0) | Doppeltür 138 ×2 |  |
| T02 | W1 West Guard Post | W4 West Fan Room | (-1610, 162, 600) | (-2985.3, 300.4, 1112.5) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T03 | W2 West Corridor | W3 West Washroom | (-2110, 162, 470) | (-3912.4, 300.4, 871.5) | 60 × 138 | (1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T04 | W3 West Washroom | W4 West Fan Room | (-1770, 162, 440) | (-3281.9, 300.4, 815.9) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T05 | W5 West Stairwell | W2 West Corridor | (-2185, 162, 200) | (-4051.4, 300.4, 370.8) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T06 | W5 West Stairwell | U1 West Gallery | (-2015, -351, 200) | (-3736.2, -650.8, 370.8) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T07 | O1 East Corridor | O2 East Ventilation Hall | (1400, 150, 890) | (2595.9, 278.1, 1650.2) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T08 | O1 East Corridor | O4 East Washroom | (1150, 150, 965) | (2132.3, 278.1, 1789.3) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T09 | O3 East Stairwell | O2 East Ventilation Hall | (1475, 150, 600) | (2735, 278.1, 1112.5) | 120 × 138 | (0, 0, 1) | Durchgang (gekürzt) |  |
| T10 | O3 East Stairwell | O2 East Ventilation Hall | (1645, -351, 600) | (3050.2, -650.8, 1112.5) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T11 | S1 South Stairwell | U3b South Gallery East | (430, -351, -577) | (797.3, -650.8, -1069.9) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T12 | S1 South Stairwell | S0 Exit Lock | (260, 150, -577) | (482.1, 278.1, -1069.9) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T13 | U1 West Gallery | U3a South Gallery West | (-1940, -351, 275) | (-3597.2, -650.8, 509.9) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T14 | U1 West Gallery | U6a Cross Gallery West | (-1940, -351, 975) | (-3597.2, -650.8, 1807.9) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T15 | U1 West Gallery | K1 Barracks | (-1940, -351, 660) | (-3597.2, -650.8, 1223.8) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T16 | U1 West Gallery | M1 Mess Hall | (-1940, -351, 1460) | (-3597.2, -650.8, 2707.1) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T17 | U1 West Gallery | M6 Day Room | (-1940, -351, 2060) | (-3597.2, -650.8, 3819.7) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T18 | U3a South Gallery West | K4 Locker Room | (-1790, -351, 260) | (-3319, -650.8, 482.1) | 60 × 138 | (1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T19 | U3a South Gallery West | K6 Store Room | (-1440, -351, -427) | (-2670.1, -650.8, -791.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T20 | U3b South Gallery East | A3 Storage Hall | (60, -351, -427) | (111.3, -650.8, -791.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T21 | U5a Central Gallery South | U5b Central Gallery North | (-325, -351, 1050) | (-602.6, -650.8, 1946.9) | 120 × 138 | (0, 0, 1) | Durchgang (gekürzt) |  |
| T22 | U5a Central Gallery South | A3 Storage Hall | (-250, -351, 60) | (-463.6, -650.8, 111.3) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T23 | U5b Central Gallery North | L5 Spares Store | (-250, -351, 1760) | (-463.6, -650.8, 3263.4) | 60 × 138 | (1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T24 | U6a Cross Gallery West | M1 Mess Hall | (-1540, -351, 1050) | (-2855.5, -650.8, 1946.9) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T25 | U6b Cross Gallery East | O2 East Ventilation Hall | (1400, -351, 975) | (2595.9, -650.8, 1807.9) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T26 | U6b Cross Gallery East | L2 Filter Chamber | (400, -351, 1050) | (741.7, -650.8, 1946.9) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T27 | U6b Cross Gallery East | L3 Fan Control Room | (1180, -351, 1050) | (2188, -650.8, 1946.9) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T28 | K1 Barracks | U6a Cross Gallery West | (-1300, -351, 900) | (-2410.5, -650.8, 1668.8) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T29 | K1 Barracks | K2 Quarters Washroom | (-1190, -351, 760) | (-2206.5, -650.8, 1409.2) | 60 × 138 | (1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T30 | K2 Quarters Washroom | U6a Cross Gallery West | (-760, -351, 900) | (-1409.2, -650.8, 1668.8) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T31 | K2 Quarters Washroom | K3 Showers | (-1020, -351, 400) | (-1891.3, -650.8, 741.7) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T32 | K2 Quarters Washroom | K5 Infirmary | (-770, -351, 400) | (-1427.7, -650.8, 741.7) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T33 | K4 Locker Room | K1 Barracks | (-1600, -351, 400) | (-2966.7, -650.8, 741.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T34 | K6 Store Room | U5a Central Gallery South | (-400, -351, -190) | (-741.7, -650.8, -352.3) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T35 | K6 Store Room | K4 Locker Room | (-1590, -351, 100) | (-2948.2, -650.8, 185.4) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T36 | M1 Mess Hall | M2 Kitchen | (-1200, -351, 1560) | (-2225, -650.8, 2892.6) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T37 | M2 Kitchen | M3 Cold Store | (-750, -351, 1600) | (-1390.7, -650.8, 2966.7) | 60 × 138 | (1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T38 | M6 Day Room | U2 North Gallery | (-1640, -351, 2300) | (-3040.9, -650.8, 4264.7) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T39 | M7 Supply Radio Room | U2 North Gallery | (-1125, -351, 2300) | (-2086, -650.8, 4264.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T40 | L2 Filter Chamber | L1 Ventilation Plant | (550, -351, 1300) | (1019.8, -650.8, 2410.5) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T41 | L3 Fan Control Room | L1 Ventilation Plant | (1050, -351, 1300) | (1946.9, -650.8, 2410.5) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T42 | L5 Spares Store | L1 Ventilation Plant | (300, -351, 1860) | (556.3, -650.8, 3448.8) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T43 | A1 Armoury | U6b Cross Gallery East | (450, -351, 900) | (834.4, -650.8, 1668.8) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T44 | A1 Armoury | A2 Ammo Store | (700, -351, 600) | (1297.9, -650.8, 1112.5) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T45 | A3 Storage Hall | A1 Armoury | (360, -351, 500) | (667.5, -650.8, 927.1) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T46 | T1 Central Stairwell | U6b Cross Gallery East | (-175, -351, 1050) | (-324.5, -650.8, 1946.9) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T47 | T1 Central Stairwell | V2 Power Gallery | (-5, -771, 1050) | (-9.3, -1429.6, 1946.9) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T48 | T2 North Stairwell | U2 North Gallery | (-1425, -351, 2450) | (-2642.2, -650.8, 4542.8) | 120 × 138 | (0, 0, -1) | Durchgang (gekürzt) |  |
| T49 | T2 North Stairwell | V1 Technical Gallery | (-1255, -771, 2450) | (-2327, -1429.6, 4542.8) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T50 | V1 Technical Gallery | G7 Pump House | (-1900, -771, 2450) | (-3523, -1429.6, 4542.8) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T51 | V2 Power Gallery | G1 Generator Hall | (100, -771, 900) | (185.4, -1429.6, 1668.8) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T52 | V2 Power Gallery | G1 Generator Hall | (800, -771, 900) | (1483.4, -1429.6, 1668.8) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T53 | V2 Power Gallery | G8 Maintenance Maze | (-350, -771, 975) | (-649, -1429.6, 1807.9) | 60 × 138 | (-1, 0, 0) | Einzeltür 138 ×1 (gekürzt) |  |
| T54 | G1 Generator Hall | G2 Switch Room | (1000, -771, 560) | (1854.2, -1429.6, 1038.4) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T55 | G1 Generator Hall | G3 Transformer Room | (1000, -771, 110) | (1854.2, -1429.6, 204) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T56 | G2 Switch Room | G3 Transformer Room | (1200, -771, 300) | (2225, -1429.6, 556.3) | 120 × 138 | (0, 0, -1) | Doppeltür 138 ×2 |  |
| T57 | G5 Computer Room | V1 Technical Gallery | (-840, -771, 2300) | (-1557.5, -1429.6, 4264.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T58 | G5 Computer Room | G6 Telecoms Centre | (-500, -771, 1960) | (-927.1, -1429.6, 3634.2) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T59 | G6 Telecoms Centre | V1 Technical Gallery | (-150, -771, 2300) | (-278.1, -1429.6, 4264.7) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T60 | G9 Workshop | G5 Computer Room | (-1050, -771, 1800) | (-1946.9, -1429.6, 3337.6) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T61 | G8 Maintenance Maze | G9 Workshop | (-875, -771, 1500) | (-1622.4, -1429.6, 2781.3) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T62 | G8 Maintenance Maze | G10 West Cable Gallery | (-1775, -771, 1500) | (-3291.2, -1429.6, 2781.3) | 120 × 138 | (0, 0, 1) | Durchgang (gekürzt) |  |
| T63 | T3 Deep East Stairwell | G1 Generator Hall | (375, -771, -150) | (695.3, -1429.6, -278.1) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T64 | T3 Deep East Stairwell | Y1b Deep Gallery East | (545, -1191, -150) | (1010.5, -2208.4, -278.1) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T65 | T4 Deep West Stairwell | G8 Maintenance Maze | (-1775, -771, -150) | (-3291.2, -1429.6, -278.1) | 60 × 138 | (0, 0, 1) | Einzeltür 138 ×1 (gekürzt) |  |
| T66 | T4 Deep West Stairwell | Y1a Deep Gallery West | (-1605, -1191, -150) | (-2976, -2208.4, -278.1) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T67 | Y1a Deep Gallery West | Z1 Cell Block | (-1125, -1191, 0) | (-2086, -2208.4, 0) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T68 | Y1a Deep Gallery West | Z3 Cell Guard Room | (-1600, -1191, 0) | (-2966.7, -2208.4, 0) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T69 | Y1a Deep Gallery West | Y2 Emergency Tunnel | (-1825, -1191, 0) | (-3383.9, -2208.4, 0) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T70 | Y1b Deep Gallery East | A4 Archive | (-140, -1191, 0) | (-259.6, -2208.4, 0) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T71 | Y1b Deep Gallery East | D1 Decontamination | (475, -1191, 0) | (880.7, -2208.4, 0) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T72 | Z1 Cell Block | Z2 Interrogation Room | (-1125, -1191, 950) | (-2086, -2208.4, 1761.5) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |
| T73 | Z3 Cell Guard Room | Z1 Cell Block | (-1450, -1191, 75) | (-2688.6, -2208.4, 139.1) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T74 | D1 Decontamination | Y1b Deep Gallery East | (650, -1191, 250) | (1205.2, -2208.4, 463.6) | 120 × 138 | (1, 0, 0) | Doppeltür 138 ×2 |  |
| T75 | D1 Decontamination | B1 Command Bunker | (475, -1191, 350) | (880.7, -2208.4, 649) | 120 × 138 | (0, 0, 1) | Doppeltür 138 ×2 |  |

## Schlüsseltüren (Vorschlag, nicht gesetzt – keyflags bleiben 0)

Laufzeit-Türen sind bewusst schlüssellos (Stock-Verhalten, nichts kann den Spieler einsperren). Vorschlag für Main / NPC-Bot:

| Bereich | Rahmen | Vorschlag |
|---|---|---|
| Waffenkammer | T43, T44, T45 | U6b->A1 und A3->A1 verschlossen, Schlüssel in der Wachstube W1 (Spind) |
| Zellentrakt | T67, T72, T73 | Y1a->Z1 und Z3->Z1 verschlossen, Schlüssel (Key 0x04, stock Bunker-2-Zellenschlüssel-Stil) beim Wachhabenden in Z3 |
| Kommandobunker | T75 | D1->B1 verschlossen, Schlüsselkarte im Archiv A4 oder beim Offizier in G6 |

Die Lüftungsschächte bleiben als schlüsselfreie Umgehung offen – damit hat jedes verschlossene Ziel einen zweiten Weg (Gitter je Raum: STEALTH_BUNKER3.md).

## Lüftungsgitter (0, `PROP_HATCHSEVX`, schießbar, nur Solo)

Öffnung 120 × 100 BG (2,23 × 1,85 m) in der Schachtwand, Gitter-Prop deckt die ganze Öffnung; Schacht 110 BG hoch, Wand/Decke Textur 1164, Boden 619. Keine Waypoints im Schacht. Der echte Walker kommt durch jede Öffnung (Harness).

| Gitter | Schacht | Raum | Mitte BG | Boden BG | Ebene |
|---|---|---|---|---|---|

## Versteckte Wände (3, Stock-Schiebewand `PROP_ARCHSECDOOR1`, obj 297)

Öffnung 120 × 138 BG ohne Rahmen; die Wand ist **ein** Flügel auf dem Stock-Schiebetür-Record (Vorlage = Props 46/47, live kopiert), unverlinkt (linkedDoorOffset 0), Bounding-Box = ganze Öffnung, schlüssellos, alle Schwierigkeitsgrade. Die Wirtswand ist beidseitig wie das Paneel bemalt (Textur 1474 unten / 1469 oben), damit die Fläche nicht auffällt. Bond schiebt sie mit der Aktionstaste auf (maxFrac 0.8 ⇒ 96 BG lichte Breite). Keine Waypoints hindurch (Wachen benutzen sie nicht). Walker-Test durch die offene Wand: setupgen + Harness.

| ID | Raum A | Raum B | Ebene | Mitte BG | Flügel-Pad BG | Schieberichtung | Grund | Walker |
|---|---|---|---|---|---|---|---|---|
| H01 | A4 Archive | A5 Restricted Archive | z = 850 | (-100, -1260, 850) | (-42, -1232, 850) | (-1, 0, 0) | Sonderarchiv hinter dem letzten Regalgang: KGB-Akten, nur für den Kommandanten | ok |
| H02 | A2 Ammo Store | A3 Storage Hall | z = 500 | (800, -420, 500) | (858, -392, 500) | (-1, 0, 0) | Abkürzung der Quartiermeister vom Munitionslager in die Lagerhalle (an Waffenkammer/Kamera C05 vorbei) | ok |
| H03 | G8 Maintenance Maze | G1 Generator Hall | x = -250 | (-250, -840, 375) | (-250, -812, 433) | (0, 0, -1) | Zugemauerter alter Wartungsdurchbruch vom Labyrinth in die Kraftwerkshalle (hinter den Rohren) | ok |

## Rahmen-IDs: Stand bc9b224 → jetzt

Durch das Zusammenlegen von G8a/G8b zu **G8** und den Wegfall der Tür K5/U5a (dort läuft jetzt der Schacht X1) haben sich die Nummern ab T36 verschoben; die Gitter sind neu durchnummeriert. Wer IDs aus dem NPC-Plan v2 (bc9b224) benutzt, bitte umschlüsseln (maschinenlesbar: `frame_ids_bc9b224.json`). Getter per Name sind davon nicht betroffen.

| bc9b224 | jetzt | Räume |
|---|---|---|
| T01 | – (entfallen/zusammengelegt) | W1 / stock60 |
| T02 | – (entfallen/zusammengelegt) | O1 / stock7 |
| T03 | – (entfallen/zusammengelegt) | S1 / stock8 |
| T04 | T01 | W1 / W2 |
| T05 | T02 | W1 / W4 |
| T06 | T03 | W2 / W3 |
| T07 | T04 | W3 / W4 |
| T08 | T05 | W5 / W2 |
| T09 | T06 | W5 / U1 |
| T10 | T07 | O1 / O2 |
| T11 | T08 | O1 / O4 |
| T12 | T09 | O3 / O2 |
| T13 | T10 | O3 / O2 |
| T14 | T11 | S1 / U3b |
| T15 | T13 | U1 / U3a |
| T16 | T14 | U1 / U6a |
| T17 | T15 | U1 / K1 |
| T18 | T16 | U1 / M1 |
| T19 | T17 | U1 / M6 |
| T20 | T18 | U3a / K4 |
| T21 | T19 | U3a / K6 |
| T22 | T20 | U3b / A3 |
| T23 | T21 | U5a / U5b |
| T24 | T22 | U5a / A3 |
| T25 | T23 | U5b / L5 |
| T26 | T24 | U6a / M1 |
| T27 | T25 | U6b / O2 |
| T28 | T26 | U6b / L2 |
| T29 | T27 | U6b / L3 |
| T30 | T28 | K1 / U6a |
| T31 | T29 | K1 / K2 |
| T32 | T30 | K2 / U6a |
| T33 | T31 | K2 / K3 |
| T34 | T32 | K2 / K5 |
| T35 | T33 | K4 / K1 |
| T36 | – (entfallen/zusammengelegt) | K5 / U5a |
| T37 | T34 | K6 / U5a |
| T38 | T35 | K6 / K4 |
| T39 | T36 | M1 / M2 |
| T40 | T37 | M2 / M3 |
| T41 | T38 | M6 / U2 |
| T42 | T39 | M7 / U2 |
| T43 | T40 | L2 / L1 |
| T44 | T41 | L3 / L1 |
| T45 | T42 | L5 / L1 |
| T46 | T43 | A1 / U6b |
| T47 | T44 | A1 / A2 |
| T48 | T45 | A3 / A1 |
| T49 | T46 | T1 / U6b |
| T50 | T47 | T1 / V2 |
| T51 | T48 | T2 / U2 |
| T52 | T49 | T2 / V1 |
| T53 | T50 | V1 / G7 |
| T54 | T51 | V2 / G1 |
| T55 | T52 | V2 / G1 |
| T56 | – (entfallen/zusammengelegt) | V2 / G8b |
| T57 | T54 | G1 / G2 |
| T58 | T55 | G1 / G3 |
| T59 | T56 | G2 / G3 |
| T60 | T57 | G5 / V1 |
| T61 | T58 | G5 / G6 |
| T62 | T59 | G6 / V1 |
| T63 | T60 | G9 / G5 |
| T64 | – (entfallen/zusammengelegt) | G8a / G10 |
| T65 | – (entfallen/zusammengelegt) | G8b / G9 |
| T66 | T63 | T3 / G1 |
| T67 | T64 | T3 / Y1b |
| T68 | – (entfallen/zusammengelegt) | T4 / G8a |
| T69 | T66 | T4 / Y1a |
| T70 | T67 | Y1a / Z1 |
| T71 | T68 | Y1a / Z3 |
| T72 | T69 | Y1a / Y2 |
| T73 | T70 | Y1b / A4 |
| T74 | T71 | Y1b / D1 |
| T75 | T72 | Z1 / Z2 |
| T76 | T73 | Z3 / Z1 |
| T77 | T74 | D1 / Y1b |
| T78 | T75 | D1 / B1 |
| – (neu) | T12 | S1 / S0 |
| – (neu) | T53 | V2 / G8 |
| – (neu) | T61 | G8 / G9 |
| – (neu) | T62 | G8 / G10 |
| – (neu) | T65 | T4 / G8 |
