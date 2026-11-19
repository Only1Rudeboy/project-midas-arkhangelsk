# Control v9 — Sentry Gun auf echter Hebevorrichtung, verriegelte Deckenluke, echte 3D-Ventilatoren

Basis: control_v8 + Translation v2.1 (J-Fix 166f4b8) + Level-Namen-Fix (1af2de0).
Maschine, Türen, Wachen Chr 34/35, Teleport `control_wachstube`, Stan/Kollision,
Raum 85, Panel/Alarm/007-Regeln und das Lüftungsbrummen bleiben wie in v8.

## Deckenluke (geschlossen bis zum Alarm)
- Die Decke über dem Geschütz ist jetzt **zu**: zweiflügelige Stahlluke
  (Nieten-Unterseite, Warnstreifen an der Mittelfuge), Scharniere mit
  Scharnierbändern an den Außenkanten, Warnstreifen-Rahmen rund um die Öffnung.
- **Verriegelung:** zwei Riegelbolzen in Gehäusen am Westflügel greifen in
  Schließbleche am Ostflügel; eine Überlappungsleiste deckt die Fuge ab.
- **Warnleuchte** (rot) am Südrand der Luke; blinkt, während die Luke fährt
  und solange der Alarm läuft.

## Hebevorrichtung
- Das Geschütz hängt an einem **Schlitten** (Trägerplatte, Abstandshalter,
  Gleitschuhe, Flansch fürs Geschütz) an **Führungsschienen** an der Süd- und
  Nordwand des Schachts und an einem **3-stufigen Teleskop-Hydraulikzylinder**
  mit Kopfplatte an der Schachtdecke. Nichts schwebt mehr.

## Ablauf bei Alarm (jeder Alarm, alle Schwierigkeitsgrade)
1. 0,0–0,5 s: Riegel fahren zurück
2. 0,5–1,6 s: Ostflügel schwenkt nach oben in den Schacht,
   0,8–1,9 s: Westflügel (versetzt, damit die Flügel an der Fuge nicht kollidieren)
3. 1,9–3,9 s: Schlitten fährt mit dem Geschütz 100 Einheiten herunter
   (Zylinderstufen fahren mit aus)
4. erst dann: Geschütz aktiv (zielt, feuert)
- Vorher ist das Geschütz **unverwundbar und durchschießbar** (PROPFLAG_INVINCIBLE,
  PROPFLAG2_SHOOTTHROUGH), inaktiv und sieht Bond nicht. Die Flags werden am
  Ende genau zurückgesetzt.
- Offline-Kollisionsprüfung (13 Prüfungen über den ganzen Ablauf, alle 4 Ticks):
  Flügel/Riegel/Schlitten/Zylinder/Geschütz berühren weder Schacht noch einander.

## Ventilatoren
- Die flachen, per Textur gedrehten Scheiben sind ersetzt durch **echte
  3D-Lüfter**: Gehäuse mit Ringöffnung und Lippe, Lüfterrohr, Rückwand, Motor
  mit Deckel, 3 Statorstreben, 5 verwundene Rotorblätter auf Nabe mit
  Nasenkegel, Schutzgitter (4 Speichen, Ring, Mittelscheibe) davor.
- Die Rotoren drehen wirklich (Vertex-Rotation um die Achse, 100°/s); der
  zweite Lüfter ist eine halbe Blattteilung versetzt. 007-Panel: Auslaufen in 3 s.

## Technik / Sicherheit
- Alle beweglichen Teile sind ein zusammenhängender Block am Ende von Raum 93s
  Vertexliste (785 Vertices, 8 Gruppen); nur diese werden geschrieben, nur wenn
  sich etwas ändert (Lüfter nur, wenn Raum 93 gezeichnet wird). Danach werden
  die BG-Trefferboxen der betroffenen 58 Vertex-Batches neu berechnet (Kugeln
  und Sicht treffen die Teile dort, wo sie gezeichnet sind) und der
  Raum-Cache verworfen.
- Raum-Neuladen wird erkannt und die aktuelle Stellung neu aufgetragen.
- **Fail closed:** hat jemand anderes einen beweglichen Vertex verändert oder
  passt die Batch-Tabelle nicht, bleibt die Luke zu und das Geschütz oben,
  geschützt und inaktiv (Log-Zeile).
- Einschusslöcher auf beweglichen Teilen (Luke/Schacht, Rotorscheiben) werden
  entfernt, damit sie nicht in der Luft hängen.
- Weiter nur Runtime-Hooks in `port_controlpatch.c`, ROM unverändert,
  GE_ROMDATA_FALLBACK=OFF. Raum 93: 3500 Dreiecke, 4694 Vertices, DL 13576 Byte.
