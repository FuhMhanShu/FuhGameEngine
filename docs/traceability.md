# Anforderungen und Nachweise
### FPS-02C: Primäraktion

`player_mouse_look` prüft die Freigabe der opt-in Primäraktion; Desktop- und expliziter Skriptpfad. Spiel-Smoke und reale Hardwareprüfung separat. [Konzept](concepts/relative-mouse-look.md).
### FPS-02B: Blickabfrage

`runtime_eye_aim` prüft die CPU-Auswahl und Verdeckung mit bestehender Ray/AABB-API. Aktuelle Fixed-Step-Probe im Player; End-to-End-Spiel-Smoke und redaktionelle Darstellung offen. [Konzept](concepts/eye-aim.md).
### FPS-01C: Sprint

`physics_character_controller` prüft die neutralen/erhöhten Laufgeschwindigkeiten, normierte Diagonalen, Freigabe und Kollision (Legacy und native Physik falls verfügbar). Die Desktop-Eingabe und `PlaySession` verwenden denselben ticklokalen Controller. Keine eigene Kollisionsmethode. [Konzept](concepts/character-sprint.md).

### FPS-01D.1: Ducken-Kollision

`physics_character_controller` prüft die verkleinerte Kapsel und Aufstehfreiheit (Legacy und gemeinsamer Runtime-Pfad mit nativer Physik falls verfügbar). Keine neue Physikmethode. [Konzept](concepts/character-crouch.md).


Stand: 20.12.2026 (Zeilen M5/M6/M7/M8/M9/M10 ergänzt). Referenz des hardwaregeprüften M2-Bestands:
`774028c323ab2765f4955c88a63b89f3a7160d88` (Main nach PR #17).
Die folgenden Nachweise sind Teilabnahmen, keine pauschale Behauptung, alle
Anforderungen der jeweiligen Etappe seien erfüllt.

| Anforderungsbereich | Nachweis im Referenzstand | Rest |
| --- | --- | --- |
| RB-1–RB-3, QS-1 | CMake, `examples/package_consumer`, `tools/check_layering.py`, CI `.github/workflows/build.yml` | geplante Einzelmodul-Ziele |
| RT-1, RT-2, RT-4, RT-8 | `headless_application`, `gameplay_fixed_step`, `engine_configuration`, `gameplay_random_stream` | weitere Runtime-Features, vollständiger Replay |
| SYS-1–SYS-3 | `entity_registry`, `entity_scene_binding`, `entity_system_schedule`; [ADR 001](adr/001-entity-registry.md) | Jobs, Inspector und umfassende Reflexion |
| PHY-1–PHY-6, CAM-1 | `physics_character_controller`, `fuhgame_walk_world --seed 42 --once`; [ADR 002](adr/002-kinematic-character.md) | native Kapsel-Sweeps und dynamische Mitfahrt: `physics_dynamic_bodies`, `tools/editor/smoke.py` (P3.7); weitere Kamera-Rigs, Schwimmen und vollständige Kollisionsabnahme offen |
| TIER-4, TIER-5, PI-1/PI-6 | [Pi-5-Hardwarebericht](spikes/pi5.md); Desktop-GL 3.1, V3D, Terrain-, Character-, Streaming- und Avatar-Readback | vollständige Feature-Matrix/FPS; [Pi 4](spikes/pi4.md) offen |
| LIC-1, LIC-3 | [LICENSE](../LICENSE), [LICENSING](../LICENSING.md), [THIRD_PARTY](../THIRD_PARTY.md), [ADR 007](adr/007-lizenz-polyform.md) | Export-Attribution in M10 |
| ED-8 (Teil) | [Projektmanifest v1](concepts/project-manifest.md), Unit-Test `project_manifest` und Paket-Consumer | Projektbrowser, Import, Modulregistrierung und vollständige Asset-Validierung |
| ED-2, SYS-4–SYS-6 (Teil) | [Komponenten und Prefabs v1](concepts/prefabs.md), Unit-Tests `project_prefab`, `project_scene_prefab`, Paket-Consumer | GPU-Fachadapter, Inspector, Migration, verschachtelte Prefabs und Performance-Abnahme |
| Level-Dokumente (M3.3, Teil) | [Level v1](concepts/levels.md), Unit-Test `project_level`, Paket-Consumer | Fachgeneratoren, Editor-UI, vollständige Projektvalidierung und Performance |
| Editor-Shell / KI-Commands (M3.4, Teil) | [Editor](concepts/editor.md), Unit-Test `editor_session`, Ubuntu-Framebuffer/MCP-Smoke | vollständige Asset-/Komponentenbearbeitung, Gizmos, Play-Isolation, Performance |
| ED-3, ED-16 (Teil): Commands, Undo/Redo, Transaktionen, Löschen/Duplizieren, Drag-and-Drop/`level_place` (M3.5) | [Editor](concepts/editor.md), Unit-Test `editor_session` (Batch-Rollback, Undo/Redo, Log, Replay, History-Grenze, Delete/Duplicate auch für generierte Inhalte, Place), Ubuntu-Framebuffer/MCP-Smoke mit simuliertem Drag-and-Drop | Erzeugen neuer Entities/Komponenten, Play-Isolation, fehlerhafte Importdatei |
| ED-10 (Teil), U-18: Geo-Import als Level-Welt (M3.5) | [Level v2](concepts/levels.md#geo-welt-v2), [Geo-Import](concepts/editor.md#geo-import-overpass-api), Unit-Tests `project_level` (v1-Migration, Welt-Validierung) und `editor_session` (Offline-Fixture; Ortsformen `place` via injiziertem Resolver und `center`+`radiusMeters` samt Validierung), manueller Lauf mit Live-Terrain | Live-Overpass-Nachweis, Wasser/Materialien in der Vorschau, Performance |
| Player-Laufzeitstart (Teil von Schritt 7) | `fuhgame_player examples/geo_demo --once` und `examples/editor_demo --once` (CI, GL 3.1): Projekt laden, Geo- bzw. flache Welt, Streaming-Kollision, Bewegung, Tiefen-Readback | Prefab-Meshes, Spawn-/Kamera-Komponenten, Export ohne Quellassets (M10) |
| ED-1, ED-4 (Teil): Play/Pause/Step/Stop (M3.5) | [Editor](concepts/editor.md#play-sitzung), Unit-Test `editor_session` (Isolation von Dokument/History/Dateien, Pause, Einzelschritt, Freigabe), MCP `game_*` | Übernahme von Laufzeitänderungen, `entity_*`/`world_set` |
| ED-10 (Teil), GEN-R6 (Teil), U-16: Dungeon als Level-Welt (M3.6) | [Dungeon-Welt](concepts/levels.md#dungeon-welt-v2), [Editor](concepts/editor.md#dungeon-generator), Unit-Tests `project_level` (Roundtrip, Bereichsprüfung) und `editor_session` (gleiche Parameter → gleicher Graph, anderer Seed → anderer, Undo, Spielen mit Wandkollision), `fuhgame_player examples/dungeon_demo --once` unter GL 3.1, Editor-Smoke klickt „Erzeugen“, „Würfeln“ und einen Raum-Override im Reiter „Räume“; Override-Bindung an den Raumgraphen (`editor_session`), Türen blockieren/öffnen/kein Schließen auf der Figur (`editor_session`); Spawn-Regeln: Roundtrip/Validierung (`project_level`), Spawns auf Sockeln, Tag-Regel im Bossraum, Instanzen im Spiel, Undo (`editor_session`); Editor-Smoke fügt im Reiter „Räume“ eine Spawn-Regel hinzu und löscht sie; Raumtyp-Override: gleicher Graph, neue Rolle, Ein-/Ausgang abgelehnt, Spawn-Regeln folgen, Undo (`editor_session`) | Schlüssel/Bossraum-Logik |
| Bedienbarkeit (M3, Teil): deutsche Editor-Oberfläche, Reiter-Layout, Hilfe, Tastenkürzel, Tutorials | [Tutorials](README.md), [Editor](concepts/editor.md#m34-erste-editor-shell-und-ki-bedienung), Editor-Smoke bedient die Oberfläche über deutsche Beschriftungen (`--click „Erzeugen“` usw.) | Nutzertest mit Kindern, weitere Sprachen |
| ED-10 (Teil), CON-2 (Teil), U-17: Epochen-Objekte (M3.6) | [Epochen-Objekte](concepts/editor.md#epochen-objekte), [`prop.period`](concepts/prefabs.md#epochen-objekte-propperiod), `editor_session` (Katalog, Validierung ohne Dateien, Anlegen + Platzieren, Wiederverwendung, kein Überschreiben, Welt-AABB, Kollision in der Play-Sitzung, Undo/Redo, Speichern/Öffnen), Editor-Smoke zieht zwei Objekte aus dem Reiter „Dinge“ in eine Projektkopie | Türflügel/Deckel als Gameplay, LOD, feinere Kollision |
| CSG-Meshes aus FuhGLCore für NPCs und andere Formen (C++), Hinweis für KI-Modelle | [CSG-Meshes](concepts/csg-meshes.md), [AGENTS.md](../AGENTS.md), Unit-Tests `render_csg_mesh` (Vereinigung, Differenz, Schnitt, gültiges Mesh ohne falsch gedrehte Dreiecke auch bei dünnen und runden Formen, Dreiecksbudget) und `editor_session` (MCP `instructions`) | CSG als Prefab-Daten, MCP-Befehl, Editor-Oberfläche; keine Hardware-Messung |
| ECO-6/PI-5 (Teil): LOD für Meshes und Landschaften, Hinweis für KI-Modelle | [LOD](concepts/lod.md), [AGENTS.md](../AGENTS.md), Unit-Tests `physics_chunk_collision` (Stufen werden kleiner, Kollision unverändert, Straßen bleiben über grobem Gelände), `render_csg_mesh` (LOD-Kette) und `editor_session` (MCP `instructions`), Player-Ausgabe `Landscape LOD` | Objekt-LOD ohne Löcher in Dächern, Pflanzen-Instanzen, Editor, Messung auf echter Grafikhardware und Pi |
| Polygone reduzieren mit Detailschutz (FuhGLCore `reduceMesh`) | [LOD](concepts/lod.md#polygone-reduzieren), [AGENTS.md](../AGENTS.md), Unit-Test `render_csg_mesh` (reduzierter Helm), FuhGLCore `test_simplify` ; Editor-Regler und `prop_set_detail`: `editor_session` (Reduktion, Undo, Kopie, Speichern, Play), Editor-Smoke `editor-detail*` (Vorschau = Ergebnis) | Andere Meshes im Editor, Meshes mit Skelett |
| Lebendige Landschaft (C++/Level): dichte Pflanzen, Wind, Gras, Tiere, Epoche, Wandrelief | [Landschaft](concepts/levels.md#landschaft-pflanzen-wind-tiere-epoche), Unit-Test `project_level` (Roundtrip, Standardwerte, Ablehnung, freie Platzierungen, Dreiecksbudget), Player-Smoke in FuhTowerDefense | Messung auf echter Hardware, Editor-Befehl, Schatten im Wind |
| Module bauen aus: Prop dreht mit der Platzierung und wechselt das Modell, Zahlung mit mehreren Materialien, Ziele ohne Scheibe | [Entwickler](entwickler.md#eigene-modelle-aus-dem-spielmodul), Unit-Test `game_logic` (alles oder nichts), Bauabschnitte in FuhTowerDefense | Kollision, Schaden |
| TD-04 (Teil): Hindernisse zur Laufzeit, auch zerstörbar oder mit Durchfahrt, Wasser gesperrt, gemeinsames Wegfeld, Wegvorschau | [Entwickler](entwickler.md#laufwege-und-spielwerte-td-04-erster-teil), Unit-Test `gameplay_logic` (Feld gegen A*, Sperren, gedrehte Box, Umkehren, schwächstes Hindernis, Einschlagen, offenes Tor, Fluss mit und ohne Brücke), `editor_module_scene` (Einschlagen im Editor-Spieltest), `strategy_view` (überlappende Ziele), Spiellauf in FuhTowerDefense | Kollision mit der Figur |
| TD-05 (Teil): Angriffe, Geschosse, Flächenschaden, Verlangsamen, werfende NPCs, Belagerung mit Fracht (`Landed`), Boss-Bausteine, rollende Körper, schwingende Balken und Explosionen | [Entwickler](entwickler.md#angriffe-td-05-erster-teil), Unit-Test `runtime_combat` (Flug, Vorhalten, Mindestabstand, Fläche, Bremsen und Ende, Werfer hält an, zerstört, geht weiter, Verstärkung, Trefferbericht, Rollstein, Kettenreaktion), Spiellauf in FuhTowerDefense | Teams, Heilung, weitere Statuswirkungen |
| Felder und Kulisse einer Landschaft | [Levels](concepts/levels.md#landschaft-pflanzen-wind-tiere-epoche), `field_mesh.hpp`, `tests/level_test.cpp` (Rundlauf, Grenzen, Gelände, keine Bäume) | Anzeige im Editor, Messung auf echter Hardware |
| Himmel, Wetter, Horizont, Impostors, flache Strategiekamera | [Entwickler](entwickler.md#tageslicht), [Landschaft](concepts/levels.md#landschaft-pflanzen-wind-tiere-epoche), `tools/player/play_weather.hpp`, `tests/strategy_view_test.cpp`, `tests/module_scene_test.cpp` (Startansicht folgt der Drehung der Platzierung), Player-Smoke in FuhTowerDefense | Messung auf echter Hardware, Wolken in „standard“ |
| Straßenbelag, Brücken, Wasser, Tageslicht und Lampen der Landschaft | [Landschaft](concepts/levels.md#landschaft-pflanzen-wind-tiere-epoche), `runtime::Lamp` (`<fuhgame/runtime/spawn.hpp>`), `ModelMesh::lamp`, Lampenschatten (`gl_smoke_render` in FuhGlGraphics), Feldwege (`buildPathMesh`, `buildReliefPath`, Unit-Test `level`), Relief für Modelle (`ModelMesh::materials`), Post-Pass `mood` (`tools/player/mood_pass.cpp`), Player-Smoke in FuhTowerDefense | Lampenschatten im Bild „standard“, Messung auf echter Hardware |
| Erweiterte Modellreliefs, High-Profil | FuhGlGraphics-PR #247; vorhandene Projektion auch für Animationsbilder mit wechselnder Topologie, 7 Materialnamen, PBR-Zellwerte; CPU-Teiltest der Grafikbibliothek (84 Prüfungen) | vollständiger Player-/GPU-Test, Bildzeiten; Routineanpassung vorhandener Verfahren, keine neuen externen Inhalte oder Abhängigkeiten |
| Standard-Renderer auf alter Grafik (unter OpenGL 3.3: drei Lampen, Objekt-LOD; überall: von vorn nach hinten) | [LOD](concepts/lod.md), `tools/player/draw_order.hpp`, Unit-Test `player_draw_order` (Reihenfolge, neuere Grafik ohne Abstriche, Fensterlicht mit Detailstufen) | 30 Bilder je Sekunde auf dem Pi 5: Gebäude zusammenfassen, Lampen außer Reichweite im Shader überspringen |
| Meshes eines Spiels ansehen, ändern, importieren | [Meshes](concepts/meshes.md), [Tutorial 40](tutorials/40-meshes.md), Unit-Test `project_mesh_library` (Import, Skelett und Animationen, beschädigte Dateien, Modul-Meshes, statische Reliefregeln, Farbanpassung, unveränderte Kollisionsbox, Animationsfallback, Undo, Export, fehlende Datei), Editor-Smoke `editor-mesh-*` (Ablage, Änderung, Undo pixelgleich, Player) | Morph Targets |
| Modul-Modelle in Bauansicht und Editor-Spieltest | [Meshes](concepts/meshes.md#modulmodelle-in-bauansicht-und-spieltest), Unit-Test `editor_module_scene` (Vorschau ohne Dokumentänderung, Figur, Turm, Treffer, Klick, Taste) | Detailstufen, Relief, Tageszeit und Lampen im Editor |
| M3-Abnahme, BLD-1 (Teil, Projektvorlage): Neues Projekt | [Neues Projekt](concepts/editor.md#neues-projekt), `editor_session` (Projekt-IDs, Vorlagen, kein Anlegen in belegte Ordner, leeres Projekt → zwei Räume aus Seed → Play → Stop ohne Dateiänderung → Speichern → Öffnen, Dungeon-Vorlage spielbar), Editor-Smoke legt über die Startseite ein Dungeon-Projekt an | weitere Vorlagen (Geo-Ort), Projekt umbenennen/löschen im Editor |
| ED-5–ED-7, ED-9, CON-1–CON-3 | M3 geplant | fachliche Generator-Tests |
| PHY-7, GP-4 (Teil), PHY-9 (Teil), PHY-13 (Teil): Trigger und dynamische Körper | [Spiel-Bausteine](concepts/editor.md#spiel-bausteine), `dynamic_bodies_test` (Fallen und Liegenbleiben, Abprallen, Stapeln zur Ruhe, Wand, Reibung Box gegen Ball, Spieler als Hindernis, bitgleiche Wiederholung, Trigger einmal/mehrfach, Dinge-Filter, Schieben und Meldung über `PlayObjects`), `editor_session` (`body_create`/`trigger_create`, nie überschreiben, Ball fällt und kommt zur Ruhe, Zone meldet genau einmal, Speichern/Öffnen), Editor-Smoke (Reiter „Spiel“, Play mit Meldung), Player zeichnet Körper und meldet Auslöser | Broadphase für 500 Körper, Sensor-/Rotations-CCD (Aktionen: siehe M5-Grundlage) |
| Editor-Orbit-Kamera (M3) | [Konzept](concepts/editor-camera.md), `editor_camera`, EGL-Smoke (inkl. Picking nach Navigation) | Native Desktop-Ereignisse, Geo-Großwelt-Abnahme |
| Direkte 3D-Objektbearbeitung (M3) | [Gizmos](concepts/editor-gizmos.md), `editor_gizmo`, `editor_camera`, EGL-Smoke (Picking, 4 Formate, Verschieben bei 3 Größen, Drehen, Skalieren, Vorschau, ein Command, Undo/Redo, Escape) | Native Desktop-/HiDPI-Abnahme, Mehrfachauswahl, vollständige Dekorationsverdeckung |
| PHY-1–3, PHY-9, PHY-13 (Teil): native 3D-Physikwelt | [Physik-Konzept](concepts/physics-engine.md), `physics_world` (Kräfte, Drehung, Schlafen, Körper/Layers, Entfernen, Wiederholbarkeit, Heightfield, Mesh, Türen/Chunk-Reload und Terrain-Fallback), SDK-Consumer, EGL-Spielplatz mit echten Screenshots | vollständige Kontakt-Ereignisse, Sensor-/Rotations-CCD, Gelenke, Benchmark |
| PHY-9 (Teil): translatorische CCD | [CCD-Konzept](concepts/physics-engine.md#p2--schnelle-körper-continuous-collision-detection-vierte-lieferung), `physics_world` (Konvexformen, Filter, dünne Wände, Heightfield, Mesh, kleine Kugel, Teleport), `physics_dynamic_bodies` (echte Runtime-Brücke), `editor_session` (Default/Opt-out), SDK-Consumer, EGL-Vergleich und Editor-Checkbox-Smoke | Sensor-/Rotations-CCD, Extremwerte und Benchmark mit 500 Körpern |
| CAM-1 (Teil): Kamerawechsel | `physics_character_controller` (Modus-Wechsel, von oben ohne Wandsprung, Augenhöhe, unabhängiger Ego-Nickwinkel ±85°), Taste C in Player und Play-Sitzung; Start-Kamera pro Level (`editor_session` `cameraChecks`) | Überblenden ohne Sprung, weitere Gameplay-Kamera-Rigs |
| PHY-7/9 (Teil): freie Kugelgelenke (P3.8) | [Physik-Konzept](concepts/physics-engine.md#p38--freie-kugelgelenke), `physics_joints`, `project_level`, `editor_session`, SDK-Consumer, GUI/MCP/Player-Smoke mit echten Framebuffer-Bildern | Feder/Dämpfer, Bruchgrenzen |
| PHY-7/9 (Teil): passive Federn/Dämpfer (P3.9) | [Physik-Konzept](concepts/physics-engine.md#p39--federn-und-dämpfer), `physics_joints`, `project_level`, `editor_session`, SDK-Consumer, GUI/MCP/Player-Smoke und reale Framebuffer-Bilder | Rotationsfedern nicht Teil von P3 |
| PHY-7/9 (Teil): brechbare Verbindungen (P3.10) | [Physik-Konzept](concepts/physics-engine.md#p310--brechbare-verbindungen), `physics_joints`, `project_level`, `editor_session`, SDK-Consumer, GUI/MCP/Player-Smoke und reale Framebuffer-Bilder | Materialermüdung und Subtick-Bruch nicht Teil von P3 |
| PHY-1–3, ED (Teil): Physik-Inspector P4.1 | [Physik-Konzept](concepts/physics-engine.md#p41--zentraler-physik-inspector), `project_level`, `editor_session`, installierter SDK-Consumer, GUI/MCP/Player-Smoke und reale Framebuffer-Bilder | Materialvorlagen, Debug und weitere P4-Stufen |
| PHY-2–3, ED (Teil): Kontaktmaterialien P4.3 | [Physik-Konzept](concepts/physics-engine.md#p43--kontaktmaterialien), `project_level`, `physics_dynamic_bodies`, `editor_session`, SDK, GUI/MCP/Player-Smoke, Framebuffer-PNGs | Lightweight-Kontakte approximiert, kein Spieler-Rutschmodell |
| PHY-2–3, ED (Teil): Gelenkgeometrie P4.4 | [Physik-Konzept](concepts/physics-engine.md#p44--gelenkgeometrie), `editor_session`, `editor_gizmo`, SDK, GUI/MCP/Player-Smoke, Framebuffer-PNGs | Bestehende Gelenkarten und kartesische Weltachsen, keine neuen Solver-Constraints |
| PHY-1–3, ED (Teil): Kollisionsformen P4.2 | [Physik-Konzept](concepts/physics-engine.md#p42--kollisionsformen-und-3d-vorschau), `project_level`, `physics_dynamic_bodies`, `editor_session`, SDK, GUI/MCP/Player-Smoke und Framebuffer-PNGs | Compound-/Mesh-Formen, feste Rundkörper und initiale Collider-Rotation nicht Teil von P4.2 |
| PHY-1–3, ED (Teil): Physik-Debug P4.5 | [Physik-Konzept](concepts/physics-engine.md#p45--physik-debug), editor_session, editor_gizmo, SDK, GUI/MCP/Player-Smoke und Framebuffer-PNGs | Lightweight ohne Solverimpulse; keine Terrain-Mesh-Drahtansicht oder vollständige Kraftbilanz |
| AUD-1, AUD-2, AUD-3, AUD-4 (Teil), AUD-6, AUD-8: Ausgabe, Musik, Klang-Dokument, Lautstärke | [Klänge und Musik](concepts/audio.md), [ADR 005](adr/005-audio-backend.md), Unit-Tests `runtime_game_sounds` (Ausgabe über den Audio-Thread, Überblenden, zwei Stimmen zugleich, links/rechts, Beobachtung eines Levels), `audio_system` (auch: Klänge mit 16 Bit im Speicher); `--audio` nimmt auf | Hörprobe auf Windows und macOS, Gerätewechsel, Doppler |
| Klänge erzeugen für KI-Modelle, Editor-Reiter „Klänge“, Ton im Spieltest | [Klänge und Musik erzeugen](concepts/audio-erzeugen.md), [AGENTS.md](../AGENTS.md), Unit-Test `editor_audio_tools`, `editor_session` (114 Befehle) | OGG schreiben, Hörprobe durch Menschen |
| Benchmark in Grafikstufen mit Bericht | [Benchmark](concepts/benchmark.md), Unit-Test `player_benchmark` (Stufen, Auswertung, Bericht) | Messwerte von Pi 5 und Desktop, Browser mit W2 |
| PHY-8, PHY-10 | M4 geplant | Physik-/Input-Abnahme |
| GP-4, GP-12 (Teil), GP-11/ED-11 (Teil): Regel-Baukasten, Spielzustand, HUD (M5-Grundlage) | [Spiellogik](concepts/game-logic.md), `gameplay_logic` (strikte Validierung mit Diagnose je Regel, Schrittbudget, deterministische Ereignisse, Sieg/Timer-Niederlage, Snapshot, Editor-Befehle mit Undo/Redo, Münzjagd im Play-Lauf, Schatzsuche), `editor_session` (Werkzeugliste), Player-Smoke `examples/treasure_hunt --once` | visueller Graph, Untergraphen, Breakpoints/Watch (GP-13), Knotenregistrierung (ED-17) |
| ED-11, ED-17, GP-11–GP-13 (Rest) | M5 geplant | Graph-Editor, Debugger, Registrierung |
| AI-1 (Teil), AI-2 (Teil), AI-6 (Teil), AI-7 (Teil): Navigationsgitter und Figuren (M6-Grundlage) | [Figuren und Navigation](concepts/game-logic.md#figuren-und-navigation-m6-grundlage), `gameplay_logic` (Pfad um eine Wand, Sichtlinie durch Wand blockiert, Verfolgen bis `npc_touch`, bitgleiche Wiederholung, Patrouille, Wächter, Spielstand, `npc_create`, Verstecken hält an, Löschen entfernt Regel, Nachtwache), Player-Smoke `examples/night_watch --once` | AI-3–AI-5, AI-8–AI-10, GEN-R5, Türen |
| AI-3–AI-5, AI-8–AI-10, GEN-R5 | M6 geplant | gestreamtes Navmesh, Hindernisse, Steering, Bevölkerung, LOD, Debug, Klick-Bewegung |
| ANI (Teil): optionale NPC-Übergangsclips | [Mesh-Animationen](concepts/meshes.md#optionale-übergänge-für-npcs), `runtime_npc_motion`, `editor_module_scene` (CPU-Auswahl, Phasen, Unterbrechung und Profil im Spieltest) | Spielmodelle, echter 200-NPC-Grafikvergleich, Laufzeit-Blending |
| ED-12–ED-14, ANI-1–ANI-11, HUD-1–HUD-5 | M7 geplant | Clip-/UI-/Effekt-Roundtrip, Rückfälle und Vorschau |
| VFX-1/4 (Teil): Rezept und Zeitsteuerung (VFX-A.1) | [VFX-Assets](concepts/effect-definition.md), `project_effect_definition` (strikter JSON-Roundtrip, Projektdateien, Referenzen, Zeitfenster, Loop/Stop; lokal mit GCC geprüft); `project_export` um Export-Roundtrip und Ablehnung fehlerhafter VFX ergänzt (CI-Abnahme ausstehend) | AssetDatabase-Adapter und visuelles/Audio-Rendering |
| VFX-1/4 (Teil): Instanzen und Lifecycle (VFX-A.2) | `runtime_effect_pool` (parallele Instanzen, Budget, Handles, Ereignisse, Katalog, Emitter-/Licht-Deskriptoren; lokal mit GCC geprüft); `gameplay_world` um Pause, Einzelschritt, Levelwechsel und Save-Cleanup ergänzt (CI-Abnahme ausstehend) | GPU-/CPU-Ressourcen-Pooling, AssetDatabase- und Render-/Audio-Anschluss |
| VFX-1/4 (Teil): Forward-Ausgabe (VFX-A.3) | `runtime_effect_render` (echte Farb-/Tiefen-Readbacks, GPU GL 4.5, CPU GL 3.3 und 3.1); `runtime_effect_commands` (MCP/Konsole, Generationen, unverändertes Dokument); [VFX-Werkstatt](tutorials/29-effekte-ausprobieren.md) mit echten Player-/Editor-Bildern | GUI-Baukasten, Sprite-Assets, Audio und Ereignisbindung, Pi-/Browser-Nachweis |
| VFX-2/3 (Teil): Emitterparameter (VFX-A.4) | `project_effect_definition` (optionale Emitterfelder, strikte Grenzwerte, Roundtrip und Rückwärtskompatibilität), `runtime_effect_pool` (Übertragung in Graphics-Emitter), `runtime_effect_render` (Flammen-/Alpha-Pixel und unveränderte Tiefe auf GL 4.5 / 3.3 / 3.1), [Tutorial 30](tutorials/30-feuer-rauch-regen.md) mit echten Player-/Editor-Bildern | Visuelle Bearbeitung, Asset-/Shader-Cache, Texturen/Kurven und Hardware-Abnahme |
| VFX-1 (Teil): AssetDatabase-Anbindung (VFX-A.5) | `project_effect_assets` (echte Graphics-Importdaten, stabile IDs, Typen, veraltete/fehlende Cache-Daten, Mehrfachreferenzen, transaktionaler Katalog, Editor-Sitzung); Player-/Editor-Smoke mit `--effect-cache`, [Tutorial 31](tutorials/31-effekt-assets.md) | Import-/Aktualisierungsoberfläche, Sprite-/Mesh-/Sound-Adapter; der Cache ist freiwillig und nicht exportpflichtig |
| VFX-4/5 (Teil): kontextgebundener Ressourcenpool (VFX-A.6) | `runtime_effect_pool` (Ohne-GL-Ausfall, Slotbudget, Lebensdauer); `runtime_effect_render` (Leerlauf unsichtbar, Reset, Loop-Replay, Wiederverwendung ohne Neuerstellung, Budget und explizite Freigabe); realer Player-/Editor-Replay in CI, [Tutorial 32](tutorials/32-effekt-pool.md) | Tier-Budgets siehe [VFX-E](#vfx-e--effekt-budget); Engine-WebGL und Pi 5 ungemessen |
| VFX-2/ED-14 (Teil): Rezeptbearbeitung (VFX-B.1) | `editor_effect_draft` (begrenzte Historie, no-op/redo, Dateikonflikte); `runtime_effect_commands` (Konsole/MCP, ungültige Änderungen, Undo/Redo, explizites Speichern, Dateiänderungskonflikt, Reopen); Editor-/Player-Framebuffer nach gespeichert verändertem Rezept, [Tutorial 33](tutorials/33-effekt-bearbeiten.md) | Vorlagen/neue Assets, Strukturwerkzeuge, Live-Vorschau ungespeicherter Entwürfe |
| VFX-2/ED-14 (Teil): grafischer Rezept-Inspektor (VFX-B.2.1) | `editor_effect_inspector` (nur geänderte Felder, keine unnötigen Emitterfelder, RGB erhält Alpha, ungültige Zahlen atomar ablehnen); `tools/editor/smoke.py` (echte GUI-Auswahl und Texteingabe, validierter Patch, Undo/Redo, Verwerfen, Speichern/Öffnen, Player-Pixelvergleich), [Tutorial 34](tutorials/34-effekt-inspektor.md) | Freie Schichtstruktur und Live-Vorschau vor dem Speichern |
| VFX-2/ED-14 (Teil): Vorlagen und Registrierung (VFX-B.2.2) | `project_effect_template` (Feuer/Funken, Validierung, Roundtrip, Pfad-/ID-/Dateikonflikte, Schreibschutz), `runtime_effect_commands` (MCP/Konsole, Undo/Redo der Registrierung, Manifest-Konflikte, Öffnen und Laufzeit), `tools/editor/smoke.py` (echte GUI-Erstellung, Player-Pixelvergleich), [Tutorial 35](tutorials/35-effekt-vorlagen.md) | Freie Schichten/Expertenwerkzeuge und ungespeicherte Live-Vorschau |
| VFX-2/ED-14 (Teil): Schichtstruktur (VFX-B.2.3) | `editor_effect_draft` (IDs, Grenzen, leere Rezepte, Move-No-op, Undo/Redo, keine impliziten Dateischreibvorgänge), `runtime_effect_commands` (MCP/Konsole gemeinsam), `tools/editor/smoke.py` (echte GUI, Speicherung/Wiederöffnung und Player-Pixelvergleich), [Tutorial 36](tutorials/36-effekt-schichten.md) | Live-Vorschau, weitere Schichtarten und Zeitachsen |
| VFX-2/ED-14 (Teil): ungespeicherte Live-Vorschau (VFX-B.3) | `editor_effect_preview` (feste Ticks, Pause, Replay, Grenzen, Sink-Cleanup), `runtime_effect_commands` (MCP/Konsole, Undo/Redo, Isolation vom Spiel und Dateisystem), `tools/editor/smoke.py` (echte GUI-Bedienung, Pixelvergleich ungespeicherter Entwürfe, Save/Player), [Tutorial 37](tutorials/37-effekt-vorschau.md) | Kurven und weitere Darstellungsarten |
| VFX-3/ED-14 (Teil): Zeitfenster und Dauer/Loop (VFX-C.1) | `editor_effect_draft` (Dauer, keine implizite Fensterkürzung, Undo/Redo, Roundtrip), `editor_effect_inspector` (präzise Zahleneingabe, normierte Balken), `runtime_effect_commands` (MCP, getrennte Phasen und One-shot), `tools/editor/smoke.py` (echte GUI-Eingabe, zwei Vorschauphasen, gespeicherter Player), [Tutorial 38](tutorials/38-effekt-zeitachse.md) | Kurven, weitere Renderer-Schichten |
| VFX-3/ED-14 (Teil): Scrubbing (VFX-C.2) | `editor_effect_preview` (Replaybudget, Rücksprung, Ende/Loop, Abbruch, ungültige Zeiten), `runtime_effect_commands` (validierte Befehle), `tools/editor/smoke.py` (echte Eingabe, gleiche Pixel nach Rücksprung, getrennte Phasen, keine Dateischreibvorgänge), [Tutorial 39](tutorials/39-effekt-scrubbing.md) | Kurven, Burst-Emitter und weitere Renderer-Schichten |
| VFX-3/ED-14 (Teil): Lichtintensitätskurven (VFX-C.3.1) | `project_effect_definition` (Grenzen, Interpolation, Roundtrip), `editor_effect_draft` (validierte Patches, Undo/Redo), `runtime_effect_pool` (Lichtstärke in Schichtfenstern, Loop/Replay), `tools/editor/smoke.py` (Lichtphasen und gespeicherter Player), [Tutorial 40](tutorials/40-lichtkurven.md) | Partikelkurven und Bursts |
| VFX-3/ED-14 (Teil): grafische Lichtkurven (VFX-C.3.2) | `editor_effect_inspector` (präzise Punkt-Patches, implizite konstante Kurve, Einfügen/Entfernen, Grenzen), `editor_effect_draft` (GUI-Patches über gemeinsame Draft-Validierung, Fehler, Undo/Redo), `tools/editor/smoke.py` (echte Kurvenseite, Lichtphasen, Save/Reopen und Player-Pixelvergleich), [Tutorial 40](tutorials/40-lichtkurven.md) | Partikelkurven, weitere Renderer-Schichten |
| VFX-3/ED-14 (Teil): Partikel-Emissionskurve (VFX-C.3.3) | `project_effect_definition` (Grenzen, Interpolation, Roundtrip), `editor_effect_draft` (Partikel-Patch und Undo/Redo), `runtime_effect_pool` (begrenzte Rate, Schichtzeit, Standard-Emitter, Loop/Replay), `tools/editor/smoke.py` (isolierte Vorschauphasen, gespeicherter Player, Datei-Isolation), [Tutorial 41](tutorials/41-emissionskurven.md) | Grafischer Partikelkurveneditor, Bursts und weitere Renderer-Schichten |
| VFX-3/ED-14 (Teil): grafische Emissionskurven (VFX-C.3.4) | `editor_effect_inspector` (gemeinsamer Kurvenadapter, typgerechte Teil-Patches, Vorlagen, präzise Punkte), `editor_effect_draft` (Validierung, falsche Reihenfolge, Undo/Redo, unveränderte Lichtschicht), `tools/editor/smoke.py` (native Kurvenregler, isolierte Phasen, Save/Reopen, Player-Pixelvergleich), [Tutorial 41](tutorials/41-emissionskurven.md) | Weitere Partikelkurven, Bursts und Renderer-Schichten |
| VFX-2/3/ED-14 (Teil): Partikelgrößenkurve (VFX-C.3.5) | `project_effect_definition` (Float-abgesicherte Zeitpunkte, Grenzwerte, JSON-/Dateiroundtrip), `editor_effect_inspector` und `editor_effect_draft` (getrennte Kurvenfelder, Vorlagen, Punkte, Undo/Redo), `runtime_effect_pool` (je Partikelalter übertragene Deskriptoren), `tools/editor/smoke.py` (gleicher Vorschauzeitpunkt vor/nach Änderung und gespeicherter Player), [Tutorial 42](tutorials/42-partikelgroesse.md) | Farb-/Deckkraftkurve, Bursts und Renderer-Schichten |
| VFX-2/3/ED-14 (Teil): Partikeldeckkraftkurve (VFX-C.3.6) | `project_effect_definition` (gemeinsame Float-/Grenzwertprüfung und Dateiroundtrip), `editor_effect_inspector` und `editor_effect_draft` (getrennte Alterskurven, Vorlagen, Punkte, Undo/Redo), `runtime_effect_pool` (atomare Graphics-Deskriptoren für Größe und Deckkraft), `tools/editor/smoke.py` (gleicher Vorschauzeitpunkt vor/nach Änderung und gespeicherter Player), [Tutorial 43](tutorials/43-partikeldeckkraft.md) | Bursts und Renderer-Schichten |
| VFX-2/3/ED-14 (Teil): Partikelfarbkurve (VFX-C.3.7) | `project_effect_definition` (vierwertige RGB-Schlüssel, Float-Grenzen, JSON-/Dateiroundtrip), `editor_effect_inspector` und `editor_effect_draft` (Kanäle, gemeinsame Zeitpunkte, exakte übrige Koordinaten, Undo/Redo), `runtime_effect_pool` (atomare Farb-/Größen-/Deckkraftdeskriptoren), `tools/editor/smoke.py` (gleichzeitige Framebuffer, kanalweise Pixelprüfung, gespeicherter Player), [Tutorial 44](tutorials/44-partikelfarbe.md) | Bursts und Renderer-Schichten |
| VFX-2/3/ED-14 (Teil): Spawn-Bursts (VFX-C.4.1) | `project_effect_definition` (Zeit-/Anzahlgrenzen, JSON-/Dateiroundtrip), `editor_effect_draft` (atomare Änderungen, Undo/Redo), `runtime_effect_pool` (Zeitintervalle, Nullzeit, Loop, begrenztes Catch-up), `runtime_effect_render` (echte Burst-/Replay-Pixel bei Rate null), `tools/editor/smoke.py` (gespeicherte Rezeptdaten, Sprung/Replay, Player, Datei-Isolation), [Tutorial 45](tutorials/45-spawn-bursts.md) | Weitere Schichtarten und Hardware-Nachweise |
| VFX-2/3/ED-14 (Teil): grafische Burst-Liste (VFX-C.4.2) | `editor_effect_inspector` (präzise Zahlen, Einfügen, Entfernen, Grenzen), `editor_effect_draft` (validierte GUI-Patches, Fehler, Undo/Redo), `tools/editor/smoke.py` (native Felder, Vorschau, Save/Reopen, identischer Player), [Tutorial 45](tutorials/45-spawn-bursts.md) | Weitere Schichtarten und Hardware-Nachweise |
| VFX-3/ED-14 (Teil): statische Ribbon-Pfade/Strahlen (VFX-C.5.3) | `project_effect_definition` (Grenzen/Roundtrip), `editor_effect_draft` (Patch/Undo/Redo), `runtime_effect_pool` (Zeitfenster, aktuelle Position, Budget), `runtime_effect_render` (echte Tiefe, Move/Stop), `tools/editor/smoke.py` (Vorschau/Replay, Standard-/High-Player), [Tutorial 46](tutorials/46-ribbon-pfade.md) | Bewegte Trail-Historie, Texturen und Hardware-Nachweise |
| VFX-3/ED-14 (Teil): grafische Ribbon-Punktliste (VFX-C.5.4) | `editor_effect_inspector` (präzise XYZ-Patches, Reihenfolge, Grenzen, Breite/Mischung, No-op), `tools/editor/smoke.py` (GUI-Eingaben, Ablehnung, Undo/Redo, Rezept und Vorschau-/Player-Pixelgleichheit), [Tutorial 46](tutorials/46-ribbon-pfade.md) | Bewegte Trail-Historie |
| VFX-3/ED-14 (Teil): Trail-Schicht anlegen (VFX-C.5.4b) | `editor_effect_draft` (Starter, Grenzen, Undo/Redo), `runtime_effect_commands` (MCP), `tools/editor/smoke.py` (GUI-Anlage, keine ungespeicherten Dateischreibvorgänge, Save/Reopen, Standard-/High-Player), [Tutorial 46](tutorials/46-ribbon-pfade.md) | Bewegte Trail-Historie |
| VFX-3 (Teil): CPU-Mesh-Snapshots (VFX-C.6.2) | `project_effect_mesh_assets` (Dreiecke, Grenzwerte, fehlerhafte Pack-Dateien, atomare Fehler); `project_effect_assets` (echter glTF-Import im Testprojekt, geteilter Snapshot, defekter Cache, Isolation), [Tutorial 31](tutorials/31-effekt-assets.md) | GPU-Upload, Material und Darstellung in Vorschau/Player |
| VFX-1/VFX-3 (Teil): Import-Snapshot der Rezeptvorschau (VFX-C.6.3a) | `project_effect_assets` (Opt-in, echter glTF-Import, Seek und ungespeicherter Edit trotz später defektem Pack, Neustart-Fehler, Datei-Isolation), [Tutorial 31](tutorials/31-effekt-assets.md) | Texturen und Sound offen |
| VFX-3 (Teil): statische Mesh-Schichten Forward (VFX-C.6.3b) | `runtime_effect_pool` (Snapshot-Lease bei Rezeptwechsel), `runtime_effect_render` (echte Mesh-Pixel, Move/Stop, geteilte Ressourcen, Asset-Budget), `tools/editor/smoke.py` (importiertes Testdreieck, Rezeptvorschau/Play/Standard mit/ohne Cache und Datei-Isolation), [Tutorial 31](tutorials/31-effekt-assets.md) | Importierte Materialien, Texturen, Animation und Kollision nicht Teil |
| VFX-3 (Teil): statische Mesh-Schichten High/Deferred (VFX-C.6.3c) | `runtime_effect_render` (parallele Frame-Metadaten, unveränderte Szene, kein Schattenwurf), `tools/editor/smoke.py` (High-Framebuffer mit/ohne Cache, kein Standard-Fallback, Datei-Isolation), [Tutorial 31](tutorials/31-effekt-assets.md) | Keine eigenen Schatten, keine persistente Bewegungsidentität/TAA-Bewegungsvektoren, keine importierten Materialien |
| VFX-1/VFX-3 (Teil): geprüfte CPU-Textur-Snapshots (VFX-C.6.4a) | `project_effect_mesh_assets` (FGGT-Format, gekürzte Packs, Grenzwerte, atomare Fehler), `project_effect_assets` (gemeinsame importierte Textur, defekter Cache, unveränderter Katalog und Projektdateien), [Tutorial 31](tutorials/31-effekt-assets.md) | GPU-Upload und sichtbare Textur-/Materialanbindung |
| VFX-3 (Teil): importierte Partikel-Sprites (VFX-C.6.4c) | `runtime_effect_pool` (unveränderliche Sprite-Lease), `runtime_effect_render` (echte transparente/opake Pixel, PBO-/Unpack-Zustand, gemeinsame Ressourcen, Budget, Stop/Reuse und Rückfall), `tools/editor/smoke.py` (Cache an/aus, Vorschau/Play/Standard/High, Datei-Isolation), [Tutorial 31](tutorials/31-effekt-assets.md) | Trail-/Decal-Texturen, Mesh-Materialien und Audio offen |
| VFX-3 (Teil): importierte Ribbon-Texturen (VFX-C.6.4e) | `runtime_effect_pool` (typisierte Lease und Pfadidentität), `runtime_effect_render` (gemeinsame Partikel-/Ribbon-Textur, transparente Pixel, Stop und untexturierter Rückfall), `tools/editor/smoke.py` (Cache an/aus, Vorschau/Play/Standard/High, unveränderte Dateien); [Tutorial 31](tutorials/31-effekt-assets.md) | Decal-Texturen, Materialien und bewegte Trail-Historie |
| VFX-3 (Teil): typisierte Asset-Zuweisung (VFX-C.6.5a) | `editor_effect_draft` (gemeinsamer Quelltypfilter, falscher Typ atomar abgelehnt, Undo/Redo, Entwurf ohne Speichern); [Tutorial 31](tutorials/31-effekt-assets.md) | Grafische Auswahl und tatsächlicher Import bleiben getrennt |
| VFX-3 (Teil): grafische Asset-Auswahl (VFX-C.6.5b) | `editor_effect_inspector` (typisierte ID-Liste, Patch, optionale Löschung, No-op); `tools/editor/smoke.py` (nativer Ribbon-Chooser, Undo/Redo, Save/Reopen, Standard/High und Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Auswahl prüft Quelltyp, kein Import und keine Cache-Aktualisierung |
| VFX-3 (Teil): geprüfte CPU-Mesh-Materialien (VFX-C.6.6b) | `project_effect_mesh_assets` (FGGM/FGGX, Legacy, Material-/Bildgrenzen, ungültige Zuordnungen und atomare Fehler), `project_effect_assets` (reale Import-Materialzuordnung, gemeinsamer Katalog); [Tutorial 31](tutorials/31-effekt-assets.md) | GPU-Materialien, Texturbindung und Blendpfade folgen separat |
| VFX-3 (Teil): sichtbare opake Mesh-Materialfaktoren (VFX-C.6.6c) | `project_effect_mesh_assets` (GL-freie Faktoren, Zuordnung, Kappung, Fallback), `runtime_effect_render` (Material-Presets, echte Forward-Pixel), Editor-Smoke (reale Import-Vorschau, Play und Standard-/High-Player, Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Texturbindung, weitere Alpha-/Materialmodi offen |
| VFX-3 (Teil): opake Mesh-Base-Color-Texturen (VFX-C.6.6d) | `project_effect_mesh_assets` (Bildzuordnung, Extent, Bytezahl, Fallback), `runtime_effect_render` (gemeinsamer Upload, echte Forward-Pixel, Budget und Freigabe); Editor-Smoke (reales eingebettetes Bild, Vorschau/Play/Standard/High und Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Keine weiteren Materialbilder oder Alpha-Modi |
| VFX-3 (Teil): opake Mesh-Normalmaps (VFX-C.6.6e) | `project_effect_mesh_assets` (Bildzuordnung, Stärke, Extent, Fallback), `runtime_effect_render` (Normal-only, gemeinsamer Bildindex, Budget und Freigabe); Editor-Smoke (reales eingebettetes Bild, High-Vergleich, Forward-Fallback und Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Normalstärke ≠ 1 und weitere Materialbilder/Alpha-Modi nicht unterstützt |
| VFX-3 (Teil): Decal-Boxen und Textur-Leases (VFX-C.7.2a) | `runtime_effect_pool` (Zeitfenster, Move, Stop, Loop, G8-Projektion, Deckkraft, Weltgrenze, 16er Budget, fehlende Textur und Snapshot-Lebensdauer); [Tutorial 31](tutorials/31-effekt-assets.md) | Noch kein GPU-Upload oder sichtbarer Decal-Pass; Forward bleibt unverändert |
| VFX-3 (Teil): Decal-GPU-Leases (VFX-C.7.2b1) | `runtime_effect_render` (opt-in, gemeinsame Textur mit Ribbon, Stop, kein Retry bei Budget, fehlender Cache, Deaktivierung); [Tutorial 31](tutorials/31-effekt-assets.md) | Forward bleibt unverändert |
| VFX-3 (Teil): sichtbare G8-Decals (VFX-C.7.2b2) | `runtime_effect_high_decal` (HighQuality, echte Framebuffer, Material-ID 0, Grafikschalter, Stop), `tools/editor/smoke.py` (Import-Player High/Standard, Grafikschalter und Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Standard/Editor Forward ohne Decals; grafische Bedienung folgt |
| VFX-3/ED-14 (Teil): Decal-Asset-Auswahl (VFX-C.7.3a) | `editor_effect_inspector` (typisierte Bild-IDs, Pflichtreferenz, No-op), `editor_effect_draft` (atomare Ablehnung, Undo/Redo), `tools/editor/smoke.py` (native Auswahl, Save/Reopen, Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Keine Forward-Projektion |
| VFX-3/ED-14 (Teil): Decal-Schicht anlegen (VFX-C.7.3b) | `editor_effect_draft` (Pflichtreferenz, Quelltyp, atomare Ablehnung, Undo/Redo, Save/Reopen), `editor_effect_inspector` (gemeinsamer Quelltypfilter), `tools/editor/smoke.py` (MCP-Katalog, native Anlage, Save/Reopen, Datei-Isolation); [Tutorial 31](tutorials/31-effekt-assets.md) | Keine Forward-Projektion oder Cache-Aktualisierung |
| VFX-4 (Teil): Ereignisbindung via Spielregeln (VFX-D.1) | `gameplay_logic` (Aktionen `effect`/`effect_stop`/`sound` in Regeln, `EffectRequest`/`SoundRequest` in `LogicRequests`, `EffectPool::stopByAsset`, PlaySession spielt Sounds über AudioEngine mit 3D-Position, Editor-Vorlagen mit Asset-Auswahl), `game_logic_test` (Headless: effect+sound requests, JSON-Roundtrip, Validierung) | Animationsbindungen, Objekt-/Knochen-Anker |
| VFX-2–VFX-5, GFX-2, ED-14 (Rest): universeller visueller Effekt-Editor | Geplant ([Roadmap](roadmap.md#m7-vfx)) | GUI/MCP/Undo, mehrphasiger Zauber und nicht-magischer Effekt, Gameplay-Unabhängigkeit, gemessene Tier-/Web-Rückfälle |
| GEN-R1–GEN-R9, ED-15, weitere Genres | M8 geplant | eigene Genre-Module und Dungeon-RPG-Referenz |
| SAV-1 (Teil), SAV-2 (Teil), SAV-3 (Teil): Spielstände (M9-Grundlage) | [Spielstände](concepts/game-logic.md#spielstände-runtimesavegame), `gameplay_logic` (Laden in der Mitte stellt Werte, Ort und Zeit her, fallender Körper mit Geschwindigkeit, Figuren, geändertes Level abgelehnt, ungültiger Slot abgelehnt, Slotliste), manueller F5/F9-Test im Player | Migrationen, Prüfsumme, Backup, Autosave, Simulationsfelder, SAV-4, SAV-6 |
| GP-4/GP-12 (Teil), SAV-1 (Teil), BLD-1 (Teil): Spiel über mehrere Level, Gegenstände, Leben (M8/M10-Grundlage) | [Spiel über mehrere Level](concepts/game-world.md), [Tutorial 28](tutorials/28-mehrere-level.md), `gameplay_world` (Dokument- und Manifestprüfung, Querprüfung über Level, Laufzeit mit Gegenständen, `zone_use`, `zone_stay`/`cooldown`, Heiltrank, `level_load`, GameState-Snapshot; Burgabenteuer durch `PlaySession` durchgespielt: Wechsel hin und zurück mit `keepLevels`, Spielstand im zweiten Level, Sieg), `editor_session` (`game_*`- und `level_*`-Befehle, Levelwechsel beim Spielen öffnet das Ziel-Level, ungespeichertes Level abgelehnt, Spielstand öffnet sein Level, 79 Werkzeuge), CI `fuhgame_player examples/castle_quest --once` und `--level cellar --once` | Inventar-Bildschirm, Gegenstandswerte, Dialoge/Quests, Undo für `game.json` |
| SAV-1–SAV-6 (Rest), NET-1 | M9 geplant (SAV-5 als Datenbasis M3) | Migration, Seed-Welt-Hash, optionaler Netzwerkadapter |
| BLD-1 (Teil), LIC-1/LIC-3 (Export-Attribution): Spielordner ohne Editor (M10-Grundlage) | `project_export` und GUI **Weitergeben** ([Tutorial 27](tutorials/27-weitergeben.md)), Test `project_export` (nur Manifest-Dateien, Sidecar/Hinweise, Startskripte, `LIESMICH.txt` mit Nennung, `licenses/`, Ablehnungen und Aufräumen, Ablehnung bei ungespeichertem Projekt), CI exportiert `examples/night_watch` und startet `start.sh` und den Player ohne Argument | Cook, Cross-Export, Web-Export (W4), Installer/Signatur |
| ANI-1 (Teil: Gehen↔Stehen): Figuren als animierte Menschen (M7-Grundlage) | `gameplay::HumanFigures`, `gameplay_procedural_avatar` (stabile Seeds, Skalierung, Gangzyklus aus Bewegung, Ruhehaltung), Player- und Editor-Darstellung, Smoke `examples/night_watch` | ANI-2 Zustandsmaschine, ANI-3 Blend-Spaces, Root-Motion, GPU-Skinning/LOD |
| HUD-2 (Teil): Startbild und Pausenmenü (M7-Grundlage) | `runtime::PlayMenu`, `PlayHud::drawMenu`, `gameplay_logic` (Menüführung, gesperrte Einträge, Layout), CI `fuhgame_player examples/night_watch --menu title\|pause --once` | Einstellungen (Grafik, Audio, Steuerung, Sprache), Gamepad, gestaltbare Layouts, HUD-3 |
| BLD-1–BLD-5 (Rest), ED-18, CON-4, GEN-D | M10 geplant (Projektvorlage M3, Export-Grundlage) | Cook, Shipping-Konfiguration, Release-Artefakte, Genre- und Tier-Abnahme |

Weitere Anforderungen und Akzeptanzkriterien bleiben in [requirements.md](requirements.md)
dokumentiert; diese Übersicht wird mit nachgewiesenen Implementierungen ergänzt.
Die [Roadmap](roadmap.md) enthält keine automatischen Abnahmebehauptungen.

Modul-Modelle (CSG/LOD, Animationsbilder): `tools/player/main.cpp` (`loadModels`), nachgewiesen über FuhTowerDefense `tests/models_test.cpp` und den Player-Lauf in dessen CI.

Platzende NPCs (`SpawnRequest::burst`): `src/runtime/combat.cpp`, nachgewiesen in `tests/combat_test.cpp` (Kettenreaktion, Schaden an Hindernissen, Reichweite).

Aura (`SpawnRequest::aura`) und Feuer (`runtime::Fire`): `src/runtime/combat.cpp`, `src/runtime/npc_agents.cpp`, nachgewiesen in `tests/combat_test.cpp` (nur Nachbarn, kein Aufaddieren, Ende mit dem Träger; Rinne statt Kreis, Überspringen mit Grenze, Ausbrennen).

Figuren bei Nacht (weniger Tusche, heller Rand, leuchtende Augen): `tools/player/high_quality.cpp` und `living_landscape.hpp`, nachgewiesen über den Player-Lauf in der CI von FuhTowerDefense.

Held (`runtime::Hero`, `Obstacle::friendGap`, `Picked::npc`/`ground`): `src/runtime/hero.cpp`, `npc_agents.cpp` und `tools/player/main.cpp`, nachgewiesen in `tests/hero_test.cpp` (Laufen, eigenes Tor, kein Weg, Kampf, Wache, Fallen und Rückkehr, Wächter mit `SpawnRequest::hunt`, `nearby`) und in der CI von FuhTowerDefense.

Zustand nativer Module (GE-01: `NativeModule::state`, `TravelRequest`, `CurrentLevel`, `openDoors`): `src/project/native_modules.cpp`, `tools/player/main.cpp`, `play_session.cpp`, nachgewiesen in `tests/native_modules_test.cpp`, `tests/game_world_test.cpp` und in der CI von FuhTowerDefense (Gruft hin und zurück, gleiche Nacht nach dem Laden).

Bild auf schwächeren Geräten und Ladezeit (`HighQuality::setSavings`/`keepFluent`, `--savings`, `project::cachedModels`): `tools/player/high_quality.cpp`, `src/project/model_cache.cpp`, nachgewiesen in `tests/model_cache_test.cpp` (bauen, lesen, anderer Schlüssel, beschädigte Datei) und in Bildvergleichen aller vier Stufen.

Flüssiges Bild (`Fluency`, `HighQuality::setPixelLimit`, `--megapixels`, `joinHouses`, Schatten je Kaskade): `tools/player/fluency.hpp`, `high_quality.cpp`, `town_look.cpp`, nachgewiesen in `tests/player_picture_test.cpp` (Sparstufen vor und zurück, neuer Versuch in schwereren Szenen, Bildpunktgrenze, zusammengefasste Häuser), in `gl_smoke_culling` von FuhGlGraphics und in Bildvergleichen dreier Level mit dem Stand davor.

Umschalter „Einfache Grafik“ (`runtime::simpleGraphics`, `wantsSimpleGraphics`): `src/runtime/graphics_options.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/graphics_options_test.cpp` und im echten Fenster (X11).

Vereinfachte Bäume mit geschlossener Krone und ganzem Stamm (`project::simplifiedPlant`): `src/project/simplify_plants.cpp`, nachgewiesen in `tests/level_test.cpp` und in Bildern von Adorf und Markneukirchen.

Leben in der Landschaft (umhergehende Kulisse `runtime::Roamer`, Vogelschwärme aus `landscape.flocks`, Schaumstreifen auf Flüssen): `src/runtime/roaming.cpp`, `src/project/level_landscape.cpp`, `tools/player/main.cpp`, `living_landscape.cpp`, `town_look.cpp`, nachgewiesen in `tests/roaming_test.cpp` (Umkreis, Hindernis, Boden, Nacht, Heimweg), `tests/level_test.cpp` (Lesen und Schreiben) und in den Bildern von FuhTowerDefense.

Bausteine für Fähigkeiten (`Hero::armour`, `Blast::point`): `src/runtime/hero.cpp`, `combat.cpp`, `module_bodies.cpp`, nachgewiesen in `tests/hero_test.cpp`.

Ego-Ausrüstung (`GameHud::viewModel`, `HudViewModel`): Opt-in über Modellkatalog, existierende `FigureView` und Player-HUD. `runtime_game_hud` prüft Fenstergrößen, Klickdurchlässigkeit, Modale und ungültige Werte. Echter Player-Smoke mit eigenem neutralem, zweifarbigen Testmodell prüft Framewahl und Unterdrückung mit `--no-hud`. Routineintegration des unveränderten FigureView-Verfahrens, keine neuen Shader/Algorithmen, Assets von Dritten oder Abhängigkeiten. Upstream-Pins 02.01.2027: Graphics `3582e34931be942a9a5654fa630e921840695650`, Core `a7428f9b7cf1cc8dcf412f45c2d5363f4de193c7`, identisch mit deren main; Bullet unverändert. Alte Hardware ohne GL 3.3 bleibt ohne Overlay; echte Hardware- und kommerzielle Freigabe separat.

Endbanner-Neustart (NativeModule): `restartKeyStartsFresh` bei Playing/Won/Lost mit und ohne Modul, gemeinsam genutzt vom Player für physische und semantische Skripttaste. R nach Spielende setzt den vorhandenen frischen Run-/Mode-Pfad in Gang, während Playing R Eigentum des Moduls bleibt. `gameplay_logic` prüft alle Policy-Kombinationen; echte Native-Demo verliert am Timer, R startet genau einmal neu, der neue Lauf hat frischen Zähler und Outcome Playing. Routine-Inputkorrektur, keine neuen Abhängigkeiten oder Verfahren.

Mittelmarkierung (`GameHud::reticle`, `HudReticle`): Spielbild, neutraler Standard ohne Markierung, zentriert und ohne Eingabefläche. `runtime_game_hud` prüft Fenstergrößen, Modaldialoge, ungültige Werte und Klickdurchlässigkeit; tatsächlicher Player-Smoke prüft die Testfarbe in der Bildmitte. Routine-UI-Verwendung der vorhandenen Bild-/Batch2D-API, keine neue Renderingmethode oder Fremdinhalte.

Gezeichnetes HUD (`hud::GameHud`, `HudPainter`, `HudStyle`, `HudFont`, `runtime::HudRenderer`, `NativeModule::hud`, `PickTarget::active`): `src/hud/game_hud.cpp`, `src/runtime/hud_renderer.cpp`, `src/project/native_modules.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (Bilder, Bezahlbarkeit, Anordnung ohne Überlappung in fünf Fenstergrößen, Klicks, Umbruch) und in der CI von FuhTowerDefense (Bauen, Lernen und Plündern über Knöpfe).

Schadenszahlen (`runtime::DamageNumbers`): `src/runtime/damage_numbers.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/damage_numbers_test.cpp` (Treffer, stetiger Schaden, Heilung, letzter Schlag, Höchstzahl).

Bausteine für nachgebaute Orte und Tutorials: `landscape.plants`, `landscape.climate`, `scenery.size` (`src/project/level_landscape.cpp`, `src/project/level_world.cpp`, nachgewiesen in `tests/level_test.cpp`), Dachtexturen in `ModelMesh::surfaceMaterial` (`tools/player/living_landscape.cpp`, `src/project/mesh_library.cpp`), `GameHud::guide` (`src/hud/game_hud.cpp`, `src/runtime/hud_renderer.cpp`, `tests/game_hud_test.cpp`), `TravelRequest::fresh` (`GameState::refresh`, `tests/game_world_test.cpp`), entfernte `runtime::Prop` verschwinden (`tools/player/main.cpp`). In der CI von FuhTowerDefense läuft damit ein ganzes Tutorial.

Mengen und Schwärme (`SpawnRequest::space`, `NpcAgents::setSpace`): `src/runtime/npc_agents.cpp`, `src/runtime/combat.cpp`, gebündeltes Zeichnen in `tools/player/main.cpp`, nachgewiesen in `tests/npc_spawn_test.cpp` (Abstand, Breite, Stau an einer Mauer, alle kommen an, 400 Figuren).

Druckwelle (`push` in `Attacker`, `Blast`, `Body`, `Swing`; `NpcAgents::shove`, `landing`): `src/runtime/combat.cpp`, `npc_agents.cpp`, `module_bodies.cpp`, Flugbahn in `tools/player/main.cpp`, nachgewiesen in `tests/combat_test.cpp`.

Boden und feste Kulisse (`landscape.pads`, `settle`, `ModelMesh::solid`, `stand`): `src/project/level_world.cpp`, `src/runtime/scenery_ground.cpp`, `CollisionWorld::addMesh`, nachgewiesen in `tests/scenery_ground_test.cpp` (Zaun am Hang, Umweg um ein Haus, Klick auf ein Haus, Höhe der Platzierungen) und `tests/level_test.cpp` (ebener Platz am Hang).

Kamera, die folgt (`StrategyView::follow`, `runtime::FollowCamera`): `src/runtime/follow_camera.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/follow_camera_test.cpp` (Ausweichen, Schwenken, Heranzoomen, Rückkehr).

Stimmen nach Nähe (`GameSounds::Speaker`, `voice.<Modell>`, `greet.<Modell>`): `src/runtime/game_sounds.cpp`, nachgewiesen in `tests/game_sounds_test.cpp`.

Grafikschalter (`runtime::GraphicsOptions`, Menüseite „Grafik“, `graphics.cfg`, `--graphics`): `src/runtime/graphics_options.cpp`, `play_menu.cpp`, `tools/player/standard_look.cpp`, `high_quality.cpp`, nachgewiesen in `tests/graphics_options_test.cpp`; Bild „standard“ mit Himmel, Dunst und Schatten über `fuhgl::render::ForwardLook` (FuhGLCore, Test `gl_smoke_forward_look`).

Bilder aus 3D-Modellen (`hud::meshPicture`, `hud::HudShot`): `include/fuhgame/hud/mesh_picture.hpp`, `src/hud/mesh_picture.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (füllt das Bild, Vorderes verdeckt Hinteres, Umriss, leere und kaputte Netze). Nicht prüfpflichtig: gewöhnliches Zeichnen von Dreiecken mit Tiefenpuffer auf dem Prozessor, einmal beim Start, eigener Code ohne fremde Bestandteile.

Tafel über der Anzeige (`hud::HudBoard`, `hud::loadHudPicture`): `src/hud/game_hud.cpp`, `src/runtime/hud_renderer.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (fünf Fenstergrößen, Klicks auf Marken und Knöpfe, nichts darunter erreichbar, Bild aus einer Datei). In der CI von FuhTowerDefense läuft damit eine Reise über drei Level.

Inventar mit Vergleichskarte (`hud::HudInventory`, `hud::HudTip`): `src/hud/game_hud.cpp`, `src/runtime/hud_renderer.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (fünf Fenstergrößen, Klicks auf Stücke, Plätze und Knöpfe, Karte immer im Fenster) und in der CI von FuhTowerDefense.

Tragen (`runtime::Wear`, `project::ModelSocket`, `ModelMesh::fit`, `runtime::FigureView`): `src/runtime/wear.cpp`, `src/project/model_sockets.cpp`, `src/runtime/figure_view.cpp`, `tools/player/main.cpp`, `tools/editor/main.cpp`, nachgewiesen in `tests/wear_test.cpp` (Lage wie die Haut, Skalierung, Namen), `tests/model_cache_test.cpp` und in Bildern von FuhTowerDefense.

Was die Figur sieht (`Hero::sight`, `seen`): `src/runtime/hero.cpp`, nachgewiesen in `tests/hero_test.cpp`.

Partikel für Einschläge (`EffectPool::has`, `ModelMesh::besideEffect`, `shine`, Schalter `particles`) und kleine Wolken (`volume`, `heat`, `EffectParticleRenderer::setLight`, `systems`): `tools/player/main.cpp`, `tools/player/high_quality.cpp`, `src/project/effect_definition.cpp`, nachgewiesen in `tests/effect_definition_test.cpp`, `tests/model_cache_test.cpp`, `tests/graphics_options_test.cpp`; das Bild prüft FuhGlGraphics in `gl_smoke_forward_particles`.

Frei bauen (`runtime::Siting`, `runtime::Site`): `src/runtime/siting.cpp`, Vorschau in `tools/player/main.cpp`, nachgewiesen in `tests/siting_test.cpp` (Platzierung anlegen, verschieben, entfernen, Level geht vor; Wand, Hang, Rand, Hindernis, Drehung; Hauswand, Hausinneres, Dachüberstand; Linien aus Stücken) und im CI-Lauf „Freies Bauen“ von FuhTowerDefense.

Abgang (`SpawnRequest::leave`): `src/runtime/leaving.cpp`, nachgewiesen in `tests/leaving_test.cpp` (beginnt liegend, ohne Sprung, endet außer Sicht). Dauereffekt (`runtime::LastingEffect`) und Zusatz an `Prop::at`: `tools/player/main.cpp`, nachgewiesen im CI-Lauf von FuhTowerDefense.

Aufheben (`runtime::Pickup`, `Taken`): `src/runtime/pickup.cpp`, nachgewiesen in `tests/pickup_test.cpp` (nur in Reichweite und auf derselben Höhe, einmal, blinkt am Ende, Gefallene heben nichts auf). Überblick (`runtime::Lookout`, `Defeated::at`) und bremsende Druckwelle (`Blast::slow`): `src/runtime/combat.cpp`, nachgewiesen in `tests/combat_test.cpp`. Messbalken (`GameHud::meters`): `src/hud/game_hud.cpp`, `src/runtime/hud_renderer.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (überdeckt nichts, Klick auf seine Knöpfe).

Besondere Geschütze (`Attacker::crew`, `pierce`, `pieces`, `fireSeconds`): `src/runtime/combat.cpp`, gezeichnet in `tools/player/main.cpp` und `src/runtime/module_scene.cpp`, nachgewiesen in `tests/combat_test.cpp` (drei Schützen, drei Ziele, nacheinander; Durchschlag trifft genau die erlaubte Zahl; Brocken treffen rundum, ein Feuer bleibt).

Dunkle Dungeons (`LevelDungeon::gloom`, `Hero::lantern`, nächste Lampen je Bild): `src/project/level.cpp`, `tools/player/main.cpp`, `high_quality.cpp`, nachgewiesen in `tests/level_test.cpp` (Speichern und Laden) und in Bildern beider Renderer.

Verfallene, krumme Dungeons mit großen Hallen und eigenen Raumarten (`LevelDungeon::grandRooms`, `decay`, `crooked`, `dungeonShares`): `src/project/level.cpp`, `src/project/level_world.cpp`, Editor und `world_set_dungeon`, nachgewiesen in `tests/level_test.cpp` (Speichern, Laden, Bereichsprüfung) und in Bildern.

Wind nach dem Wetter, Laubwirbel, Gras und Büsche weichen Figuren aus: `tools/player/breeze.cpp`, nachgewiesen in `tests/breeze_test.cpp` und in Bildern beider Renderer.

Naturhöhlen (`LevelDungeon::cave`, `relief`, `water`, `crystals`, `fungi`, `mines`): `src/project/level_world.cpp`, nachgewiesen in `tests/level_test.cpp` (Kammern, Wasser, gleiche Höhle aus gleichem Seed) und in Bildern.

Lampen eines Moduls (`runtime::Lamp`, `ModelMesh::lamp`) leuchten auch im Dungeon: `tools/player/main.cpp`, nachgewiesen in Bildern.

Feste Props (`runtime::SolidProps`, `NavGrid::setShape`): `src/runtime/scenery_ground.cpp`, `src/runtime/npc_agents.cpp`, nachgewiesen in `tests/scenery_ground_test.cpp`.

Auflösung, ruhige Kamera, scharfe Figuren, Schatten von außerhalb: `src/runtime/graphics_options.cpp`, `tools/player/fluency.hpp`, `StrategyCamera::between`, `tools/player/main.cpp`, nachgewiesen in `tests/graphics_options_test.cpp`, `tests/player_picture_test.cpp`, `tests/strategy_view_test.cpp` und in FuhGlGraphics (`gl_smoke_temporal`, `test_scene`).

Dungeon in Kacheln (`runtime::tiledMesh`): `src/runtime/mesh_tiles.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/mesh_tiles_test.cpp`.

Ladebildschirm (`NativeModule::loading`, `HudLoading`, `HudRenderer::drawLoading`, `runtime::LoadingProgress`): `tools/player/loading_screen.cpp`, `src/runtime/hud_renderer.cpp`, `src/project/native_modules.cpp`, `tools/player/main.cpp` (Modelle und HUD zwischen den Leveln behalten), nachgewiesen in `tests/game_hud_test.cpp`, `tests/native_modules_test.cpp` und mit `--loading-shot`.

Spielmodi (`GameDefinition::modes`, `PlayMenu::setModes`, `CurrentLevel::mode`, `NativeModule::openStarts`, `runtime::EndRunRequest`): `src/project/game_definition.cpp`, `src/runtime/play_menu.cpp`, `src/project/native_modules.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/game_world_test.cpp`, `tests/game_logic_test.cpp` und mit `--mode`, `--menu mode`.

Blattkarten, glatte Äste, Nadelbäume (`project::leafyPlant`, `distantPlant`, `landscape.conifers`): `src/project/simplify_plants.cpp`, `src/project/level_landscape.cpp`, `src/project/level_world.cpp`, `tools/player/living_landscape.cpp`, nachgewiesen in `tests/level_test.cpp` und in FuhGlGraphics (`test_procedural_vegetation`).

Bodennebel (`Daylight::fog`): `tools/player/mood_pass.cpp`, `tools/player/high_quality.cpp`, `tools/player/standard_look.cpp`, nachgewiesen in Bildern.

Spuren hinter Geschossen: `tools/player/main.cpp`, Plätze in `EffectParticleRenderer::maxSystems` (`tests/effect_render_smoke.cpp`), nachgewiesen in Bildern.

Schläge gegen die Hauptfigur (`NpcAgents::attack`, `Hero::hurtImpact`, `flinch`): `src/runtime/npc_agents.cpp`, `src/runtime/hero.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/hero_test.cpp`. Materialien `rags`, `decay`: FuhGlGraphics (`test_detail_materials`).

Welt aus Abschnitten (`TravelRequest::near`, `PrepareLevel`, `HudLoading::quiet`, `landscape.walkAll`): `src/runtime/npc_agents.cpp`, `src/runtime/hero.cpp`, `src/runtime/spawn.cpp`, `src/runtime/play_audio.cpp` (`nextLevel`), `include/fuhgame/physics/streamed_scene.hpp` (`ReadyChunks`), `tools/player/groundwork.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/land_grid_test.cpp`, `tests/chunk_collision_test.cpp`, `tests/game_sounds_test.cpp`, `tests/npc_spawn_test.cpp` und im Spieltest von FuhTowerDefense.

Alte Wege, Brücken, Wildblumen (`landscape.roadWear`, `landscape.flowers`): `src/project/level_world.cpp`, `tools/player/town_look.cpp`, `tools/player/living_landscape.cpp`, nachgewiesen in Bildern; Erzeugung in FuhGlGraphics (`test_procedural_roadgen`).

Spielstände überstehen Updates (SAV-2, SAV-3 Teil; `fitSaveGame`, `GameState::fit`, `GameLogic::fit`, `CharacterController::stands`, `SaveGame::fromBackup`): `src/runtime/save_game.cpp`, `src/runtime/game_logic.cpp`, `src/runtime/play_session.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/game_world_test.cpp` ([Spielstände](concepts/game-logic.md#spielstände-runtimesavegame)).

Vollbild (`runtime::fullscreenOption`, `wantsFullscreen`, F11): `src/runtime/graphics_options.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/graphics_options_test.cpp` und im echten Fenster (X11 mit Fenstermanager).

Kantenglättung und Superabtastung (`smoothing`, `resolution=125|150`): `src/runtime/graphics_options.cpp`, `src/runtime/play_hud.cpp` (zweispaltige Grafikseite), `tools/player/main.cpp`, `tools/player/fluency.hpp`, nachgewiesen in `tests/graphics_options_test.cpp`, `tests/player_picture_test.cpp` und in Bildern. Schutzrechte: nicht prüfpflichtig, Mehrfach- und Superabtastung sind Grundfunktionen von OpenGL ohne eigenes Verfahren.

Weitergehen abseits der Straßen (`runtime::findOpenSpawn`, `TravelRequest::near`): `src/runtime/play_session.cpp`, `tools/player/main.cpp`, nachgewiesen in `tests/spawn_search_test.cpp`.

Indirektes Licht (`bounce`, `HighQuality::bouncePossible`, `drawnBySoftware`): `tools/player/high_quality.cpp`, `src/runtime/graphics_options.cpp`, nachgewiesen in Bildern und in FuhGlGraphics (`test_voxel_gi`, `gl_smoke_voxel_gi`). Schutzrechtsprüfung für die Auslieferung: offen.

Texte in mehreren Sprachen (HUD-3): `runtime::text`, `runtime::loadTexts` in `src/runtime/texts.cpp`, Menüpunkt „Sprache“ in `src/runtime/play_menu.cpp`, `--language` im Player, nachgewiesen in `tests/texts_test.cpp`. Offen: weitere Schriften, Editor. Schutzrechte: nicht prüfpflichtig, Nachschlagen von Texten in einer Tabelle ist ein Grundverfahren; keine fremden Bestandteile.

Freie Tasten (HUD-2, Teil): `runtime::KeyMap` in `src/runtime/key_map.cpp`, `controls` in `src/project/game_definition.cpp`, Seite „Steuerung“ in `src/runtime/play_menu.cpp`, nachgewiesen in `tests/key_map_test.cpp`. Schutzrechte: nicht prüfpflichtig, Zuordnungstabelle ohne eigenes Verfahren; keine fremden Bestandteile.

Gamepad (HUD-2, Teil): `runtime::PadPilot` in `src/runtime/pad_pilot.cpp`, `pad` in `src/project/game_definition.cpp`, `fuhgl::Gamepads` (FuhGLCore F59), nachgewiesen in `tests/pad_pilot_test.cpp` und im Player mit `--pick pad:…`. Offen: Probe mit echten Controllern. Schutzrechte: nicht prüfpflichtig, übliche Belegung von Sticks und Knöpfen ohne eigenes Verfahren; keine fremden Bestandteile.

Lesen und Sehen (HUD-2, Teil): `hud::Comfort` in `src/hud/comfort.cpp`, `runtime::comfortOptions` in `src/runtime/graphics_options.cpp`, Seiten „Einstellungen“ und „Lesen und Sehen“ in `src/runtime/play_menu.cpp`, nachgewiesen in `tests/graphics_options_test.cpp`, `tests/game_logic_test.cpp` und `tests/game_hud_test.cpp` (nichts überdeckt sich bei 130 %, 1280x720 bis 3840x2160). Offen: Probe mit Betroffenen, Sprachausgabe. Schutzrechte: nicht prüfpflichtig, Maßstab, Farbtausch und ein Menü sind Grundverfahren; keine fremden Bestandteile.

Karte zu jedem Knopf (HUD-2, Teil): `HudButton::tip` in `include/fuhgame/hud/game_hud.hpp`, `layoutHudTip(…, stacked)` in `src/hud/game_hud.cpp`, gezeichnet in `src/runtime/hud_renderer.cpp`, nachgewiesen in `tests/game_hud_test.cpp` (bleibt im Fenster, verdeckt den Knopf nicht) und im Player mit `--pick tip:ID`. Schutzrechte: nicht prüfpflichtig, Hinweis an der Maus ist ein Grundverfahren; keine fremden Bestandteile.

Relief im Bild „standard“: Schalter `relief` in `src/runtime/graphics_options.cpp`, `fuhgl::render::ForwardLook::relief` (FuhGLCore, Test `gl_smoke_forward_look`), Wirkung in `tools/player/standard_look.cpp`. Gemessen nur mit Software-Renderer (960x540, Adorf): Median 528 und 573 ms ohne, 584 und 624 ms mit Relief, also rund 10 % mehr. Offen: Raspberry Pi 5 und echte Grafikkarten. Schutzrechte: Normal Mapping und einfaches Parallax Mapping sind lange veröffentlichte Standardverfahren und im Bild „high“ schon enthalten, hier vereinfacht übernommen; keine eigene Patentrecherche, keine Freigabe; keine fremden Bestandteile.

## QE – Quest-, Dialog- und Konsequenzsystem (Plan, 29.12.2026)

QE-04A: [Bedingungssystem](concepts/conditions.md), `project::Condition`
und `runtime::ConditionPlan` (Composite, typisierte Fact-/Literal-Operanden,
vierwertiges Ergebnis, atomare Validierung, begrenzte vollständige
Dependencies). `gameplay_condition` lokal C++17 mit echten Engine-Quellen
erfolgreich, neue Quellen und Tests -Wall/-Wextra/-Wpedantic/-Werror
syntaxgeprüft. PR #264 gemergt; Linux x64/ARM und Windows erfolgreich,
macOS abgebrochen (Run 52825663673). QE-04B folgt, C bleibt offen.
Prüfbedarf: Standard-Composite und vorhandene read-only Query-Facade,
keine neue technische Methode, keine Fremdimplementierung oder neuen
Abhängigkeiten; keine gesonderte Patentrecherche oder kommerzielle Freigabe.

QE-01: [Bestandsanalyse](concepts/quest-system.md), Revisionsbasis
`c13451b876e07b32ff26ffd162b7ee5a16eefa6c`.
[QE-Roadmap](roadmap.md#qe). Die bestehende Evidenz bezieht sich auf den
jeweils vorhandenen Teil; QE-02–16 sind **offen**, keine neuen Tests ausgeführt.

| Anforderungen | Bestehende Grundlage / Testregistrierung | Geplanter QE-Nachweis (offen) |
| --- | --- | --- |
| GP-4/11/12, ED-11 | `gameplay_logic`, `gameplay_world` | QE-02–06/09/14: typisierter Graph, Regel-/Event-Adapter, Bedingungen, Actions, Budget, Parallel-/Subquests |
| SYS-1–3, RT-8, ED-17, GP-8 | `entity_registry`, `entity_system_schedule`, `gameplay_random_stream`, `project_native_modules`, `runtime_native_module_host` | QE-03/08/15: Provider und Stable-ID-Resolver, Strategy, registrierte Deskriptoren, Paketconsumer |
| GEN-2, GEN-A1/3/5, HUD-1/3 | `runtime_texts`, `runtime_game_hud`, `gameplay_world` | QE-07/08: Dialogwahl, Lokalisierung, Quest-Journal, Folgen und Szene-übergreifende Fakten |
| SAV-1–3, NET-1 (optional) | `gameplay_world`, `project_native_modules` | QE-10: Snapshot/Migration/Retry, Pending Actions, Historie, RNG, NativeState-Editor-Parität; autorisierbare Inputs |
| ED-3/4/11/15/16/17, GP-13 | `editor_session`, `editor_effect_draft`, `editor_effect_preview` | QE-11–14: GUI/MCP-Graph und Fach-Editoren, Undo/Batch, Vorschau/Debugger, Diagnosen, echte Screenshots |
| W2–W4, RB-4/9, GEN-1/2 | `.github/workflows/build.yml`, SDK-Consumer (native; Browser nicht abgenommen) | QE-15/16: plattformübergreifende Tests, Web- und Pi-5-Abnahme, zwei Spielszenarien plus unabhängiger SDK-Consumer |

QE-01 (30.12.2026): Die Analyse aus PR #243 ist gemergt. Auf Basis von
`18f216edccc3ae48b6b5afd92a3d74cf5be7a689` wurde
[ADR 008](adr/008-quest-graph-core.md) mit konkretisiertem Tick-/Event-,
Schema-, Save-/Migration- und Extension-Vertrag sowie den QE-02A–D-Slices
zur Annahme vorgelegt. Architekturprüfung durch Quellcode-Abgleich,
keine produktiven Änderungen oder neuen Testläufe. Die QE-02A–D-Abnahmen
bleiben geplant. Die PR-#243-CI meldete Linux x64/ARM64 und Windows erfolgreich,
macOS abgebrochen; keine vollständige Plattform-Abnahme daraus ableiten.

QE-02A: [Questgraph v1](concepts/quest-graph.md) (`quest_graph.hpp/.cpp`,
`quest_instance.hpp/.cpp`, Projektintegration `GameProject::quests`).
Neue CTest-Registrierung `project_quest_graph` sowie erweiterter
`gameplay_world` für Katalog-/Whole-Project-Validierung; lokale
GL-freie C++17-Kompilierung und Questgraph-/Manifest-Tests erfolgreich.
Vollständiger Engine-Build und plattformübergreifende CI noch ausstehend.
Interpreter, Snapshot und UI sind weiter offen (QE-02B–D).

QE-02B: `quest_graph.hpp/.cpp`, `quest_runtime.hpp/.cpp` und
`quest_instance` – [Knoten, Scheduler und Snapshot v1](concepts/quest-graph.md).
`gameplay_quest_runtime` prüft lokale/Parameter-Bool-Verzweigung, WaitTicks,
Objective-Aktivierung/Fehler/Cancel, Sofort-Zyklus, deterministische
Mehrinstanz-Ausführung, Rundlauf-Cursor, Signal-Transaktion, Trace und
Snapshot inkl. semantischem Fingerprint. `installed_quest_runtime`
registriert einen unabhängigen SDK-Consumer. Lokal mit gepinnter JSON-
Implementierung und g++ C++17/Werror: Questgraph-, Quest-Runtime-,
Manifest-Test und Consumer-Smoke erfolgreich. Vollständiger SDK-Build,
plattformübergreifende CI, Host-Hook und Save-Datei noch ausstehend.


QE-02C.1: `quest_host.hpp/.cpp`, `PlaySession`, Player und Editor-Save-Guard.
`gameplay_quest_host`: gleicher Snapshot zweier Hosts, Pause/Levelwechsel,
gültige/veraltete/doppelte Objective-Signale, Cancel und Reset. `gameplay_world`:
Quest-Asset in privater Castle-Quest-Kopie, Levelwechsel vom bekannten
Rückkehr-Spawn `gate-back` (ohne Feuer-/Kampfpfad), manueller Tick,
Objective-Eingabe unmittelbar vor Travel mit Fortsetzung im Ziellevel,
Save-/Load-Ablehnung und Stop; Legacy-Save-Regressionspfad unverändert.
CI-/Player-Smoke-Abnahme sowie NativeModuleCatalog-Registry (QE-02C.2),
Browser und echte Save-Persistenz (QE-10) noch ausstehend.

Prüfbedarf QE-02C.1 (30.12.2026): Routineintegration des vorhandenen
Interpreters über einen einfachen Adapter/Fassade; kein neues technisches
Verfahren, keine externen Code-/Asset-Übernahmen, Abhängigkeiten oder
Lizenzänderungen. Keine gesonderte Patentrecherche notwendig; keine
kommerzielle Freigabe.


QE-02C.2: `QuestNodeRegistry`, `NativeModule::questNodes` und
`questObjectiveReaders`, optionaler Extension-Block mit Version/Fingerprint,
`nativeQuestObjectiveProbe` (Player/PlaySession, vorhandene GameLogic/ECS
read-only). `project_quest_graph` prüft Schema/Registry-Kontext; `project_native_modules`
prüft Opt-in, Namespace/Kollisionen, Reader-Vertrag und Exceptions;
`gameplay_quest_host` prüft deterministische Probe-Reihenfolge,
transaktionale Fehler, Signalvorrang und Rückgabe true/false/nullopt;
`gameplay_world` verwendet eine native Objective-Spezialisierung auf
der privaten Castle-Quest-Kopie; `installed_quest_runtime` registriert
einen Deskriptor über das SDK. GL-freie C++17-Tests lokal erfolgreich;
vollständige Engine-/CI-/Referenzspiel- und Browser-Abnahme ausstehend.

Prüfbedarf QE-02C.2 (30.12.2026): Standard-Registry/Adapter und
Read-only Callback-Schnittstelle für den vorhandenen Interpreter.
Routine-Integration ohne neues technisches Verfahren, neue externe
Abhängigkeiten, Fremdcode oder Assets; keine gesonderte Patentrecherche,
keine kommerzielle Freigabe.


QE-02D.1: `editor::QuestDraft` und Session/MCP (`quest_list`,
`quest_node_catalog`, `quest_create/open/inspect/validate/replace/batch/
undo/redo/save/close`), validierte atomare Graph-Änderungen, 32
asset-lokale Snapshots, neues Asset-Template ohne Overwrite und bestehende
Project-History/Save-/Export-/Play-Grenzen. `editor_quest_draft` prüft
Datei-/Manifestkonflikte, Grenzen, Extension-Version, Batch-Rollback,
Undo/Redo und explizites Save. `editor_session` prüft Registrierung,
MCP-Discovery, Play/Stop-Isolation, Save/Reopen auf privater Castle-Quest-
Kopie. `project_export` prüft Quest-Roundtrip und Ablehnung von ungültigen/unregistrierten Graphen. GL-freier C++17/Werror-Draft-Test lokal erfolgreich; vollständige
CI-/GUI-Abnahme und Screenshots ausstehend (QE-02D.2).

Prüfbedarf QE-02D.1 (30.12.2026): Standard-Command-/Snapshot-Draft und
bestehendes validiertes Projekt-I/O; Routineänderung, keine neuen
technischen Verfahren, Fremdcode, Assets oder Abhängigkeiten, keine
gesonderte Patentrecherche oder kommerzielle Freigabe.

QE-02D.1 CI-Korrektur: `tools/editor/smoke.py` erwartet 126 statt 114
MCP-Tools, prüft alle zwölf Quest-Tool-Namen ohne Duplikate sowie die
lesenden Quest-Listen-/Knotenkatalog-Aufrufe über echten MCP-stdio.
Vor der Korrektur waren alle 55 Linux-x64-CTest-Tests erfolgreich;
ARM, Windows und macOS erfolgreich. Der grafische Smoke scheiterte
allein an der veralteten Toolanzahl; korrigierter Run 52740130067 vollständig erfolgreich (PR #252).


QE-02D.2: neuer Desktop-Reiter Quests, Auswahl über stabile Asset-/Node-/Edge-IDs,
transaktionales Einfügen von Wait/Objective/Branch, Feldänderung, Rewire,
lineares Entfernen, separater Quest-Undo/Redo sowie explizite Save-/Discard-Grenzen.
`editor_quest_inspector` prüft die GL-freien Command-Builder gegen QuestDraft
inklusive Verbindungsschutz, alternativer Endpunkte, Undo/Redo und Save/Reopen.
Lokaler C++17/Werror-Test erfolgreich. `tools/editor/smoke.py` ergänzt echte
GUI-Klick-/Tastaturtests, drei Framebuffer-Aufnahmen und Datei-Isolation auf
privater Castle-Quest-Kopie. Plattform-CI und Screenshot-Abnahme ausstehend.

Prüfbedarf QE-02D.2 (30.12.2026): bestehender Inspector/Command-/Snapshot-Ansatz,
keine neuen Abhängigkeiten, Fremdcode oder Assets; Routineintegration ohne
neues technisches Verfahren, keine gesonderte Patentrecherche oder kommerzielle Freigabe.


QE-02D.2 Abnahme: PR #253 gemergt; Run 52750234122 erfolgreich (vollständige CI).

QE-03A: `runtime::WorldQueries`, `FactAddress`/`FactScope`/`FactDescriptor` und
`FactStatus`, vorhandene QuestValueKind-Validierung, begrenzte instanzlokale
Provider-Registry; `addLegacyWorldQueries` liest die bestehenden GameLogic-/
GameState-Variablen, Items und Timer. `gameplay_world_query` prüft unabhängige
Provider, Kollisionen, Limits, Asset-ID-Auflösung, Scope-Isolation,
Typ-/Callbackfehler, Statusvertrag und echten GameLogic-Levelwechsel.
Lokaler GL-freier C++17-Test mit den echten Engine-Quellen erfolgreich;
neue Dateien mit -Wall/-Wextra/-Wpedantic/-Werror geprüft. Bestehende
Warnung in game_logic.cpp (LevelLoadRequest::near) beim Gesamtlink
nicht zum Fehler erhoben. ECS-Zerstörung/Entladung bisher nur als Provider-Vertrag getestet; echte
ECS-/Native-Resolver, Player-/PlaySession-Wiring und Referenzspiele folgen
QE-03B, Änderungsnotifikation QE-03C. Plattform-CI ausstehend.

Prüfbedarf QE-03A (30.12.2026): Standard-Registry/Strategy und lesender
Adapter über bestehende Datenbesitzer und Wertvalidierung; Routineintegration
ohne neues technisches Verfahren, fremden Code, Assets oder Abhängigkeiten.
Keine gesonderte Patentrecherche oder kommerzielle Freigabe.


QE-03A CI: PR #254 gemergt; Run 52756253165 Linux x64/ARM und Windows
erfolgreich, macOS abgebrochen (kein nachgewiesener Testfehler), Main-CI ausstehend.

QE-03B.1: `EntityFactResolver`, `levelEntityResolver`, `ecs.exists` und
typisierte lesende ECS-Callbacks; bestehende LevelInstance/PrefabInstance-
Zuordnung und Registry-Generationen bleiben maßgeblich. `gameplay_entity_world_query`
prüft reale Zerstörung, Indexwiederverwendung, Unload/Rematerialisierung,
Scope-Isolation, fehlerhafte Lookups und live gelesene Komponenten.
`project_level` ergänzt echte Hybrid-Level-Materialisierung/Root-Unload.
NativeModuleCatalog, Host-Integration und Referenzspiele folgen QE-03B.2.
Lokaler GL-freier C++17-Test mit -Wall/-Wextra/-Wpedantic/-Werror erfolgreich;
vollständiger Build/Level-Integrationstest und Plattform-CI ausstehend.

Prüfbedarf QE-03B.1 (30.12.2026): Standard-Adapter/Resolver auf der vorhandenen
Registry- und Prefab-Identität; keine neue Technik, Fremdcode, Assets oder
Abhängigkeiten. Keine gesonderte Patentrecherche oder kommerzielle Freigabe.


QE-03B.1 CI: PR #255 gemergt; Run 52762168482 Linux x64/ARM und Windows
erfolgreich, macOS abgebrochen (kein nachgewiesener Testfehler).

QE-03B.2a: `project/world_fact.hpp` gemeinsamer Datenvertrag mit Runtime-Alias,
`NativeModule::worldQueries`, `NativeModuleCatalog::worldQueryDescriptors`,
aktivierte Reader und `runtime::buildWorldQueries`/`nativeWorldFactReader`.
Player/PlaySession nutzen dieselbe lazy Fact-Brücke am Quest-Tick;
`project_native_modules` prüft Auswahl, Namespace, Limits, atomare Aktivierung,
Level-/Entity-Resolver, falsche Typen und native Objective-Abfragen über echte
Registry. Lokale GL-freie C++17-Tests native_modules/world_query/entity_world_query
 erfolgreich (neue Dateien -Werror; bestehende Warnung in game_logic.cpp beim
 Gesamtlink nicht als Fehler behandelt); Desktop-Build, CI und konkrete
Referenzspiel-Abnahme ausstehend. Dynamische Entity-Owner/Referenzspiele folgen
B.2b. Keine neue Save-Datei oder Änderung der Legacy-Regeln.

Prüfbedarf QE-03B.2a (30.12.2026): bekannte Registry-/Strategy-/Adapter-Muster,
vorhandene Modulaktivierung und Wertprüfung; Routineintegration ohne neue
technische Verfahren, Fremdcode, Assets oder Abhängigkeiten. Keine gesonderte
Patentrecherche oder kommerzielle Freigabe.


QE-03B.2a CI: PR #256 gemergt; Run 52773920335 Linux x64/ARM und Windows
 erfolgreich, macOS abgebrochen (kein nachgewiesener Testfehler).

QE-03B.2b.1: `FactScopeKind::DynamicEntity`, modul-eigene
`NativeDynamicEntityResolver`-Strategy und dynamisches `ecs.exists` über
bestehende Host-Brücke. `project_native_modules` prüft Auswahl, ungültige
Adressen, Owner-Isolation, Exception-/Ergebnisvertrag, ECS-Indexwiederverwendung,
Retirement und Root-Unload/Rematerialisierung. Local C++17-Headless-Test erfolgreich;
vollständige Desktop-/Plattform-CI ausstehend. Die Native-Query-Kapazität
bleibt 248 (9 Built-ins). Owner-Save/Restore- und Quest-Save-Nachweis offen.
Referenzprüfung FuhTowerDefense (Vogtland-Spiel): `main.cpp`, `state.hpp`,
`waves.hpp`, Engine `runtime/spawn.hpp`; host-eigene Spawn-IDs sind nur
live-eindeutig, daher bleibt B.2b.2 inklusive konkreter Spielabnahme offen.

Prüfbedarf QE-03B.2b.1 (30.12.2026): Erweiterung vorhandener Registry-/Strategy-/
Adapter-Muster, Generationen und NativeState; eigenständige Routineintegration,
keine neue Technik, Fremdcode, Assets oder Abhängigkeiten. Keine gesonderte
Patentrecherche oder kommerzielle Freigabe.


QE-03B.2b.2: `NpcSpawnEpochs`/`NpcSpawnIdentity`, Inkarnationsserien an
`NpcAgents::add`, gemeinsamer run-lokaler Epochenbesitz in Player und
PlaySession, vier NPC-Queries (261 Provider, weiterhin 248 native).
`runtime_npc_spawn_identity` lokal C++17/Werror erfolgreich. `runtime_npc_spawn`
und `editor_module_scene` erweitern echte Spawn-/Despawn- und Query-Tests.
Lokale C++17-Syntaxprüfung der NPC-/Provider-/Integrationstest-Quellen mit
gepinnten Headern erfolgreich (bestehende SpawnRequest-Aggregatwarnungen
beim Test nicht als Fehler behandelt); Integrationstest-Ausführung und
Plattform-CI ausstehend. Keine Persistenz über Save/Reload; QE-10 offen.
Referenzspiel-Integration nach Engine-Update B.2b.3, keine Spielrepo-Änderung.
Prüfbedarf (30.12.2026): Standard-Monotoniezähler, bestehender read-only
Registry/Adapter und NPC-Owner; Routineintegration ohne neue Technik,
Fremdcode, Assets oder Abhängigkeiten, keine kommerzielle Freigabe.


QE-03B.2b.2 CI: PR #258 gemergt; Run 52783554584 erfolgreich.
B.2b.3: Referenzgraph und Spiel-Objective auf FuhTowerDefense-Branch
`feature/qe-03b2b3-vogtland-quest-reference` vorbereitet;
Graph/Objective lokal geprüft, echte Spawn-Integrationstest-Ausführung offen.
Separates Engine-Pin-Update gemäß ADR-004: FuhTowerDefense PR #133;
Spiel-CI und Referenzspiel-Abnahme noch nicht abgeschlossen.

QE-03C.1: `WorldFactObserver` und `WorldFactChange` mit expliziter,
begrenzter Dependency-Menge, deterministischer Reihenfolge, einmaligem
Read pro Adresse/Tick, kanonischen skalaren Snapshots und Statuswechseln.
`gameplay_world_fact_observer` prüft den vollständigen Scope-Schlüssel,
Deduplizierung, atomare Grenzen, echte GameLogic-Owner-/Levelwechsel,
Provider-Diagnosen und unabhängige Run-Observer. Lokaler GL-freier C++17-Test
mit echten Engine-Quellen erfolgreich; neue Quellen -Wall/-Wextra/-Wpedantic/-Werror,
bestehende game_logic.cpp-Aggregatwarnung beim Gesamtlink nicht als Fehler behandelt.
Host-Wiring folgt C.2, narrativer Owner C.3. PR #260 gemergt; Linux x64/ARM
und Windows erfolgreich, macOS-Job abgebrochen (Run 52808730915).

Prüfbedarf QE-03C.1 (30.12.2026): Standard-Observer/Strategy und existierender
lesender Registry-Vertrag, keine neue Technik, Fremdcode, Assets oder
Abhängigkeiten. Keine gesonderte Patentrecherche oder kommerzielle Freigabe.

QE-03C.2: gemeinsamer `QuestHost::fixedWorldTick` und `nativeQuestFixedTick`
für Player und PlaySession, manifestselektierte Native-Abhängigkeiten,
getrennte SDK-Quelle, deduplizierte Union, stabiler Beobachtungstick und
transienter Batch-Zugriff im Native Objective. Kein neuer Owner, keine
Save-Format-Änderung. `gameplay_quest_host`, `project_native_modules` und
`gameplay_world_fact_observer` lokal mit echten C++17-Quellen erfolgreich;
neue Kernquellen und Unit-Tests mit -Wall/-Wextra/-Wpedantic/-Werror
syntaxgeprüft. `editor_module_scene` um echten Tick-/Restart-Test erweitert;
vollständiger Player-/Editor-Build und Plattform-CI ausstehend.
PR #261 gemergt; plattformübergreifende CI erfolgreich (52813704757).
C.3 narrativer Owner folgt; QE-10 Persistenz bleibt offen.

Prüfbedarf QE-03C.2 (30.12.2026): Routine-Wiring der vorhandenen
Observer-/Strategy-Schnittstelle, keine neue technische Methode,
Fremdimplementierung, Assets oder Abhängigkeiten. Keine gesonderte
Patentrecherche oder kommerzielle Freigabe.

QE-03C.3: `NarrativeFacts` / `NarrativeFactDefinition`, ausgewählte
NativeModule-Metadaten und gemeinsamer QuestHost-Owner; explizite typisierte
Scopes, atomare Schreibtransaktion, C.2-Observer, Snapshot formatVersion 1
mit strikt gleicher Schema-Adressmenge. Keine Änderung der bestehenden
GameState-/ECS-Owner und keine zweite Save-Datei. Save-/Load-Sperre bei
vorhandenem narrativem Schema bis zur QE-10-Integration. Die bestehende
Native-Kapazität 248 bleibt erhalten.
`gameplay_narrative_facts`, `project_native_modules` und
`gameplay_quest_host` lokal C++17 erfolgreich; neue Kernquellen und
Unit-Tests mit -Wall/-Wextra/-Wpedantic/-Werror syntaxgeprüft.
`editor_module_scene` erweitert; vollständiger Desktop-/Plattform-CI
sowie Browser-Host-Abnahme ausstehend. Referenzspiele separat nach
Engine-Pin und CI; keine spielbezogenen Regeln im Engine-Repo.

Prüfbedarf QE-03C.3 (30.12.2026): Standard-Map/Registry, vorhandene
Query-Facade, Transaktionsvalidierung und vorhandenes JSON-Snapshot-Muster.
Eigenständige Routineänderung, keine neue technische Methode,
Fremdimplementierung, Assets oder Abhängigkeiten; keine gesonderte
Patentrecherche oder kommerzielle Freigabe.

QE-03C.3: PR #263 gemergt; Linux x64/ARM und Windows erfolgreich,
macOS-Job abgebrochen (Run 52821707067).

QE-04B: `ConditionDocument` JSON formatVersion 1, strikte transaktionale
Codec-Validierung; `ConditionPredicateSchemas` und
`runtime::ConditionRegistry` mit typisierten benannten Parametern,
manifestselektierten `NativeModule::conditionPredicates` und gemeinsamer
`buildConditionRegistry`-SDK-Brücke. Callback ohne World-/Action-Handle,
nur aufgelöste Werte, keine Ausführung beim Laden/Validieren.
`gameplay_condition_document`, `gameplay_condition` und
`project_native_modules` lokal C++17 erfolgreich, neue Quellen und Tests
-Wall/-Wextra/-Wpedantic/-Werror syntaxgeprüft. Plattform-CI ausstehend.
Quest-Guard, Asset-Einbettung, Host-Watches und Inspector folgen QE-04C.
Prüfbedarf QE-04B (30.12.2026): Standard-Registry/Strategy, bestehender
JSON-Parser und Composite-Validierung, keine neue technische Methode,
Fremdimplementierung, Assets oder Abhängigkeiten. Keine gesonderte
Patentrecherche oder kommerzielle Freigabe.


### QE-04C.1 – eingebettete Quest-Guards

- Daten: QuestNode.condition, ConditionDocument-v1-Validierung, drei
  erforderliche Ausgänge, suspending cycle, eigener Fingerprint-Abschnitt.
- Runtime: ConditionPlan je Guard; Fixed-Tick true/false/error bzw.
  Indeterminate-Wartezustand, bestehende Budget-/Snapshot-Semantik.
- Host: exakte deduplizierte Katalog-Watches, reservierter Owner,
  transaktionale Konfiguration, gemeinsame WorldQueries-Typauflösung.
- Editor/MCP: Feldmetadaten condition-document; visuelle
  Condition-Erstellung/Native-Prädikate bleiben C.2/C.3 vorbehalten.
- Unit-Test: gameplay_quest_guard (Roundtrip, Fingerprint, Validierung,
  true/false/error, fehlender Wert, Pause, Snapshot, FactChanges,
  Typfehler und transaktionale Host-Konfiguration); bestehende
  Quest-Graph-/Runtime-/Host-Tests als Regression. Plattform-CI und
  Referenzspiel-/Browser-Abnahme stehen noch aus.

### QE-04C.2 – native Guard-Prädikate

- Daten: gemeinsamer ConditionPredicateSchemas-Vertrag, kontextfreie
  strukturelle Quest-Validierung; strikte Prüfung durch ausgewählten
  Projekt-/Editor-/Runtime-Katalog mit Manifest-Asset-IDs.
- Runtime: getrennte Daten- und Callback-Registry, exakte Versions- und
  Parameter-Schema-Bindung; bestehende ConditionPlan-/Fixed-Tick-Semantik.
- Player/PlaySession: gemeinsame manifestselektierte Registry-Komposition.
- MCP: Guard-Katalog mit ausgewählten Prädikat-Metadaten.
- gameplay_quest_guard erweitert: unbekanntes Prädikat, falsche Version,
  fehlende/falsche Argumente, fehlende/inkompatible Bindung, echte
  Projektladung, MCP-Validierung ohne Callback, fehlende Werte, true/false/error.
  Plattform-CI, Browser- und Referenzspiel-Abnahme ausstehend.

### QE-04C.3.1 – visueller Condition-Inspector

- Standard-UI/Composite-Authoring auf bestehendem QuestDraft, kein neues
  Verfahren, keine neuen externen Abhängigkeiten oder Schutzrechtsprüfung
  erforderlich (Routineänderung UI/Tests gemäß AGENTS.md).
- GL-freie Command-Builder: vollständige Guard-Insertion, Baum-Pfadauswahl,
  Wrap/Append/Remove, Vergleich-/Status-Blätter, exakte FactAddress-Eingabe.
- editor_quest_inspector erweitert: Kanten, Typen, Verschachtelung,
  ungültige Eingaben, Mindestarity, Undo/Redo und persistierter Roundtrip.
- GUI-Smoke quest-condition-inspector: echte Maus-/Tastaturinteraktion,
  verschachtelter Guard, Speichern und exakte JSON-Ausgänge, CI-Screenshot.
  Lokaler GL-freier Test sowie Python-Syntax erfolgreich; GUI-/Plattform-CI
  und tatsächliche Screenshot-Abnahme noch ausstehend.
- C.3.2: schema-gestützte Predicate- und FactAddress-Auswahl; bestehende
  native Blätter bleiben vollständig erhalten.

- Praxis-Tutorial: `docs/tutorials/47-quest-bedingungen.md`, verlinkt in beiden Tutorial-Übersichten und in den Konzepten.


### QE-04C.3.2 – native Prädikate und Faktadress-Formular

- Session-Katalog: ausgewählte Module, native Query-Schemas, exakte
  narrative Adressen und eingebaute Provider-Vorlagen; keine Laufzeitaufrufe.
- Editor: registrierte ID/Version und benannte typisierte Argumente,
  Faktadress-Formular mit expliziten Scope-Feldern und Typfilter,
  strikte ConditionDocument-Validierung, einziges QuestDraft-Batch.
- editor_quest_inspector: Modulauswahl, Callback-Freiheit, ungültige
  Adressen/Argumente/Asset-IDs, Undo/Redo, Save/Reopen.
- GUI-Smoke quest-fact-inspector: tatsächliche Auswahl, Subject-Eingabe,
  gespeicherte Adresse, unveränderte Leveldatei und CI-Screenshot.
  Native GUI-, Browser-, Referenzspiel- und Plattform-Abnahme ausstehend.
- Dokumentation: Condition-Konzept, Editor-Konzept, erweitertes Tutorial 47.


### QE-05A – Command-Schema, Registry und Ausführungsbelege

- Daten: `project/action_schema.hpp`, exakte ID/Version und benannte
  Pflichtargumente; vorhandene QuestValueKind-/Manifest-Asset-Prüfung,
  begrenzte Kataloge und Eingaben, keine Callback-Ausführung.
- Runtime: `runtime/action.hpp`, run-lokaler Command-Dispatcher, Handler
  pro Capability, Ausführungsbeleg vor Ausführung reserviert,
  idempotente Wiederholung, Konflikt- und Budgetdiagnostik, kein
  stiller Retry bei unklarem Owner-Ausgang.
- CTest `gameplay_action`: Schema- und Registrierungsfehler,
  Asset-/Typgrenzen, Reentranz, Kosten-/Belohnungs-Test-Owner und
  echte NarrativeFacts-Transaktion als zweiter Owner, gültige und
  verworfene Belege, Exceptions, Budget, Run-Isolation.
- Keine neue Host-/Graph-/Editor-Anbindung, keine persistente
  Exactly-once-Garantie. NativeModule- und Owner-Adapter, Quest-Knoten,
  Browser und Referenzspiele folgen. Plattform-CI ausstehend.
- Standard-Command-/Registry-Pattern unter Wiederverwendung des bestehenden
  Skalartyps, eigenständige Routine-SDK-Erweiterung; keine neuen Verfahren,
  Abhängigkeiten oder Assets, keine kommerzielle Rechtsfreigabe.
- [Konzept](concepts/actions.md), [Tutorial 48](tutorials/48-quest-actions.md).


### QE-05B.1 – NativeModule- und NarrativeFacts-Adapter

- Data-only: `NativeModule::actions`, `NativeModuleCatalog::actionSchemas`,
  exakte Modulownership, Manifest-Selektion, zehn reservierte eingebaute
  Schema-Slots, atomare Gesamtvalidierung bei Aktivierung.
- Runtime: gemeinsamer SDK-Binder `buildActionRegistry`, ein aktueller
  ECS-Resolver pro Aufruf, kein gespeicherter Level-Handle; native
  Owner-Callbacks bleiben vertrauenswürdiger verlinkter C++-Code.
  `addNarrativeActions` nutzt ausschließlich `NarrativeFacts::apply`.
- CTest `gameplay_action_native`: fehlende/abgewählte/fremde Module,
  Capacity-Rollback, echte ECS-Registry-Wechsel/Travel, ledger-idempotente
  Replays, fünf Typ-Lanes, Asset-/Scope-Isolation, Unset, zweite Run-Instanz,
  echte Condition- und Observer-Auswertung nach Mutation.
- B.1 SDK-only; Legacy-/Request-Adapter, QuestHost/Player/PlaySession,
  Action-Graph/Editor und Browser-/Referenzspiel-Abnahme ausstehend.
- Routine-Command-Adapter mit bestehender ECS-/NarrativeFacts-Schnittstelle,
  keine neuen Verfahren, Abhängigkeiten oder Assets. Plattform-CI ausstehend.
- [Konzept](concepts/actions.md), [Tutorial 48](tutorials/48-quest-actions.md).


### QE-05B.2a – bestehende Variablen, Inventar und Timer

- Daten: sechs feste Legacy-State-Schemas, gemeinsame Katalogkapazität,
  explizite Level-/Game-Adressierung, Number-/Integer-Validierung.
- Runtime: `ActiveLegacyLogic`-Resolver und `GameLogic::applyStateAction`
  auf den vorhandenen Ownern; strikte Unterdeckungs-/Kapazitätsprüfung,
  keine Teilmutation bei Ablehnung; keine Änderung alter Clamp-Regeln.
- Geordnete transiente Änderungsmarker in GameState/GameLogic, bestehende
  Regelwarteschlange und cascadeLimit, keine zweite Event-Kaskade.
- CTest `gameplay_action_legacy`: Owner-Zustand, doppelte Belege,
  ausbleibende Mutation bei Ablehnung, Timer-/Scope-Verhalten, echter
  Query-/Condition-/Observer-Zugriff, Legacy-Regelreihenfolge,
  gepufferte game-weite Folge über Travel, Budgetgrenze und Kompatibilität.
- Keine automatische Quest-/Host-Ausführung; Host-Requests B.2b, Graph C,
  Event-/Save-Persistenz QE-06/QE-10; Referenz-/Browser-Abnahme offen.
- Eigenständige Routine-SDK-Erweiterung mit bestehenden Verfahren,
  keine neuen externen Abhängigkeiten/Assets; Plattform-CI ausstehend.
- [Konzept](concepts/actions.md), [Tutorial 48](tutorials/48-quest-actions.md).


### QE-05B.2b – Host-Requests

- Sechs gemeinsame Schemas für Levelwechsel, Teleport, Effektstart/-stopp,
  Sound und Servo; keine zweite Host-Warteschlange.
- `HostActionContext`/Resolver und vorhandene `LogicRequests`, validierte
  Zielplatzierungen aus `loadGameProject`, echte Assetpfad-Typisierung.
- CTest `gameplay_action_host`: exakte Request-Inhalte, Schema-Parität,
  Replay, Quellen-/Ziel-/Asset-/Anker-/Servo-Prüfung, bereits vorhandene
  Requests, Travel-Konflikte, Budget, Unload und Spielende.
- SDK-only; automatische Fixed-Tick-/Graph-/Editor-Anbindung C,
  Persistenz QE-10, Referenzspiel-/Browser-Abnahme und Plattform-CI offen.
- Routine-Command-Adapter, keine neuen externen Abhängigkeiten oder Assets.
- [Konzept](concepts/actions.md), [Tutorial 48](tutorials/48-quest-actions.md).


### QE-05C.1 – Action-Knoten und SDK-Interpreter

- Graph-v1-Kind action, drei Pflichtausgänge, Literal-Invocation, strikte
  Struktur-/Manifest-/Schema-Prüfung, separater Fingerprint-Abschnitt;
  Action-only-Zyklen bleiben ungültig.
- Gemeinsamer Engine-/Native-Schema-Katalog, MCP quest_node_catalog
  und bestehender validierter quest_batch/Undo/Redo.
- Optionale SDK-ActionRegistry-Bindung, Run-Dispatcher mit eindeutiger
  Instanz/Tick/Step-Belegidentität, Reentranzschutz, Outcome-Routing,
  begrenztes bestehendes Receipt- und Step-Budget.
- CTest gameplay_quest_action plus project_quest_graph und QuestDraft-
  Regression: echte Inventory-Owner, mehrfache Instanzen, Version/Assets,
  Scope des ausgewählten Moduls, Reset, Exception, Schleife/Budget.
- Keine automatische Player-/PlaySession-Ausführung (C.2), keine
  visuellen Action-Formulare oder dynamischen Bindings (C.3),
  Save-/Ledger-Restore gesperrt bis QE-10; Referenzspiel/Browser offen.
- Routine-Interpreter-/Command-Integration mit vorhandenen Verfahren,
  ohne neue Abhängigkeiten oder Assets; Plattform-CI ausstehend.
- [Konzept](concepts/actions.md), [Tutorial 48](tutorials/48-quest-actions.md).

### QE-05C.2 bis QE-10 – Quests im laufenden Spiel

- Knoten assign, wait-time, wait-event, emit-event, schedule, unschedule, line, choice, journal, fork, join, subquest;
  Wertquellen (Literal, Parameter, Variable, Ereignisfeld, Fakt), `triggers` und `events` je Graph, Prüfung über
  Graphgrenzen (`validateQuestCatalog`). Fingerprints alter Graphen unverändert.
- `QuestActionHost`, `collectQuestEvents`, `nativeQuestFixedTick` mit `QuestTickLink`: gleiche Ausführung in Player und PlaySession,
  Host-Wünsche im selben Tick. Der Player führt nun auch `effect`, `effect_stop` und `sound` der bestehenden Regeln aus.
- `HudDialog`, `quest_screen.hpp`: Gespräch, Ziel und Tagebuch als HUD-Daten, GL-frei getestet.
- `SaveGame::narrative`, `QuestHost::snapshot/restore` mit Bericht; PlaySession speichert und lädt auch mit Spielmodulen.
- CTest `gameplay_quest_flow` (Ereignisse, Folgen mit Wiederholung, Dialog, sechs Entscheidungsarten, Seed-Gleichheit, verschachteltes
  Fork/Join, Teilquests, Kaskade über 1000 Ticks, 19 ungültige Graphen, Migration, beschädigte Stände; Speichern und Fortsetzen Tick für
  Tick verglichen), `gameplay_quest_example` (examples/ferry_market durchgespielt, Spur-Prüfsumme, Texte in beiden Sprachen),
  `gameplay_world` (Modulereignis → Strategie → Inventar, Effekt, Modulaktion, Teleport, spätere Folge, Spielstand),
  `runtime_game_hud` (Dialogfeld).
- Offen: Referenzquests im Spiel (QE-16), Browser, Messung auf dem Pi 5.
- Schutzrechte: nicht prüfpflichtig, Begründung im [Konzept](concepts/quest-ablauf.md#herkunft-und-schutzrechte).
- [Konzept](concepts/quest-ablauf.md), [Tutorial 49](tutorials/49-quest-gespraeche.md).

### QE-11 bis QE-14 – Quest-Editor

- `quest_authoring.hpp` (geführte Operationen, Formulare aus Schemas, Anordnung, Warnungen), `quest_simulator.hpp` (Testlauf, Zurückspulen,
  Wegsuche), Befehle `quest_form`, `quest_layout`, `quest_sim`, `game_quests` und neue Operationen in `quest_batch`.
- Graph über der 3D-Ansicht, Formular rechts, Testlauf links; dieselben Befehle wie über MCP.
- CTest `editor_quest_editor`: Quest nur mit geführten Operationen gebaut, jede Knotenart eingefügt, Formularwerte zurückgeschrieben,
  Überlappungsfreiheit, Testlauf, Zurückspulen, Wegsuche, fehlende Texte, laufendes Spiel.
- `tools/editor/smoke.py`: echte Klicks (Linie wählen, Knoten einfügen, Text setzen, speichern); danach Testlauf und Wegsuche mit
  Byte-Vergleich des ganzen Projekts.
- Offen: Browser.
- Schutzrechte: nicht prüfpflichtig, Begründung im [Konzept](concepts/quest-editor.md#herkunft-und-schutzrechte).

### QE-15 – Quests im SDK

- CTest `runtime_greenhouse` (Engine-Build) und `installed_greenhouse` (gegen das installierte Paket): Spiel ohne Figur, Gespräch und
  Bildschirm. Fehlendes Modul wird beim Start und beim Laden der Quest benannt; Spielstand als Text gespeichert, geladen und bis zum
  selben Endzustand weitergespielt; feste Prüfsumme der Questspur.
- Keine Änderung an der Engine nötig. Offen: Browser.
- Schutzrechte: nicht prüfpflichtig, reines Beispiel mit vorhandenen Schnittstellen; keine fremden Inhalte.

### VFX-D.2 – Animationsmarker und Anker

- `project::ModelMark` (`MeshSettings::marks`, `ModelMesh::marks`), `runtime::ModelMarks`, `runtime::AnchoredEffects`, `LastingEffect::socket`;
  benannte glTF-Knoten bewegter Modelle werden zu `ModelSocket`s. Player und PlaySession benutzen dieselben Klassen.
- CTest `runtime_model_marks`: strenges Dokument, Auslösen genau einmal je Durchlauf, übersprungene und gehaltene Bilder, Folgen und Ende mit der
  Figur, volles Budget, abgeschaltete Effekte. `project_mesh_library`: Anker je Bild. `smoke.py`: Marker mit echten Klicks angelegt und entfernt.
- CI: `examples/forge` im Player, drei Schläge in 200 Ticks.
- Schutzrechte: nicht prüfpflichtig, Begründung im [Konzept](concepts/animation-marker.md#herkunft-und-schutzrechte).

### VFX-E – Effekt-Budget

- Anforderung: [Roadmap](roadmap.md) VFX-E, Anforderung VFX-5. Beschreibung: [Effekt-Budget](concepts/effekt-budget.md).
- `runtime_effect_pool`: Anteile nach Abstand, Sparstufe und Wunsch, mindestens ein Partikel je Stoß, ruhiges Licht (kurze Blitze fallen weg, Kurven werden zum Mittelwert).
- `runtime_effect_render`: nächste Schichten und Lichter zuerst, Wechsel bei bewegter Kamera, kein neuer Speicher, der Effekt-Pool bleibt unverändert.
- `runtime_graphics_options`, `gameplay_logic`: Einstellung `effects` wird gespeichert und passt ins Menü.
- CI: `tools/vfx_stress.py` startet den Player mit 48 Effekten in allen Stufen.
- Ungeprüft: echte Grafikkarte, Raspberry Pi 5, Browser.

### QE-12 – Übersicht, Vorlagen, globale Regeln

- `editor/quest_overview.hpp`, Befehle `quest_overview`, `quest_templates`, `quest_create` mit `template` oder `event`. [Konzept](concepts/quest-editor.md#übersicht-vorlagen-regeln), [Tutorial 57](tutorials/57-quest-uebersicht.md).
- CTest `editor_quest_overview`: jede Vorlage gültig und im Testlauf bis zum Erfolg spielbar, Regel als Quest, alle fünf Arten von Zusammenhängen auch im Kreis, offener Entwurf zählt mit.
- `tools/editor/smoke.py`: Quest aus Vorlage und Regel mit echten Klicks angelegt.
- Schutzrechte: nicht prüfpflichtig, Textvorlagen und Auswertung eigener Dokumente.

### VFX-C.12 – Räumliches Feuer und flimmernde Luft

- `project_effect_definition`: Regeln beider Schichten.
- `runtime_camera_reaction`: Anfachen, Höhe und Ort, Luft ohne Flamme, nur die vier nächsten, gültige Ersatzflamme.
- `runtime_effect_render`: Ersatzflamme an, aus und wieder an.
- `tools/editor/smoke.py`: beide Schichten anlegen, speichern, Vorschau.
- Von Hand: `bonfire` und `hot-air` im Player auf hoher Stufe und Standard, Software-Rendering.
- Offen: Tempo auf Pi 5 und echter Grafikkarte; Patentsuche in DPMAregister und Espacenet vor einem kommerziellen Release.

### VFX-C.10 und VFX-C.11 – Übrige Mesh-Karten und Kamera-Ruck

- `project_effect_mesh_assets`: Grenze des Ausschnitts für `MASK` und `BLEND`, Leuchten nur laut Bild, Zuordnung und Mittelwerte der Karten, ungültige Werte.
- `runtime_effect_render` (echte Bilder): Karten mit der hohen Stufe, Mittelwerte ohne sie, eine gemeinsame Karte für zwei Instanzen, Budget, Ausschnitt.
- `gl_smoke_pbr` (FuhGLCore #88) und `gl_smoke_material_maps` (FuhGlGraphics #253): Werte im G-Buffer.
- `runtime_camera_reaction`: Ruck erst im Zeitfenster, schwächer mit der Entfernung, Ereignisse gehen weiter. `project_effect_definition`: Regeln der Schicht.
- `tools/editor/smoke.py`: Kamera-Ruck anlegen und speichern.
- Offen: Pi 5, echte Grafikkarte.

### VFX-A.7 und VFX-C.9 – Dateien und Klänge im Effekt

- Beschreibung: [Dateien eines Effekts](concepts/effect-definition.md#dateien-eines-effekts-vfx-a7), [Klang-Schichten](concepts/effect-definition.md#klang-schichten-vfx-c9), [Tutorial 56](tutorials/56-effekt-dateien.md).
- CTest `runtime_effect_sounds`: Rezept, hörbares Signal am stummen Gerät, nahtlose Wiederholung, Abstand, Ende der Schicht, Obergrenze; Bilder und Modelle aus dem Projekt, kaputte Dateien, kein Zugriff außerhalb; Import bei offenem Entwurf.
- `tools/editor/smoke.py`: Datei in das Fenster gezogen, Klang-Schicht angelegt und gespeichert; Modell ohne Cache gibt dasselbe Bild wie mit Cache.
- `examples/forge`: Funkenbild und Ambossklang, beide selbst erzeugt.
- Ungeprüft: Klang mit echtem Ausgabegerät (Ohr), Raspberry Pi 5, Browser.

### VFX-C.8 – Bewegte Spuren

- Anforderung: [Roadmap](roadmap.md) VFX-C, Anforderung VFX-3. Beschreibung: [Bewegte Spuren](concepts/effect-definition.md#bewegte-spuren-vfx-c8).
- `project_effect_definition`: Lesen, Schreiben, Grenzen, `points` und `seconds` schließen sich aus.
- `runtime_effect_pool`: Länge nach Zeit, schmaler und blasser zum Ende, über das Ende eines Durchlaufs hinweg, Sprung, Stillstand, Stopp.
- `tools/editor/smoke.py`: Spur mit echten Klicks anlegen, speichern, in der Vorschau anspringen.
- CI: `examples/forge` zeigt je Schlag Schwung und Funken.
- Ungeprüft: echte Grafikkarte, Raspberry Pi 5.

### HUD: kleine Anzeige und Gespräche am unteren Rand

- Beschreibung: [Schnittstellen für Spiele](concepts/spiel-schnittstellen.md) (`HudStyle::compact`, `HudDialog::bottom`, Ziffern).
- `game_hud_test`: Die kleine Anzeige deckt mindestens 12 % weniger Bild ab und zeigt alles weiter an; Gespräche stehen am Rand, Antworten nebeneinander, drei Fenstergrößen.
- Standardwerte bleiben: Spiele ohne diese Schalter sehen aus wie vorher.
- Schutzrechte: nicht prüfpflichtig, reine Anordnung vorhandener Bausteine.

### CIN-01 – Bestandsanalyse und Planung für Cinematics

- [CIN-Konzept](concepts/cinematics.md), [Roadmap CIN-01–CIN-16](roadmap.md#cin);
  konkretisiert die bestehenden Anforderungen GEN-2/GEN-A4, CAM-2,
  GP-1/2, ANI, AUD, VFX, ED und TIER. Revisionsbasis und Soll–Ist
  sind im Konzept dokumentiert; bestehende Maßnahmen sind keine
  Nachweise für einen fertigen Sequencer.
- Geplant: versionierte Sequenz-Assets, GL-freier Timeline-Kern,
  Kamera-/Actor-/Effekt-/Audio-/Media-Tracks, gemeinsame Host- und
  Quest-Anbindung, lokalisierte barrierearme Wiedergabe,
  integrierter Editor und SDK-/Export-Vertrag.
- Referenz: bestehendes Intro in FuhTowerDefense / Call of the Vogt
  (separates Fenster, Prototype-Media, eigenes Startup-Testprogramm);
  neutrales SDK-Beispiel und Echtzeit-Quest-Szene geplante CIN-16-Abnahmen.
- Status: nur Dokumentation; keine neuen Tests, Builds, Medien oder
  Implementierung in diesem PR. ADR vor CIN-02. Native CI, Pi-5-
  Performance-/Bild-/Hörprüfung, Browser W2–W4 und kommerzielle
  Freigabe bleiben offen. Schutzrechte: reine Planung ohne neue
  technische Verfahren/Abhängigkeiten, spätere konkrete Verfahren
  vor Integration gemäß AGENTS.md prüfen.

### Wegvorschau von mehreren Seiten

- `RoutePreview`: je Entität ein Weg, alle werden gezeigt (`tools/player/main.cpp`), beschrieben auf der [Entwickler-Seite](entwickler.md).
- Nachweis: Call of the Vogt zeigt in Adorf zwei Wege; die Ausgabe `Route preview:` nennt beide Längen. Ein Weg allein sieht aus wie vorher.
- Schutzrechte: nicht prüfpflichtig, dieselben Pfeile mehrfach.
### CIN-02 bis 05, 11 und 12 – Kern für Zwischenszenen

- Beschreibung: [ADR 009](adr/009-cinematic-kern.md), [Was es heute gibt](concepts/cinematics.md#stand), [Tutorial 55](tutorials/55-zwischenszenen.md).
- Code: `project/cinematic.*`, `runtime/cinematic.*`, `HudRenderer::drawCinematic`, `GameSounds::scene`, Regelaktion `cinematic`, `editor/cinematic_commands.cpp`, Einbau in `tools/player/main.cpp`.
- `cinematic_test`: Hin- und Rückweg der Datei, 21 abgelehnte Dokumente, gleiche Ereignisse bei fünf Schrittweiten, langer Sprung ohne Verlust, Pause, Überspringen, Abbruch, Kamera, fehlende Platzierung, Editor-Befehle.
- CI: `examples/cutscene_demo` im Player, einmal durch Überspringen beendet.
- Offen: Pi 5, echter Controller, Browser, Bildprüfung auf echter Grafikkarte, Anzeige beim Test im Editor.
- Schutzrechte: nicht prüfpflichtig, Begründung im ADR.

### CIN-06, 07, 09, 12 und 13 – Figuren, Effekte, Ton und Quests in Zwischenszenen

- Beschreibung: [Was es heute gibt](concepts/cinematics.md#stand), [Tutorial 55](tutorials/55-zwischenszenen.md).
- Code: `CinematicActor`, `CinematicEffect`, `once`, `hideHero`, `fade` in `project/cinematic.*`; `CinematicActorView`, `CinematicEffectView` in `runtime/cinematic.*`; Regelereignisse `cinematic_event` und `cinematic_end`; Questaktion `engine.host.cinematic.play`; Anzeige in `tools/player/main.cpp`.
- Meshes eines Projekts ohne Modul lassen sich jetzt im Player über ihren Namen nutzen.
- `cinematic_test`: Weg, Blick, Gelände, Bewegung, Effekt an einer Figur, zweiter Aufruf einer gesehenen Szene, Ereignisse für Regeln, fünf weitere abgelehnte Dokumente. `action_host_test`: Questaktion.
- Bilder aus `examples/cutscene_demo` angesehen. Mit Ton nicht angehört.
- Offen: die Reste in der Tabelle des Konzepts, Pi 5, echte Grafikkarte, Controller.
- Schutzrechte: nicht prüfpflichtig. Figuren entlang von Schlüsselpunkten zu bewegen und fertige Bilder der Modelle zu zeigen sind Grundverfahren; eigener Code, `smith.gltf` und `sparks.vfx.json` stammen aus `examples/forge`.

### CIN-04 und 12 – Szenen ohne Spielhilfen, Tests ohne Szenen

- Code: Der Player blendet die Wegpfeile (`runtime::RoutePreview`) aus, solange eine Szene ihre Kamera zeigt. `CinematicHost::skipAll`, Player-Option `--skip-scenes`.
- `cinematic_test`: überspringbare Szene endet im ersten Schritt mit ihren nötigen Ereignissen, eine feste Szene läuft weiter. Die Wegpfeile prüft ein Bild aus dem Player.
- Schutzrechte: nicht prüfpflichtig, Anzeige und Testoption ohne neues Verfahren.

### Große Mengen von Figuren, Schritt 1: Bewegung

- Beschreibung: [Obergrenze und Messwerte](concepts/game-logic.md#obergrenze-und-messwerte).
- Code: `NpcAgents` (Obergrenze 4096, seltener planen, Höhe einmal je Takt), `CollisionWorld::raycast` (senkrechter Strahl).
- `npc_spawn_test`: 1500 Figuren kommen alle an; senkrechter und schräger Strahl treffen denselben Boden.
- Offen: sparsame ferne Modelle, Überblenden zwischen Haltungen, Messung auf Pi 5 und echter Grafikkarte.
- Schutzrechte: nicht prüfpflichtig. Routineoptimierung vorhandener Verfahren ohne neue Technik: seltener rechnen, Doppeltes vermeiden, Höhe direkt ablesen.

### FPS-01B: relative Eingabe

- FuhGLCore-Referenz: `c4995a67a71943d752fe73306994aaed6a815139` (PR #87; Core-CI samt X11/Xvfb-Integration erfolgreich).
- Engine: `player_mouse_look` prüft die Capture-Policy und Freigabeübergänge; Paket-CI prüft die Verlinkung des neuen API. Manuelle Abnahme am physischen Desktop bleibt offen. [Konzept](concepts/relative-mouse-look.md).

### Große Mengen von Figuren, Schritt 2: sparsame ferne Modelle

- Beschreibung: [Modelle aus Spielmodulen](concepts/lod.md#modelle-aus-spielmodulen).
- Code: `ModelMesh::distant`, `lodFrames` im Player, Modellcache (neue Kennung), `applyMeshSettings`, Prüfung in `NativeModuleCatalog::models`.
- `model_cache_test`, `mesh_library_test`.
- Schutzrechte: nicht prüfpflichtig. Eine weitere Detailstufe im vorhandenen LOD-Verfahren, das Modell liefert das Spiel.

### Große Mengen von Figuren, Schritt 3: Wegfelder ohne Ruckler

- Beschreibung: [Obergrenze und Messwerte](concepts/game-logic.md#obergrenze-und-messwerte).
- Code: `NavGrid::startField`, `reachField`, `growField`, `cut`; `NpcAgents::fieldTo`; Hinweis im Player.
- `game_logic_test`: schrittweise und ganz gerechnete Felder haben dieselben Entfernungen und Wege.
- Schutzrechte: nicht prüfpflichtig. Kürzeste Wege nach Dijkstra mit Entfernungsfächern (Dial 1969, Denardo und Fox 1979), vorzeitig angehalten; eigener Code.

### Mehr als 16 Ziele: Wegfelder verdrängen sich nicht mehr

- Beschreibung: [Obergrenze und Messwerte](concepts/game-logic.md#obergrenze-und-messwerte).
- Code: `NpcAgents::fieldLimit`, `fieldsStarted`, `fieldTo`.
- `npc_spawn_test`: 80 Figuren mit 40 Zielen, jedes Feld wird genau einmal begonnen.
- Gemessen auf ARM (Cortex-A78), 2000 Figuren, 17 Ziele: 21,6 ms je Takt mit 16 Feldern, 1,1 ms mit 64. Raspberry Pi 5 nicht gemessen.
- Schutzrechte: nicht prüfpflichtig, nur eine andere Obergrenze eines vorhandenen Zwischenspeichers.

### Minikarte

- Beschreibung: [Gezeichnetes HUD](concepts/native-modules.md#gezeichnetes-hud). Teil von HUD-5; die Karte aus dem Raumgraphen eines Dungeons ist offen.
- Code: `hud::HudMap`, `resolveMap`, `mapGround`, `HudRenderer::setMapGround`; Einbau in `tools/player/main.cpp`.
- `game_hud_test`: Platzierungen, Norden oben, Sicht, Alarm am Rand, 3000 gleiche Marken, Grund, Lage neben und über den Karten, Klick.
- Gezeichnet im Beispielspiel geprüft, auf echter Grafikkarte und Raspberry Pi nicht.
- Schutzrechte: nicht prüfpflichtig. Übersichtskarte mit Abstandsprüfung, übliches HUD-Element, eigener Code ohne fremde Bestandteile.

### Große Figuren kreisen nicht mehr um einen Wegpunkt

- Beschreibung: [Mengen und Schwärme](concepts/game-logic.md#mengen-und-schwärme).
- Ursache: Die eigene Bahn im Gedränge ist bis zu 3 × `space` breit, der Umkreis eines Wegpunkts war aber für kleine Figuren bemessen. Zwei große
  (`space` 3) konnten ihn endlos umkreisen, eine Welle endete dann nie.
- Code: `bulk()` in `npc_agents.cpp`. Figuren mit `space` bis 1 laufen unverändert.
- `npc_spawn_test`: drei Lagen, die ohne die Korrektur hängen. Dazu eine einmalige Suche mit 600 zufälligen Paaren: vorher 20 hängend, danach keines.
- Schutzrechte: nicht prüfpflichtig, Fehlerkorrektur einer Entfernungsschwelle.

### Schneller Start: Detailstufen und HUD-Bilder nur einmal berechnen

- Beschreibung: [Modelle aus Spielmodulen](concepts/lod.md#modelle-aus-spielmodulen), [Spielstände](tutorials/25-spielstaende.md).
- Code: `project::SimplifyCache`, `hud::cachedPictures`, `runtime::cacheDirectory`; Einbau in `tools/player/main.cpp`.
- `simplify_cache_test`: mit und ohne Datei dasselbe Ergebnis bis aufs Bit, zweiter Start rechnet nichts, anderes Programm, geänderte und beschädigte Datei.
- Gemessen im Beispielspiel auf einem Server mit zwei Kernen: Abschnitt „models“ 9,6 s beim ersten, rund 1 s beim zweiten Start.
- Schutzrechte: nicht prüfpflichtig, gewöhnlicher Zwischenspeicher eigener Ergebnisse.

### CIN-04 bis 13 – Zwischenszenen vollständig im Ablauf

- Beschreibung: [Was es heute gibt](concepts/cinematics.md#stand), [ADR 009, Ergänzung](adr/009-cinematic-kern.md), [Tutorial 55](tutorials/55-zwischenszenen.md).
- Code: `project/cinematic.*`, `project/media.*`, `runtime/cinematic.*`, `tools/player/scene_media.hpp`, `HudRenderer::setScenePicture` und `cinematicOptionRects`, `PlayAudio::voice`, `AudioEngine::setPaused`, `seconds`
  und `setDucking`, `PlayMenu::setScenes`, `SaveGame::scene`, `HighQuality::setScene`, Einbau in `tools/player/main.cpp`.
- Korrektur im Mixer: Ducking brauchte das Vielfache der eingestellten Zeit, weil die Hüllkurve je Block nur um einen Abtastwert weiterging. Jetzt stimmt die Zeit, und der Pegel gleitet innerhalb eines Blocks.
- `cinematic_test`: Hin- und Rückweg aller Spuren, 15 weitere abgelehnte Dokumente, Kurve ohne Knick, Ausweichen, Licht, Wetter, Look, Bilder, Bewegungswechsel, Entscheidung, Speichern und Laden, Wiederholen, Film mit
  Sprüngen und Fehlern, Export. `audio_test`: Dauer des Absenkens, angehaltene Stimme. `game_logic_test`: Menü.
- Player: `examples/cutscene_demo` mit Entscheidung, Speichern, Laden und Levelwechsel; Bilder in „hoch“ und „Standard“ angesehen. Stimme und Bild lagen in der Aufnahme höchstens 17 ms auseinander.
- Offen: mit dem Ohr, auf dem Pi 5, auf echter Grafikkarte, mit echtem Controller und im Browser nicht geprüft.
- Schutzrechte: Vorprüfung der Tiefenschärfe im [Konzept](concepts/cinematics.md#schutzrechte), sonst Grundverfahren.

### CIN-02 und 14 bis 16 – Szenen-Editor, Messung, Export und SDK-Beispiel

- Beschreibung: [Im Editor](concepts/cinematics.md#im-editor), [Messen](concepts/cinematics.md#messen), [Tutorial 58](tutorials/58-szenen-editor.md).
- Code: `editor/cinematic_draft.*`, `editor/cinematic_commands.cpp`, `tools/editor/scene_timeline.hpp`, `tools/editor/scene_panel.hpp`, Einbau in `tools/editor/main.cpp`; 99-%-Wert, Ladezeit und Speicher in `tools/player/benchmark.*`.
- `cinematic_test`: alle Operationen, 16 Formulare stimmen mit dem Dokument überein, alles oder nichts, Rückgängig, Prüfung, Speicherschutz, Vorlagen, Export. `runtime_cutscene_consumer` und `installed_cutscene`: Szene, Entscheidung
  und Film nur mit dem SDK. `benchmark_test`: Bericht.
- `tools/editor/smoke.py`: eine Szene mit Maus und Tastatur gebaut, gespeichert und im Player gezeigt; Ansehen ändert keine Datei; dieselben Befehle über MCP.
- Export des Beispiels gestartet, der Film läuft im exportierten Player.
- Offen: Pi 5, echte Grafikkarte, Browser. Ein Kurveneditor fehlt, Übergänge haben vier feste Arten.
- Schutzrechte: nicht prüfpflichtig. Eine Zeitachse mit Balken und Rauten ist in Schnittprogrammen seit Jahrzehnten üblich; eigener Code.
