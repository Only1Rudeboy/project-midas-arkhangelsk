# Arkhangelsk – STACK_PLAN (vertikale Schichtung, Design, kein Build) – 18.11.2026 08:1x
Quelle der Zahlen: port/tools/arkhangelsk/ark_measure.py, ark_stack.py (Ausgabe: /workspace/ge/ark/stack_numbers.txt).
ROM nur gelesen. Host-Einheit = Dam-authored ("auth", s16 in Stan/Vertices). live = auth / 0.23364 (= prop->pos, Welt).

## 1. Grundsatz
- Host-Stage = Dam-Slot (LEVELID_DAM, levelscale 0.23364), Dam bleibt 1:1 stock an seinem Ort (wie Surface bei SurBunk).
- Facility (levelscale 1.20648) und Runway (0.089571) werden live 1:1 übernommen: Facility x fa = 0.193654, Runway x fr = 2.608421.
- Warum Dam als Host: nur Dam-Host passt in s16. Host Facility: Dam-Stan x5.16 -> |x,z| bis 53 900 > 32 767 (unmöglich).
  Host Runway: Facility x0.074 -> 1 Einheit = 11 live (zu grob). Host Dam: Facility 1 Einheit = 4.28 live (0.4 % Vertices verschmelzen, s. ARK_PLAN Risiko 4).

## 2. Echte Höhen (gemessen)
| Ebene | BG y auth (live) | Stan/Boden y auth (live) | Höhe live | Fläche live (x × z) |
|---|---|---|---|---|
| Dam (stock) | -8455..2811 (-36 188..12 031) | -6255..78 (Bungee-Fallschacht 64/51/59; Dammfuß -7465 = -31 951) | 48 220 | 56 900 × 80 700 |
| Facility | -1266..1042 fac (-1 049..864) | -577..321 fac | 1 913 | 11 005 × 9 245 |
| Runway | -239..360 run (-2 668..4 019) | -60..-19 run (Piste ≈ -500 live) | 6 687 (mit Bergen) | 14 900 × 30 200 |
- Bungee: Absprung Pad 330 (Dam auth -1,0,-709) auf der Krone. Dammkrone y≈0, Dammfuß y -7465 -> Fall 7465 auth = **31 951 live**.
  Stock blendet bei y < -16 968 live ab (ai_24), die Mauer läuft von z -583 (oben) bis z +160 (Fuß) schräg nach vorne.
- Fog/Clip (bgfog.c): Dam far 15 000, Facility 5 000, Runway 15 000 (live). -> Schichtabstand **G = 20 000 live = 4 673 auth** (15 000 + 5 000 Reserve).
  (Technisch reichen schon Portale – getrennte Schichten haben keine gemeinsamen Portale außer den Schächten. G=20 000 ist die Sicherheitsmarge, die Rudi wollte.)

## 3. Platzierung (Host auth; live in Klammern)
- **Achse A** (x 0, z 250) (live 0 / 1 070): Bungee-Endpunkt = Laser-Platte = Vent-Schacht = Facility-Start-Vent.
- **Dam**: unverändert. Neues Plattform-Stück am Dammfuß, Oberkante y -7465 (-31 951), 90 auth vor dem Mauerfuß (z 160).
- **Facility**: Rotation 0°, T_F(p) = (fa·(px-137), -13329.6 + fa·py, 250 + fa·(pz+1154)).
  Facility-Pad 167 (Stock-Start im Vent, Raum 13) -> (0, -13220.8, 250) = genau unter A. Vent-Kanal-Decke Raum 13 (y 1042 fac) -> -13127.8.
  Facility y -13574.8..-13127.8 (live -58 101..-56 188).
- **Achse B** (x 1835.3, z -827.9) (live 7 855 / -3 543): Facility-Ausgang (Doppeltür 57/58 = pad3d 133/134 -> (1835.6, -13429.5, -734.9);
  Endraum 69, Fernwand z -6651 fac; Schachtkopf hinter Raum 69, Boden -13441.3 (-57 530)).
- **Runway**: Rotation 180° um B, Start-Pad 53 (Raum 1) -> (1835.3, -19293.5, -827.9) = genau unter B.
  T_R(p) = (1835.3 - fr·(px-654), -19186.6 + fr·py, -827.9 - fr·(pz+485)). Runway y -19810.0..-18247.6 (live -84 789..-78 101).
  Flugzeug (pad3d 2) -> (1102.3, -19277.9, 2813.5).
- s16-Check: tiefster Punkt -19 810 > -32 768 ✓ (Reserve 12 958 auth). Max lokale Vertexgröße: Dam 4706, Facility 400, Runway 1497 ✓.

## 4. Abstände und Fahrten
| Strecke | auth | live | Umsetzung |
|---|---|---|---|
| Krone -> Plattform (Bungee) | 7 465 | 31 951 | spielbarer Bungee, Seil 7,3° schräg (s. 6) |
| Dam-BG-Unterkante -> Facility-Oberkante (G) | 4 673 | 20 000 | – |
| Plattform -> Vent-Kanaldecke (Schacht 1) | 5 663 | 24 237 | Laser-Platte, dann Abseilfahrt ~8 s |
| Facility-Unterkante -> Runway-Oberkante (G) | 4 673 | 20 000 | – |
| Ausgang-Boden -> Runway-Boden (Schacht 2) | 5 852 | 25 048 | Lastenaufzug-Fahrt ~10 s |
| A <-> B horizontal | 2 128 | 9 110 | (kein Gang nötig, Facility selbst) |
Gleiche Schichtabstände ✓ (beide 20 000 live).

## 5. Symmetrie-Prüfung
- **Erreichbar**: gemeinsame Achse A für Bungee-Ende, Platte, Vent und Facility-Start (exakt, Abweichung 0). Gleiche Abstände G. Runway-Start exakt unter dem Facility-Ausgang (Achse B).
- **Nicht exakt erreichbar**: (a) eine einzige Achse für alle vier Anschlüsse – Vent und Ausgang liegen in der Facility 9 110 live auseinander
  (fester Abstand der Stock-Facility). Variante "eine Achse" bräuchte einen 9 110-live-Gang zurück unter A (~45 s laufen) – nicht empfohlen.
  (b) Absprungpunkt exakt über A – die Mauer steht bis 743 auth (3 180 live) vor; senkrecht unter Pad 330 liegt Beton.
  Option: 4 100-live-Sprungbrett an der Krone (Kragarm) -> dann exakt senkrecht. Empfehlung: 7,3° Bungee-Bogen (sieht wie ein echter Absprung aus).
- Schicht-Mitten liegen nahe A: Dam 1 294 auth (5 540 live), Facility 1 018 (4 359), Runway 1 835 (7 850; mit Rotation 180°, bei 0° wären es 17 500).

## 6. Querschnitt (Blick von +x, y nach oben, live, nicht maßstäblich)
```
 y live
 +12 031 ─┬─ Dam BG-Oberkante (Berge)
       0  │   Krone ●Pad330 ──╮  Bungee (31 951 live Fall, Seil 7,3°)
          │   [Dam, stock]     │
 -31 951  │   Dammfuß-Plattform ▣ LASER-PLATTE (Achse A)        
          │                    ┃ Schacht 1 (Abseilen, 24 237)
 -36 188 ─┴─ Dam BG-Unterkante  ┃
            ░░ Abstand G 20 000 ┃ ░░
 -56 188 ─┬─ Facility-Oberkante ┃ = Vent-Kanaldecke Raum 13
 -56 586  │  ● Facility-Start Pad 167 (Achse A) ── Facility ── Ausgang Tür 57/58 ●──╮ (Achse B, 9 110 live daneben)
 -58 101 ─┴─ Facility-Unterkante                                                 ┃ Schacht 2 (Aufzug, 25 048)
            ░░ Abstand G 20 000                                                   ┃ ░░
 -78 101 ─┬─ Runway-Oberkante (Berge)                                            ┃
 -82 578  │                                       Runway-Start Pad 53 (Achse B) ●┘ ── Piste ── Flugzeug ✈ (Missionsende)
 -84 789 ─┴─ Runway-Unterkante
            A (x 0 / z 1 070 live)                             B (x 7 855 / z -3 543 live)
```

## 7. Laser-Platte (Rudi 08:04, 1:1 wie Train-Bodenluke)
Train stock (UsetuptraZ): Door #371 = PROP_HATCHDOOR (Modell 177, "Train Floor Hatch"), DOORTYPE_FALLAWAY, pad3d 167, Flags 0x41020000/0x20000000;
20 × PROP_HATCHBOLT (Modell 119, StandardProp, Scale-Wort 12, Flags 0x00000008 / 0x00202001 = in-air, remove-when-destroyed, explosion-immune),
pad3d 10129..10152 entlang der Schnittnaht; nach jedem Bolzen ein LockDoor-Record (Tür, Bolzen). Watch-Laser zerstört die Bolzen
(kein Explosionsschaden), propobj.c:5213: FALLAWAY + geschlossen + doorIsPadlockFree -> doorActivateWrapper -> Platte fällt, Kollision
weg (bottom -10000). Train-Intro gibt StartWeapon 23 (ITEM_WATCHLASER) + StartAmmo Typ 24 × 300.
Ark: dieselben Records in der Plattform am Dammfuß, Mitte = Achse A (0, -7465, 250). Bolzen-Layout aus Train-pad3d relativ zu pad3d 167,
Train auth -> Host x1.5556 (0.23364/0.15019713). Platte fällt in Schacht 1 (Fall-Physik wie SurBunk-Gitter, propobj-Hooks vorhanden).
Watch-Laser + 300 Schuss im Ark-Start-Inventar (Entscheidung Rudi: ab Start oder per Q-Funk nach der Landung).

## 8. Sound-Zonen (für team/sound, Bond prop->pos.y in live)
- GE_ARK_Y_DAM_FAC = **-46 188** (Mitte Abstand 1: -36 188 / -56 188; Bond kreuzt ihn nur in Schacht 1)
- GE_ARK_Y_FAC_RUN = **-68 101** (Mitte Abstand 2: -58 101 / -78 101; nur in Schacht 2)
- GE_ARK_Y_XFADE = **2 000** (200 wäre bei ~3 000 live/s Fahrt nur 0,13 s; 2 000 = ~1,3 s Überblendung, weit weg von allen Böden)
