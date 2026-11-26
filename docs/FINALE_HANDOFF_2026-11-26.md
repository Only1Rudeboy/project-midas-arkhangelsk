# Project Midas – Facility Finale Handover (2026-11-26)

Zentrale Übergabe für alle Bots / Contributors, die parallel am filmnahen Neuaufbau des **Facility-Finales** (`facility_end/finale_v032`) arbeiten.

## 1. Aktueller Stand & Commit-Basis
- **Repo:** `Only1Rudeboy/project-midas`
- **Aktiver Branch:** `facility_end/finale_v032` (Basis-Release auf PC war `506c459` / v0.3.3d)
- **Letzter Code-Commit:** `712884b` (Phase 0.4 Fundament – Linux & Windows 0 Warnings, 4/4 Smoke-Tests auf 007 bestanden)
- **Installierte Version auf Rudeboys PC (`D:\Games\Project Midas`):** weiterhin `v0.3.3d` (`506c459`). Noch keine neue Installation seit Phase 0.4.

## 2. Checkliste – Aktueller Fortschritt
Vollständige Spezifikation inkl. What-If-Regeln: siehe `docs/FINALE_SPEC.md`.

- [x] **0.1** 2D- & 3D-Pläne (Bottling Room, Raum 65, Labortrakt 49–61) korrigiert erstellt
- [x] **0.2** Vollständiges Film-Drehbuch inkl. What-If-Regeln abgestimmt
- [x] **0.3** Zentrale Spezifikation (`docs/FINALE_SPEC.md`) angelegt
- [x] **0.4** Architektur-Fundament (`712884b`):
  - `port/src/port_ark_finale_sm.h/.c`: 10-Phasen-State-Machine (`FACEND_PHASE_*`) mit sauberem Übergangs-Log (`ark: facend: phase X -> Y`)
  - Zentraler NPC-Slot-Verwalter (prüft lebende Chrs & `chrnum`-IDs, verhindert Leichen-Slot-Klau)
  - `facend_reset_all()` sauber in `portArkRtReset` (Level-Load & Restart) eingehängt
  - `ark_finale` spawnt Bond jetzt in **Raum 59** mit Blick auf Raum 60 (alter Tür-Spawn bleibt als `ark_finale_door`)
  - Smoke-Test `GE_ARK_FIN59` inkl. Abort & Restart auf 007 (`d3`) grün
- [ ] **0.5** Blender-5.3-Animationspipeline aufsetzen (GE-Guard-Rig, 3D-Raumreferenzen, Exporter & `.blend`-Vorschau)
- [ ] **Paket 1** Film-Start (Räume 50–62 Boden + Raum 60 Bodenluke + Alec kriecht raus + Wissenschaftler in 62 + Warten an Decoder-Tür)
- [ ] **Paket 2** Versiegelung, Alecs Sprint & 2 kurzsichtige Raum-65-Wachen auf Südbalkon (Treppen-Kugeln + Sturz über Texturgeländer)
- [ ] **Paket 3** Zeitgesteuerte Glasraum-62-Salve, dauerhafte Glas-Einschusslöcher bis Glasbruch, Sprung durch 311/312
- [ ] **Paket 4** Decoder-Tür-Sprengung, Sturm (~5 Wachen + unsterblicher Ourumov), Geiselnahme -> Facility X, Rolltor 70 & Runway-Türen 57/58 erst nach Schuss auf Alec öffnen
- [ ] **Bonus 5.1 / 5.2** Langer Facility-Vent-Schacht ab Raum 60 (Body Armour + starke Waffe) / MIDI-Musikübergänge

## 3. Verifizierte Koordinaten & Geometrie-Fakten
**Koordinaten-Regel (wichtig!):** GoldenEye 007 ist rechtshändig mit `+Y` nach oben. Blick Richtung Norden (`+Z` oben): `+X` ist **links (West)**, `-X` ist **rechts (Ost)**.

- **Raum 59 `ark_finale`-Spawn:** Game-Koords `x 2122.6, y -6612.0 (feet), z -446.8`, Room `195` (= Facility Raum 59), Yaw `90°` (Blick nach Westen durch Tür 59↔60 in Raum 60). Stock-Plan-Koords: `x 11097, y -32, z -1987`.
- **Raum 60 Mitte (Position für Boden-Lüftungsklappe):** Game-Koords `x 2040.5, z -446.8` (ca. 82.1 Units westlich vor dem Raum-59-Spawn).
- **Grüner Trigger-Kreis für Raum-65-Wachen (Paket 2):** Stock-Plan-Koords ca. `x 9850, z -4150`.
- **Glasscheiben Raum 62:** Scheiben `311` und `312`.
- **Versiegelte/gesperrte Türen:** Decoder-Tür `61↔68`, Förderband-Rolltor `70`, Runway-Türen `57/58`, Raum-65-Balkontür Prop `69`, alte Galerie-Tür `104` (Pad `132`).

## 4. Umgebung auf Rudeboys PC
- **Spiel-Ordner:** `D:\Games\Project Midas`
- **Git-Mirror für Push:** `D:\GoldenAi\project-midas\.gitmirror`
- **Installierte 3D-/Animations-Tools (verifiziert 26.11.2026):**
  - Blender 5.3: `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe`
  - Cascadeur: `C:\Program Files\Cascadeur\cascadeur.exe`
- **Vorschau-Ablage für `.blend`-Dateien:** `D:\GoldenAi\finale_anims\`

## 5. Verbindliche Projektregeln (für alle Bots)
1. **Nur Runtime-Hooks im Port-Code** — ROM-Dateien niemals verändern, keine ROM-Daten oder `.exe` ins Git committen.
2. **Spiel niemals selbst starten** (nur wenn Rudeboy explizit „starte“ sagt). Niemals während laufendem Spiel installieren.
3. **Single-Player Story-Mode only**, während der Entwicklung nur auf **007-Schwierigkeit (`d3`)** testen.
4. **Alle Ingame-Texte auf Englisch** (Kommunikation mit Rudeboy auf Deutsch).
5. **Öffentlicher Name:** immer `Rudeboy` in Repo-Texten/Doku.
6. **Kein Force-Push**, `main` nicht anfassen.
7. **Arbeitsteilung:** Wer Prop-/3D-Design (z. B. Bodenluke Raum 60, Vent-Ansatz, Texturen/Blender-Assets) macht, legt Dateien sauber getrennt (z. B. `docs/` oder neue dedizierte Prop-Module) an, damit keine Merge-Konflikte mit `port/src/port_ark_finale_sm.c` entstehen.
