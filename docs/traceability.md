# Anforderungen und Nachweise

Stand: 10.12.2026. Referenz des belegten Ist-Bestands:
`2a1c2ec5169a6df6679ed4b469a309624ca31b05` (Main nach PR #12).
Die folgenden Nachweise sind Teilabnahmen, keine pauschale Behauptung, alle
Anforderungen der jeweiligen Etappe seien erfüllt.

| Anforderungsbereich | Nachweis im Referenzstand | Rest |
| --- | --- | --- |
| RB-1–RB-3, QS-1 | CMake, `examples/package_consumer`, `tools/check_layering.py`, CI `.github/workflows/build.yml` | geplante Einzelmodul-Ziele |
| RT-1, RT-2, RT-4, RT-8 | `headless_application`, `gameplay_fixed_step`, `engine_configuration`, `gameplay_random_stream` | weitere Runtime-Features, vollständiger Replay |
| SYS-1–SYS-3 | `entity_registry`, `entity_scene_binding`, `entity_system_schedule`; [ADR 001](adr/001-entity-registry.md) | Reflexion, Prefabs, Jobs, Inspector |
| PHY-1–PHY-6, CAM-1 | `physics_character_controller`, `fuhgame_walk_world --seed 42 --once`; [ADR 002](adr/002-kinematic-character.md) | exakte Kapsel-Sweeps, vollständig integrierte Chunk-Kollision, weitere Kamera-Rigs |
| TIER-4, TIER-5, PI-1/PI-6 | [Pi-5-Hardwarebericht](spikes/pi5.md); Desktop-GL 3.1, V3D, Engine-Terrain-Readback | vollständige Feature-Matrix/FPS, Character-/Streaming-Hardwaretest; [Pi 4](spikes/pi4.md) offen |
| LIC-1, LIC-3 | [LICENSE](../LICENSE), [THIRD_PARTY](../THIRD_PARTY.md), [ADR 0001](adr/0001-lizenz.md) | Export-Attribution in M10 |
| ED-1–ED-10, ED-16, SYS-4–SYS-6, CON-1–CON-3, GEN-R6 | M3 geplant | Projekt-Roundtrip, Prefab/Level-Validator, Undo/Redo, Play-Isolation, Generator-Tests |
| ED-19–ED-21 | M3 geplant | Modus-Roundtrip, Vorlagen, Drag-and-drop, Tastaturworkflow, Recovery, erste Usability-Erprobung |
| PHY-7–PHY-10, CAM-1, AUD-1–AUD-4 | M4 geplant | Physik-/Input-/Audio-Abnahme |
| ED-11, ED-17, GP-11–GP-13 | M5 geplant | Graph-Validator, Schrittbudget, deterministische Events, Headless/Editor-Parität |
| ED-22–ED-23 | M5 geplant | Regel-/Graph-Parität, No-Code-Sammelspiel, Usability-Prüfung mit unerfahrenen Nutzern und freiwillig mit Kindern |
| AI-1–AI-10, GEN-R5 | M6 geplant | authored/streamed Navmesh, Pfad, Hindernis, NPC-Verhalten |
| ED-12–ED-14, ANI-1–ANI-11, HUD-1–HUD-5 | M7 geplant | Clip-/UI-/Effekt-Roundtrip, Rückfälle und Vorschau |
| GEN-R1–GEN-R9, ED-15, weitere Genres | M8 geplant | eigene Genre-Module und Dungeon-RPG-Referenz |
| SAV-1–SAV-6, NET-1 | M9 geplant (SAV-5 als Datenbasis M3) | versionierter Roundtrip, Migration, optionaler Netzwerkadapter |
| BLD-1–BLD-5, ED-18, ED-24, CON-4, GEN-D | M10 geplant (Projektvorlage M3) | Cook, Standalone-Export, Genre- und Tier-Abnahme |

Weitere Anforderungen und Akzeptanzkriterien bleiben in [requirements.md](requirements.md)
dokumentiert; diese Übersicht wird mit nachgewiesenen Implementierungen ergänzt.
Die [Roadmap](roadmap.md) enthält keine automatischen Abnahmebehauptungen.
