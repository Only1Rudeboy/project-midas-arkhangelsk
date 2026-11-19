# Control v10 — Sentry Gun in Raum 93: Rundumsicht und echte Sichtlinie

Basis: control_v9 (von Rudi am 2026-11-09 installiert). Alles aus v9 bleibt
unverändert: Hebevorrichtung, verriegelte Luke, Ablauf bei Alarm, 3D-Lüfter,
Brummen, Panel/007-Regeln, Wache 3, Teleport, Level-Namen.

Betrifft **nur das eine Deckengeschütz in Raum 93** (unser Laufzeit-Record
`s_cpGunRec`, erkannt am Zeiger, nicht an Nummern), **alle Schwierigkeitsgrade**
(wie das Geschütz selbst). Alle anderen Geschütze und alle Wachen im Spiel
bekommen exakt das Stock-Ergebnis zurück.

## Rundumsicht (360°)
- Sobald das Geschütz unten und aktiv ist, wird das Stock-Flag
  `PROPFLAG_INMOTION` gesetzt (das Stock-Geschütz setzt es selbst erst nach
  dem ersten Sichtkontakt). Damit fällt der ±70°-Blickkegel nach Südwest weg.
- Sichtlinie ist weiterhin nötig: Rundumsicht heißt nicht durch Wände sehen.

## Echte 3D-Sichtlinie (Fallback)
- Zuerst läuft der Stock-Test (Bodenlinie über Stan-Kacheln, auf Höhe des
  Geschützes) unverändert. Nur wenn der scheitert, prüft v10 einen echten
  Strahl vom Drehpunkt des Geschützes (8 Einheiten unter dem Pad) zu
  Bonds Brust (20 Welt-Einheiten unter den Augen, wie das Stock-Geschütz zielt):
  - durch die Level-Dreiecke mit dem Projektil-Test des Spiels
    (`bgTestBulletHitBackground`, die Live-Vertices samt Luke/Schlitten),
    Räume 93 und 85;
  - Objekte, Türen, Wachen, Pfadsperren (CDTYPE 0x1B wie Stock) blockieren,
    jetzt in 3D: geblockt, wenn der Strahl an der Kreuzung innerhalb der
    Höhe des Objekts liegt (Glas ist ein Objekt und blockt wie bisher).
- Bond muss in Raum 93 stehen, oder in Raum 85 bei offener Blast Door, und
  der Strahl muss durch die Türöffnung gehen. Andere Räume: nie.
- Nie nach oben in den Lukenschacht.
- Das Ergebnis setzt dieselbe Stock-Variable `hasLineOfSight`; daraus folgen
  Zielen, `is_active` und Feuern genau wie beim Stock-Geschütz. Die
  Feuer-Entscheidung benutzt also dieselbe Sicht.
- Höchstens ein Strahl pro 4 Ticks, außer Bond bewegt sich mehr als 6 Einheiten.

## Sicherheit
- Eingefahren (Luke zu, Alarm noch nicht gelaufen, oder Animation
  fail-closed) bleibt alles wie v9: unverwundbar, durchschießbar, inaktiv,
  sieht nie; der Hook gibt dort nur den Stock-Wert durch.
- Räume 93/85 nicht geladen (keine Vertices/Trefferboxen) → Stock-Ergebnis.
- Anderes Level → Stock-Ergebnis.
- Position, Ausrichtung und Ruhelage des Geschützes unverändert (Problem
  „Lauf in der Wand“ nicht verschlimmert; Offline-Prüfung: beim Zielen auf
  sichtbare Positionen steckt der Lauf nirgends in Geometrie, v9 und v10 je 0).

## Log-Zeilen
- `control_v10: roof gun 360 deg awareness on (still needs a clear line of sight)`
- `control_v10: roof gun 3D sight on (floor test first, then a real ray to Bond's chest)`
- `control_v10: roof gun sees Bond (stock floor line)` / `(3D line, room 93)` / `(3D line, room 85)`
- `control_v10: roof gun lost Bond (<Grund>)` — Grund: level geometry,
  object/door/guard, blast door closed, not through the doorway,
  Bond outside room 93/85, rooms not loaded, above the gun, beyond aim distance
- (höchstens alle 0,5 s eine Sicht-Zeile)
- `GE_SNDDBG=1`: die Stock-Zeile `ge: agstat … los=… active=…` bleibt.

## Tests (offline, echte ROM-Daten, O0/O2/ASan+UBSan)
`port/tools/control_v10/test.sh <rom>`: alle v9-Tests plus v10:
- Bodenraster Raum 93 (2312 Punkte, stehend/geduckt): v9 sah 56 %, v10 73 %
  (stehend) / 69 % (geduckt). Im Umkreis von 120 um das Geschütz:
  v9 433/618, v10 617/618. Rest liegt im Schatten des Maschinenblocks.
- Frühere tote Winkel N/O/SO unter dem Geschütz (6 Punkte, stehend+geduckt): alle gesehen.
- Tür zu: 3D-Strahl sieht nichts in Raum 85. Tür offen: nur durch die Öffnung.
  Räume 80/87/88/90/91: nie. 882/882 Strahlen hinter die Wände von Raum 93 geblockt.
- Hohe Kiste auf der Linie blockt, niedrige darunter nicht; Türprisma blockt.
- Eingefahren nie gesehen; andere Geschütze = Stock; Räume nicht geladen,
  Animation fail-closed, anderes Level, Gierwinkel-Grenzen → Stock.
