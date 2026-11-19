# Control v7 — Lüftungsraum (Raum 93) nördlich von Raum 85

Auf Rudis Wunsch (blau markiertes Quadrat, grüne Striche an der Nordwand von 85):

- **Entfernt:** die v1–v6-Räume 93 (Wachstube) und 94 (Waffenkammer) westlich von
  Raum 91 komplett: Geometrie, Stan, Portale, die vier Model-144-Türen
  (Boundpads 197–200), Pads 231–234, Wachen Chr 34–37 mit D5K, alte Teleportziele.
  Raum 91 ist wieder Stock (kein BG/Stan-Override mehr).
- **Neu: genau ein Raum 93** im Innenhof nördlich von 85 (AABB X −1491…−1161,
  Z 158…453 plus Türtunnel ab Z 142, Y 0…301). `g_MaxNumRooms` = 94, kein Raum 94.
  Bauart wie Raum 85: dieselben Wand-/Pfeiler-/Rostpanel-/Rohrpanel-/Warnpanel-
  Dreiecke, Texturen, UVs und Vertexfarben, Felsdecke auf Höhe 301 (Buckel 306),
  Boden 0x8D8 mit gleicher UV-Abbildung.
- **Blast Door** (Natalyas Tür, Modell 176 PROP_VERTDOOR, 113 × 151) genau
  zwischen den grünen Strichen (X −1405…−1292) in einer neuen Öffnung der
  Nordwand von 85; ein Portal 85↔93. Unverriegelt (keyflags 0), sonst identisch
  mit Stock-Tür 196 (Tempo, Autoclose 900, Sound 3, NO_PORTAL_CLOSE).
- **Sentry Gun** (Roof Gun Modell 98, Klon der Roof Gun von Raum 85) an der Decke
  in der linken oberen Ecke von Rudis Bild (NO-Ecke), zielt anfangs auf den
  Bereich hinter der Tür. Lädt auf allen Schwierigkeitsgraden.
- **2 Wachen** Chr 34/35 (Vorlage Chr 10: Body 0, AI 2, Health 10, Reaction 100,
  MP5K) auf Pads 231/232, beide mit Blick zur Tür.
- **Lüftungsanlage:** zentrales Lüftungsgerät (genietetes Stahlgehäuse auf
  Sockel, 2 Ventilatoren + Bedienfeld zur Tür, Ansauggitter hinten und seitlich),
  darauf je ein Übergangskasten mit Flansch und ein runder Kanal (Zuluft und
  Abluft) mit Versteifungsring bis in die Felsdecke (Deckenkragen).
- `control_wachstube` (Name unverändert) setzt Bond direkt hinter die Blast Door
  in Raum 93, Blick in den Raum.
- Alle v5/v6-Schutzmechanismen bleiben: Portal am Live-n (141), Scale-Erhalt
  nach spätem `stanLoadFile`, Floor-Preflight aller neuen Pads mit echtem Finder,
  Fail-closed-Rollback (Stock-Stan, Index, Scale), ehrliche Logmeldungen.
- Train und alle anderen Level: unverändert, BG-Hook ist dort jetzt still.
