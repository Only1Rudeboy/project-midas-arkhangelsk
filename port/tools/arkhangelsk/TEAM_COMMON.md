# Arkhangelsk – gemeinsame Schnittstellen für alle Teams (Stand 18.11. 08:1x, Main)
Plan: ../ARK_PLAN.md, Lage: ../STACK_PLAN.md (Zahlen: ../stack_numbers.txt). Worktree /workspace/ge/ark_wt, Branch arkhangelsk (161ce47).
Regeln: nur lokal, nie push, keine Cloud, ROM nie verändern, nur Runtime-Hooks. Nichts selbst einbauen/installieren – Main integriert nach Rudis OK.
Main baut alles auch ohne Team-Lieferungen; eure Beiträge sind optionale Upgrades (gleiche Schnittstelle, austauschbar).
## Einheiten
- Host = Dam-Slot (LEVELID_DAM). "auth" = Dam-authored (Stan/Vertices s16). **live = auth / 0.23364 = prop->pos (Welt)**.
- Facility: Host = fa·fac_auth, fa = 0.193654, Rotation 0: T_F(p) = (fa·(x-137), -13329.6 + fa·y, 250 + fa·(z+1154)).
- Runway: fr = 2.608421, Rotation 180 um B: T_R(p) = (1835.3 - fr·(x-654), -19186.6 + fr·y, -827.9 - fr·(z+485)).
## Achsen / Punkte (Host auth | live)
| Punkt | auth (x,y,z) | live (x,y,z) |
|---|---|---|
| Bungee-Absprung Pad 330 (Krone) | (-1, 0, -709) | (-4, 0, -3035) |
| Achse A: Plattform/Laser-Platte (Oberkante) | (0, -7465, 250) | (0, -31951, 1070) |
| Facility Vent-Kanaldecke Raum 13 | (0, -13127.8, 250) | (0, -56188, 1070) |
| Facility-Start Pad 167 | (0, -13220.8, 250) | (0, -56586, 1070) |
| Facility-Ausgang Tür 57/58 (pad3d 133/134) | (1835.6, -13429.5, -734.9) | (7856, -57480, -3146) |
| Achse B: Aufzugskopf (Boden) | (1835.3, -13441.3, -827.9) | (7855, -57530, -3543) |
| Runway-Start Pad 53 (Boden) | (1835.3, -19293.5, -827.9) | (7855, -82578, -3543) |
| Flugzeug pad3d 2 | (1102.3, -19277.9, 2813.5) | (4718, -82511, 12042) |
Schichten y live: Dam -36188..12031 | Facility -58101..-56188 | Runway -84789..-78101. Abstand je 20000 live.
## Raum-IDs (geplant)
Dam 1..136 (stock), Facility 137..213 (= fac_id + 136), Runway 214..230 (= run_id + 213), neu 231..~242 (Reihenfolge P1:
231 Plattform, 232-234 Schacht 1, 235 Deckenstück Raum 13, 236 Ausgangsgang, 237 Aufzugskopf, 238-240 Schacht 2, 241 Ankunft Runway).
## Setup-Offsets
pads: Facility +368, Runway +680 | pad3d: Facility +96, Runway +232 | chrnum: Dam +0, Facility +0x40, Runway +0x90
Flags: Facility bleibt, Dam 16-21 -> 0-5, Runway 16-20 -> 6,7,10,11,12.
## Zeitplan der Übergänge (Ticks @60 Hz, Main-Vorschlag, kann sich in P4 ändern)
Bungee: Absprung 0 -> Tiefpunkt ~150 -> 2 Nachschwinger -> Ruhe ~330 -> Loslassen/Landung ~360.
Laser: ~5 s pro Bolzenreihe (frei gespielt); Platte fällt ~60 Ticks. Abseilen Schacht 1: ~480 Ticks (8 s). Aufzug Schacht 2: ~600 Ticks (10 s).
## Hooks (Namen fix, Main implementiert)
portArkBungeeBegin(), portArkBungeeLand(), portArkPlateCut(), portArkRappelBegin()/End(), portArkLiftBegin()/End(), portArkEnterFacility(),
portArkEnterRunway(), portArkZone() -> 0 Dam / 1 Facility / 2 Runway.
