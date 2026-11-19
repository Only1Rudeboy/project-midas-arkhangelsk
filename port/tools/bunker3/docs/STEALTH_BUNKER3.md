# Bunker 3 – Stealth (nur Solo-Story, nie Multiplayer) – Entwurf offline, NICHT im Spiel getestet

Generiert von `docgen_setup.py` aus `build/stealth.json` (stealth.py) und `build/setup.json`. Ein Bild: `stealth_overview.png` (Kamera-Abdeckung + Stealth-Routen, beschriftet „Entwurf offline, NICHT im Spiel“). Alles andere steht in Tabellen.

## Regeln, nach denen gerechnet wurde (Engine-Code, nicht geschätzt)

* Kamera (propobj.c, CCTV-Tick): Basisrichtung = Montage → Look-Pad, Schwenk zwischen unkD0 und unkCC = **±30°** (Stock-Bunker-2-Kamera, Vorlage live gesucht: Rohwert 0x1555/−0x1555), Sichtkegel **±45°** um die aktuelle Richtung, **keine Reichweitengrenze** (unkE8 = −100), Sichtlinie = `stanTestLineUnobstructed` (2D über den Boden). Abgedeckt = irgendwann im Schwenk sichtbar (±75°).
* Raster 25 BG, Abdeckung = Anteil der Bodenzellen. Dunkelzone = gebackene Bodenvertex-Helligkeit < 0.25.
* Gezählt werden nur **unsere** Kameras/Alarme: `portBunker3StealthCount(PROPDEF_CCTV|PROPDEF_ALARM, &zerstört)` liest live über die angehängten Setup-Records – keine fest verdrahteten Zahlen.

## Kameras (18, Stock-CCTV obj 24, Vorlage live kopiert)

| ID | Raum | Montage BG (x, y, z) | Blick auf (x, z) | Gierwinkel | Abdeckung Raum |
|---|---|---|---|---|---|
| C01 | W1 West Guard Post | (-1547, 238, 622) | (-1627, 740) | -34° | 80 % |
| C02 | O1 East Corridor | (1378, 226, 943) | (1109, 890) | -101° | 100 % |
| C03 | U1 West Gallery | (-2063, -275, 2423) | (-2015, 300) | 179° | 100 % |
| C04 | U6b Cross Gallery East | (1378, -275, 1028) | (-200, 975) | -92° | 90 % |
| C05 | A1 Armoury | (237, -243, 522) | (435, 680) | 51° | 70 % |
| C06 | A3 Storage Hall | (1063, -233, -405) | (410, 33) | -56° | 80 % |
| C07 | M1 Mess Hall | (-1918, -233, 1072) | (-1600, 1510) | 36° | 40 % |
| C08 | L1 Ventilation Plant | (322, -233, 1322) | (760, 1760) | 45° | 50 % |
| C09 | K6 Store Room | (-422, -233, 78) | (-1112, -167) | -110° | 30 % |
| C10 | V1 Technical Gallery | (213, -695, 2428) | (-2000, 2375) | -91° | 60 % |
| C11 | G1 Generator Hall | (-228, -653, -128) | (370, 390) | 49° | 40 % |
| C12 | G5 Computer Room | (-522, -653, 2278) | (-885, 2020) | -125° | 40 % |
| C13 | G2 Switch Room | (1015, -653, 735) | (1015, 330) | 180° | 50 % |
| C14 | Y1a Deep Gallery West | (-1300, -1115, -25) | (-600, -75) | 94° | 70 % |
| C15 | Z1 Cell Block | (-837, -1083, 22) | (-1125, 800) | -20° | 20 % |
| C16 | B1 Command Bunker | (165, -1073, 905) | (800, 885) | 92° | 50 % |
| C17 | B1 Command Bunker | (873, -1073, 923) | (545, 530) | -140° | 50 % |
| C18 | D1 Decontamination | (628, -1083, 328) | (455, 180) | -130° | 80 % |

## Alarmanlagen (10, `PROP_ALARM2` als Wandalarm wie Bunker 1, Bunker 2 hat keine)

| ID | Raum | Position BG | Wandnormale | Zweck |
|---|---|---|---|---|
| A01 | W1 West Guard Post | (-1513, 184, 690) | (-1, 0, 0) | Wachstube (Wachposten) |
| A02 | Z3 Cell Guard Room | (-1747, -1169, 280) | (1, 0, 0) | Wachraum Zellentrakt |
| A03 | B1 Command Bunker | (860, -1169, 947) | (0, 0, -1) | Kommandobunker |
| A04 | B1 Command Bunker | (153, -1169, 400) | (1, 0, 0) | Kommandobunker |
| A05 | A1 Armoury | (203, -329, 560) | (1, 0, 0) | Waffenkammer |
| A06 | M7 Supply Radio Room | (-1280, -329, 1953) | (0, 0, 1) | Wachposten Mannschaftstrakt |
| A07 | G2 Switch Room | (1050, -749, 303) | (0, 0, 1) | Schaltwarte |
| A08 | L3 Fan Control Room | (1297, -329, 1262) | (-1, 0, 0) | Lüftersteuerung |
| A09 | Y1b Deep Gallery East | (100, -1169, -147) | (0, 0, 1) | Wachposten Tiefstollen |
| A10 | G5 Computer Room | (-700, -749, 1803) | (0, 0, 1) |  |

## Pro Raum: Kameras, Abdeckungslücken, Alarme, Dunkelzonen, Routen

Nur Räume mit Kamera, Alarm, Dunkelzone oder Zielroute. Lücken = größte unbeobachtete Flächen (BG-Rechtecke).

| Raum | Ebene | Kameras | Abdeckung | Lücken (unbeobachtet) | Alarme | Dunkel | Dunkelzonen | Routen |
|---|---|---|---|---|---|---|---|---|
| W1 West Guard Post | E0 | C01 | 80 % | x -1770..-1670, z 750..775 | A01 | 0 % | – | O4/1, O5/1, O6/1, O7/1, O8/1 |
| W2 West Corridor | E0 | – | 0 % | ganzer Raum | – | 0 % | – | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| W3 West Washroom | E0 | – | 0 % | ganzer Raum | – | 0 % | – | O4/2, O5/2, O6/2, O7/2, O8/2 |
| W4 West Fan Room | E0 | – | 0 % | ganzer Raum | – | 10 % | x -1520..-1470, z 340..540 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| W5 West Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | – | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| O1 East Corridor | E0 | C02 | 100 % | x 1364..1389, z 830..930 | – | 0 % | – | – |
| S1 South Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | x 360..410, z -796..-671 | O9/1, O9/2 |
| U1 West Gallery | E-1 | C03 | 100 % | – | – | 0 % | – | O4/1, O5/1, O6/1, O7/1, O8/1 |
| U2 North Gallery | E-1 | (C03, C08) | 10 % | x -1940..385, z 2400..2425; x -1815..385, z 2350..2375; x -390..-240, z 2300..2325 | – | 0 % | – | O4/2, O5/2, O6/1, O6/2, O7/2, O8/2 |
| U3b South Gallery East | E-1 | – | 0 % | ganzer Raum | – | 0 % | – | O9/1, O9/2 |
| U5a Central Gallery South | E-1 | (C04) | 10 % | x -300..-275, z -427..923; x -350..-325, z -427..898; x -400..-375, z -252..-127 | – | 0 % | – | O4/1, O5/1, O7/1, O8/1, O8/2, O9/1, O9/2 |
| U5b Central Gallery North | E-1 | – | 0 % | ganzer Raum | – | 0 % | – | O4/2, O8/2 |
| U6a Cross Gallery West | E-1 | (C04) | 100 % | x -1590..-1490, z 1025..1050 | – | 0 % | – | O4/1, O5/1, O7/1, O8/1 |
| U6b Cross Gallery East | E-1 | C04 | 90 % | – | – | 0 % | – | O4/1 |
| K1 Barracks | E-1 | – | 0 % | ganzer Raum | – | 10 % | x -1465..-1365, z 425..475 | – |
| K4 Locker Room | E-1 | – | 0 % | ganzer Raum | – | 20 % | x -1565..-1365, z 125..175; x -1540..-1440, z 200..225 | – |
| K6 Store Room | E-1 | C09 | 30 % | x -1500..-1475, z -427..23; x -1475..-1425, z -427..23; x -1400..-1375, z -427..23 | – | 0 % | x -1650..-1625, z -352..-252; x -650..-625, z -77..23 | – |
| M1 Mess Hall | E-1 | C07 | 40 % | x -1790..-1215, z 1650..1675; x -1765..-1190, z 1500..1525; x -1765..-1190, z 1550..1575 | – | 0 % | – | – |
| M7 Supply Radio Room | E-1 | – | 0 % | ganzer Raum | A06 | 0 % | – | O4/2, O5/2, O6/2, O7/2, O8/2 |
| L1 Ventilation Plant | E-1 | C08 | 50 % | – | – | 0 % | – | O4/2 |
| L3 Fan Control Room | E-1 | – | 0 % | ganzer Raum | A08 | 0 % | – | O4/1, O4/2 |
| L4 Exhaust Duct | E-1 | (C08) | 40 % | – | – | 100 % | x 365..490, z 2100..2125; x 365..490, z 2150..2175 | – |
| L5 Spares Store | E-1 | – | 0 % | ganzer Raum | – | 0 % | – | O4/2 |
| A1 Armoury | E-1 | C05 | 70 % | x 440..690, z 625..675; x 465..690, z 525..575; x 540..690, z 600..625 | A05 | 0 % | – | – |
| A3 Storage Hall | E-1 | C06 | 80 % | x 800..825, z -102..498; x 650..675, z 48..473; x 600..625, z 98..473 | – | 0 % | – | – |
| T1 Central Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | – | O5/2 |
| T2 North Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | – | O5/2, O6/1, O6/2, O7/2 |
| V1 Technical Gallery | E-2 | C10 | 60 % | x -1960..-1835, z 2425..2450; x -1310..-1185, z 2425..2450; x 115..240, z 1050..1075 | – | 0 % | – | – |
| V2 Power Gallery | E-2 | – | 0 % | ganzer Raum | – | 0 % | – | O5/2 |
| G1 Generator Hall | E-2 | C11 | 40 % | – | – | 0 % | – | O5/1, O7/1, O8/1, O8/2, O9/1, O9/2 |
| G2 Switch Room | E-2 | C13 | 50 % | – | A07 | 0 % | – | O5/1, O5/2 |
| G3 Transformer Room | E-2 | – | 0 % | ganzer Raum | – | 40 % | x 1100..1125, z -160..-10; x 1100..1125, z 115..265 | – |
| G4 East Cable Shaft | E-2 | – | 0 % | ganzer Raum | – | 30 % | x 1050..1075, z 1315..1590; x 1075..1125, z 1315..1590 | – |
| G5 Computer Room | E-2 | C12 | 40 % | x -1185..-610, z 1850..1875; x -1110..-985, z 1800..1825; x -910..-785, z 1900..1925 | A10 | 60 % | x -1135..-560, z 2175..2225; x -1110..-985, z 1850..1875 | O5/2, O6/1, O6/2, O7/2 |
| G9 Workshop | E-2 | – | 0 % | ganzer Raum | – | 0 % | x -1135..-1035, z 1600..1625; x -1135..-1035, z 1675..1725 | O5/2, O7/2 |
| G10 West Cable Gallery | E-2 | – | 0 % | ganzer Raum | – | 20 % | x -1835..-1710, z 2250..2275; x -1835..-1710, z 2275..2300 | – |
| G7 Pump House | E-2 | – | 0 % | ganzer Raum | – | 10 % | x -1885..-1760, z 2750..2775; x -1885..-1760, z 2775..2825 | – |
| G8 Maintenance Maze | E-2 | – | 0 % | ganzer Raum | – | 30 % | x -1310..-835, z 675..725; x -1160..-885, z 650..675 | O5/2, O7/2 |
| T3 Deep East Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | – | O7/1, O8/1, O8/2, O9/1, O9/2 |
| T4 Deep West Stairwell | None | – | 0 % | ganzer Raum | – | 0 % | – | O7/2 |
| Y1a Deep Gallery West | E-3 | C14 | 70 % | x -1885..-1285, z -160..-10; x -1285..-1235, z -435..-160 | – | 0 % | – | O7/1 |
| Y1b Deep Gallery East | E-3 | (C14) | 70 % | – | A09 | 0 % | – | O7/1, O8/1, O9/1 |
| Z1 Cell Block | E-3 | C15 | 20 % | – | – | 0 % | – | O7/1, O7/2 |
| Z3 Cell Guard Room | E-3 | – | 0 % | ganzer Raum | A02 | 0 % | – | – |
| A4 Archive | E-3 | – | 0 % | ganzer Raum | – | 90 % | x -485..140, z 50..75; x -485..140, z 800..825 | – |
| D1 Decontamination | E-3 | C18 | 80 % | x 515..640, z 25..75; x 515..640, z 175..225; x 540..640, z 100..125 | – | 0 % | – | O8/1, O9/1 |
| B1 Command Bunker | E-3 | C16, C17 | 50 % | x 190..890, z 475..525; x 165..690, z 425..475; x 190..715, z 525..575 | A03, A04 | 0 % | – | O8/1, O8/2, O9/1, O9/2 |
| S3K Snow Basin (Surface 3) | S3 | – | 0 % | ganzer Raum | – | 0 % | – | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| S3T Intake Tower | S3 | – | 0 % | ganzer Raum | – | 40 % | – | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| D0a Start Duct (iced) | E0 | – | 0 % | ganzer Raum | – | 100 % | x -1840..-1790, z 752..802 | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| D0k W1 Observation Chamber | E0 | – | 0 % | ganzer Raum | – | 100 % | x -1793..-1643, z 641..841 | O4/1, O4/2, O5/1, O5/2, O6/1, O6/2, O7/1, O7/2, O8/1, O8/2 |
| D0b Start Duct South | E0 | – | 0 % | ganzer Raum | – | 100 % | x -1748..-1698, z 542..642 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1a Quarters Duct Entry | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1940..-1765, z -259..141 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1b Quarters Duct Lockers | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1778..-1628, z 92..442 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1s Quarters Duct Step | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1688..-1638, z 440..490 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1c Quarters Duct North | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1688..-1563, z 480..1030 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1k Mess Observation Chamber | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1697..-1497, z 1013..1163 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1d Quarters Duct East | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1510..-1360, z 1102..1477 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1e Quarters Duct Kitchen | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1358..-1233, z 1422..1822 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D1f Quarters Duct Radio Room | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -1300..-1275, z 1822..2247; x -1275..-1250, z 1822..2247 | O4/2, O5/2, O6/2, O7/2, O8/2 |
| D2a Weapons Duct Entry | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 32..182, z -1161..-761 | – |
| D2b Weapons Duct South | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -198..27, z -828..-403 | – |
| D2 Ambush 3 Chamber | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -248..-73, z -404..-204 | – |
| D2c Weapons Duct Store | E-1 | – | 0 % | ganzer Raum | – | 100 % | x -158..217, z -17..133; x -158..-108, z -217..-67 | – |
| D2d Weapons Duct Middle | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 172..522, z 122..447 | – |
| D2e Weapons Duct Armoury | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 472..797, z 442..642 | – |
| D2f Weapons Duct East | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 732..1082, z 642..917 | – |
| D2i Weapons Duct Plant | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 952..1077, z 922..1297 | O4/2 |
| D2h Fan Control Stub | E-1 | – | 0 % | ganzer Raum | – | 100 % | x 1022..1072, z 1082..1157 | O4/2 |
| D4r Ambush 2 Ramp | E-1 | – | 0 % | ganzer Raum | – | 100 % | – | O5/1, O7/1, O8/1, O8/2, O9/1, O9/2 |
| D4s Ambush 2 Duct | E-2 | – | 0 % | ganzer Raum | – | 100 % | – | O5/1, O7/1, O8/1, O8/2, O9/1, O9/2 |
| D4a Ambush 2 Chamber | E-2 | – | 0 % | ganzer Raum | – | 100 % | x -102..73, z 683..883 | O5/1, O7/1, O8/1, O8/2, O9/1, O9/2 |
| D4b Switch Room Duct | E-2 | – | 0 % | ganzer Raum | – | 100 % | x 70..420, z 1172..1547 | O5/2 |
| D4c Switch Room Duct Middle | E-2 | – | 0 % | ganzer Raum | – | 100 % | x 422..772, z 932..1232 | O5/2 |
| D4d Switch Room Duct East | E-2 | – | 0 % | ganzer Raum | – | 100 % | x 772..1122, z 950..975; x 772..1122, z 975..1000 | O5/2 |
| D4k Switch Room Observation Chamber | E-2 | – | 0 % | ganzer Raum | – | 100 % | x 1103..1303, z 443..618 | O5/2 |
| D5 Computer Room Duct | E-2 | – | 0 % | ganzer Raum | – | 100 % | x -1180..-1030, z 2572..2947 | O5/2, O6/1, O6/2, O7/2 |
| D5b Computer Room Duct Middle | E-2 | – | 0 % | ganzer Raum | – | 100 % | x -1038..-888, z 2272..2622 | O5/2, O6/1, O6/2, O7/2 |
| D5c Computer Room Duct South | E-2 | – | 0 % | ganzer Raum | – | 100 % | x -898..-673, z 2067..2317 | O5/2, O6/1, O6/2, O7/2 |
| D6a Cell Duct | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1530..-1155, z -610..-485 | O7/2 |
| D6 Ambush 1 Chamber | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1277..-1077, z -503..-303 | O7/2 |
| D6r Cell Block Ramp | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1178..-1128, z -310..-260 | O7/2 |
| D6b Cell Duct Guard Hall | E-3 | – | 0 % | ganzer Raum | – | 100 % | – | O7/2 |
| D6c Cell Junction Chamber | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1187..-987, z -42..158 | O7/2 |
| D6e Cell Corridor Duct | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1188..-1063, z 145..545 | – |
| D6d Cell Corridor Chamber | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1247..-1047, z 542..717 | – |
| D6f Emergency Tunnel Escape Duct | E-3 | – | 0 % | ganzer Raum | – | 100 % | x -1803..-1228, z 607..932 | – |
| D7a Command Duct | E-3 | – | 0 % | ganzer Raum | – | 100 % | x 152..302, z -470..-70 | O8/2, O9/2 |
| D7b Command Duct Archive | E-3 | – | 0 % | ganzer Raum | – | 100 % | x 12..162, z -128..272 | O8/2, O9/2 |
| D7c Command Duct Bunker | E-3 | – | 0 % | ganzer Raum | – | 100 % | x 62..237, z 222..572 | O8/2, O9/2 |

Kameras in Klammern: sehen von einem offenen Nachbarraum herein.

## Ziele (max. 10, nach Schwierigkeit)

| ID | Ziel (DE) | Objective (EN, im Spiel) | Raum | Agent | Secret Agent | 00 Agent | 007 |
|---|---|---|---|---|---|---|---|
| O1 | Alle Überwachungskameras zerstören | Destroy all security cameras | – |  | ✔ | ✔ | ✔ |
| O2 | Alle Alarmanlagen zerstören | Destroy all alarm panels | – |  |  | ✔ | ✔ |
| O3 | Keinen Alarm auslösen | Do not trigger the alarm | – |  |  |  | ✔ |
| O4 | Lüftung abschalten (Lüftersteuerung) | Shut down the ventilation | L3 Fan Control Room | ✔ | ✔ | ✔ | ✔ |
| O5 | Schaltplan fotografieren (Schaltwarte) | Photograph the wiring diagram | G2 Switch Room |  |  | ✔ | ✔ |
| O6 | Daten herunterladen (Rechenzentrum) | Download the data | G5 Computer Room | ✔ | ✔ | ✔ | ✔ |
| O7 | Gefangenen befreien (Zellentrakt) | Free the prisoner | Z1 Cell Block |  | ✔ | ✔ | ✔ |
| O8 | Kommandobunker erreichen | Reach the command bunker | B1 Command Bunker | ✔ | ✔ | ✔ | ✔ |
| O9 | Bunker verlassen (Treppenhaus Süd) | Exit the bunker | S1 South Stairwell | ✔ | ✔ | ✔ | ✔ |

* Agent 4 Ziele, Secret Agent 6, 00 Agent 8, 007 alle 9.
* O1/O2 zählen live `portBunker3StealthCount` (alle unsere Kameras bzw. Alarme zerstört). O3 = Engine-Alarm nie ausgelöst (Main/NPC-Bot).

## Routen zu jedem Ziel (je 2, Raumfolge; Route 2 = Stealth-Route mit wenig Kamera-Abdeckung)

| Ziel | Route | Räume | Türen/Gitter |
|---|---|---|---|
| O4 | 1 (direkt) | S3K → S3T → D0a → D0k → W1 → W2 → W5 → U1 → U6a → U5a → U6b → L3 | S3_grate_tower, S3T/D0a, D0a/D0k, W1_grate_obs, T01, T05, T06, T14, P05, P06, T27 |
| O4 | 2 (Stealth) | S3K → S3T → D0a → D0k → D0b → W4 → W3 → W2 → W5 → D1a → D1b → D1s → D1c → D1k → D1d → D1e → D1f → M7 → U2 → U5b → L5 → L1 → D2i → D2h → L3 | S3_grate_tower, S3T/D0a, D0a/D0k, D0k/D0b, W4_grate_exit, T04, T03, T05, D1_grate_in, D1a/D1b, D1b/D1s, D1s/D1c, D1c/D1k, D1k/D1d, D1d/D1e, D1e/D1f, M7_grate_exit, T39, P04, T23, T42, L1_grate_obs, D2i/D2h, L3_grate_exit |
| O5 | 1 (direkt) | S3K → S3T → D0a → D0k → W1 → W2 → W5 → U1 → U6a → U5a → D4r → D4s → D4a → G1 → G2 | S3_grate_tower, S3T/D0a, D0a/D0k, W1_grate_obs, T01, T05, T06, T14, P05, D4a_grate_in, D4r/D4s, D4s/D4a, O7_amb2_grate, T54 |
| O5 | 2 (Stealth) | S3K → S3T → D0a → D0k → D0b → W4 → W3 → W2 → W5 → D1a → D1b → D1s → D1c → D1k → D1d → D1e → D1f → M7 → U2 → T2 → D5 → D5b → D5c → G5 → G9 → G8 → V2 → T1 → D4b → D4c → D4d → D4k → G2 | S3_grate_tower, S3T/D0a, D0a/D0k, D0k/D0b, W4_grate_exit, T04, T03, T05, D1_grate_in, D1a/D1b, D1b/D1s, D1s/D1c, D1c/D1k, D1k/D1d, D1d/D1e, D1e/D1f, M7_grate_exit, T39, T48, D5_grate_in, D5/D5b, D5b/D5c, G5_grate_exit, T60, T61, T53, T47, D4b_grate_in, D4b/D4c, D4c/D4d, D4d/D4k, G2_grate_obs |
| O6 | 1 (direkt) | S3K → S3T → D0a → D0k → W1 → W2 → W5 → U1 → U2 → T2 → D5 → D5b → D5c → G5 | S3_grate_tower, S3T/D0a, D0a/D0k, W1_grate_obs, T01, T05, T06, P01, T48, D5_grate_in, D5/D5b, D5b/D5c, G5_grate_exit |
| O6 | 2 (Stealth) | S3K → S3T → D0a → D0k → D0b → W4 → W3 → W2 → W5 → D1a → D1b → D1s → D1c → D1k → D1d → D1e → D1f → M7 → U2 → T2 → D5 → D5b → D5c → G5 | S3_grate_tower, S3T/D0a, D0a/D0k, D0k/D0b, W4_grate_exit, T04, T03, T05, D1_grate_in, D1a/D1b, D1b/D1s, D1s/D1c, D1c/D1k, D1k/D1d, D1d/D1e, D1e/D1f, M7_grate_exit, T39, T48, D5_grate_in, D5/D5b, D5b/D5c, G5_grate_exit |
| O7 | 1 (direkt) | S3K → S3T → D0a → D0k → W1 → W2 → W5 → U1 → U6a → U5a → D4r → D4s → D4a → G1 → T3 → Y1b → Y1a → Z1 | S3_grate_tower, S3T/D0a, D0a/D0k, W1_grate_obs, T01, T05, T06, T14, P05, D4a_grate_in, D4r/D4s, D4s/D4a, O7_amb2_grate, T63, T64, P12, T67 |
| O7 | 2 (Stealth) | S3K → S3T → D0a → D0k → D0b → W4 → W3 → W2 → W5 → D1a → D1b → D1s → D1c → D1k → D1d → D1e → D1f → M7 → U2 → T2 → D5 → D5b → D5c → G5 → G9 → G8 → T4 → D6a → D6 → D6r → D6b → D6c → Z1 | S3_grate_tower, S3T/D0a, D0a/D0k, D0k/D0b, W4_grate_exit, T04, T03, T05, D1_grate_in, D1a/D1b, D1b/D1s, D1s/D1c, D1c/D1k, D1k/D1d, D1d/D1e, D1e/D1f, M7_grate_exit, T39, T48, D5_grate_in, D5/D5b, D5b/D5c, G5_grate_exit, T60, T61, T65, D6_grate_in, D6a/D6, D6/D6r, D6r/D6b, D6b/D6c, Z1_grate_a |
| O8 | 1 (direkt) | S3K → S3T → D0a → D0k → W1 → W2 → W5 → U1 → U6a → U5a → D4r → D4s → D4a → G1 → T3 → Y1b → D1 → B1 | S3_grate_tower, S3T/D0a, D0a/D0k, W1_grate_obs, T01, T05, T06, T14, P05, D4a_grate_in, D4r/D4s, D4s/D4a, O7_amb2_grate, T63, T64, T71, T75 |
| O8 | 2 (Stealth) | S3K → S3T → D0a → D0k → D0b → W4 → W3 → W2 → W5 → D1a → D1b → D1s → D1c → D1k → D1d → D1e → D1f → M7 → U2 → U5b → U5a → D4r → D4s → D4a → G1 → T3 → D7a → D7b → D7c → B1 | S3_grate_tower, S3T/D0a, D0a/D0k, D0k/D0b, W4_grate_exit, T04, T03, T05, D1_grate_in, D1a/D1b, D1b/D1s, D1s/D1c, D1c/D1k, D1k/D1d, D1d/D1e, D1e/D1f, M7_grate_exit, T39, P04, T21, D4a_grate_in, D4r/D4s, D4s/D4a, O7_amb2_grate, T63, D7_grate_in, D7a/D7b, D7b/D7c, B1_grate_exit |
| O9 | 1 (direkt) | B1 → D1 → Y1b → T3 → G1 → D4a → D4s → D4r → U5a → U3b → S1 | T75, T71, T64, T63, O7_amb2_grate, D4s/D4a, D4r/D4s, D4a_grate_in, P03, T11 |
| O9 | 2 (Stealth) | B1 → D7c → D7b → D7a → T3 → G1 → D4a → D4s → D4r → U5a → U3b → S1 | B1_grate_exit, D7b/D7c, D7a/D7b, D7_grate_in, T63, O7_amb2_grate, D4s/D4a, D4r/D4s, D4a_grate_in, P03, T11 |

## Lüftungsschächte und Gitter

Schächte sind **kein** Teil des Wachen-Wegnetzes: keine Waypoints darin, keine Links hinein (Harness prüft: 0 Waypoints in den Schachträumen). Schacht 110 BG (2,04 m) hoch, Öffnung 120 × 100 BG – Bond passt aufrecht hindurch (GoldenEye hat kein Kriechen); keine Schachtdecke liegt über der Decke des Stock-Raums, aus dem der Flügel abgeht (checks.py „ceiling“). Jede Öffnung hat ein schießbares Gitter `PROP_HATCHSEVX`; der echte Walker kommt durch jede Öffnung (Harness, 24 Öffnungen).

### Schachtnetz

Ein Schachtraum je Ebene; er zerfällt in getrennte Teilstücke (die Gänge der Ebene trennen sie). Netztest: Flutfüllung über den Schachtboden (stealth.py) **und** über die echte Stan im Harness – jedes Teilstück verbindet mindestens 2 Öffnungen, kein Sackgassen-Schacht.

| Schacht | Teil | Öffnungen | verbindet |
|---|---|---|---|
| D0 | 1 | W1_grate_obs, W4_grate_exit | W1 ↔ W4 |
| D1 Decontamination | 1 | D1_grate_in, M1_grate_obs, M7_grate_exit | M1 ↔ M7 ↔ W5 |
| D2 Ambush 3 Chamber | 1 | D2_grate_in, O7_amb3_grate, A1_grate_exit, L3_grate_exit, L1_grate_obs | A1 ↔ A3 ↔ L1 ↔ L3 ↔ S1 |
| D4a Ambush 2 Chamber | 1 | D4a_grate_in, O7_amb2_grate | G1 ↔ U5a |
| D4b Switch Room Duct | 1 | D4b_grate_in, G2_grate_obs | G2 ↔ T1 |
| D5 Computer Room Duct | 1 | D5_grate_in, G5_grate_exit | G5 ↔ T2 |
| D6 Ambush 1 Chamber | 1 | D6_grate_in, O7_amb1_grate, Z1_grate_a, Z1_grate_b, D6_grate_y | T4 ↔ Y1a ↔ Y2 ↔ Z1 |
| D7 | 1 | D7_grate_in, B1_grate_exit | B1 ↔ T3 |

### Öffnungen (Kamerablick = eine unserer Kameras sieht den Boden bis 80 BG vor der Öffnung)

| Gitter | Schacht | Raum | Position BG | Nächster Wachen-Waypoint | Abstand | Nächster Wachposten (Name) | Abstand | Im Kamerablick | Kameras |
|---|---|---|---|---|---|---|---|---|---|
| S3_grate_tower | S3T | S3K Snow Basin (Surface 3) | (-1900, 369, 840) | S3K_path1 (#343) | 58 | S3_smoker | 149 | **nein** | – |
| W1_grate_obs | D0k | W1 West Guard Post | (-1710, 254.5, 737.5) | W1_T01 (#0) | 174 | W1_post2 | 90 | **ja** | C01 |
| W4_grate_exit | D0b | W4 West Fan Room | (-1720, 254.5, 520) | W4_T04 (#7) | 180 | W4_guard1 | 165 | **nein** | – |
| D1_grate_in | D1a | W5 West Stairwell | (-1940, -154, -231) | W5_path2 (#222) | 142 | – | – | **nein** | – |
| M1_grate_obs | D1k | M1 Mess Hall | (-1600, -176.5, 1100) | M1_T24 (#47) | 251 | M1_mg2 | 271 | **ja** | C07 |
| M7_grate_exit | D1f | M7 Supply Radio Room | (-1272, -196.5, 2270) | M7_T39 (#76) | 269 | M7_post1 | 167 | **nein** | – |
| D2_grate_in | D2a | S1 South Stairwell | (185, -124, -1133) | S1_path3 (#231) | 112 | – | – | **nein** | – |
| O7_amb3_grate | D2 | A3 Storage Hall | (-150, -156.5, -307.5) | A3_T20 (#39) | 342 | A3_guard1 | 79 | **ja** | C06 |
| A1_grate_exit | D2g | A1 Armoury | (445, -191.5, 530) | A1_T45 (#89) | 246 | A1_guard1 | 152 | **ja** | C05 |
| L3_grate_exit | D2h | L3 Fan Control Room | (1050, -186.5, 1180) | L3_hub (#271) | 240 | L3_mg2 | 164 | **nein** | – |
| L1_grate_obs | D2i | L1 Ventilation Plant | (980, -128, 1300) | L1_T41 (#81) | 306 | L1_guard3 | 271 | **nein** | – |
| D4a_grate_in | D4r | U5a Central Gallery South | (-250, -391, 780) | U5a_P06 (#160) | 206 | U5a_guard4 | 169 | **nein** | – |
| O7_amb2_grate | D4a | G1 Generator Hall | (10, -456.5, 780) | G1_T51 (#101) | 398 | G1_mg2 | 74 | **ja** | C11 |
| D4b_grate_in | D4b | T1 Central Stairwell | (70, -601, 1511.5) | T1_path2 (#281) | 135 | – | – | **nein** | – |
| G2_grate_obs | D4k | G2 Switch Room | (1200, -635, 520) | G2_post1 (#193) | 208 | G2_post1 | 34 | **ja** | C13 |
| D5_grate_in | D5 | T2 North Stairwell | (-1180, -601, 2911.5) | T2_path2 (#284) | 135 | – | – | **nein** | – |
| G5_grate_exit | D5c | G5 Computer Room | (-697, -635, 2040) | G5_T58 (#114) | 259 | G5_post1 | 180 | **nein** | – |
| D6_grate_in | D6a | T4 Deep West Stairwell | (-1530, -1066, -582) | T4_path3 (#325) | 111 | – | – | **nein** | – |
| O7_amb1_grate | D6 | Y1a Deep Gallery West | (-1180, -1098.5, -390) | Y1a_hub (#326) | 279 | Y1a_guard4 | 201 | **ja** | C14 |
| Z1_grate_a | D6c | Z1 Cell Block | (-1100, -1066.5, 55) | Z1_T67 (#133) | 195 | Z1_guard4 | 56 | **ja** | C15 |
| Z1_grate_b | D6d | Z1 Cell Block | (-1150, -1066.5, 647.5) | Z1_hub (#330) | 301 | Z1_alarm1 | 68 | **nein** | – |
| D6_grate_y | D6f | Y2 Emergency Tunnel | (-1825, -1082.5, 900) | Y2_hub (#341) | 270 | Y2_guard2 | 243 | **nein** | – |
| D7_grate_in | D7a | T3 Deep East Stairwell | (300, -964, -442) | T3_hub (#318) | 106 | – | – | **nein** | – |
| B1_grate_exit | D7c | B1 Command Bunker | (215, -996.5, 600) | B1_officer1 (#202) | 312 | B1_officer1 | 166 | **ja** | C17 |

### Pflichträume mit Gitter (Zielräume, Kamera-/Alarmräume, Wachräume, WCs)

| Raum | Grund | Gitter | davon im toten Winkel |
|---|---|---|---|
| W1 West Guard Post | Kamera, Alarm, Wachraum | W1_grate_obs | – |
| W3 West Washroom | WC | **keins** | – |
| O1 East Corridor | Kamera | **keins** | – |
| O4 East Washroom | WC | **keins** | – |
| S1 South Stairwell | Ziel | D2_grate_in | D2_grate_in |
| U1 West Gallery | Kamera | **keins** | – |
| U6b Cross Gallery East | Kamera | **keins** | – |
| K2 Quarters Washroom | WC | **keins** | – |
| K6 Store Room | Kamera | **keins** | – |
| M1 Mess Hall | Kamera | M1_grate_obs | – |
| M7 Supply Radio Room | Alarm | M7_grate_exit | M7_grate_exit |
| L1 Ventilation Plant | Kamera | L1_grate_obs | L1_grate_obs |
| L3 Fan Control Room | Ziel, Alarm | L3_grate_exit | L3_grate_exit |
| A1 Armoury | Kamera, Alarm | A1_grate_exit | – |
| A3 Storage Hall | Kamera | O7_amb3_grate | – |
| V1 Technical Gallery | Kamera | **keins** | – |
| G1 Generator Hall | Kamera | O7_amb2_grate | – |
| G2 Switch Room | Ziel, Kamera, Alarm | G2_grate_obs | – |
| G5 Computer Room | Ziel, Kamera, Alarm | G5_grate_exit | G5_grate_exit |
| Y1a Deep Gallery West | Kamera | O7_amb1_grate | – |
| Y1b Deep Gallery East | Alarm | **keins** | – |
| Z1 Cell Block | Ziel, Kamera | Z1_grate_a, Z1_grate_b | Z1_grate_b |
| Z3 Cell Guard Room | Alarm, Wachraum | **keins** | – |
| D1 Decontamination | Kamera | **keins** | – |
| B1 Command Bunker | Ziel, Kamera, Alarm | B1_grate_exit | – |
| D6b Cell Duct Guard Hall | Wachraum | **keins** | – |

Ausnahme O1 Ostgang: ein Gang (kein Raum), seine Kamera C02 überwacht den Gang; O2 selbst hat 3 Gitter. Ein eigenes Gitter in O1 bräuchte ein weiteres Portal – das Portal-Budget ist mit 123/123 erschöpft. K3 Duschraum zählt nicht als WC; er liegt direkt an K2 (WC, Gitter).

**Jeder Zielraum hat mindestens einen Schachtausgang im toten Winkel** (stealth.py bricht sonst ab).

### Texturen (Vorgabe: keine Facility-Texturen)

* Schächte: Wand/Decke 1164, Boden 619 – Bunker 2s eigene Lüftungskanal-Texturen, keine Zierleisten/Lampen, Grundlicht 0.10 (dunkel).
* Gitter: Facility hat **kein** Gitter-Prop. Das Stock-Lüftungsgitter ist `PROP_HATCHSEVX` aus Severnaya (eigene Textur) ⇒ passt ohne Retexturierung.

## Versteckte Wände (3)

Stock-Schiebewand `PROP_ARCHSECDOOR1` (Archives) auf einer bemalten Wirtswand (1474/1469), Details in TUEREN.md. Keine Waypoints hindurch; Wachen kennen sie nicht. Walker-Test durch die geöffnete Wand: setupgen (Laufweg-Prüfung) + Harness (echter Walker).

| ID | zwischen | Grund (Spielwelt) | Spielerischer Nutzen | Getter |
|---|---|---|---|---|
| H01 | A4 Archive ↔ A5 Restricted Archive | Sonderarchiv hinter dem letzten Regalgang: KGB-Akten, nur für den Kommandanten | einziger Türweg ins Sonderarchiv A5 (Geheimziel); zweiter Weg nur über Schacht | `portBunker3PadByName("H01")`, `portBunker3HiddenPad(0)` |
| H02 | A2 Ammo Store ↔ A3 Storage Hall | Abkürzung der Quartiermeister vom Munitionslager in die Lagerhalle (an Waffenkammer/Kamera C05 vorbei) | Abkürzung Waffenkammer A2 → Lagerhalle A3 an der Kamera vorbei | `portBunker3PadByName("H02")`, `portBunker3HiddenPad(1)` |
| H03 | G8 Maintenance Maze ↔ G1 Generator Hall | Zugemauerter alter Wartungsdurchbruch vom Labyrinth in die Kraftwerkshalle (hinter den Rohren) | Labyrinth G8 → Kraftwerkshalle G1 hinter den Generatoren, umgeht die Tür T65 | `portBunker3PadByName("H03")`, `portBunker3HiddenPad(2)` |

## Alarm-Regeln (Rudi; Logik bei Main / NPC-Bot)

* **Alarmtafel (PROP_ALARM2) zerschießen/abschalten stoppt nur den Ton** – der Alarm bleibt ausgelöst (Engine-Zustand), O3 ist trotzdem verloren.
* **Alarm vor dem Öffnen der Zelle**: der Gefangene lebt, es kommen Zusatzwachen vor die Zelle (Pads `Z1_alarm1`–`Z1_alarm4`), **O3 ist verloren**. Die Zelle bleibt erreichbar (Deckung `Z1_cover1`).
* **Alarm während der Flucht** (Zelle offen, Gefangener unterwegs): **der Gefangene ist tot, O7 ist verloren.**
* **O7 zählt nur, wenn der Gefangene S1 lebend erreicht** (`S1_exit` = `O7_route33`, Raum `portBunker3RoomByKey("S1")`).
* O7 gibt es ab **Secret Agent** (auf Agent nicht). Die Logik (Zustände, Spawns, Tod, Zielauswertung) gehört dem NPC-Bot bzw. Main – wir liefern Pads, Räume, Getter.

## O7 Fluchtroute Z1 → S1 (33 Pads, 10939 BG = 202.6 m)

Nur Türen und Treppen (keine Schächte, keine versteckten Wände). Walker-Test mit Sprint-Radius 24 BG: setupgen (Laufweg mit 24 BG seitlichem Abstand) und Harness (echter Walker auf der Mittellinie **und** ±24 BG parallel, alle Segmente). Kein Knick über 90°, keine Engstelle unter 48 BG + Wandabstand. Getter: `portBunker3PadByName("O7_routeNN")`, Ziel zusätzlich `S1_exit`.

| # | Pad | Raum | Position BG | Knick | Hinweis |
|---|---|---|---|---|---|
| 1 | O7_route01 | Z1 | (-1320, -1260, 765) | 0° | Start: Gefangener in Zelle 3 West (Z1) |
| 2 | O7_route02 | Z1 | (-1125, -1260, 765) | 90° | Fluchtroute, Knick 90° |
| 3 | O7_route03 | Y1a | (-1125, -1260, -280) | 90° | Fluchtroute, Knick 90° |
| 4 | O7_route04 | Y1a | (-800, -1260, -280) | 90° | Fluchtroute, Knick 90° |
| 5 | O7_route05 | Y1a | (-800, -1260, -75) | 90° | Fluchtroute, Knick 90° |
| 6 | O7_route06 | Y1b | (470, -1260, -75) | 25° | Fluchtroute, Knick 25° |
| 7 | O7_route07 | Y1b | (545, -1260, -110) | 65° | Fluchtroute, Knick 65° |
| 8 | O7_route08 | T3 | (545, -1250.9, -205) | 0° | Fluchtroute, Knick 0° |
| 9 | O7_route09 | T3 | (545, -1050, -611.5) | 90° | Fluchtroute, Knick 90° |
| 10 | O7_route10 | T3 | (375, -1050, -611.5) | 90° | Fluchtroute, Knick 90° |
| 11 | O7_route11 | T3 | (375, -848.4, -205) | 0° | Fluchtroute, Knick 0° |
| 12 | O7_route12 | G1 | (375, -840, -100) | 0° | Fluchtroute, Knick 0° |
| 13 | O7_route13 | G1 | (375, -840, 700) | 63° | Fluchtroute, Knick 63° |
| 14 | O7_route14 | G1 | (100, -840, 840) | 63° | Fluchtroute, Knick 63° |
| 15 | O7_route15 | V2 | (100, -840, 975) | 90° | Fluchtroute, Knick 90° |
| 16 | O7_route16 | V2 | (-5, -840, 975) | 90° | Fluchtroute, Knick 90° |
| 17 | O7_route17 | T1 | (-5, -830.9, 1105) | 0° | Fluchtroute, Knick 0° |
| 18 | O7_route18 | T1 | (-5, -630, 1511.5) | 90° | Fluchtroute, Knick 90° |
| 19 | O7_route19 | T1 | (-175, -630, 1511.5) | 90° | Fluchtroute, Knick 90° |
| 20 | O7_route20 | T1 | (-175, -429.1, 1105) | 0° | Fluchtroute, Knick 0° |
| 21 | O7_route21 | U6b | (-175, -420, 990) | 84° | Fluchtroute, Knick 84° |
| 22 | O7_route22 | U5a | (-325, -420, 975) | 84° | Fluchtroute, Knick 84° |
| 23 | O7_route23 | U5a | (-325, -420, 60) | 90° | Fluchtroute, Knick 90° |
| 24 | O7_route24 | A3 | (-150, -420, 60) | 37° | Fluchtroute, Knick 37° |
| 25 | O7_route25 | A3 | (60, -420, -100) | 53° | Fluchtroute, Knick 53° |
| 26 | O7_route26 | A3 | (60, -420, -250) | 0° | Fluchtroute, Knick 0° |
| 27 | O7_route27 | A3 | (60, -420, -370) | 0° | Fluchtroute, Knick 0° |
| 28 | O7_route28 | U3b | (60, -420, -502) | 90° | Fluchtroute, Knick 90° |
| 29 | O7_route29 | U3b | (430, -420, -502) | 90° | Fluchtroute, Knick 90° |
| 30 | O7_route30 | S1 | (430, -420, -632) | 0° | Fluchtroute, Knick 0° |
| 31 | O7_route31 | S1 | (430, -170, -1235.5) | 90° | Fluchtroute, Knick 90° |
| 32 | O7_route32 | S1 | (260, -170, -1235.5) | 90° | Fluchtroute, Knick 90° |
| 33 | O7_route33 (= S1_exit) | S1 | (260, 81, -650) | 0° | Ziel: oberer Treppenabsatz S1 an der Stock-Tür (Ausgang) |

Wachposten an der Route (≤ 250 BG, gleiche Ebene, 37): A3_guard4, A3_mg1, A3_mg2, A4_guard1, A4_guard3, D1_guard1, D1_guard3, D1_mg1, D1_mg2, G1_guard4, G1_mg2, G1_patrol1, K6_guard2, K6_mg1, U3b_guard2, U3b_guard3, U5a_guard2, U5a_guard3, U5a_guard4, U5b_guard1, U6a_guard4, U6b_guard1, V2_guard1, V2_guard2, Y1a_guard2, Y1a_guard4, Y1a_mg1, Y1a_mg2, Y1b_A09, Y1b_guard1, Y1b_guard2, Y1b_guard3, Z1_guard1, Z1_guard2, Z1_guard3, Z1_guard4, Z2_guard1.

### LD9: Umzingelungs-Ring entlang der Route (offline)

Je Route-Pad 4 Ringpunkte in 140 cm (75,5 BG) Abstand, 24 BG Bodenfreiheit, freie Sicht auf den Pad (Rotation 0°/45° probiert). **11 von 33** Route-Pads haben alle 4 Ringpunkte; die übrigen liegen in Gängen/Treppen (zu schmal für einen Ring) – dort nur die 3 Hinterhalt-Abschnitte benutzen.

| Pad | Raum | Ringpunkte frei | Rotation |
|---|---|---|---|
| O7_route01 | Z1 | 2/4 | 0° |
| O7_route02 | Z1 | 4/4 | 0° |
| O7_route03 | Y1a | 4/4 | 0° |
| O7_route04 | Y1a | 4/4 | 30° |
| O7_route05 | Y1a | 3/4 | 0° |
| O7_route06 | Y1b | 3/4 | 30° |
| O7_route07 | Y1b | 4/4 | 0° |
| O7_route08 | T3 | 1/4 | 0° |
| O7_route09 | T3 | 2/4 | 0° |
| O7_route10 | T3 | 2/4 | 0° |
| O7_route11 | T3 | 1/4 | 0° |
| O7_route12 | G1 | 4/4 | 0° |
| O7_route13 | G1 | 4/4 | 0° |
| O7_route14 | G1 | 4/4 | 0° |
| O7_route15 | V2 | 3/4 | 0° |
| O7_route16 | V2 | 3/4 | 0° |
| O7_route17 | T1 | 1/4 | 0° |
| O7_route18 | T1 | 2/4 | 0° |
| O7_route19 | T1 | 2/4 | 0° |
| O7_route20 | T1 | 1/4 | 0° |
| O7_route21 | U6b | 3/4 | 0° |
| O7_route22 | U5a | 2/4 | 0° |
| O7_route23 | U5a | 3/4 | 0° |
| O7_route24 | A3 | 4/4 | 0° |
| O7_route25 | A3 | 4/4 | 0° |
| O7_route26 | A3 | 4/4 | 0° |
| O7_route27 | A3 | 4/4 | 0° |
| O7_route28 | U3b | 3/4 | 0° |
| O7_route29 | U3b | 2/4 | 0° |
| O7_route30 | S1 | 2/4 | 0° |
| O7_route31 | S1 | 2/4 | 0° |
| O7_route32 | S1 | 2/4 | 0° |
| O7_route33 | S1 | 1/4 | 0° |

## Hinterhalt-Abschnitte (3) – SURRENDER_KNEEL (Anim-ID 48)

Je Abschnitt: Kniepunkt (= Umzingelungspunkt), Brems-Ansatzpunkt 140 cm (75,5 BG) davor in Laufrichtung, die gerade Strecke davor ist eben und frei (Walker mit Sprint-Radius, Höhenunterschied < 1 BG), 4 Wachen-Pads im Kreis 2–3 m (108–162 BG) mit freier Sicht (Kopfhöhe → Kniehöhe 100 cm) auf den Kniepunkt, eine ebene Fläche für eine Timed Mine (Radius 30 BG) und ein Rettungs-Sichtpunkt hinter einem Schachtgitter. Sicht vom Sichtpunkt (Augenhöhe 80 BG über dem Schachtboden, 12 BG hinter dem Gitter) in **Kopf- (92 BG) und Brusthöhe (70 BG)** auf alle 4 Pads und den Gefangenen, Kniepunkt zusätzlich in **Kniehöhe 100 cm (53,9 BG)**, alles ≤ 15 m (809 BG). 3D-LOS über Raum- und Öffnungsboxen, Einbauten blockieren.

**Bond vom Pad aus unsichtbar:** jede Sichtlinie Pad → Sichtpunkt läuft durch genau das eine Gitter zwischen Schacht und Raum (setupgen prüft: keine zweite Öffnung zwischen den beiden Räumen). Die Engine-Sicht der Wachen (`chraction.c` `chrCanSeeBond`: `stanTestLineUnobstructed` mit `CDTYPE_OBJS`) wird vom intakten Gitter-Prop blockiert; zusätzlich ist der Schacht dunkel (Helligkeit unten). Wird das Gitter zerschossen, ist Bond sichtbar.

### amb1 – Wachhalle vor dem Zellentrakt (E-3) (Y1a Deep Gallery West)

| Pad | Position BG | Getter-Name | Prüfung |
|---|---|---|---|
| Kniepunkt | (-1125, -1260, -280) | `O7_amb1_kneel` | Sicht vom Sichtpunkt: Knie ja / Brust ja / Kopf ja |
| Brems-Ansatz | (-1125, -1260, -204.5) | `O7_amb1_brake` | 75,5 BG vor dem Kniepunkt, gerade Anlaufstrecke 1045 BG (19.4 m), Höhenunterschied 0.0 BG |
| Wache | (-1033.1, -1260, -188.1) | `O7_amb1_guard1` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (-1216.9, -1260, -188.1) | `O7_amb1_guard2` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (-1209.9, -1260, -364.9) | `O7_amb1_guard3` | Radius 120 BG (2.2 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (-1040.1, -1260, -364.9) | `O7_amb1_guard4` | Radius 120 BG (2.2 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Timed Mine | (-1055, -1260, -280) | `O7_amb1_mine` | ebene Fläche Radius 30 BG |
| Rettungs-Sichtpunkt | (-1180, -1095, -478) | `O7_amb1_view` | hinter Gitter O7_amb1_grate, max. Abstand 364 BG (6.8 m), Helligkeit 0.03 |

Posten im Raum: Y1a_guard1, Y1a_guard2, Y1a_guard3, Y1a_guard4, Y1a_mg1, Y1a_mg2.

### amb2 – Kraftwerkshalle zwischen den Generatoren (E-2) (G1 Generator Hall)

| Pad | Position BG | Getter-Name | Prüfung |
|---|---|---|---|
| Kniepunkt | (375, -840, 700) | `O7_amb2_kneel` | Sicht vom Sichtpunkt: Knie ja / Brust ja / Kopf ja |
| Brems-Ansatz | (375, -840, 624.5) | `O7_amb2_brake` | 75,5 BG vor dem Kniepunkt, gerade Anlaufstrecke 800 BG (14.8 m), Höhenunterschied 0.0 BG |
| Wache | (466.9, -840, 791.9) | `O7_amb2_guard1` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (283.1, -840, 791.9) | `O7_amb2_guard2` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (283.1, -840, 608.1) | `O7_amb2_guard3` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (466.9, -840, 608.1) | `O7_amb2_guard4` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Timed Mine | (445, -840, 700) | `O7_amb2_mine` | ebene Fläche Radius 30 BG |
| Rettungs-Sichtpunkt | (-49, -453, 780) | `O7_amb2_view` | hinter Gitter O7_amb2_grate, max. Abstand 667 BG (12.4 m), Helligkeit 0.04 |

Posten im Raum: G1_guard1, G1_guard2, G1_guard3, G1_guard4, G1_mg1, G1_mg2, G1_mg3, G1_patrol1, G1_patrol2, G1_west1, G1_west2.

### amb3 – Ladezone der Lagerhalle (E-1) (A3 Storage Hall)

| Pad | Position BG | Getter-Name | Prüfung |
|---|---|---|---|
| Kniepunkt | (60, -420, -250) | `O7_amb3_kneel` | Sicht vom Sichtpunkt: Knie ja / Brust ja / Kopf ja |
| Brems-Ansatz | (60, -420, -174.5) | `O7_amb3_brake` | 75,5 BG vor dem Kniepunkt, gerade Anlaufstrecke 150 BG (2.8 m), Höhenunterschied 0.0 BG |
| Wache | (151.9, -420, -158.1) | `O7_amb3_guard1` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (-31.9, -420, -158.1) | `O7_amb3_guard2` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (-31.9, -420, -341.9) | `O7_amb3_guard3` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Wache | (151.9, -420, -341.9) | `O7_amb3_guard4` | Radius 130 BG (2.4 m), Blick auf den Kniepunkt; vom Sichtpunkt Kopf ja / Brust ja |
| Timed Mine | (130, -420, -250) | `O7_amb3_mine` | ebene Fläche Radius 30 BG |
| Rettungs-Sichtpunkt | (-219, -153, -307.5) | `O7_amb3_view` | hinter Gitter O7_amb3_grate, max. Abstand 481 BG (8.9 m), Helligkeit 0.03 |

Posten im Raum: A3_guard1, A3_guard2, A3_guard3, A3_guard4, A3_mg1, A3_mg2.

## Z1-Alarmtrupp (LD6) – Alarm vor dem Öffnen der Zelle

Vier Posten-Pads vor der Gefangenenzelle (Zelle 3 West, Z1), erreichbar über Y1a (Tür T69 Y1a/Z1). Blickrichtung auf den Zugangsgang bzw. die Zelle und das nächste Gitter. Deckungspunkt `Z1_cover1` (hinter der Kiste an der Gangkreuzung, erreichbar über Y1a) hat 3D-LOS in Kopf- und Brusthöhe auf alle vier – ein einzelnes Gitter sieht nicht alle vier.

| Pad | Stufe ab | Position BG | Blick | Hinweis | LOS vom Deckungspunkt (Kopf/Brust) | Abstand |
|---|---|---|---|---|---|---|
| `Z1_alarm1` | Secret Agent | (-1160, -1260, 715) | (-0.8, 0, 0.6) | Z1-Alarmtrupp ab SA: vor der Zellentür (Zelle 3 West), Blick auf die Zelle | ja/ja | 617 BG |
| `Z1_alarm2` | Secret Agent | (-1160, -1260, 38) | (0.2, 0, -1) | Z1-Alarmtrupp ab SA: in der Tür T67 (Y1a/Z1, Z1-Seite), Blick nach Y1a | ja/ja | 114 BG |
| `Z1_alarm3` | 00 Agent | (-1360, -1260, 75) | (1, 0, 0) | Z1-Alarmtrupp ab 00: an der Tür T73 (Z3/Z1, West), Blick den Gang nach Osten | ja/ja | 294 BG |
| `Z1_alarm4` | 007 | (-1097.2, -1260, 876.2) | (-0, 0, -1) | Z1-Alarmtrupp ab 007: nahe der Tür T72 (Z1/Z2, Nord), Blick den Zellengang hinunter | ja/ja | 772 BG |
| `Z1_cover1` | – | (-1068, -1260, 105) | (-0.1, 0, 1) | Deckungspunkt hinter der Kiste an der Gangkreuzung (erreichbar über Y1a, Tür T67): LOS auf Z1_alarm1–4 | – | – |

**Gefangener:** `Z1_objective1` liegt jetzt in **Zelle 3 West** ((-1290, -1260, 795)) – das ist die Zelle mit dem Schachtgitter X3/Z1; der NPC-Plan v2 nennt noch (-1125, 470). Bitte den NPC-Bot informieren.

## Spawn-Pads (LD7)

| Pad | Raum | Position BG | Blick | Hinweis |
|---|---|---|---|---|
| `T4_spawn` | T4 Deep West Stairwell | (-1641.5, -1260, -272.3) | (0.3, 0, 1) | LD7: Spawn außer Sicht am unteren Ende von T4 (Ausgang T66 T4/Y1a) |
| `T3_spawn` | T3 Deep East Stairwell | (545, -1260, -182) | (0, 0, 1) | LD7: Spawn außer Sicht am unteren Ende von T3 (Ausgang T64 T3/Y1b) |

Keine Kamera in den Treppenhäusern ⇒ Spawn außer Sicht (setupgen prüft).

## NPC-Tabellen: Wachposten, Scharfschützen, MG-Stellungen (Vorschlag, Logik beim NPC-Bot)

Alle Pads benannt, mit Raum und Blickrichtung (`look`), Getter `portBunker3PadByName(name)`, Daten in `bunker3_names.json` (Feld `look`). Wie alle Bunker-3-Änderungen auf **allen** Schwierigkeitsgraden vorhanden; welche Pads besetzt werden, entscheidet der NPC-Bot je Stufe.

* Figuren laut Plan: Agent 20, Secret Agent 34, 00 Agent 48, 007 69. Posten-Pads gesamt: **251** (dazu 4 Alarmtrupp-, 12 Hinterhalt-, 2 Spawn-Pads) ⇒ auch auf 007 freie Auswahl.
* `{Raum}_guardN`: Raumposten (Ecken, Türseiten, Mitte), 30 BG Bodenfreiheit, ≥ 30 BG auseinander, nie auf einem Ziel-Pad, Blick in den Raum.
* `{Raum}_sniper1`: längste freie Sichtachse des Raums (Abstand in der Notiz); `O2_gallery` erhöht (+501 BG), `B1_sniper` kniend.
* `{Raum}_mgN`: MG-Stellung an Engstellen (vor Türen), Deckung hinter Einbauten; 3 gebaute MG-Nester (2 Kisten, 56 BG hoch): G1, B1, L1.
* Geometrie-Props: Pads sind **keine** Props. Bunker 3 hängt 185 Props an (130 Türflügel + 3 versteckte Wände + 18 Kameras + 10 Alarme + 24 Gitter) – Rest von MAX_PROPS 600 bleibt für Figuren/Waffen.

| Raum | Wachposten | Scharfschütze | MG | Waypoint-Posten / Patrouille |
|---|---|---|---|---|
| W1 West Guard Post | W1_guard1, W1_guard2 | – | – | W1_post1, W1_post2, W1_talk1, W1_talk2, W1_round1, W1_round2, W1_round3, W1_round4 |
| W2 West Corridor | W2_guard1, W2_guard2 | – | – | – |
| W3 West Washroom | W3_guard1, W3_guard2, W3_guard3 | – | – | – |
| W4 West Fan Room | W4_guard1, W4_guard2, W4_guard3 | – | – | – |
| O1 East Corridor | O1_guard1, O1_guard2 | – | – | O1_patrol1 |
| O2 East Ventilation Hall | O2_guard1, O2_guard2, O2_guard3, O2_guard4 | – | O2_mg1 | O2_post1, O2_gallery |
| O4 East Washroom | O4_guard1, O4_guard2, O4_guard3 | – | – | – |
| U1 West Gallery | U1_guard1, U1_guard2, U1_guard3, U1_guard4 | – | – | – |
| U2 North Gallery | U2_guard1, U2_guard2, U2_guard3, U2_guard4 | – | – | – |
| U3a South Gallery West | U3a_guard1, U3a_guard2, U3a_guard3 | – | – | – |
| U3b South Gallery East | U3b_guard1, U3b_guard2, U3b_guard3 | – | – | – |
| U5a Central Gallery South | U5a_guard1, U5a_guard2, U5a_guard3, U5a_guard4 | – | – | – |
| U5b Central Gallery North | U5b_guard1, U5b_guard2, U5b_guard3 | – | – | – |
| U6a Cross Gallery West | U6a_guard1, U6a_guard2, U6a_guard3, U6a_guard4 | – | – | – |
| U6b Cross Gallery East | U6b_guard1, U6b_guard2, U6b_guard3, U6b_guard4 | – | – | – |
| K1 Barracks | K1_guard1, K1_guard2, K1_guard3 | – | – | K1_sleeper1, K1_sleeper2, K1_sleeper3 |
| K2 Quarters Washroom | K2_guard1, K2_guard2, K2_guard3 | – | – | – |
| K3 Showers | K3_guard1, K3_guard2, K3_guard3 | – | – | – |
| K4 Locker Room | K4_guard1, K4_guard2, K4_guard3 | – | – | – |
| K5 Infirmary | K5_guard1, K5_guard2 | – | – | – |
| K6 Store Room | K6_guard1, K6_guard2, K6_guard3, K6_guard4 | – | K6_mg1, K6_mg2 | K6_west |
| M1 Mess Hall | M1_guard1, M1_guard2, M1_guard3 | – | M1_mg1, M1_mg2 | M1_post1, M1_post2 |
| M2 Kitchen | M2_guard1, M2_guard2, M2_guard3 | – | – | – |
| M3 Cold Store | M3_guard1, M3_guard2, M3_guard3 | – | – | – |
| M6 Day Room | M6_guard1, M6_guard2, M6_guard3, M6_guard4 | – | – | – |
| M7 Supply Radio Room | M7_guard1, M7_guard2, M7_guard3 | – | – | M7_post1, M7_A06 |
| L1 Ventilation Plant | L1_guard1, L1_guard2, L1_guard3, L1_guard4 | – | L1_mg1, L1_mg2 | L1_post1 |
| L2 Filter Chamber | L2_guard1, L2_guard2, L2_guard3 | – | – | – |
| L3 Fan Control Room | L3_guard1, L3_guard2, L3_guard3 | – | L3_mg1, L3_mg2 | L3_post1 |
| L5 Spares Store | L5_guard1, L5_guard2, L5_guard3, L5_guard4 | – | L5_mg1, L5_mg2 | – |
| A1 Armoury | A1_guard1, A1_guard2, A1_guard3 | – | A1_mg1, A1_mg2 | A1_post1, A1_post2, A1_A05 |
| A2 Ammo Store | A2_guard1, A2_guard2, A2_guard3 | – | – | – |
| A3 Storage Hall | A3_guard1, A3_guard2, A3_guard3, A3_guard4 | – | A3_mg1, A3_mg2 | – |
| V1 Technical Gallery | V1_guard1, V1_guard2, V1_guard3, V1_guard4 | – | – | – |
| V2 Power Gallery | V2_guard1, V2_guard2, V2_guard3 | – | – | – |
| G1 Generator Hall | G1_guard1, G1_guard2, G1_guard3, G1_guard4 | – | G1_mg1, G1_mg2, G1_mg3 | G1_patrol1, G1_patrol2, G1_west1, G1_west2 |
| G2 Switch Room | G2_guard1, G2_guard2, G2_guard3 | – | G2_mg1, G2_mg2 | G2_post1, G2_A07 |
| G3 Transformer Room | G3_guard1, G3_guard2, G3_guard3 | – | – | – |
| G4 East Cable Shaft | G4_guard1, G4_guard2, G4_guard3 | – | – | – |
| G5 Computer Room | G5_guard1, G5_guard2, G5_guard3, G5_guard4 | – | G5_mg1, G5_mg2 | G5_post1, G5_A10 |
| G6 Telecoms Centre | G6_guard1, G6_guard2, G6_guard3, G6_guard4 | – | – | – |
| G9 Workshop | G9_guard1, G9_guard2, G9_guard3 | – | – | – |
| G10 West Cable Gallery | G10_guard1, G10_guard2, G10_guard3 | – | – | – |
| G7 Pump House | G7_guard1, G7_guard2, G7_guard3 | – | – | – |
| G8 Maintenance Maze | G8_guard1, G8_guard2 | – | – | G8a_patrol1, G8a_patrol2, G8b_ambush1 |
| Y1a Deep Gallery West | Y1a_guard1, Y1a_guard2, Y1a_guard3, Y1a_guard4 | – | Y1a_mg1, Y1a_mg2 | – |
| Y1b Deep Gallery East | Y1b_guard1, Y1b_guard2, Y1b_guard3 | – | – | Y1b_A09 |
| Z1 Cell Block | Z1_guard1, Z1_guard2, Z1_guard3, Z1_guard4 | – | – | – |
| Z2 Interrogation Room | Z2_guard1, Z2_guard2, Z2_guard3 | – | – | – |
| Z3 Cell Guard Room | Z3_guard1, Z3_guard2, Z3_guard3 | – | Z3_mg1, Z3_mg2 | Z3_post1, Z3_post2, Z3_A02 |
| A4 Archive | A4_guard1, A4_guard2, A4_guard3, A4_guard4 | – | – | – |
| D1 Decontamination | D1_guard1, D1_guard2, D1_guard3 | – | D1_mg1, D1_mg2 | D1_east |
| B1 Command Bunker | B1_guard1, B1_guard2, B1_guard3, B1_guard4 | – | B1_mg1 | B1_post1, B1_post2, B1_officer1 |
| Y2 Emergency Tunnel | Y2_guard1, Y2_guard2, Y2_guard3 | – | – | – |
| S0 Exit Lock | S0_guard1, S0_guard2 | – | – | – |
| S3K Snow Basin (Surface 3) | – | – | – | S3_smoker |

### Scharfschützen-Posten

| Pad | Raum | Position BG | Blick | erhöht | Sichtachse | Hinweis |
|---|---|---|---|---|---|---|

### MG-Stellungen

| Pad | Raum | Position BG | Blick | Engstelle | Deckung | Nest gebaut |
|---|---|---|---|---|---|---|
| `L1_mg1` | L1 | (1055, -420, 1570) | (-0, 0, -1) | T41 (270 BG) | ja | ja |
| `G1_mg1` | G1 | (636.8, -840, 133.6) | (-0.7, 0, -0.7) | T63 (386 BG) | ja | ja |
| `B1_mg1` | B1 | (710.8, -1260, 623) | (-0.7, 0, -0.8) | T75 (361 BG) | ja | ja |
| `G1_mg2` | G1 | (-63.8, -840, 785.3) | (0.8, 0, 0.6) | T51 (200 BG) | nein | nein |
| `G1_mg3` | G1 | (636.2, -840, 785.3) | (0.8, 0, 0.6) | T52 (200 BG) | nein | nein |
| `A3_mg1` | A3 | (-135.3, -420, -103.8) | (-0.6, 0, 0.8) | T22 (200 BG) | nein | nein |
| `A3_mg2` | A3 | (223.8, -420, -312.3) | (-0.8, 0, -0.6) | T20 (200 BG) | nein | nein |
| `O2_mg1` | O2 | (1514.7, -420, 811.2) | (-0.6, 0, 0.8) | T25 (200 BG) | nein | nein |
| `Y1a_mg1` | Y1a | (-697, -1260, -40.3) | (1, 0, -0.2) | P12 (200 BG) | nein | nein |
| `Y1a_mg2` | Y1a | (-1288.8, -1260, -114.7) | (0.8, 0, 0.6) | T67 (200 BG) | nein | nein |
| `G5_mg1` | G5 | (-1003.8, -840, 2185.3) | (0.8, 0, 0.6) | T57 (200 BG) | nein | nein |
| `G5_mg2` | G5 | (-649.4, -840, 1840.7) | (0.8, 0, 0.6) | T58 (191 BG) | ja | nein |
| `L1_mg2` | L1 | (713.8, -420, 1414.7) | (-0.8, 0, -0.6) | T40 (200 BG) | nein | nein |
| `A1_mg1` | A1 | (286.2, -420, 785.3) | (0.8, 0, 0.6) | T43 (200 BG) | nein | nein |
| `A1_mg2` | A1 | (558.4, -420, 631.9) | (-0.8, 0, -0.6) | T45 (238 BG) | ja | nein |
| `M1_mg1` | M1 | (-1820.7, -420, 1298.1) | (-0.6, 0, 0.8) | T16 (201 BG) | nein | nein |
| `M1_mg2` | M1 | (-1341.6, -420, 1181.9) | (-0.8, 0, -0.6) | T24 (238 BG) | nein | nein |
| `K6_mg1` | K6 | (-514.7, -420, -26.2) | (0.6, 0, -0.8) | T34 (200 BG) | nein | nein |
| `K6_mg2` | K6 | (-1276.2, -420, -312.3) | (-0.8, 0, -0.6) | T19 (200 BG) | nein | nein |
| `G2_mg1` | G2 | (1235, -840, 560) | (-1, 0, 0) | T54 (235 BG) | ja | nein |
| `G2_mg2` | G2 | (1328.6, -840, 453.2) | (-0.6, 0, -0.8) | T56 (200 BG) | nein | nein |
| `L3_mg1` | L3 | (1214.7, -420, 1247) | (-0.2, 0, -1) | T27 (200 BG) | nein | nein |
| `L3_mg2` | L3 | (886.2, -420, 1185.3) | (0.8, 0, 0.6) | T41 (200 BG) | nein | nein |
| `Z3_mg1` | Z3 | (-1515.5, -1260, 181.3) | (-0.4, 0, -0.9) | T68 (200 BG) | nein | nein |
| `Z3_mg2` | Z3 | (-1564.7, -1260, 238.8) | (0.6, 0, -0.8) | T73 (200 BG) | nein | nein |
| `D1_mg1` | D1 | (606, -1260, 159.1) | (-0.6, 0, -0.8) | T71 (174 BG) | ja | nein |
| `D1_mg2` | D1 | (542.8, -1260, 160) | (0.8, 0, 0.6) | T74 (140 BG) | ja | nein |
| `L5_mg1` | L5 | (185.3, -420, 2023.8) | (0.6, 0, -0.8) | T42 (200 BG) | nein | nein |
| `L5_mg2` | L5 | (-93, -420, 1640.7) | (-0.8, 0, 0.6) | T23 (197 BG) | nein | nein |

## Sitzliste (Sitz-Pads für den Animation Bot)

Pad auf der Sitzfläche, Blick weg von der (gedachten) Lehne: am Tisch zum Tisch, sonst zur freien Fläche. Soll-Sitzhöhe 45 cm ±5; Abweichungen > 5 cm sind markiert (Bettkanten/Kojen – dort sitzt man auf der Liegefläche). 32-cm-Prüfung: 17,3 BG begehbarer Boden geradeaus ab Sitzvorderkante (setupgen-Walker mit 8 BG Seitenabstand, Harness: echter Walker für alle nicht markierten). Getter `portBunker3PadByName(name)` / `portBunker3SitPad(i)`.

| Name | Raum | Typ | Pad BG | Sitzhöhe | Abweichung | Blick | 32 cm frei | Markiert |
|---|---|---|---|---|---|---|---|---|
| `W1_seat1` | W1 | Hocker am Tisch | (-1700, 117, 662) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `W1_seat2` | W1 | Hocker am Tisch | (-1700, 117, 778) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `K1_seat1` | K1 | Etagenbett unten (Bettkante) | (-1853, -388, 833) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat2` | K1 | Etagenbett unten (Bettkante) | (-1683, -388, 833) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat3` | K1 | Etagenbett unten (Bettkante) | (-1513, -388, 833) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat4` | K1 | Etagenbett unten (Bettkante) | (-1343, -388, 833) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat5` | K1 | Etagenbett unten (Bettkante) | (-1653, -388, 467) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat6` | K1 | Etagenbett unten (Bettkante) | (-1483, -388, 467) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K1_seat7` | K1 | Etagenbett unten (Bettkante) | (-1313, -388, 467) | 32 BG = 59.3 cm | +14.3 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K4_seat1` | K4 | Bank | (-1530, -396, 250) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `K4_seat2` | K4 | Bank | (-1470, -396, 250) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `K5_seat1` | K5 | Krankenbett (Kante) | (-739, -380, 165) | 40 BG = 74.2 cm | +29.2 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `K5_seat2` | K5 | Krankenbett (Kante) | (-599, -380, 165) | 40 BG = 74.2 cm | +29.2 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `M1_seat1` | M1 | Bank am Messetisch | (-1730, -396, 1156) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat2` | M1 | Bank am Messetisch | (-1623.3, -396, 1156) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat3` | M1 | Bank am Messetisch | (-1516.7, -396, 1156) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat4` | M1 | Bank am Messetisch | (-1410, -396, 1156) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat5` | M1 | Bank am Messetisch | (-1730, -396, 1264) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat6` | M1 | Bank am Messetisch | (-1623.3, -396, 1264) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat7` | M1 | Bank am Messetisch | (-1516.7, -396, 1264) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat8` | M1 | Bank am Messetisch | (-1410, -396, 1264) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat9` | M1 | Bank am Messetisch | (-1730, -396, 1346) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat10` | M1 | Bank am Messetisch | (-1623.3, -396, 1346) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat11` | M1 | Bank am Messetisch | (-1516.7, -396, 1346) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat12` | M1 | Bank am Messetisch | (-1410, -396, 1346) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat13` | M1 | Bank am Messetisch | (-1730, -396, 1454) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat14` | M1 | Bank am Messetisch | (-1623.3, -396, 1454) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat15` | M1 | Bank am Messetisch | (-1516.7, -396, 1454) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat16` | M1 | Bank am Messetisch | (-1410, -396, 1454) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat17` | M1 | Bank am Messetisch | (-1730, -396, 1536) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat18` | M1 | Bank am Messetisch | (-1623.3, -396, 1536) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat19` | M1 | Bank am Messetisch | (-1516.7, -396, 1536) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat20` | M1 | Bank am Messetisch | (-1410, -396, 1536) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `M1_seat21` | M1 | Bank am Messetisch | (-1730, -396, 1644) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat22` | M1 | Bank am Messetisch | (-1623.3, -396, 1644) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat23` | M1 | Bank am Messetisch | (-1516.7, -396, 1644) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M1_seat24` | M1 | Bank am Messetisch | (-1410, -396, 1644) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |
| `M6_seat1` | M6 | Bank | (-1800, -396, 2070) | 24 BG = 44.5 cm | -0.5 cm | (1, 0, 0) | ja |  |
| `M6_seat2` | M6 | Bank | (-1800, -396, 2130) | 24 BG = 44.5 cm | -0.5 cm | (1, 0, 0) | ja |  |
| `Z1_seat1` | Z1 | Zellenpritsche (Kante) | (-1399, -1220, 273) | 40 BG = 74.2 cm | +29.2 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `Z1_seat2` | Z1 | Zellenpritsche (Kante) | (-1399, -1220, 503) | 40 BG = 74.2 cm | +29.2 cm | (1, 0, 0) | ja | **±5 cm überschritten** |
| `Z1_seat3` | Z1 | Zellenpritsche (Kante) | (-1340, -1220, 711) | 40 BG = 74.2 cm | +29.2 cm | (0, 0, 1) | ja | **±5 cm überschritten** |
| `Z1_seat4` | Z1 | Zellenpritsche (Kante) | (-851, -1220, 273) | 40 BG = 74.2 cm | +29.2 cm | (-1, 0, 0) | ja | **±5 cm überschritten** |
| `Z1_seat5` | Z1 | Zellenpritsche (Kante) | (-851, -1220, 503) | 40 BG = 74.2 cm | +29.2 cm | (-1, 0, 0) | ja | **±5 cm überschritten** |
| `Z1_seat6` | Z1 | Zellenpritsche (Kante) | (-851, -1220, 733) | 40 BG = 74.2 cm | +29.2 cm | (-1, 0, 0) | ja | **±5 cm überschritten** |
| `Z2_seat1` | Z2 | Hocker am Tisch | (-1125, -1236, 1022) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, 1) | ja |  |
| `Z2_seat2` | Z2 | Hocker am Tisch | (-1125, -1236, 1138) | 24 BG = 44.5 cm | -0.5 cm | (0, 0, -1) | ja |  |

G2 Schaltwarte, G5 Rechenzentrum, G6 Fernmeldezentrale: **keine Sitzmöbel** in der Geometrie (G2/G6: Konsolen + Pult `desk` 50 BG hoch ohne Hocker, G5: Serverreihen) ⇒ dort keine Sitz-Pads. Pads ohne Möbel würden in der Luft sitzen; für Sitzende dort müsste erst ein Hocker (Geometrie, kein Prop) an das Pult.

47 Sitze, 15 markiert, alle 32-cm-Prüfungen bestanden: ja.

## Kojenliste (Liegen in der Koje, Animation Bot)

Pad auf der Liegefläche (Mitte), Kopfrichtung = `head`, Aufstehfläche neben der Koje (Walker: 24 BG frei, setupgen; Harness: Boden dort). Getter `portBunker3PadByName("{Raum}_bunkN")` / `portBunker3SitPad(B3_NSEATS + i)`.

| Name | Raum | Typ | Pad BG | Liegefläche | Kopfrichtung | Aufstehen (Seite, Punkt BG) | Walker |
|---|---|---|---|---|---|---|---|
| `K1_bunk1` | K1 | Etagenbett unten | (-1869, -388, 833) | 32 BG = 59.3 cm | (0, 0, 1) | +x (-1817, -420, 833) | ok |
| `K1_bunk2` | K1 | Etagenbett oben | (-1869, -328, 833) | 92 BG = 170.6 cm | (0, 0, 1) | +x (-1817, -420, 833) | ok |
| `K1_bunk3` | K1 | Etagenbett unten | (-1699, -388, 833) | 32 BG = 59.3 cm | (0, 0, 1) | +x (-1647, -420, 833) | ok |
| `K1_bunk4` | K1 | Etagenbett oben | (-1699, -328, 833) | 92 BG = 170.6 cm | (0, 0, 1) | +x (-1647, -420, 833) | ok |
| `K1_bunk5` | K1 | Etagenbett unten | (-1529, -388, 833) | 32 BG = 59.3 cm | (0, 0, 1) | +x (-1477, -420, 833) | ok |
| `K1_bunk6` | K1 | Etagenbett oben | (-1529, -328, 833) | 92 BG = 170.6 cm | (0, 0, 1) | +x (-1477, -420, 833) | ok |
| `K1_bunk7` | K1 | Etagenbett unten | (-1359, -388, 833) | 32 BG = 59.3 cm | (0, 0, 1) | +x (-1307, -420, 833) | ok |
| `K1_bunk8` | K1 | Etagenbett oben | (-1359, -328, 833) | 92 BG = 170.6 cm | (0, 0, 1) | +x (-1307, -420, 833) | ok |
| `K1_bunk9` | K1 | Etagenbett unten | (-1669, -388, 467) | 32 BG = 59.3 cm | (0, 0, -1) | +x (-1617, -420, 467) | ok |
| `K1_bunk10` | K1 | Etagenbett oben | (-1669, -328, 467) | 92 BG = 170.6 cm | (0, 0, -1) | +x (-1617, -420, 467) | ok |
| `K1_bunk11` | K1 | Etagenbett unten | (-1499, -388, 467) | 32 BG = 59.3 cm | (0, 0, -1) | +x (-1447, -420, 467) | ok |
| `K1_bunk12` | K1 | Etagenbett oben | (-1499, -328, 467) | 92 BG = 170.6 cm | (0, 0, -1) | +x (-1447, -420, 467) | ok |
| `K1_bunk13` | K1 | Etagenbett unten | (-1329, -388, 467) | 32 BG = 59.3 cm | (0, 0, -1) | +x (-1277, -420, 467) | ok |
| `K1_bunk14` | K1 | Etagenbett oben | (-1329, -328, 467) | 92 BG = 170.6 cm | (0, 0, -1) | +x (-1277, -420, 467) | ok |
| `K5_bunk1` | K5 | Krankenbett | (-757, -380, 165) | 40 BG = 74.2 cm | (0, 0, -1) | +x (-703, -420, 165) | ok |
| `K5_bunk2` | K5 | Krankenbett | (-617, -380, 165) | 40 BG = 74.2 cm | (0, 0, -1) | -x (-671, -420, 165) | ok |
| `Z1_bunk1` | Z1 | Zellenpritsche | (-1414, -1220, 273) | 40 BG = 74.2 cm | (0, 0, -1) | +x (-1363, -1260, 273) | ok |
| `Z1_bunk2` | Z1 | Zellenpritsche | (-1414, -1220, 503) | 40 BG = 74.2 cm | (0, 0, -1) | +x (-1363, -1260, 503) | ok |
| `Z1_bunk3` | Z1 | Zellenpritsche | (-1340, -1220, 696) | 40 BG = 74.2 cm | (-1, 0, 0) | +z (-1340, -1260, 747) | ok |
| `Z1_bunk4` | Z1 | Zellenpritsche | (-836, -1220, 273) | 40 BG = 74.2 cm | (0, 0, -1) | -x (-887, -1260, 273) | ok |
| `Z1_bunk5` | Z1 | Zellenpritsche | (-836, -1220, 503) | 40 BG = 74.2 cm | (0, 0, -1) | -x (-887, -1260, 503) | ok |
| `Z1_bunk6` | Z1 | Zellenpritsche | (-836, -1220, 733) | 40 BG = 74.2 cm | (0, 0, -1) | -x (-887, -1260, 733) | ok |

Obere Kojen: Aufstehfläche = Boden neben dem Bett (Absteigen über die Bettkante).

