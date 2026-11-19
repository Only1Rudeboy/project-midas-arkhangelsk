# Control v11 — Sentry Gun in Raum 93: Kugeln fliegen auf der echten 3D-Linie

Basis: control_v10 (von Rudi am 2026-11-09 installiert). Alles aus v9/v10
bleibt: Hebevorrichtung, Luke, Lüfter, Rundumsicht, 3D-Sicht.

## Ursache der „unsichtbaren Wand“
Das Stock-Geschütz verfolgt seine Kugeln nicht in 3D. Pro Schuss (propobj.c):
1. Mündung = Modellpunkt am Lauf (nur wenn auf dem Bildschirm), sonst die
   Prop-Position.
2. Von dort läuft ein **Bodenlinien-Test über die Stan-Kacheln** (nur Türen
   zählen) entlang der waagrechten Zielrichtung.
3. Wo diese Linie die begehbare Fläche verlässt (Rand des Maschinenblocks,
   Stan-Rand der Säule, der innen vor den Wänden liegt), **endet der Schuss**:
   Endpunkt = Punkt der Ziellinie über dieser Kante, minus 26.
4. Bond nimmt nur Schaden, wenn er näher ist als dieser Endpunkt.
Es gibt keine Trefferwürfel; Zielgenauigkeit = Schwenk ±0,8·Zielgrenze.
Vom Deckengeschütz aus ist diese Bodenkante eine unendlich hohe, unsichtbare
Wand. v10 hat die *Sicht* in 3D geprüft (deshalb dreht es sich und feuert),
die *Kugel* aber noch über den Boden: an genau den Stellen, die nur die
3D-Sicht sieht, kam die Stock-Kugel nie an (Offline: 0 von 220 Stellen), auch
in ~40 % der übrigen Stellen nicht. Die Kugeln des Spielers dagegen laufen
über den echten 3D-Test gegen Level-Dreiecke und Objekte – daher konnte Rudi
das Geschütz immer treffen.
Nicht die Ursache: Hatch/Schlitten-Geometrie, das Upside-down-Flag, der Raum
des Props (93, richtig).

## Fix (nur dieses Geschütz, alle Schwierigkeitsgrade)
- Nach der Stock-Schusslinie ersetzt `portControlGunShot()` deren Endpunkt
  durch den ersten Treffer einer **3D-Kugellinie** entlang der echten
  Zielrichtung: Level-Dreiecke der Räume 93 und 85 (derselbe
  `bgTestBulletHitBackground` wie die Sicht, Live-Vertices inkl. Luke) und
  Objekte/Türen/Wachen/Pfadsperren (gleiche Regeln wie die Sicht).
  Wände, zue Blast Door und Objekte blocken weiter; nie nach oben in den Schacht.
- Sicht und Schuss starten jetzt auf derselben Linie (Ziellinie des
  Geschützes ab `runtime_pos`, höchstens auf Drehpunkthöhe).
- Treffsicherheit, Schwenk, Kadenz (30/s), Schaden und Abstandsabschwächung:
  Stock. Leuchtspur und Funken gehen bis zum echten Treffpunkt.
- Andere Geschütze, eingefahrenes Geschütz, anderes Level, Räume nicht
  geladen, Animation fail-closed: Stock-Endpunkt unverändert.

## Tests (offline, echte ROM-Daten, O0/O2/ASan+UBSan)
- Raum 93, alle gesehenen Stellen (stehend 1698, geduckt 1590): Stock-Kugel
  erreicht Bond bei 61 % / 66 %, v11 bei 100 % / 100 %; nur per 3D-Sicht
  gesehene Stellen: Stock 0/220 bzw. 0/112, v11 220/220 bzw. 112/112.
- Frühere tote Winkel N/O/SO: v11 trifft überall.
- Tür zu: 0/874 Schüsse nach Raum 85 kommen an. Tür offen: 159 von 161
  gesehenen Stellen getroffen, nur durch die Öffnung.
- Räume 80/87/88/90/91: 0/142 Schüsse kommen durch. Hohe Kiste blockt, niedrige nicht.
- Stowed/anderes Geschütz/Aufwärts/Räume nicht geladen/fail-closed/anderes
  Level: Stock-Schuss unverändert.

## Log-Zeilen
- `control_v11: roof gun shots follow the 3D bullet line (level triangles + objects/doors), not the floor edge`
- `control_v11: roof gun shot line clear to <n> units` bzw.
  `control_v11: roof gun shot line level geometry room 93 at <n> units`
  (/ `room 85` / `object/door/guard`), höchstens alle 2 s
- alle control_v9/control_v10-Zeilen bleiben; `GE_SNDDBG` agstat bleibt.
