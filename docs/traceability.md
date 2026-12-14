# Anforderungen und Nachweise

Stand: 11.12.2026. Referenz des hardwaregeprüften M2-Bestands:
`774028c323ab2765f4955c88a63b89f3a7160d88` (Main nach PR #17).
Die folgenden Nachweise sind Teilabnahmen, keine pauschale Behauptung, alle
Anforderungen der jeweiligen Etappe seien erfüllt.

| Anforderungsbereich | Nachweis im Referenzstand | Rest |
| --- | --- | --- |
| RB-1–RB-3, QS-1 | CMake, `examples/package_consumer`, `tools/check_layering.py`, CI `.github/workflows/build.yml` | geplante Einzelmodul-Ziele |
| RT-1, RT-2, RT-4, RT-8 | `headless_application`, `gameplay_fixed_step`, `engine_configuration`, `gameplay_random_stream` | weitere Runtime-Features, vollständiger Replay |
| SYS-1–SYS-3 | `entity_registry`, `entity_scene_binding`, `entity_system_schedule`; [ADR 001](adr/001-entity-registry.md) | Jobs, Inspector und umfassende Reflexion |
| PHY-1–PHY-6, CAM-1 | `physics_character_controller`, `fuhgame_walk_world --seed 42 --once`; [ADR 002](adr/002-kinematic-character.md) | exakte Kapsel-Sweeps, weitere Kamera-Rigs, vollständige Kollisionsabnahme |
| TIER-4, TIER-5, PI-1/PI-6 | [Pi-5-Hardwarebericht](spikes/pi5.md); Desktop-GL 3.1, V3D, Terrain-, Character-, Streaming- und Avatar-Readback | vollständige Feature-Matrix/FPS; [Pi 4](spikes/pi4.md) offen |
| LIC-1, LIC-3 | [LICENSE](../LICENSE), [THIRD_PARTY](../THIRD_PARTY.md), [ADR 0001](adr/0001-lizenz.md) | Export-Attribution in M10 |
| ED-8 (Teil) | [Projektmanifest v1](concepts/project-manifest.md), Unit-Test `project_manifest` und Paket-Consumer | Projektbrowser, Import, Modulregistrierung und vollständige Asset-Validierung |
| ED-2, SYS-4–SYS-6 (Teil) | [Komponenten und Prefabs v1](concepts/prefabs.md), Unit-Tests `project_prefab`, `project_scene_prefab`, Paket-Consumer | GPU-Fachadapter, Inspector, Migration, verschachtelte Prefabs und Performance-Abnahme |
| Level-Dokumente (M3.3, Teil) | [Level v1](concepts/levels.md), Unit-Test `project_level`, Paket-Consumer | Fachgeneratoren, Editor-UI, vollständige Projektvalidierung und Performance |
| Editor-Shell / KI-Commands (M3.4, Teil) | [Editor](concepts/editor.md), Unit-Test `editor_session`, Ubuntu-Framebuffer/MCP-Smoke | vollständige Asset-/Komponentenbearbeitung, Gizmos, Play-Isolation, Performance |
| ED-3, ED-16 (Teil): Commands, Undo/Redo, Transaktionen, Löschen/Duplizieren, Drag-and-Drop/`level_place` (M3.5) | [Editor](concepts/editor.md), Unit-Test `editor_session` (Batch-Rollback, Undo/Redo, Log, Replay, History-Grenze, Delete/Duplicate auch für generierte Inhalte, Place), Ubuntu-Framebuffer/MCP-Smoke mit simuliertem Drag-and-Drop | Erzeugen neuer Entities/Komponenten, Play-Isolation, fehlerhafte Importdatei |
| ED-10 (Teil), U-18: Geo-Import als Level-Welt (M3.5) | [Level v2](concepts/levels.md#geo-welt-v2), [Geo-Import](concepts/editor.md#geo-import-overpass-api), Unit-Tests `project_level` (v1-Migration, Welt-Validierung) und `editor_session` (Offline-Fixture), manueller Lauf mit Live-Terrain | Live-Overpass-Nachweis, Wasser/Materialien in der Vorschau, Performance |
| Player-Laufzeitstart (Teil von Schritt 7) | `fuhgame_player examples/geo_demo --once` und `examples/editor_demo --once` (CI, GL 3.1): Projekt laden, Geo- bzw. flache Welt, Streaming-Kollision, Bewegung, Tiefen-Readback | Prefab-Meshes, Spawn-/Kamera-Komponenten, Export ohne Quellassets (M10) |
| ED-1, ED-4 (Teil): Play/Pause/Step/Stop (M3.5) | [Editor](concepts/editor.md#play-sitzung), Unit-Test `editor_session` (Isolation von Dokument/History/Dateien, Pause, Einzelschritt, Freigabe), MCP `game_*` | Übernahme von Laufzeitänderungen, `entity_*`/`world_set` |
| ED-10 (Teil), GEN-R6 (Teil), U-16: Dungeon als Level-Welt (M3.6) | [Dungeon-Welt](concepts/levels.md#dungeon-welt-v2), [Editor](concepts/editor.md#dungeon-generator), Unit-Tests `project_level` (Roundtrip, Bereichsprüfung) und `editor_session` (gleiche Parameter → gleicher Graph, anderer Seed → anderer, Undo, Spielen mit Wandkollision), `fuhgame_player examples/dungeon_demo --once` unter GL 3.1, Editor-Smoke klickt „Erzeugen“, „Würfeln“ und einen Raum-Override im Reiter „Räume“; Override-Bindung an den Raumgraphen (`editor_session`), Türen blockieren/öffnen/kein Schließen auf der Figur (`editor_session`); Spawn-Regeln: Roundtrip/Validierung (`project_level`), Spawns auf Sockeln, Tag-Regel im Bossraum, Instanzen im Spiel, Undo (`editor_session`); Editor-Smoke fügt im Reiter „Räume“ eine Spawn-Regel hinzu und löscht sie; Raumtyp-Override: gleicher Graph, neue Rolle, Ein-/Ausgang abgelehnt, Spawn-Regeln folgen, Undo (`editor_session`) | Schlüssel/Bossraum-Logik |
| Bedienbarkeit (M3, Teil): deutsche Editor-Oberfläche, Reiter-Layout, Hilfe, Tastenkürzel, Tutorials | [Tutorials](README.md), [Editor](concepts/editor.md#m34-erste-editor-shell-und-ki-bedienung), Editor-Smoke bedient die Oberfläche über deutsche Beschriftungen (`--click „Erzeugen“` usw.) | Nutzertest mit Kindern, weitere Sprachen |
| ED-10 (Teil), CON-2 (Teil), U-17: Epochen-Objekte (M3.6) | [Epochen-Objekte](concepts/editor.md#epochen-objekte), [`prop.period`](concepts/prefabs.md#epochen-objekte-propperiod), `editor_session` (Katalog, Validierung ohne Dateien, Anlegen + Platzieren, Wiederverwendung, kein Überschreiben, Welt-AABB, Kollision in der Play-Sitzung, Undo/Redo, Speichern/Öffnen), Editor-Smoke zieht zwei Objekte aus dem Reiter „Dinge“ in eine Projektkopie | Türflügel/Deckel als Gameplay, LOD, feinere Kollision |
| M3-Abnahme, BLD-1 (Teil, Projektvorlage): Neues Projekt | [Neues Projekt](concepts/editor.md#neues-projekt), `editor_session` (Projekt-IDs, Vorlagen, kein Anlegen in belegte Ordner, leeres Projekt → zwei Räume aus Seed → Play → Stop ohne Dateiänderung → Speichern → Öffnen, Dungeon-Vorlage spielbar), Editor-Smoke legt über die Startseite ein Dungeon-Projekt an | weitere Vorlagen (Geo-Ort), Projekt umbenennen/löschen im Editor |
| ED-5–ED-7, ED-9, CON-1–CON-3 | M3 geplant | fachliche Generator-Tests |
| PHY-7, GP-4 (Teil), PHY-9 (Teil), PHY-13 (Teil): Trigger und dynamische Körper | [Spiel-Bausteine](concepts/editor.md#spiel-bausteine), `dynamic_bodies_test` (Fallen und Liegenbleiben, Abprallen, Stapeln zur Ruhe, Wand, Reibung Box gegen Ball, Spieler als Hindernis, bitgleiche Wiederholung, Trigger einmal/mehrfach, Dinge-Filter, Schieben und Meldung über `PlayObjects`), `editor_session` (`body_create`/`trigger_create`, nie überschreiben, Ball fällt und kommt zur Ruhe, Zone meldet genau einmal, Speichern/Öffnen), Editor-Smoke (Reiter „Spiel“, Play mit Meldung), Player zeichnet Körper und meldet Auslöser | Drehung, Gelenke, Schlafzustand, Broadphase für 500 Körper, CCD für sehr schnelle Körper, Stay-Ereignisse, Aktionen statt Meldungen (M5) |
| Editor-Orbit-Kamera (M3) | [Konzept](concepts/editor-camera.md), `editor_camera`, EGL-Smoke (inkl. Picking nach Navigation) | Native Desktop-Ereignisse, Geo-Großwelt-Abnahme |
| Direkte 3D-Objektbearbeitung (M3) | [Gizmos](concepts/editor-gizmos.md), `editor_gizmo`, `editor_camera`, EGL-Smoke (Picking, 4 Formate, Verschieben bei 3 Größen, Drehen, Skalieren, Vorschau, ein Command, Undo/Redo, Escape) | Native Desktop-/HiDPI-Abnahme, Mehrfachauswahl, vollständige Dekorationsverdeckung |
| PHY-1–3, PHY-9, PHY-13 (Teil): native 3D-Physikwelt | [Physik-Konzept](concepts/physics-engine.md), `physics_world` (Kräfte, Drehung, Schlafen, Körper/Layers, Entfernen, Wiederholbarkeit, Heightfield, Mesh, Türen/Chunk-Reload und Terrain-Fallback), SDK-Consumer, EGL-Spielplatz mit echten Screenshots | Runtime-/ECS-Integration der statischen Brücke, Kontakte, CCD, Gelenke, Benchmark |
| CAM-1 (Teil): Kamerawechsel | `physics_character_controller` (Modus-Wechsel, von oben ohne Wandsprung, Augenhöhe), Taste C in Player und Play-Sitzung; Start-Kamera pro Level (`editor_session` `cameraChecks`) | Überblenden ohne Sprung, weitere Gameplay-Kamera-Rigs |
| PHY-8, PHY-10, AUD-1–AUD-4 | M4 geplant | Physik-/Input-/Audio-Abnahme |
| ED-11, ED-17, GP-11–GP-13 | M5 geplant | Graph-Validator, Schrittbudget, deterministische Events, Headless/Editor-Parität |
| AI-1–AI-10, GEN-R5 | M6 geplant | authored/streamed Navmesh, Pfad, Hindernis, NPC-Verhalten |
| ED-12–ED-14, ANI-1–ANI-11, HUD-1–HUD-5 | M7 geplant | Clip-/UI-/Effekt-Roundtrip, Rückfälle und Vorschau |
| GEN-R1–GEN-R9, ED-15, weitere Genres | M8 geplant | eigene Genre-Module und Dungeon-RPG-Referenz |
| SAV-1–SAV-6, NET-1 | M9 geplant (SAV-5 als Datenbasis M3) | versionierter Roundtrip, Migration, optionaler Netzwerkadapter |
| BLD-1–BLD-5, ED-18, CON-4, GEN-D | M10 geplant (Projektvorlage M3) | Cook, Standalone-Export, Genre- und Tier-Abnahme |

Weitere Anforderungen und Akzeptanzkriterien bleiben in [requirements.md](requirements.md)
dokumentiert; diese Übersicht wird mit nachgewiesenen Implementierungen ergänzt.
Die [Roadmap](roadmap.md) enthält keine automatischen Abnahmebehauptungen.

