# Bunker 3 v28 – Phase 1 (Runtime-Hooks)

Branch `v28-bunker3` (Basis 49ad6e6), nur lokal, nichts gepusht, Spiel nie gestartet, ROM unverändert.
Eingemergt: Designer ef70147 + 9f7280a, NPC-Bot v8 a192467.

## Erledigt
- **MAX_PROPS 600 → 1024** (a11dd90). Audit: Lookup- und On-Screen-Listen auf MAX_PROPS+1, Raum-Prop-Chunks 256 → 512 (ein Define).
  Bug im Stock-Code gefunden: Die Free-List hat nach einem vollen Level einen veralteten prev-Zeiger wiederverwendet. Behoben.
  Spitze laut NPC v8 auf 007: 531/1024. PORTMAX 255, MAXROOMCOUNT 150 (B3 braucht 139). Stan-Region-Slots sind auf dem PC ungenutzt.
- **Gitter-Bolzen:** Nur die Uhr-Laser (Item 23) können sie zerstören. Tagging-API `b3vBoltTag/BoltOf`; 96/96 Bolzen werden beim Levelstart über ihre Position getaggt.
  Positionen kommen datengetrieben aus `b3_meta.json` (gen_meta.py), B1/G5 sind nicht eingebaut.
  Sind alle 4 Bolzen weg, geht einmalig `b3gdOnGrateOpen(g)` an die Wachen.
  Laser-Reichweite 161,8 BG; alle View-Pads liegen darin (amb1 153 BG ist knapp).
- **Sniper-Kegel in Bunker 3 entfernt:** B1_sniper → B1_maptable als Gewehrwache, O2_gallery bleibt ein 007-Sniper ohne Kegel.
- **O7-Rettung:** kein 20-s-Limit. Das Zeitfenster SA 1,5 / 00 1,0 / 007 0,7 s startet, sobald Bond am View-Pad steht oder den Gefangenen bzw. die Wachen sieht.
- **Licht:** Lampen lassen sich zerschießen, die Raumhelligkeit wird über Vertex-Faktoren gesetzt.
  Dunkle Räume senken die Sicht (über v8 `b3hRoomDark`, kein doppelter Faktor).
  Alarm: LIGHTOP-Puls und rote Tönung über Vertexfarben, kein Bloom.
- **Portal-Akustik:** Graph-Distanz, Schächte gedämpft, Sonderregel nah am Gitter. Hook in `sub_GAME_7F053894`.
- **Schritte:** Bodenmaterial pro Raum/Zone, Frame-Tabelle (Stock-Fallback auf 1/4 und 3/4), Bond-Schrittlänge 220 BG / 5.
- **Schnee** (S3K, Außenräume) und **Atem** (kalte Räume); Lüfter D2c dreht, die Lampe flackert mit.
- **Nebel/Himmel:** Surface-Nebel in S3K/S3T, auch im Intro; sonst bleibt der Bunker-Nebel. Er wird nach Bonds Raum umgeschaltet.
- **Intro-Kamera:** icam0 → icam0b mit Train-Länge (c2). Hat ein Pad keine Kachel, wird die Kachel von S3_start genommen.
- **Ducken:** In den 322 Crawl-Kacheln wird automatisch gehockt.
- **Merge-Bugs behoben:**
  - Keine Wachen, Schlüssel oder Ziele, weil die Stock-Templates fehlten → `portBunker3StockDefs`.
  - Schlüssel lagen auf dem Bunker-2-Pad 49 → jetzt auf S3_start.
  - Die Türnummern hatten sich geändert → Alias-Schicht (146 Namen, geprüft gegen geo.h; nur noch für die v27-Tools).
- **NPC v8:** gemergt; `-DB3V8_MAIN_HOOKS` ist gesetzt. Hooks in `port_b3v28_hooks.c`:
  - echt umgesetzt: RoomDark, Danger (Granate/Mine im Raum), DoorOffRest, BondAimsAt (Auto-Aim-Ziel);
  - Taschenlampe und nasse Fußspuren: noch No-Op mit Log.
- missing-braces in port_bunker3_game.c und sign-compare in der Glue behoben (strenges -Werror-Gate).

## Tests (offline)
- `port/tools/bunker3_v28/test.sh`: sniper 18, rescue 29, b3v 55, props 10, glue 22 – alle PASS, Logs O0/O2/ASan identisch.
- `port/tools/bunker3_npc_v8/test.sh`: check_v8, v8 214, sim 36, compile_check – PASS.
- Regress: bunker3_v27, v27_4_menu, light_v23, flood_v26, sight_v17 und control_v16 PASS.
  - v27_4_guards FAIL: Die Tabelle ist jetzt v8 (ersetzt durch den v8-Test). Außerdem hat das LD den Look von L1_post1 geändert.
  - v27_4_portmax FAIL: veraltet unter Standalone, weil kB3Patches entfernt wurde.
- Windows-Cross-Build (mingw i686, clean): 0 Fehler, 23 Warnungen – dieselben 23 wie die Basis.
- Designer-`compile_check.sh` grün. Von `test_runtime.c` hängt nichts ab.

## Offen
- Taschenlampenkegel (nur Log; ein neues Licht widerspricht dem N64-Look, braucht eine Entscheidung). Nasse Fußspuren, `b3hNearMiss`, `b3gdOnShotThroughGrate`.
- Anims 52–55 sind noch nicht im Enum: Die Daten fehlen, und PORT_ANIMEXT endet bei 51. Bunk-Liegen läuft so lange über den Fallback.
- Pincer → Gather nicht umgesetzt.
- Der LD-Fix-Commit auf 9f7280a wird gemergt, sobald er da ist. Danach: `gen_meta.py > port/src/port_b3v28_meta.h`, `gen_aliases.py`, Tests.
- Alles ist ungetestet im Spiel.

## Daten, die noch fehlen
**LD**
- Listen der Außen- und Kalträume (Schnee/Atem); bisher nur S3K/S3T.
- L1_post1-Look bestätigen: (-0,5603, -0,8283) statt (-0,4472, -0,8944).
- Konvention für die Normale der Deckengitter: n = (0,-1,0) widerspricht dem Kommentar „ra → rb“.
- Kamine an M7/A1/L3/D6_grate_y: bestätigen, dass sie gewollt sind.
- Monitor-Positionen in b3_meta.json.
- Fix-Commit für die B1/G5-Gitter.

**Animation-Bot**
- Anims 52–55 (Bunk liegen/aufstehen u. a.).
- `b3_footsteps.txt` im Format `anim <id> <frame> [<frame> …]` pro Zeile.
- Mundpunkt (Offset) für den Atem.
- Schritt-SFX pro Material.
