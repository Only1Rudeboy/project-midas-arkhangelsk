# control_v5 – Control-Räume bei ROM-Daten aktivieren

## Ursache und Fix

Control war das richtige Level (Stage 23). Der Laufzeit-Patch erwartete exakt
148 Stock-Portale aus den alten Test-Fixtures. Die originale ROM-BG-Tabelle
`bg/bg_arec_all_p.seg` enthält aber 141 Einträge bis zum NULL-Terminator.
Deshalb meldete v4 `BG baseline mismatch; stock level kept`, ließ die Räume
93/94 deaktiviert und zeigte beim Konsolenbefehl irreführend „only in Control“.

v5 zählt die vorhandenen Portal-Einträge und hängt die Verbindungen 91↔93
und 93↔94 am tatsächlichen Tabellenende an: bei dieser ROM an 141/142,
bei den alten 148er-Fixtures weiterhin an 148/149. Keine neue feste
141er-Annahme im Laufzeit-Code. Raumzahl 92, freie Primary-Mapping-Slots
93 UND 94, vorbereitete Stan-Daten und Kapazität für zwei Portale plus
Terminator bleiben zwingende Sicherheitsprüfungen. Ablehnungen und Erfolg
loggen die relevanten Zahlen; der Konsolenbefehl unterscheidet falsches
Level von geladenem Control mit noch nicht aktiven Zusatzräumen.

## Unverändert

Räume 93/94, Pads 231–234, Türen, Wachen Chr 34–37 und deren D5Ks,
Stan-Naht/Westwand und Teleport-Landepunkte sowie sämtlicher Train-Code.
Keine Änderungen an `assets/obseg`-C-Dateien; Release mit
`GE_ROMDATA_FALLBACK=OFF`. INI bleibt unverändert. Das Spiel wird weder
beim Erstellen noch vom Installer gestartet.

## Prüfung

Alle vier Control-Testgenerationen werden neu gebaut. Laufzeit-Prüfungen
verwenden jeweils 10 Reloads mit 148 und 10 mit 141 Portalen, prüfen
Kapazitätsgrenzen, belegte Räume, leere/fehlende Tabellen und Preflight.
Zusätzlich läuft die echte, aus der lokalen ROM extrahierte Control-BG durch
den Produktions-Konverter und BG-Hook: 141 Stock-Einträge unverändert,
Portale 141/142 und Terminator 143, Räume live, Setup/Guards und
Konsolen-Teleport einschließlich Fehlertext-Prüfung. Offline, ohne Spielstart.

## Installation

Nur bei beendetem ProjectMidas und exakt der auditierten control_v4-EXE.
ZIP und Payload werden per SHA256 geprüft. EXE und `midas.ini` werden unter
`D:\GoldenAi\ge_control\v5\backup_before` gesichert; Archiv unter
`D:\GoldenAi\ge_control\v5`. Nur EXE und dieser Changelog werden kopiert.
