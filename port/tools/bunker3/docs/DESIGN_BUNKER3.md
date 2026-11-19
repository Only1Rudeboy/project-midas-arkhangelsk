# Bunker 3 – Design (Entwurf offline, NICHT im Spiel)

**Bunker 3 = Bunker 2 komplett + eine Erweiterung, die nur in die Breite, Länge und vor allem
in die Tiefe geht, nie in die Höhe.** Bunker 3 ist ein **eigenes Level** mit eigenem Eintrag im
Mission-Select-Menü (englisch „Bunker 3“); es nutzt die Stage-Dateien von `LEVELID_BUNKER2`, alle Hooks
laufen nur mit `portBunker3Active()` (sonst bleibt Bunker 2 bytegleich Stock, siehe INTEGRATION.md).
Raumnamen im Spiel englisch, hier mit deutschem Namen.

## 1 Konzept

Unter dem bekannten Bunker 2 liegt ein sowjetischer Versorgungs- und Kommandokomplex auf drei
Tiefebenen. Man betritt ihn über drei neue Türen in Stock-Wänden (Westgang 60, Ostwand von
Raum 7, Südwand von Raum 8). Je tiefer, desto technischer, enger und dunkler:
E-1 Versorgung (Quartiere, WCs, Messe, Lüftung, Waffen), E-2 Technik (Kraftwerk, Schaltwarte,
Rechenzentrum, Pumpen, Wartungslabyrinth), E-3 Tiefebene (Zellen, Archiv, Dekontamination,
geheimer Kommandobunker, eingestürzter Notstollen). Look: GoldenEye-1997 – Stock-Bunker-
Texturen und -Zustände, Low-Poly-Möbel aus Quadern, Sockel/Voute/Rahmen exakt wie Raum 60,
kein Kleinkram.

**Größe** (Stan-Fläche, wie der Bodenfinder sie sieht): Stock-Innenräume 4 987 140,
Erweiterung **14 537 963 = 2,92 ×** (Grundriss 17 998 860 = 3,61 ×). Pro Ebene: E0 963 873,
Treppen 979 560, E-1 6 523 766, E-2 4 164 403, E-3 1 906 361.

## 2 Ebenen

| Ebene | Boden-Y | Inhalt |
|---|---|---|
| E0 West | 93 (wie Raum 60) | W1 Wachstube, W2 Westgang, W3 Waschraum/WC, W4 Lüfterraum (Wandlüfter), W5 Treppe ↓ |
| E0 Ost | 81 (wie Raum 7) | O1 Ostgang, O2 Lüftungshalle (Galerie auf 81, Halle bis −420, 2 Großlüfter), O3 Treppe in der Halle, O4 Waschraum |
| E0 Süd | 81 (Raum 8) | S1 Treppe ↓ direkt aus Raum 8 |
| E-1 | −420 | 8 Stollen (Raster), Quartiere K1–K6, Messe M1–M7, Lüftung L1–L5, Waffen A1–A3 |
| E-2 | −840 | V1/V2 Stollen, G1 Kraftwerkshalle (380 hoch), G2–G10, G7 Pumpenhaus, G8a/b Wartungslabyrinth |
| E-3 | −1260 | Y1a/b Tiefstollen, Z1–Z3 Zellentrakt, A4 Archiv, D1 Dekontamination, B1 Kommandobunker, Y2 Notstollen |

Treppen (7): W5, O3, S1 (E0→E-1), T1, T2 (E-1→E-2), T3, T4 (E-2→E-3); U-Treppen mit Podest,
Stufe 19,25 tief, ≈11,7 hoch (Stock-Treppenmaß).

**Nie höher (geprüft, `checks.py` Abschnitt ceiling):** höchster neuer Punkt 251 im Westflügel
(Stock-Decke Raum 60 = 251), Ost/Süd max 239 (Stock-Decke 278). E-1 ≤ −10, E-2 ≤ −430,
E-3 ≤ −850. Kein neuer Vertex in einer Stock-AABB (außer den Türlaibungen), Abstand zum
Außengelände (Raum 68) ≥ 170. Plan- und Schnittbilder: `overview.png`.

## 3 Räume

| ID | Key | Raum (DE) | Name (EN, im Spiel) | Ebene | Fläche (Stan) | Höhe | Tris | Ausstattung |
|---|---|---|---|---|---|---|---|---|
| 70 | W1 | Wachstube West | West Guard Post | E0 | 51640 | 158 | 283 | Tisch, Spinde, Konsole |
| 71 | W2 | Westgang | West Corridor | E0 | 123705 | 158 | 250 | - |
| 72 | W3 | Waschraum West | West Washroom | E0 | 100556 | 158 | 356 | WC-Kabinen, Waschbecken |
| 73 | W4 | Lüfterraum West | West Fan Room | E0 | 81900 | 158 | 226 | Wandlüfter (dreht), Lüftungskanal |
| 74 | W5 | Treppenhaus West | West Stairwell | Treppe | 150220 | 93→-420 | 418 | - |
| 75 | O1 | Ostgang | East Corridor | E0 | 65160 | 158 | 178 | - |
| 76 | O2 | Lüftungshalle Ost | East Ventilation Hall | E0 | 472202 | 659 | 993 | Großlüfter (dreht), Lüftungskanal, Rohre |
| 77 | O4 | Waschraum Ost | East Washroom | E0 | 68710 | 158 | 310 | WC-Kabinen, Urinale, Waschbecken |
| 78 | O3 | Treppenhaus Ost | East Stairwell | Treppe | 150220 | 81→-420 | 418 | - |
| 79 | S1 | Treppenhaus Süd | South Stairwell | Treppe | 150800 | 81→-420 | 426 | - |
| 80 | U1 | Weststollen | West Gallery | E-1 | 279225 | 158 | 459 | - |
| 81 | U2 | Nordstollen | North Gallery | E-1 | 300675 | 158 | 410 | - |
| 82 | U3a | Südstollen West | South Gallery West | E-1 | 245865 | 158 | 359 | - |
| 83 | U3b | Südstollen Ost | South Gallery East | E-1 | 150450 | 158 | 224 | - |
| 84 | U5a | Mittelstollen Süd | Central Gallery South | E-1 | 186690 | 158 | 308 | - |
| 85 | U5b | Mittelstollen Nord | Central Gallery North | E-1 | 151800 | 158 | 234 | - |
| 86 | U6a | Querstollen West | Cross Gallery West | E-1 | 190200 | 158 | 314 | - |
| 87 | U6b | Querstollen Ost | Cross Gallery East | E-1 | 205200 | 158 | 358 | - |
| 88 | K1 | Mannschaftsquartier | Barracks | E-1 | 286234 | 200 | 858 | Etagenbetten, Spinde, Tisch |
| 89 | K2 | Waschraum & WC Unterkunft | Quarters Washroom | E-1 | 213616 | 190 | 580 | WC-Kabinen, Urinale, Waschbecken |
| 90 | K3 | Duschraum | Showers | E-1 | 85005 | 190 | 330 | Duschen |
| 91 | K4 | Spindraum | Locker Room | E-1 | 142602 | 190 | 468 | Spinde, Bank |
| 92 | K5 | Sanitätsraum | Infirmary | E-1 | 91948 | 190 | 288 | Betten, cabinet |
| 93 | K6 | Vorratslager | Store Room | E-1 | 641680 | 220 | 736 | Regal-Labyrinth |
| 94 | M1 | Messe | Mess Hall | E-1 | 329900 | 230 | 746 | Tischreihen, Ausgabetheke |
| 95 | M2 | Küche | Kitchen | E-1 | 173810 | 200 | 362 | Herde+Haube, Ausgabetheke, Tisch |
| 96 | M3 | Kühlraum | Cold Store | E-1 | 74678 | 190 | 254 | Regale, Kisten |
| 97 | M6 | Aufenthaltsraum | Day Room | E-1 | 214760 | 190 | 404 | Tisch, Regale, Bank |
| 98 | M7 | Funkraum Versorgung | Supply Radio Room | E-1 | 91050 | 190 | 196 | Konsolen, Schreibtisch |
| 99 | L1 | Lüftungszentrale | Ventilation Plant | E-1 | 648900 | 320 | 882 | Axiallüfter (dreht), Lüftungskanal, Filterbänke, Rohre |
| 100 | L2 | Filterkammer | Filter Chamber | E-1 | 92475 | 200 | 236 | Filterbänke |
| 101 | L3 | Lüftersteuerung | Fan Control Room | E-1 | 96145 | 200 | 236 | Konsolen |
| 102 | L4 | Abluftkanal | Exhaust Duct | E-1 | 24000 | 130 | 14 | - |
| 103 | L5 | Ersatzteillager | Spares Store | E-1 | 226342 | 200 | 426 | Regale, Kisten |
| 104 | A1 | Waffenkammer | Armoury | E-1 | 160728 | 190 | 402 | Waffenständer, Kisten |
| 105 | A2 | Munitionslager | Ammo Store | E-1 | 118156 | 190 | 318 | Kisten, Waffenständer |
| 106 | A3 | Lagerhalle | Storage Hall | E-1 | 1101632 | 260 | 1300 | Kisten-Labyrinth |
| 107 | T1 | Treppenhaus Mitte | Central Stairwell | Treppe | 132080 | -420→-840 | 350 | - |
| 108 | T2 | Treppenhaus Nord | North Stairwell | Treppe | 132080 | -420→-840 | 350 | - |
| 109 | V1 | Technikstollen | Technical Gallery | E-2 | 439875 | 158 | 574 | - |
| 110 | V2 | Kraftwerksgang | Power Gallery | E-2 | 169650 | 158 | 292 | - |
| 111 | G1 | Kraftwerkshalle | Generator Hall | E-2 | 1104670 | 380 | 1402 | Generator, Rohre, Konsolen, Laufsteg |
| 112 | G2 | Schaltwarte | Switch Room | E-2 | 161200 | 200 | 294 | Konsolen, Schreibtisch |
| 113 | G3 | Trafokammer | Transformer Room | E-2 | 149500 | 240 | 338 | Trafo, Warnschild |
| 114 | G4 | Kabelschacht Ost | East Cable Shaft | E-2 | 130425 | 158 | 280 | Kabeltrassen |
| 115 | G5 | Rechenzentrum | Computer Room | E-2 | 262700 | 200 | 612 | Rechnerreihen |
| 116 | G6 | Fernmeldezentrale | Telecoms Centre | E-2 | 206080 | 200 | 312 | Konsolen, Schreibtisch |
| 117 | G9 | Werkstatt | Workshop | E-2 | 153678 | 200 | 312 | Werkbank, Kisten, Drehbank |
| 118 | G10 | Kabelgang West | West Cable Gallery | E-2 | 96000 | 158 | 182 | Kabeltrassen |
| 119 | G7 | Pumpenhaus | Pump House | E-2 | 196000 | 360 | 428 | Pumpe, Becken+Gitter, Rohre |
| 120 | G8a | Wartungslabyrinth West | Maintenance Maze West | E-2 | 612450 | 158 | 716 | - |
| 121 | G8b | Wartungslabyrinth Ost | Maintenance Maze East | E-2 | 482175 | 158 | 598 | - |
| 122 | T3 | Treppenhaus Tief Ost | Deep East Stairwell | Treppe | 132080 | -840→-1260 | 350 | - |
| 123 | T4 | Treppenhaus Tief West | Deep West Stairwell | Treppe | 132080 | -840→-1260 | 350 | - |
| 124 | Y1a | Tiefstollen West | Deep Gallery West | E-3 | 173400 | 158 | 295 | - |
| 125 | Y1b | Tiefstollen Ost | Deep Gallery East | E-3 | 203625 | 158 | 336 | - |
| 126 | Z1 | Zellentrakt | Cell Block | E-3 | 352812 | 190 | 1376 | Zellenpritschen |
| 127 | Z2 | Verhörraum | Interrogation Room | E-3 | 66952 | 190 | 206 | Tisch, Stühle |
| 128 | Z3 | Wachraum Zellen | Cell Guard Room | E-3 | 80174 | 190 | 255 | Konsolen, Spinde |
| 129 | A4 | Archiv | Archive | E-3 | 361560 | 220 | 806 | Regal-Labyrinth |
| 130 | D1 | Dekontamination | Decontamination | E-3 | 106720 | 190 | 502 | Duschen, Warnmarkierung |
| 131 | B1 | Kommandobunker | Command Bunker | E-3 | 364150 | 260 | 386 | Kartentisch, Bildschirme, Konsolen |
| 132 | Y2 | Notstollen | Emergency Tunnel | E-3 | 196968 | 158 | 372 | Geröll (Sackgasse) |

## 4 Wege, Schleifen, Sackgassen

* Raumgraph: 63 Räume, 86 Verbindungen, **23 unabhängige Schleifen**; alle 1770 Kacheln von jedem
  der drei Stock-Eingänge erreichbar.
* Große Schleifen: West (60→W1→W2→W5→E-1) ↔ Ost (7→O1→O2→O3→U6b) ↔ Süd (8→S1→U3b) –
  man kann Bunker 2 unten herum durchqueren. E-1→E-2 doppelt (T1/T2), E-2→E-3 doppelt (T3/T4).
* E-1: Stollenraster U1–U6 mit Querverbindungen durch Räume (K1, K2, K4, K6, M1, A3, L1 haben
  2–4 Türen); L1 Lüftungszentrale ist von vier Seiten erreichbar (L2, L3, L4-Abluftkanal, L5).
* E-2: Wartungslabyrinth G8a/G8b = 11×11-Zellen-DFS (Seed 1997) + 6 Schleifenwände, 4 Eingänge
  (T4, G10, V2, G9) – verschachtelt, mehrere Zellen-Sackgassen.
* Sackgassen (bewusst): A2 Munition, A4 Archiv, B1 Kommandobunker (nur über D1), G4
  Kabelschacht, G7 Pumpenhaus, G9 Werkstatt-Ende, K3 Duschen, M3 Kühlraum, M7 Funkraum,
  O4 Waschraum, Y2 Notstollen (eingestürzt, Geröll, ТУПИК-Schild), Z2 Verhörraum.
  (O3 zählt im Graph als Sackgasse, ist aber die Treppe Galerie↔Hallenboden in O2.)

## 5 Anschlusspunkte an Bunker 2

| Stock-Raum | Wand | Öffnung | neuer Raum |
|---|---|---|---|
| 60 (Westgang) | Nordwand Z 891, Boden 93 | X −1700..−1580, 120×138 | W1 Wachstube West |
| 7 | Ostwand X 872, Boden 81 | Z 830..950 | O1 Ostgang |
| 8 | Südwand Z −575, Boden 81 | X 200..320 | S1 Treppenhaus Süd |

Stan: die Stock-Kante wird an den Türpfosten gesplittet (Raum 60: 4 Punkte, 3 Teilkanten
wegen Schwelle/Sockel; 7 und 8: je 2), nur die Teilkante in der Öffnung wird gelinkt.
Portale: 3 Stock↔Neu + 91 Neu↔Neu.

## 6 Upgrades der Stock-Räume

Nur die drei Türwände (Laufzeit-Patch, ROM bleibt unberührt): Wand-Dreiecke im Türbereich
maskiert (Raum 60: 6 primär + 2 sekundär = Sicherheitsstreifen; 7: 2; 8: 2), Reststücke mit
interpolierten UV/Farben neu, Türrahmen 295 mit Laibung auf der Stock-Seite (Raum 7/8 in
Stock-Wandfarbe × 0,85). Sonst bleibt Bunker 2 unverändert – Missionsweg, Objectives und alle
121 Pads liegen nachweislich auf denselben Kacheln wie vorher.

## 7 Bewegte Teile und Sounds

| Was | Raum | Technik |
|---|---|---|
| Wandlüfter R52 (220°/s) | W4 | Rotor = eigener Vertexbereich, Ruhepose + Winkel je Tick |
| 2 Großlüfter (90°/s) | O2 | dito, Bounds = volle Rotorscheibe |
| 2 Axiallüfter in Trommeln (90°/s) | L1 | dito |
| Maschinen-Brummen | W4, O2, L1, G1 (3 Generatoren), G3 (Trafo), G7 (2 Pumpen) | ENGINE_ROOM_SFX, nächste Quelle ≤ 1100, Lautstärke über die Stock-Distanzkurve, Pan |

Abschaltbar: `GE_BUNKER3_FANS=0`. Hinweis Render-Race siehe INTEGRATION.md.

## 8 Licht

Gebacken in die Vertexfarben aus den gesetzten Lampen: Deckenpaneele, Pendelleuchten in hohen
Räumen (> 280), Lichtvouten (k 0,70), Bildschirm-/Konsolen-Glühen; Lambert mit Abwärts-
Abstrahlung, harte Schatten über Slab-Tests gegen Möbel/Maschinen (dunkel unter Tischen,
Betten, Generatoren), AO in Ecken (24 Strahlen + Eckebenen). Ambient 70/255 und Helligkeiten
an Bunker 2 angeglichen (Gang 222/147/62). Im Labyrinth leuchten nur 38 % der Zellen
(dunkle Abschnitte), L4/G4/Y2 sind fast unbeleuchtet. Stan-Kacheln bekommen die
Bodenhelligkeit (Figurenbeleuchtung).

## 9 007-Ziele und Geheimnisse (Vorschlag, noch nicht im Setup)

Nur 007, Agent/SA/00 bleiben Stock-Bunker-2:
1. **Lüftung abschalten** – Konsole in L3 Lüftersteuerung (Lüfter laufen danach aus).
2. **Schaltplan fotografieren** – G2 Schaltwarte.
3. **Daten herunterladen** – G5 Rechenzentrum.
4. **Gefangenen befreien** – Z1, Schlüssel bei den Wachen in Z3.
* Geheim: B1 Kommandobunker hinter D1 (Offizier, Schutzweste, Schlüsselkarte aus A4);
  Y2 Notstollen-Sackgasse mit Granatenkiste hinter dem Geröll.
* D1 Dekontamination wäre der natürliche Ort für Gas – falls je Gas/Luftmangel: Schaden
  immer direkt aufs Leben (Rudis Regel).

## 10 Übergabe an den NPC-Bot

`pads.json` (28 Pads, alle mit ≥ 40 Boden ringsum, `checks.py` prüft 30): Wachen, Patrouillen,
Schläfer, Koch (Zivilist), Hinterhalt, 4 Ziel-Positionen, Pickups, Geheimnisse – Tabelle unten,
Punkte auch in den Plan-PNGs. Braucht noch: Setup-Records (Guards/AI-Listen, Tür-Props für die
120×138-Rahmen, Objective-Records nach Stufe: Agent 4, Secret Agent 6, 00 Agent 8, 007 alle 9; Texte EN/DE). Raum-IDs 70..132.

| Pad | Raum | Rolle | Position (BG) | Notiz |
|---|---|---|---|---|
| bunker3_w1_guard1 | W1 (70) | guard | (-1670, 93, 800) | Wachstube West: 2 Wachen, eine sitzt am Tisch |
| bunker3_w1_guard2 | W1 (70) | guard | (-1710, 93, 680) | Wachstube West: 2 Wachen, eine sitzt am Tisch |
| bunker3_o1_patrol1 | O1 (75) | patrol | (1152, 81, 890) | Ostgang Patrouille O1<->O2-Galerie |
| bunker3_o2_guard1 | O2 (76) | guard | (1700, -420, 940) | Galerie der Lüftungshalle |
| bunker3_k1_sleeper1 | K1 (88) | sleeper | (-1640, -420, 640) | Mannschaftsquartier: schlafende Soldaten (wachen bei Alarm auf) |
| bunker3_k1_sleeper2 | K1 (88) | sleeper | (-1200, -420, 780) | Mannschaftsquartier: schlafende Soldaten (wachen bei Alarm auf) |
| bunker3_k1_sleeper3 | K1 (88) | sleeper | (-1940, -420, 680) | Mannschaftsquartier: schlafende Soldaten (wachen bei Alarm auf) |
| bunker3_m1_guard1 | M1 (94) | guard | (-1800, -420, 1490) | Messe: essende Soldaten |
| bunker3_m1_guard2 | M1 (94) | guard | (-1300, -420, 1110) | Messe: essende Soldaten |
| bunker3_m2_civilian1 | M2 (95) | civilian | (-980, -420, 1545) | Koch (unbewaffnet, 007: zählt als Zivilist) |
| bunker3_l1_guard1 | L1 (99) | guard | (780, -420, 1700) | Lüftungszentrale Techniker-Wache |
| bunker3_l3_objective1 | L3 (101) | objective | (1035, -420, 1190) | 007 Ziel 1: Lüftersteuerung abschalten (Konsole) |
| bunker3_a1_guard1 | A1 (104) | guard | (435, -420, 700) | Waffenkammer |
| bunker3_a1_guard2 | A1 (104) | guard | (695, -420, 680) | Waffenkammer |
| bunker3_a2_pickup1 | A2 (105) | pickup | (840, -420, 655) | Munition (Kisten) |
| bunker3_g1_patrol1 | G1 (111) | patrol | (405, -840, 370) | Kraftwerkshalle, Laufsteg-Runde |
| bunker3_g1_patrol2 | G1 (111) | patrol | (-195, -840, -90) | Kraftwerkshalle, Laufsteg-Runde |
| bunker3_g2_objective1 | G2 (112) | objective | (1200, -840, 480) | 007 Ziel 2: Schaltplan in der Schaltwarte fotografieren |
| bunker3_g5_objective1 | G5 (115) | objective | (-845, -840, 2080) | 007 Ziel 3: Daten im Rechenzentrum herunterladen |
| bunker3_g8a_patrol1 | G8a (120) | patrol | (-1535, -840, 690) | Wartungslabyrinth: 2 Patrouillen gegenläufig |
| bunker3_g8a_patrol2 | G8a (120) | patrol | (-1795, -840, -150) | Wartungslabyrinth: 2 Patrouillen gegenläufig |
| bunker3_g8b_ambush1 | G8b (121) | ambush | (-860, -840, 735) | Labyrinth-Sackgasse: Hinterhalt |
| bunker3_z3_guard1 | Z3 (128) | guard | (-1575, -1260, 140) | Wachraum Zellen |
| bunker3_z3_guard2 | Z3 (128) | guard | (-1615, -1260, 0) | Wachraum Zellen |
| bunker3_z1_objective1 | Z1 (126) | objective | (-1130, -1260, 420) | 007 Ziel 4: Gefangenen befreien (Zellenschlüssel im Wachraum) |
| bunker3_a4_pickup1 | A4 (129) | pickup | (-185, -1260, 620) | Archiv: Schlüsselkarte für den Kommandobunker |
| bunker3_b1_secret1 | B1 (131) | secret | (525, -1260, 530) | Geheim: Kommandobunker, Offizier + Schutzweste |
| bunker3_y2_secret1 | Y2 (132) | secret | (-1805, -1260, 720) | Notstollen-Sackgasse: Granatenkiste hinter Geröll (ТУПИК) |

## 11 Übergabe an Main

Siehe `INTEGRATION.md` (9 Aufrufstellen in bg.c/boss.c/lv.c + warncheck, Render-Race der
Rotoren, generalisierte Raumslot-Verwaltung, Visibility-Command).

## 12 Budget

| Posten | Bunker 3 | Grenze / Stock |
|---|---|---|
| Neue Räume | 63 (IDs 70..132) | ID ≤ 138 (firststaninroom[139]) |
| Dreiecke | 27 834 gesamt, max 1 402 (G1) | Stock max 746 / Raum; nur geladene Räume kosten |
| Vertices | 54 638 (+143 an Stock-Räumen) | – |
| Primär-DL | max 5 232 Bytes | 32 768 (controlScratch) |
| Portale | 75 + 94 = 169, max 7 pro Raum | PORTMAX 200, 20 pro Raum |
| Stan | 1770 Kacheln (3–8 Punkte), 68 KB | ≤ 10 Punkte, 16-Bit-Links |
| Header | 5,4 MB Quelltext (Rohdaten ≈ 1,0 MB Vtx+DL) | – |
| Raumspeicher | +3 MB MemaExtra (nur Bunker 2) | – |
