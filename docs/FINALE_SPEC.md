# Project Midas – Facility Finale Master-Spezifikation & Checkliste (Stand 2026-11-26)

## Architektur- & Effizienzregeln
- **Nur Runtime-Hooks im Port-Code**, ROM-Dateien niemals verändern.
- **Eine zentrale State Machine (Phasen-Tabelle)** für alle Finale-Events; jede Phase hat klaren Eingang, Aktion, Timeout-Fallback und Ausgang.
- **Ein zentraler NPC-/Spawn-Verwalter** (`chrnum`/Slot-Prüfung, kein blockierter Leichen-Slot, sauberer Nachschub).
- **Logik und Spezial-Animationen getrennt entwickeln:** Erst Ablauf + Phasen-Logs (`ark: facend: phase X -> Y`) stabilisieren, dann Spezial-Animationen sauber einhängen.
- **Test-Regel:** Nur 007-Schwierigkeit (`d3`), Real-Input-Smoke-Test pro Paket (inkl. Mission-Restart), max. 2 gezielte Fix-Schleifen bei einem Bug.
- **In-Game-Texte:** Englisch. **Berichte an Rudeboy:** Kurz auf Deutsch.
- **Animationen:** Blender-Retargeting-Pipeline (Mixamo / Cascadeur -> GE-Guard-Skelett) mit `.blend`-Vorschau auf Rudeboys PC (`D:\GoldenAi\...`) vor Einbau.

---

## Checkliste (wird fortlaufend abgehakt)

### Phase 0 – Vorbereitung & Grundlagen
- [x] 0.1 2D- und 3D-Pläne (Bottling Room + Raum 65 + Labortrakt 49–61) korrigiert erstellt
- [x] 0.2 Vollständiges Film-Drehbuch inkl. What-If-Regeln mit Rudeboy abgestimmt
- [x] 0.3 `FINALE_SPEC.md` als zentrale Wahrheitsquelle angelegt
- [x] 0.4 Architektur-Fundament: Finale-State-Machine + zentraler NPC-Slot-Verwalter + `ark_finale` Spawn auf Raum 59 umgestellt (712884b, 26.11.2026: Build Linux+Win 0 Warnungen, Smoke fin59/finreal/fincon/full_d3 PASS; alter Tür-Start = `ark_finale_door`)
- [x] 0.5 Blender-Animationspipeline aufsetzen (GE-Guard-Rig + 4 Raum-Referenzen: Luke 60, Balkon-Treppe, Geländer, Glaswand 311/312 + Exporter ins Port-Format)

### Paket 1 – Film-Start (Räume 50–62 & Raum 60 Bodenluke)
- [x] 1.1 Obere Ebene (Räume 50–62): Bodentextur auf hellen Film-Fliesen-/Terrazzo-Look umgestellt (26.11.2026: Runtime-DL-Hook, Floor-Batches tex 311/695/696/235 -> Stock-ROM-Textur 901 helle Marmorfliese + Vertex-Farben aufgehellt, Räume 186–198) (GM-6: Fliesenraster an Gangachse/-breite – Korridor T = Breite/3, Hallen + Raum 60 globales Raum-60-Raster T = 320/3 fac = 20,656 auth; Raum 60: genau 3 Fliesen Wand-zu-Wand, mittlere Fliese = Lukenmitte 10673/-1987; Räume 58/59 T = 134,26 fac durchgehend)
- [x] 1.2 Raum 60 Mitte: quadratische Boden-Lüftungsklappe + Facility-Vent-Ansatz eingebaut (bleibt nach Öffnen offen; langer Bonus-Rückweg-Schacht mit Body Armour + starker Waffe später) (GM-6: ersetzt exakt die mittlere Fliese 20,656 × 20,656 auth, bündig mit der Fuge; Stock-ROM-Texturen per texSelect – Gitter 240 (CI8, Mip-Level für TLUT), Schachtwände 671 (X-Paneel) / 672, Rand 673; Schacht 30,37 auth tief; Deckel wie Dam→Facility-Platte: 5 auth anheben 15 Ticks, 1 Fliese nach Osten schieben 34 Ticks, absetzen 8 Ticks, liegt flach auf der Nachbarfliese, bleibt offen; kein schwarzes Duct-Quad mehr)
- [x] 1.3 Alec-Spawn aus Tankhalle entfernt; Trigger in Raum 60 öffnet Klappe -> Alec kriecht aus dem Schacht (GM-6: eigene Animation PORT_ANIMEXT_ALEC_VENT_CLIMB (id 83, port_anim_alec_vent_climb.c, 92 Frames @30 fps, Box-Generator + Blender-5.3-Rundlauf PASS): Hände auf Nord/Süd-Rand, hochdrücken, rechtes Knie auf die West-Fliese, linkes Bein, sauber in Idle 1083; Alec wartet schon ab ark_finale im Schacht (Frame 0 gehalten, 7 auth tiefer bis zum Start, 16-Tick-Ease) -> kein Pop-in; Kletterstart bei 60 % Schiebeweg; Clip `finale_p1_notes/alec_vent_climb_preview_v2.mp4` (EN))
- [x] 1.4 Alec läuft vor zu Raum 61/62, öffnet Tür 61↔62 und erschießt Wissenschaftler (What-If: Bond tötet ihn zuerst -> passender englischer Spruch von Alec; Bond betritt 62 -> kein Block) (26.11.2026: Kneel-Fire auf den Wissenschaftler, Timeouts + Fallback; What-If-Zeile "You beat me to it, James.")
- [x] 1.5 Alec kehrt zur Decoder-Tür (61↔68) zurück und wartet auf Bond mit Tür-Decoder (26.11.2026: Wartepunkt 1888/-551, schaut Bond an, kehrt bei Abdrängen zurück; Decoder-Tür -> Stock-Liste zurück bis Paket 2)
- [x] 1.6 Real-Input-Smoke-Test Paket 1 + Restart-Test + Git-Checkpoint (26.11.2026: GE_ARK_FINP1 finp1_d3 PASS inkl. Abort/Restart + What-If-Leg; fin59/finreal_d3a/fincon_d3 PASS; Build Linux+Win 0 Warnungen)

### Paket 2 – Versiegelung, Alecs Sprint & Raum-65-Wachen
- [x] 2.1 Beide (Bond + Alec) durch Decoder-Tür drinnen -> Tür schließt von selbst -> Alec setzt Decoder innen -> Bottling Room versiegelt -> Alarm + dynamischer Beat-Loop (26.11.2026: `port_ark_fin_p2.c` – Tür wird offen gehalten bis beide drin sind, dann zu + verriegelt, Decoder innen, Alarm + Beat über Legacy-Helfer; Bond bleibt in 61: Alec ruft, nichts versiegelt)
- [x] 2.2 Alte Galerie-Wachen bei Pad 132 (Galerie-Tür 104) entfernt (26.11.2026: Galerie-Paar per SuppressSpawn gehalten, Fate-Galerie-Start im ark_finale-Fluss aus)
- [x] 2.3 Zwei Original-Wachen in Raum 65 sehr kurzsichtig eingestellt (sehen Bond nicht aus der Ferne) (26.11.2026: chr 0x59 / 0x5a, Sicht ×0,02, Gehör 0, wachen auf bei Treffer / Bond in Raum 65 / Bond < 60)
- [x] 2.4 Alec sprintet den grünen Pfad runter (Treppe bei Decoder-Tür mit U-Turn -> geradeaus nach Süden durch 68/67/66) (26.11.2026: Sprint-Legs Treppe 1 -> U-Turn Podest -> Treppe 2 -> U-Turn -> Süd über den Boden)
- [x] 2.5 Trigger am grünen Kreis (ca. x 9850, z −4150): beide Raum-65-Wachen kommen durch Prop 69 auf den Balkon (26.11.2026: stock 9850/−4150 -> auth 1881,2/−865,7, Radius 30; Prop 69 öffnet, G1 Treppe, G2 Geländer, Kampfbereitschaft zurück)
- [x] 2.6 Alec erschießt beide im schnellen Laufen (2–3 Schüsse pro Wache, kein One-Shot): Wache 1 kugelt Balkon-Treppe runter, Wache 2 fällt sauber über das Texturgeländer in die Halle (26.11.2026 GM-9: eigene Blender-5.3-Clips eingebaut – `PORT_ANIMEXT_R65_STAIR_FALL` (id 84, port_anim_r65_stair_fall.c, 96 Frames @30 fps: Rückstoß, Ferse über die oberste Stufe, physikalischer Sturz rückwärts die Treppe hinunter, Abrollen, Liegen) und `PORT_ANIMEXT_R65_RAIL_FALL` (id 85, port_anim_r65_rail_fall.c, 96 Frames: Treffer, Bauch über das Geländer, freier Fall, Rückenlandung auf dem Hallenboden); Box-Generator + Blender-5.3-Rundlauf PASS, 12-Bit exakt, BG-Kontakt geprüft (Boden 0, Wände ≤16 mm über Hautdicke); Clips spielen in place, `port_ark_fin_clip.c` führt das Becken über eine Pfadtabelle vom Anker (eine einzige Translationsquelle, kein Doppel-Move, Raum-Box bleibt gültig); die KF7 von Wache 2 löst sich beim Aufprall (Frame 60) und liegt neben der Leiche für Alec)
- [x] 2.7 Alec geht leicht links ins hintere Drittel der Tanks in Deckung/Schussposition (26.11.2026: Deckung 2005/−1054, Blick auf Glas 311/312)
- [x] 2.8 What-If-Tests Paket 2 (Bond tötet Raum-65-Wachen selbst, Bond bleibt oben) + Smoke-Test + Restart-Test + Git-Checkpoint (26.11.2026: Smoke `GE_ARK_FINP2` 2 Legs inkl. Abort/Restart + What-Ifs; finp2/finp1/fin59/finreal_d3a/fincon_d3 PASS; ark_finale_door unverändert)

### Paket 3 – Glasraum-Salve & Sprung durchs Glas
- [x] 3.1 Zeitgesteuerter Start von Ourumovs Glasraum-Auftritt nach Paket 2 (unabhängig von platzierten Minen) (26.11.2026: `port_ark_fin_p3.c` – Phase GLASS_VOLLEY gebaut; Start 90 Ticks nachdem Alec mit der KF7 in Deckung ist, Sicherheits-Timeout BALCONY_AMBUSH 150 s -> GLASS_VOLLEY)
- [x] 3.2 Wachen im Glasraum 62 sauber & versetzt vor Scheibe 311 und 312 aufgereiht, kein Friendly Fire unter Gegnern (26.11.2026: v0.3.3-Glas-Trupp – Ourumov + 12 Soldaten von den Labor-Pads, versetzte Slots vor 311/312, Ourumov dahinter und unsterblich; Runden des Trupps gehen nur auf die Scheiben)
- [x] 3.3 Ourumov ruft „Fire!“, Wachen schießen auf 311/312; Glas-Einschusslöcher despawnen nicht mehr (jede Kugel bleibt sichtbar bis Glasbruch, mit sicherem Speicher-/Decal-Limit) (26.11.2026: `port_ark_fin_decals.c` – Treffer auf den Scheiben wandern aus dem 100er-Stock-Ring in einen festen Speicher (Limit 1000, ~80 KB), gezeichnet über einen Einzeiler-Hook in propobj.c; beim Bruch verschwinden sie mit der Scheibe; Alec zielt während der Salve nur auf die Scheiben (TARGET_AIM_ONLY, 0 Schuss) – die Löcher und der Bruch kommen allein vom Trupp; Smoke: 765 Löcher bis zum Bruch, keines verloren)
- [x] 3.4 Nach Glasbruch springen Wachen mit eigener Sprung-Animation durch die Öffnung von 311 rüber Richtung Bottling Room (26.11.2026 GM-9: Blender-5.3-Clip `PORT_ANIMEXT_P3_GLASS_JUMP` (id 86, port_anim_p3_glass_jump.c, 120 Frames @30 fps: zwei Schritte zur Brüstung, Stütz-Überstieg durch die Öffnung, über den Steg, Hand aufs Geländer, drüber, Landung auf dem Hallenboden, Aufrichten in Idle) eingebaut; 4 Springer auf 4 Bahnen durch 311 (±16 / ±48 auth seitlich), alle 4 Bahnen BG-geprüft (Boden ≤19 mm, Wände 0 über Hautdicke); Clip in place, Becken pfadgeführt (`port_ark_fin_clip.c`), Landepunkt = Clip-Ende auf dem Hallenboden (kein Pop), danach Kampf; Ausweich auf die alten Stock-Clips, falls der Clip fehlt. **Regel Alec (Rudi):** Alec zielt mit der KF7 nur auf die Scheibe / die Öffnung (aim only) und eröffnet das Feuer erst, wenn der erste Springer die Glasebene überquert hat (Becken > 4 auth jenseits der Scheibe); Treffer zählen erst bei gelandeten Springern, Alec erledigt 2 sauber; arkcheck `finp3_d3` prüft 0 Schuss vor dem Überqueren, >0 danach, Löcher > 0 und Bruch durch den Trupp, 2 Kills)
- [x] 3.5 Erste Wachen reihen sich auf, Alec schießt aus dem hinteren Tank-Drittel einige ab (nicht alle) (26.11.2026: Alec erledigt 2 der 4 Springer mit je 2 gezählten KF7-Treffern, nie One-Shot; der Rest kämpft weiter; danach Übergabe an Paket 4 – DOOR_BLAST_STORM ist reserviert, die Phase hält sauber)
- [~] 3.6 What-If-Tests Paket 3 (Bond zerschießt 311/312 vorher, Bond killt Wachen sofort -> schneller Nachschub, Bond betritt 62) + Smoke-Test + Restart-Test + Git-Checkpoint (26.11.2026: Smoke `GE_ARK_FINP3` 3 Legs mit Abort/Restart: normal / Bond zerschießt 311 vor „Fire!“ + Bond tötet den Trupp mitten im Sprung / Bond tötet den Trupp vor dem Bruch -> jeweils Bruch + Übergabe, kein Soft-Lock; schneller Nachschub gehört zum Sturm in Paket 4; „Bond betritt 62“ entfällt – der Bottling Room ist versiegelt)

#### Alecs Waffen-Verlauf (Rudeboy 26.11.2026)
- ark_finale bis zu den beiden Raum-65-Wachen: **schallgedämpfte PP7** (Stock PROP_CHRWPPKSIL / ITEM_WPPKSIL); beide Wachen weiterhin mit 2–3 gezählten Treffern
- danach läuft Alec zur Stelle, wo Wache 2 nach dem Geländersturz liegt, geht in die Hocke, nimmt ihre **KF7 Soviet** auf (die fallen gelassene Waffe wird eingesammelt, keine zweite bleibt liegen), die PP7 ist weg (`port_ark_fin_gun.c`)
- Deckung, Paket 3 und alles danach: KF7 Soviet

### Paket 4 – Decoder-Tür-Sprengung, Sturm & Geiselnahme (Facility X)
- [ ] 4.1 Förderband-Rolltor (70) und Runway-Türen 57/58 schon ab Level-Start geschlossen/verriegelt
- [ ] 4.2 Ein paar Sekunden nach Glas-Sprung: Decoder-Tür explodiert (Minen-/Granaten-Explosion + Sound), fliegt sichtbar nach außen weg und wird entfernt
- [ ] 4.3 Restliche Wachen stürmen runter in die Tankhalle (~5 Wachen unten, schneller Nachschub aus 61/62 falls Bond sie wegschießt) + Ourumov rennt hinterher nach unten (bis Geiselnahme unsterblich)
- [ ] 4.4 Sobald Wachen + Ourumov unten sind: Ourumov nimmt Alec als Geisel -> **Facility X startet** (löst dynamischen Beat-Loop ab)
- [ ] 4.5 Original-Geiselnahme-Ablauf -> nach scheinbarem Schuss auf Alec öffnen sich Förderband-Rolltor (70) und Runway-Türen 57/58
- [ ] 4.6 What-If-Tests Paket 4 (Bond schießt auf Ourumov/Alec, Bond rennt zurück in 61, Bond campt auf Balkon/65) + voller Durchlauf-Test + Restart-Test + Git-Checkpoint

### Spätere Bonus-/Feinschliff-Pakete (nach den 4 Kernpaketen)
- [ ] 5.1 Langer Facility-Vent-Schacht ab Raum 60 zurück ins Level mit Body Armour & starker Waffe
- [ ] 5.2 Musik-Übergänge (Dam -> Facility -> Beat-Loop -> Facility X -> Runway) als Original-MIDI feinschleifen
