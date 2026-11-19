# control_v2 – Waffenkammer in Control

- Neue Waffenkammer (Raum 94) nördlich der Wachstube (Raum 93).
- Öffnung und Blast-Door-Paar nur in der neuen Nordwand von Raum 93.
- Gleicher Höhlenstil, Materialien und Licht wie in der Wachstube.
- Zwei leere Pads 233/234, keine neuen NPCs, Intros oder KI.
- Originaler Control-Weg, Raum 91, Portal 139 und Türen 181/182 gegenüber control_v1 unverändert.
- ROM-sichere Laufzeit-Erweiterung; keine ROM-Assets geändert.

## Bitte testen
Von der Wachstube nach Norden durch die neue Tür in die Waffenkammer gehen;
Höhlenoptik und Türöffnung prüfen, wieder zurückgehen. Die beiden ursprünglichen
Türen im Startbereich müssen unverändert funktionieren. Weiterhin keine neuen NPCs.

## Technische Prüfung ohne Spielstart
20 Level-Neuladungen im Standalone-Stan-Test; 91 → 93 → 91 sowie 93 → 94 → 93;
Wände außerhalb der Öffnungen geschlossen; vorhandene Props, Pads, KI und Wege erhalten.
Raum 91 bytegleich zu control_v1, Raum 93 nur an der Nordwand geändert.
Nordwand bestätigt bei Z=-492. Maße und Portal exakt nach Entwurf, keine Raumverschiebung.
Abstände: Raum 84: 2; Raum 81: 75; Raum 77: 166; Raum 91: 22 (GE-Einheiten).
Die Türanker werden aus dem leicht schrägen Originalpaar auf die gerade Nordwand
rotiert, der ursprüngliche kleine Tür-Rücksprung bleibt erhalten.

Neue IDs: Raum 94; Portalindex 149 (93 ↔ 94); Props 295/296 (Modell 144);
Boundpads 199/200; gewöhnliche leere Pads 233/234.
