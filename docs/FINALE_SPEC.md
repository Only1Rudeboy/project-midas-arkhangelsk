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
- [x] 1.1 Obere Ebene (Räume 50–62): Bodentextur auf hellen Film-Fliesen-/Terrazzo-Look umgestellt (26.11.2026: Runtime-DL-Hook, Floor-Batches tex 311/695/696/235 -> Stock-ROM-Textur 901 helle Marmorfliese + Vertex-Farben aufgehellt, Räume 186–198)
- [x] 1.2 Raum 60 Mitte: quadratische Boden-Lüftungsklappe + Facility-Vent-Ansatz eingebaut (bleibt nach Öffnen offen; langer Bonus-Rückweg-Schacht mit Body Armour + starker Waffe später) (26.11.2026: port_ark_fin_hatch.c, Öffnung 20×20 auth, Schacht 46 tief, Lamellen-Deckel schwingt 104° in 0,7 s, bleibt offen; Depth-Punch statt Loch, keine Kollision)
- [~] 1.3 Alec-Spawn aus Tankhalle entfernt; Trigger in Raum 60 öffnet Klappe -> Alec kriecht aus dem Schacht (mit eigener Blender-Animation nach `.blend`-Freigabe) (26.11.2026: Logik fertig — Alec 0x83 aus Tankhalle geparkt, Klettern mit PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT über FACEND_ALEC_CLIMB_ANIM; wartet auf `.blend`-Freigabe = 1-Zeilen-Tausch)
- [x] 1.4 Alec läuft vor zu Raum 61/62, öffnet Tür 61↔62 und erschießt Wissenschaftler (What-If: Bond tötet ihn zuerst -> passender englischer Spruch von Alec; Bond betritt 62 -> kein Block) (26.11.2026: Kneel-Fire auf den Wissenschaftler, Timeouts + Fallback; What-If-Zeile "You beat me to it, James.")
- [x] 1.5 Alec kehrt zur Decoder-Tür (61↔68) zurück und wartet auf Bond mit Tür-Decoder (26.11.2026: Wartepunkt 1888/-551, schaut Bond an, kehrt bei Abdrängen zurück; Decoder-Tür -> Stock-Liste zurück bis Paket 2)
- [x] 1.6 Real-Input-Smoke-Test Paket 1 + Restart-Test + Git-Checkpoint (26.11.2026: GE_ARK_FINP1 finp1_d3 PASS inkl. Abort/Restart + What-If-Leg; fin59/finreal_d3a/fincon_d3 PASS; Build Linux+Win 0 Warnungen)

### Paket 2 – Versiegelung, Alecs Sprint & Raum-65-Wachen
- [ ] 2.1 Beide (Bond + Alec) durch Decoder-Tür drinnen -> Tür schließt von selbst -> Alec setzt Decoder innen -> Bottling Room versiegelt -> Alarm + dynamischer Beat-Loop
- [ ] 2.2 Alte Galerie-Wachen bei Pad 132 (Galerie-Tür 104) entfernt
- [ ] 2.3 Zwei Original-Wachen in Raum 65 sehr kurzsichtig eingestellt (sehen Bond nicht aus der Ferne)
- [ ] 2.4 Alec sprintet den grünen Pfad runter (Treppe bei Decoder-Tür mit U-Turn -> geradeaus nach Süden durch 68/67/66)
- [ ] 2.5 Trigger am grünen Kreis (ca. x 9850, z −4150): beide Raum-65-Wachen kommen durch Prop 69 auf den Balkon
- [ ] 2.6 Alec erschießt beide im schnellen Laufen (2–3 Schüsse pro Wache, kein One-Shot): Wache 1 kugelt Balkon-Treppe runter, Wache 2 fällt sauber (Kollision + Blender/Cascadeur-Animation nach `.blend`-Freigabe) über das Texturgeländer in die Halle
- [ ] 2.7 Alec geht leicht links ins hintere Drittel der Tanks in Deckung/Schussposition
- [ ] 2.8 What-If-Tests Paket 2 (Bond tötet Raum-65-Wachen selbst, Bond bleibt oben) + Smoke-Test + Restart-Test + Git-Checkpoint

### Paket 3 – Glasraum-Salve & Sprung durchs Glas
- [ ] 3.1 Zeitgesteuerter Start von Ourumovs Glasraum-Auftritt nach Paket 2 (unabhängig von platzierten Minen)
- [ ] 3.2 Wachen im Glasraum 62 sauber & versetzt vor Scheibe 311 und 312 aufgereiht, kein Friendly Fire unter Gegnern
- [ ] 3.3 Ourumov ruft „Fire!“, Wachen schießen auf 311/312; Glas-Einschusslöcher despawnen nicht mehr (jede Kugel bleibt sichtbar bis Glasbruch, mit sicherem Speicher-/Decal-Limit)
- [ ] 3.4 Nach Glasbruch springen Wachen mit eigener Sprung-Animation (nach `.blend`-Freigabe) durch die Öffnungen von 311/312 rüber Richtung Bottling Room
- [ ] 3.5 Erste Wachen reihen sich auf, Alec schießt aus dem hinteren Tank-Drittel einige ab (nicht alle)
- [ ] 3.6 What-If-Tests Paket 3 (Bond zerschießt 311/312 vorher, Bond killt Wachen sofort -> schneller Nachschub, Bond betritt 62) + Smoke-Test + Restart-Test + Git-Checkpoint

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
