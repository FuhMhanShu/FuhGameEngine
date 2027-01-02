# FuhGameEngine – Anforderungen

Status: **v0.4 – Entwicklungsplanung** (2026-12-10), gemäß der Neupriorisierung des Maintainers.
Die Anforderungen sind Zielzustände, keine Behauptungen über bereits implementierte Funktionen.
Änderung v0.4: universelle Spieleentwicklungsumgebung, früher FuhGameEditor (M3), Projekt-/Level-/Prefab-Workflow,
visuelles Scripting, spezialisierte Editoren und optionale Gameplay-Module. Handgebaute,
generierte und hybride Levels werden gleichrangig unterstützt. [Roadmap](roadmap.md) und
[Editor-Konzept](concepts/editor.md) konkretisieren die Lieferreihenfolge.
Änderung v0.3: Portierungsplan Raspberry Pi ([8.1](#81-portierungsplan-raspberry-pi)).
Änderung v0.2: Zielgenres (Action-RPG, Shooter, Adventure, Aufbau-Strategie), Hardware-Tiers inklusive ARM/Raspberry Pi 4
und rund sechs Jahre alter PCs, Ressourcenschonung als Querschnittsanforderung
([4.3](#43-zielplattformen-und-hardware-tiers), [6.15](#615-genre-bausteine), [6.16](#616-ressourcenschonung)).
Sprache dieses Dokuments: Deutsch. Code, Kommentare und API-Doku bleiben Englisch.

Grundlage ist eine Durchsicht des Repos [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics)
(Stand: Merge PR #133). Alles unter „Ausgangslage" ist aus dem dortigen Code und den Docs entnommen, nicht
geschätzt.

## Inhalt

1. [Zweck und Leitprinzipien](#1-zweck-und-leitprinzipien)
2. [Ausgangslage: Was FuhGlGraphics schon kann](#2-ausgangslage-was-fuhglgraphics-schon-kann)
3. [Lücken: Was eine Game Engine zusätzlich braucht](#3-lücken-was-eine-game-engine-zusätzlich-braucht)
4. [Rahmenbedingungen](#4-rahmenbedingungen)
5. [Architektur](#5-architektur)
6. [Funktionale Anforderungen](#6-funktionale-anforderungen)
7. [Nicht-funktionale Anforderungen](#7-nicht-funktionale-anforderungen)
8. [Anforderungen an FuhGlGraphics (Upstream)](#8-anforderungen-an-fuhglgraphics-upstream)
9. [Offene Entscheidungen](#9-offene-entscheidungen)
10. [Meilensteine](#10-meilensteine)
11. [Risiken](#11-risiken)
12. [Anhang](#12-anhang)

Notation: Jede Anforderung hat eine ID, eine Priorität (**M** = muss, **S** = soll, **K** = kann) und einen
Meilenstein (M0–M10, siehe [Abschnitt 10](#10-meilensteine)).

---

## 1. Zweck und Leitprinzipien

**Zweck.** FuhGameEngine liefert eine universelle Spieleentwicklungsumgebung und macht aus FuhGlGraphics (Rendering, prozedurale Welt, Simulation, Editor, MCP) eine
Engine, mit der man ein **Spiel** baut: Eingabe, Spielschleife, Entities, Kollision/Physik, Audio, Animation,
KI, Speichern/Laden, Paketierung. FuhGlGraphics bleibt die Grafik- und Weltschicht; FuhGameEngine liegt
**darüber**.

**Zielbreite (Vorgabe des Maintainers):** Die Engine ist **genre-neutral** und soll Action-RPG, Shooter, Adventure
und Aufbau-Strategie tragen; weitere Genres (z. B. Plattformspiele) sollen ohne Änderungen am Kern möglich sein. Spiele sollen noch auf **rund sechs Jahre alter Hardware** laufen; eine Zielplattform
ist **ARM (Raspberry Pi 5 als Referenz; Pi 4 nur optional mit sehr niedriger Priorität)**. Es wird grundsätzlich **so hardwareschonend wie möglich** programmiert.

**Identität:** Die prozedurale Kompetenz von FuhGlGraphics (*„A seed becomes a living world."*) bleibt eine
Stärke, aber keine Voraussetzung. Ein Spiel kann eine handgebaute Arena, einen modularen Dungeon,
eine offene Seed-Welt oder eine Kombination verwenden. Kein Spiel muss Weltgenerierung, Wetter,
Menschen, Zombies oder eine bestimmte Kamera aktivieren. Der Editor ist ab M3 ein gleichrangiges Produkt.

**Leitprinzipien**

| # | Prinzip | Konsequenz |
| --- | --- | --- |
| P1 | **Integration vor Neubau.** FuhGlGraphics hat sich selbst „Integration, nicht Feature-Zahl" verordnet (`docs/project/roadmap.md`). Gleiches gilt hier. | Nichts neu bauen, was es schon gibt (Szenengraph, Commands, Streaming, Picking, UI, MCP, Serialisierung). |
| P2 | **Abhängigkeit nur in eine Richtung.** FuhGameEngine → FuhGlGraphics → FuhGLCore. Nie umgekehrt. | FuhGlGraphics bleibt ohne Spielcode baubar und testbar. |
| P3 | **Ein Szenengraph.** FuhGlGraphics schließt einen zweiten Szenengraphen ausdrücklich aus. | Gameplay-Entities referenzieren `scene::Node`, ersetzen ihn nicht ([SYS-1](#62-entities-und-komponenten)). |
| P4 | **Determinismus bleibt erhalten.** Gleicher Seed + Parameter + Engine-Version = gleiche Welt (`worldHash`). | Gameplay, Physik und KI dürfen den Weltzustand reproduzierbar machen; Zufall nur über seedbare RNG-Streams. |
| P5 | **Alles, was ein Mensch im Editor tut, kann ein Command.** (`command::CommandStack`, MCP) | Editor-Änderungen an Spielobjekten laufen über Commands (undo, Log, Replay, KI-steuerbar). Laufzeit-Gameplay nicht (Performance). |
| P6 | **Du besitzt die Schleife.** FuhGlGraphics hat kein `Engine`-Objekt. | FuhGameEngine liefert ein optionales `Application`/`Engine`-Objekt; die Subsysteme bleiben einzeln nutzbar. |
| P7 | **Ehrlicher Scope.** Dokumentierte Grenzen statt Marketing. | Jede Anforderung hat ein Akzeptanzkriterium; Teilumsetzungen werden als solche markiert. |
| P8 | **Hardwareschonend als Standard.** Der Verbrauch an CPU, GPU, Speicher, Bandbreite, Strom und Speichermedium ist eine Entwurfsgröße, kein Nachgedanke. | Budgets pro Hardware-Tier sind Tests ([4.3](#43-zielplattformen-und-hardware-tiers), [6.16](#616-ressourcenschonung)); „Leerlauf kostet nichts". |
| P9 | **Genre-neutraler Kern, Genre-Bausteine obenauf.** | Der Kern kennt kein „Inventar" und keine „Einheit"; Genre-Module sind optional und werden nur gelinkt, wenn ein Spiel sie nutzt ([6.15](#615-genre-bausteine)). |
| P10 | **Gameplay hängt nie vom Hardware-Tier ab.** Nur Optik und Dichte skalieren. | Gleiche Eingaben ergeben auf Pi 4 und High-End-PC denselben Spielzustand ([QS-4](#qs-4)). |
| P11 | **Editor-first ab M3.** | Neue Datenformate und konfigurierbare Systeme liefern Schema, Validierung, Undo-fähige Bearbeitung und eine Vorschau; dieselben Runtime-Daten laufen im Player und im Headless-Test. |
| P12 | **Projekt statt Demo als Produkt.** | Ein Entwickler kann Projekte erstellen, Assets importieren, Levels und Prefabs kombinieren, Spiellogik definieren, testen und exportieren, ohne den Engine-Quelltext zu ändern. |

**Nicht-Ziele**

- Kein zweites Rendering-Backend (Vulkan, DirectX, Metal). Desktop-GL 3.3 bleibt die Komfortbasis; der Low-Pfad nutzt die nachgewiesenen GL-3.1-Fähigkeiten, GLES 3.1 bleibt eine bedingte Option.
- Kein eigener Szenengraph, kein eigenes Mathe-/Fenster-/GL-Layer (kommt aus FuhGlGraphics/FuhGLCore).
- Kein Konsolen-Support (Switch/PlayStation/Xbox) im ersten Wurf.
- Keine allgemeine Programmier-IDE und kein Nachbau eines fremden Editors; FuhGameEditor fokussiert den vollständigen Spielbau-Workflow.
- Kein Mehrspieler als Voraussetzung für Einzelspieler; optionale Netzwerkmodule folgen in M9 ([NET-1](#614-netzwerk-optional)).
- Kein beliebig ausführbarer Fremdcode im visuellen Logikgraphen; typisierte, registrierte Knoten mit begrenzten Ausführungsrechten.
- Kein Anspruch auf **optische Parität** zwischen Hardware-Tiers. Auf dem Raspberry Pi 4 gilt „spielbar im Low-Preset" ([4.3](#43-zielplattformen-und-hardware-tiers)).
- Kein Vulkan-Pfad, auch nicht für ARM (der Pi 4 kann Vulkan, aber FuhGlGraphics schließt ein zweites Backend aus; siehe [E-11](#9-offene-entscheidungen)).

---

## 2. Ausgangslage: Was FuhGlGraphics schon kann

Historische Bestandsaufnahme (PR #133, 07.12.2026), damit niemand etwas doppelt baut. Pfade beziehen sich auf FuhGlGraphics; die tatsächliche Engine-Abnahme ist separat in [traceability.md](traceability.md) und den Hardwareberichten dokumentiert.

| Bereich | Vorhanden | Wo |
| --- | --- | --- |
| **Rendering** | Deferred-PBR-Renderer, Render Graph (~25 Passes, pro Pass CPU/GPU-Zeit und VRAM), 34 Effekte: IBL, kaskadierte und Punkt-Schatten, SSAO/HBAO, SSR, Screen-Space-GI, TAA + Upscaling, Volumetrics, Wasser, Feuer, Glas, Partikel, Decals, Post | `include/fuhglgraphics/render/`, `docs/rendering/` |
| **GPU-getriebene Instanzen** | Culling + LOD + Indirect Draw für Vegetation/Props/Häuser (GL ≥ 4.3 Compute; GL 3.3: CPU-Fallback) | `render/instance_batch.hpp` |
| **Szene** | `scene::Scene`, `Node` (TRS, Hierarchie, Komponenten), Komponenten für Mesh, Licht, Kamera, Partikel, Animation, Probes, Decals, Wasser, Feuer, Glas, Wetter, Terrain; flache `RuntimeView` (Pre-Order) | `scene/` |
| **CSG-Körper (FuhGLCore)** | `render::Solid`: Grundkörper vereinigen, ausschneiden, schneiden und als Mesh erzeugen; für komplexe NPCs und andere Formen, siehe [CSG-Meshes](concepts/csg-meshes.md) | `fuhgl/render/solid.hpp` |
| **LOD (FuhGLCore)** | `makeLodMesh`, `buildLodChain`: Detailstufen aus einem Mesh; `reduceMesh`: Polygone reduzieren mit Detailschutz; Landschaften über `physics::StreamedScene`, siehe [LOD](concepts/lod.md) | `fuhgl/render/simplify.hpp`, `fuhgl/render/lod.hpp` |
| **Abfragen/Picking** | Kamerastrahl-Picking (Möller–Trumbore auf `MeshEntry::meshData`), Szenenabfragen (Name, Komponente, Box, Sphäre, Distanz) | `scene/picking.hpp`, `scene/scene_query.hpp` |
| **Serialisierung** | Szene ↔ JSON (`.fasset`), GL-Objekte als Referenzen | `scene/serialize.hpp` |
| **Prozedurale Welt** | `generateWorld()`: Terrain → Hydrologie → Klima → Siedlungen/Straßen/Brücken/Häuser → Vegetation → Leben; Epochen (u. a. Mittelalter); jede Stufe gehasht (`worldHash`); reine CPU-Daten ohne GL | `procedural/worldgen.hpp`, `docs/world/` |
| **Weltdaten für Gameplay** | `GeneratedWorld::heightAt(x,z)`, Straßen, Siedlungen, Häuser/Footprints, Biome, Fluss-/Flowmap | `procedural/worldgen.hpp` |
| **Spawn-Planung** | `planSpawns()`: deterministische Platzierung von Menschen und Kreaturen nach Regeln (Wasser, Neigung, Footprints, Mindestabstand, Biome) | `procedural/spawn.hpp` |
| **Streaming** | `WorldStreamer`: Chunks, Worker-Threads, LOD + Skirts, budgetierter GPU-Upload, LRU-Cache, Telemetrie | `world/streaming.hpp` |
| **Simulation** | Gekoppelte Gitter-Simulation: Wetter → Bodenfeuchte → Vegetation → Brennstoff → Blitz → Feuer → Brandnarben; Fixed-Step, deterministisch (`hash()`) | `world/simulation.hpp`, `world/sim_runtime.hpp`, `weather/` |
| **Charaktere** | Mensch/Zombie/Kreatur: SDF-Körper, Morph Targets, Dual-Quaternion-Skinning, Skin-/Augen-Shader, SSSS, LODs; Clips `idle`, `walk`, `run`, bei Zombies `attack` | `character/`, `procedural/humangen.hpp`, `docs/world/characters.md` |
| **Animation** | `AnimationClip` (TRS), `AnimationPlayer` (Once/Loop/PingPong), CPU- und GPU-Skinning (GL ≥ 4.3) | `anim/` |
| **Assets** | glTF 2.0/GLB laden + exportieren, eigene PNG/JPEG-Decoder, `AssetDatabase` (stabile IDs, Content-Hash, abgeleiteter Cache), GPU-Assets mit Dedup | `io/`, `assets/`, `gpu/` |
| **Commands** | `CommandStack` (execute/undo/redo/Log/Replay-JSON), Szenen- und Terrain-Commands | `command/` |
| **MCP/KI** | JSON-RPC-2.0-Server über stdio, rund 50 Tools, laufen über denselben Command-Stack | `mcp/`, `tools/mcp_server/` |
| **UI** | Eigenes 2D-UI (Widgets, Container, Property Grid, Tree View, Menü, i18n, Text), Fenster-Eingabe-Glue ohne Qt | `ui/` |
| **Editor** | Qt-freier Editor (Viewport, Szenenbaum, Inspector, Asset-Browser, Gizmo, Welt-Panels, Profiler) | `tools/editor/`, `editor/` |
| **Qualitätssicherung** | ~118 Dateien in `tests/` (Label `unit` ohne GL, `gl_context` mit Mesa llvmpipe), Layering-Guard, Doc-Link-Check, CI auf Linux/Windows/macOS, Hardening-Flags | `tests/`, `tools/`, `.github/` |
| **Plattform (via FuhGLCore)** | Windows (Win32/WGL), Linux (X11/GLX, EGL/Wayland/headless), macOS (Cocoa); GL 3.3 Core Basis, macOS bis GL 4.1. **ARM64-Linux und OpenGL ES sind in der FuhGLCore-Doku nicht belegt** | FuhGLCore |
| **Sprache/Build** | C++17 (nicht anheben), CMake ≥ 3.20, keine Drittanbieter-Abhängigkeiten außer FuhGLCore, `-ffp-contract=off` für Determinismus | `CLAUDE.md`, `CMakeLists.txt` |

---

## 3. Lücken: Was eine Game Engine zusätzlich braucht

FuhGlGraphics benennt selbst als Nicht-Ziele: **kein Audio, keine Physik, kein Netzwerk**
(`docs/project/requirements.md`, `docs/project/roadmap.md`). Genau diese Teile sind der Grund für
FuhGameEngine.

| Lücke | Heute | Soll (Abschnitt) |
| --- | --- | --- |
| Spielschleife, Zeitsteuerung, Fixed-Step für Gameplay | Jede Anwendung baut ihre eigene Schleife; Welt-Simulation hat einen internen Akkumulator | [6.1](#61-laufzeit-kern) |
| Eingabe-Abstraktion (Aktionen, Rebinding, Gamepad) | `ui::Event` und Fenster-Callbacks nur für UI; Gamepad laut FuhGLCore-Doku nicht dokumentiert | [6.1](#61-laufzeit-kern) |
| Gameplay-Entities/Komponenten | Nur Render-Komponenten am `scene::Node` | [6.2](#62-entities-und-komponenten) |
| Kollision, Raycasts, Character Controller, Rigid Bodies | Nur Picking gegen Mesh-Dreiecke; `heightAt()` für Terrain | [6.3](#63-kollision-und-physik) |
| Audio | nichts | [6.4](#64-audio) |
| Animations-Zustandsmaschine, Blending, Events, IK | `AnimationPlayer` spielt **einen** Clip, nur TRS, „no blend trees or state machines" | [6.5](#65-animation) |
| KI: Navigation, Pfadsuche, Verhalten | Nur Spawn-Planung, keine Bewegungslogik | [6.6](#66-ki-und-navigation) |
| Gameplay-Code-Anbindung / Scripting | keine | [6.7](#67-gameplay-framework-und-scripting) |
| Speichern/Laden eines Spielstands | Szenen-Serialisierung vorhanden; kein Spielstand-Konzept, `WorldGenParams` ohne JSON-Round-Trip | [6.8](#68-speichern-und-laden) |
| Spiel-Kamera, Spiel-HUD | Editor-/Frei-Kameras (FuhGLCore), UI-Widgets | [6.9](#69-kamera-ui-und-hud) |
| Asset-Packaging, Spiel-Content-Pipeline, Prefabs, Levels | `AssetDatabase` für den Editor-Workflow, kein Release-Paket | [6.10](#610-content--und-asset-pipeline) |
| Projektverwaltung, Level-/Prefab-Editor, Play-Modus, Entity-Inspector, Logik-/UI-/Animations-/Effekteditor | Vorhandene Szene-, UI- und Asset-Bausteine; noch keine vollständige Spielentwicklungsumgebung | [6.11](#611-editor-und-mcp) |
| Debug-Werkzeuge (Konsole/CVars, Debug-Draw, CPU-Profiler) | Debug-HUD, GPU-Profiler | [6.12](#612-debug--und-profiling-werkzeuge) |
| Release-Build, Installer, Crash-Handling | nur Bibliotheks-Install | [6.13](#613-build-paketierung-distribution) |
| Job-System / Task-Parallelität | nur Worker-Threads im Streamer | [6.1](#61-laufzeit-kern) |
| Lauffähigkeit auf Raspberry Pi 4 / ARM und auf alter Hardware | Historische GL-3.3-Basis; GL-3.1-Forward-Pfad auf Pi 5 geprüft, vollständiger Low-Tier-Pfad und Pi 4 offen | [4.3](#43-zielplattformen-und-hardware-tiers) |
| Ressourcenschonung (Leerlauf, Takt, Thermik, Speichermedium) | nicht als Anforderung vorhanden | [6.16](#616-ressourcenschonung) |
| Genre-Bausteine (Fähigkeiten, Waffen, Dialoge, Einheiten-Befehle, Wirtschaft) | nichts | [6.15](#615-genre-bausteine) |

---

## 4. Rahmenbedingungen

### 4.1 Technik

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| RB-1 | **C++17**, nicht höher (wie FuhGlGraphics). | M | M0 |
| RB-2 | CMake ≥ 3.20. Einbindung von FuhGlGraphics in dieser Reihenfolge (analog zu dessen FuhGLCore-Auflösung): `-DFUHGAME_FUHGLGRAPHICS_DIR=<pfad>` → `find_package(FuhGlGraphics)` → `FetchContent` von GitHub (Tag/Commit pinnbar). | M | M0 |
| RB-3 | Ziel `FuhGameEngine::fuhgameengine` (+ Ziele je Modul, siehe [5.2](#52-module)); Installation mit `find_package(FuhGameEngine)`. | M | M0 |
| RB-4 | Plattformen: Windows, Linux (x86-64 **und ARM64/aarch64**), macOS (wie CI von FuhGlGraphics). Auf macOS und auf Low-Tier-Hardware **kein** GL ≥ 4.3 (Compute): Features mit GL-4.3-Pflicht brauchen einen Fallback oder werden dort sauber deaktiviert. | M | M1 |
| RB-5 | Headless-Betrieb (EGL surfaceless, Mesa llvmpipe) für CI, Screenshots und Replay-Tests. | M | M1 |
| RB-6 | Keine Drittanbieter-Bibliotheken ohne ADR (Architecture Decision Record, [Abschnitt 9](#9-offene-entscheidungen)). Wenn doch: nur hinter einer eigenen Schnittstelle, per CMake-Option abschaltbar, mit Lizenzprüfung. | M | M0 |
| RB-7 | Compiler-Warnungen wie bei FuhGlGraphics (`-Wall -Wextra -Wpedantic`), Hardening-Flags übernehmen, `-ffp-contract=off` für alles, was den Weltzustand berührt. | M | M0 |
| RB-8 | Qt-frei. | M | M0 |
| RB-9 | **ARM64-Build** (Linux, aarch64) von Anfang an in CI; Release-Artefakte ohne `-march=native`, Baseline `armv8-a` (NEON) bzw. x86-64 mit SSE2-Baseline und Laufzeit-Dispatch für schnellere Pfade ([ECO-8](#616-ressourcenschonung)). | M | M0 |
| RB-10 | **Kein x86-Wissen im Quelltext:** keine Intrinsics ohne portablen Fallback, keine Annahmen über Endianness, Cache-Zeilen- oder Seitengröße, `char`-Vorzeichen oder Ausrichtung. | M | M0 |

### 4.2 Lizenz

FuhGameEngine steht wie FuhGlGraphics und FuhGLCore unter PolyForm Noncommercial 1.0.0; kommerzielle Nutzung braucht
eine kostenpflichtige Lizenz. Wortlaut: [LICENSE](../LICENSE), Kurzfassung: [LICENSING](../LICENSING.md), Entscheidung:
[ADR 007](adr/007-lizenz-polyform.md).

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| <a id="lic-1"></a>LIC-1 | Entschieden: PolyForm Noncommercial 1.0.0 wie FuhGlGraphics und FuhGLCore. | M | M0 |
| LIC-2 | Attribution „Powered by FuhGlGraphics by FuhMhanShu" ist im Player automatisch im Abspann/Info-Bildschirm-Template vorgesehen und abschaltbar nur nach schriftlicher Vereinbarung. | S | M10 |
| LIC-3 | Jede neue Drittanbieter-Abhängigkeit hat eine eingetragene Lizenz (`THIRD_PARTY.md`), kompatibel mit LIC-1. | M | M0 |

### 4.3 Zielplattformen und Hardware-Tiers

Vorgaben des Maintainers: Genres Action-RPG, Shooter, Adventure, Aufbau-Strategie; Lauffähigkeit auf rund sechs
Jahre alter Hardware; ARM (Raspberry Pi 5 als Referenz) als Zielplattform; immer hardwareschonend.

**Priorität (18.12.2026):** Der Raspberry Pi 4 hat **sehr niedrige Priorität** (optional, möglicherweise gestrichen); der Pi 5 ist die ARM-Referenz für Tier L. Keine Aufgabe wartet auf den Pi 4.

**Tiers** (Zielwerte; Pi 5 ist verfügbar und erste GL-3.1-Tests sind belegt. Pi 4 ist optional, sehr niedrige Priorität):

| Tier | Beispielhardware | Grafik-API | Ziel |
| --- | --- | --- | --- |
| **L** (Low, ARM) | Raspberry Pi 5 (Referenz), vergleichbare ARM64-Boards; Pi 4 (≥ 4 GB) nur optional; 4 Kerne, geteilter RAM, microSD/SSD | OpenGL ES 3.1 oder Desktop-GL 3.1 (Mesa V3D) | spielbar im Low-Preset: intern 720p (hochskaliert), 30 FPS (Pi 5) |
| **M** (Mid, „6 Jahre alt") | PC von ca. 2020: 4 Kerne, 8 GB RAM, integrierte GPU (z. B. Intel UHD 620, AMD Vega 8) oder Einsteiger-Grafikkarte (z. B. GTX-1050-Klasse) | GL 3.3 bis 4.5 | Medium-Preset, 1080p mit dynamischer Skalierung, 60 FPS (iGPU: 30–60) |
| **H** (High) | aktuelle Hardware | GL 4.3+ | alle Effekte, 60+ FPS |

**Hardwarebefund:** Die historische Recherche vom 07.12.2026 ging von GL 3.3 Core als Basis aus.
Der [Pi-5-Hardwarebericht](spikes/pi5.md) belegt inzwischen ARM64, EGL, V3D, Desktop-GL 3.1/GLSL 1.40
und das tatsächliche Forward-Rendering der Engine-Weltdemo. Der vollständige Deferred-Renderer,
Editor-Performance, weitere Gameplay-Demos und die FPS-Zielwerte sind damit nicht abgenommen.
Der [Pi-4-Spike](spikes/pi4.md) hat sehr niedrige Priorität und wird eventuell gestrichen; GLES-Portierung nur nach Bedarf.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| TIER-1 | **Tier-Profile** L/M/H als Konfiguration (Feature-Satz, Preset, Budgets), automatisch erkannt (GL-Version und Renderer-Name, Kernzahl, RAM) und manuell überschreibbar. | Erkennung und Überschreiben per CVar und Menü; Profil im Log. | M | M1 |
| TIER-2 | **Feature-Matrix** (`docs/tiers.md`): Jedes Engine-Feature definiert sein Verhalten je Tier (voll / reduziert / aus). Kein Feature ohne definierten Rückfall. | Matrix ist vollständig; CI-Test prüft, dass jedes registrierte Feature einen Eintrag hat. | M | M2 |
| TIER-3 | **Gameplay-Unabhängigkeit** (P10): Welt-Hash, Simulation, KI-Entscheidungen und Spielzustand sind tier-unabhängig. Nur Optik (Dichte, Weitsicht, Effekte), Streaming-Radius und Audio-Stimmen skalieren. | Replay-Test ([QS-4](#qs-4)) liefert denselben Hash auf Tier L und Tier H. | M | M2 |
| TIER-4 | **Low-Tier-Renderpfad** (Vorwärts-Renderer, LDR oder schmale HDR-Formate, ein Schattenkaskaden-Satz, einfacher Himmel, Instanzierung, einfaches Wasser, einfache Partikel, FXAA/Tonemap); Shader in einer GLSL-Untermenge, die auf GL 3.1 **und** GLES 3.1 läuft; **kein** Compute-/SSBO-Zwang. Umsetzung als Upstream-Arbeit ([U-11](#u-11)). | Referenzszene läuft auf Pi 5 mit ≥ 30 FPS. | M | M2 |
| TIER-5 | **Sauberer Rückfall:** Fehlt eine GL-Fähigkeit, wird das Feature mit Warnung abgeschaltet (kein Absturz, kein schwarzes Bild); die Tier-Erkennung wählt nie ein Profil, das die GPU nicht kann. | Start auf GL 3.1 / GLES 3.1 / llvmpipe ohne Fehler. | M | M1 |
| TIER-6 | **Referenzgeräte** und Messwerte: Pi 5 als Untergrenze Tier L (Pi 4 optional), ein PC von ca. 2020 als Tier M; Ergebnisse je Release in `docs/benchmarks.md`. | Zahlen stehen im Repo und stammen aus reproduzierbaren Läufen. | M | M2 |
| TIER-7 | **Ehrliche Grenzen:** Jedes Genre dokumentiert seine Tier-L-Grenzen (z. B. Einheitenzahl, Weitsicht, Weltgröße) ([6.15](#615-genre-bausteine)). | Grenzen stehen in der Doku und werden vom Benchmark geprüft. | M | M8 |
| TIER-8 | **Textur-/Asset-Formate je Tier:** komprimierte Formate, die der Treiber unterstützt (BC auf Desktop; für GLES ETC2/ASTC je Gerät **prüfen**), Mip-Ketten, Größenstufen je Tier. | Ein Asset-Paket enthält je Tier passende Varianten oder wird beim Cook erzeugt. | S | M10 |

### 4.4 Web-Plattform

Geplanter ergänzender Zielpfad (15.12.2026), siehe
[Web-Roadmap](roadmap.md#web-plattform-w0w5-geplanter-parallelstrang-vom-15122026).
Die nativen Hardware-Tiers L/M/H und die bestehende M0–M10-Reihenfolge bleiben bestehen.

- WebAssembly aus dem gemeinsamen C++17-Code; WebGL 2 als Basis, gesonderter
  WebGPU-Pfad optional und abhängig von Fähigkeiten. Kein zweiter Gameplay-Kern.
- Kompatible Projekt-, Level- und Prefab-Daten, gleiche validierte Commands
  und gleiches Laufzeitverhalten auf Native und Web; Plattform-Adapter für
  Eingabe, Zeit, Dateien, Audio, Jobs, Geo-Import sowie sichere MCP-Anbindung.
  Spielregeln bleiben unabhängig vom Grafikprofil.
- Bestehenden Bullet-Fork als WebAssembly-Ziel prüfen; kein zweites
  Physiksystem neben der bestehenden Schnittstelle.
- Web-Player vor vollständigem Web-Editor; Web-Export als Teil M10.
  Einsteiger- und Expertenansicht, handgemachte/prozedurale/hybride Levels
  und genreunabhängige Werkzeuge gelten auch im Browser.
- Akzeptanz: reproduzierbare WASM-Builds, Browser-Smoke und gemeinsame
  Headless-/Runtime-Tests, dokumentierte Capability-Fallbacks, echte
  Screenshots und Tutorials, projektübergreifender Save/Load-Roundtrip,
  gemessene Ressourcenbudgets; keine Abnahme ohne reale Browser-Läufe.
  Native Tests und vereinbarte Pi-Ziele bleiben unverändert.

---

## 5. Architektur

### 5.1 Schichten

```
FuhGLCore                 GL-Loader, Fenster (Win32/X11/EGL/Cocoa), Mathe, Kameras, RenderGraph
   ▼
FuhGlGraphics             render/ scene/ procedural/ world/ weather/ anim/ character/ assets/ io/
                          ui/ command/ mcp/ editor/                                  (bestehend)
   ▼
FuhGameEngine
   ├─ core        Zeit, Schleife, Log, Config, Jobs, Events, Handles, Speicher
   ├─ platform    Eingabe-Abstraktion (Aktionen, Gamepad), Dateisystem/VFS, Pfade
   ├─ entity      Entities + Komponenten, Systeme, Prefabs, Binding an scene::Node
   ├─ physics     Kollision, Raycasts, Character Controller, (optional) Rigid Bodies
   ├─ audio       Mixer, 3D-Audio, Streaming
   ├─ animation   Graph/Zustandsmaschine, Blending, Events, IK (setzt auf anim/)
   ├─ ai          Navmesh, Pfadsuche, Steering, Verhalten
   ├─ gameplay    Trigger, Spawn, Spielzustand, Speichern/Laden, Scripting-Brücke
   ├─ genre       optionale Bausteine: rpg, shooter, adventure, strategy (jeweils eigenes Ziel)
   ├─ ui          Spiel-HUD-Bausteine, Menüs (setzt auf fuhglgraphics/ui)
   ├─ content     Pakete, Prefabs, Levels, Hot Reload (setzt auf AssetDatabase)
   ├─ tools       Konsole/CVars, Debug-Draw, CPU-Profiler, Replay
   ├─ scripting  typisierte Laufzeit für Logikgraphen, registrierte native Aktionen (optional)
   └─ editor      FuhGameEditor: Projekt, Level, Inspector, Prefabs, Play, Graph- und Fach-Editoren
                   (setzt auf FuhGlGraphics editor/ + EditorDocument; nur Entwicklung)
   ▼
Spiel (eigenes Projekt, Daten + optionale C++-Module; Editor ist kein Laufzeitbestandteil)
   └─ Player / eigenständiger Build aus dem gleichen Projekt und den gewählten Modulen
```

**Regeln**

- Abhängigkeiten zeigen nur nach unten. Ein Layering-Guard wie `tools/check_layering.py` mit Baseline gehört
  von Anfang an dazu ([QS-1](#qs-1)).
- Reine Logik ist GL-frei und ohne Fenster testbar (so wie `weather`, `world/simulation`, `procedural`).
- GL-Aufrufe nur auf dem GL-Thread. Alles andere darf in Jobs laufen.
- Zielarchitektur: Subsysteme einzeln nutzbar; optionale Genre- und Editor-Ziele nicht implizit linken. Heute existiert das installierbare Ziel `FuhGameEngine::fuhgameengine`; die folgende Modulaufteilung ist geplant.

### 5.2 Module

| Modul | CMake-Ziel | Abhängig von |
| --- | --- | --- |
| `core` | `fuhgame::core` | – |
| `platform` | `fuhgame::platform` | core, FuhGLCore |
| `entity` | `fuhgame::entity` | core, FuhGlGraphics `scene` |
| `physics` | `fuhgame::physics` | core, entity, FuhGlGraphics `procedural`, `world` |
| `audio` | `fuhgame::audio` | core, platform |
| `animation` | `fuhgame::animation` | core, entity, FuhGlGraphics `anim`, `character` |
| `ai` | `fuhgame::ai` | core, entity, physics |
| `gameplay` | `fuhgame::gameplay` | entity, physics, audio, animation, ai, FuhGlGraphics `command`, `world` |
| `genre` (optional) | `fuhgame::genre_rpg`, `genre_shooter`, `genre_adventure`, `genre_strategy` | gameplay (der Kern kennt sie nicht) |
| `ui` | `fuhgame::ui` | core, platform, FuhGlGraphics `ui` |
| `content` | `fuhgame::content` | core, FuhGlGraphics `assets`, `io` |
| `tools` | `fuhgame::tools` | core, ui |
| `scripting` (optional) | `fuhgame::scripting` | core, entity, registrierte Spiel-APIs |
| `editor` | `fuhgame_editor` (ausführbar) | Laufzeitmodule und optionale Tool-Registrierungen, FuhGlGraphics `editor`, `mcp` |
| Umbrella | `FuhGameEngine::fuhgameengine` (vorhanden; Modulkomposition geplant) | Kern-Laufzeit, ohne Editor und Genre-Pflichtmodule |

### 5.3 Spielschleife und Frame-Ablauf

FuhGlGraphics beschreibt seinen Frame als Folge Input → Simulation → Animation → Streaming → Szene →
Culling → Render Graph → UI → Present. FuhGameEngine setzt Gameplay **davor und dazwischen**:

```
Input            Fenster-Events → Eingabe-Abstraktion (Aktionen, Achsen)
 ↓
Fixed-Step-Schleife (n-mal, feste Schrittweite, z. B. 60 Hz – festzulegen)
   Gameplay-Systeme (Eingabe→Absicht, Trigger, Spawn, Spielregeln)
   KI (Wahrnehmung, Entscheidung, Pfadfolge)
   Physik (Bewegung, Kollision, Charakter-Controller)
 ↓
Variable Schritt (einmal pro Frame, dt)
   WorldSimulation/SimulationRuntime::update(dt)   (eigener Fixed-Step-Akkumulator, bestehend)
   WeatherSystem::update(dt)
   Animationsgraph → AnimationPlayer/Skinning
   Audio (Listener, Emitter, Wetter-/Feuer-Quellen)
 ↓
Streaming        WorldStreamer::update(Kamera)  (+ Kollisions-/Nav-Daten der Chunks, [PHY-5], [AI-3])
 ↓
Sync             Entity-Transforms → scene::Node (einseitig, [SYS-3]); Interpolation zwischen Fixed Steps
 ↓
Render           Scene::fillFrame → Forward- oder DeferredRenderer → UI/HUD → Present  (bestehend)
```

Offene Frage: ob die feste Gameplay-Schrittweite mit der Welt-Simulation (`fixedDt` = 0,5 s) geteilt oder
getrennt wird. Vorschlag: **getrennt** – die Welt-Simulation ist ein grobes Zustandsfeld und läuft in ihrem
eigenen Takt weiter ([Abschnitt 9, E-5](#9-offene-entscheidungen)).

### 5.4 Threading

- Ein GL-Thread (Render + Upload, wie heute beim Streamer).
- Ein Job-System (Thread-Pool, `parallel_for`, Abhängigkeiten) für Animation, Physik-Broadphase, Nav-Tiles,
  Audio-Dekodierung. Der Streamer behält seine Worker, kann aber später auf das Job-System umgestellt werden.
- Keine Datenrennen über Modulgrenzen: Übergabe per Handles und Snapshots, nicht per geteilten Zeigern.

---

## 6. Funktionale Anforderungen

### 6.1 Laufzeit-Kern

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| RT-1 | **`Application`/`Engine`-Objekt** (optional nutzbar): Fenster, Renderer, Schleife, Subsystem-Lebenszyklus (init, update, shutdown, in definierter Reihenfolge). | Ein Beispiel mit < 100 Zeilen öffnet ein Fenster und zeigt eine generierte Welt; ohne `Application` lassen sich Subsysteme einzeln benutzen. | M | M1 |
| RT-2 | **Zeit:** feste Gameplay-Schrittweite mit Akkumulator, Spiral-of-Death-Schutz (`maxStepsPerUpdate`, `maxFrameDt`, wie `SimulationRuntime`), Zeitskalierung, Pause, Einzelschritt. | Gleiche Eingaben liefern bei 30, 60 und 144 FPS denselben Gameplay-Zustand. | M | M1 |
| RT-3 | **Logging:** Kategorien, Level, Senken (Konsole, Datei, In-Game), Zeitstempel. Keine Ausnahmen als Fehlerweg; `bool` + `err` wie in FuhGlGraphics. | Log pro Frame ohne Allokation, wenn Level deaktiviert. | M | M1 |
| RT-4 | **Konfiguration:** JSON (vorhandener Parser `io::Json`) für Engine-/Spiel-Einstellungen; Kommandozeile; Überschreibreihenfolge (Default → Datei → CLI). | Alle Einstellungen aus [6.12](#612-debug--und-profiling-werkzeuge) (CVars) lassen sich so setzen. | M | M1 |
| RT-5 | **Job-System:** Thread-Pool, `parallel_for`, Abhängigkeiten, Prioritäten, kein GL. | Beschleunigung messbar auf ≥ 4 Kernen für Animation/Physik; Unit-Tests ohne GL. | M | M2 |
| RT-6 | **Event-System:** typisierte Ereignisse (sofort + zeitversetzt), Abmeldung beim Zerstören des Empfängers. | Keine hängenden Empfänger bei Entity-Zerstörung (Test mit Sanitizer). | S | M2 |
| RT-7 | **Handles statt Zeiger** für Entities, Assets, Audio-Instanzen (Index + Generation). | Zugriff auf ein zerstörtes Objekt wird erkannt, nicht undefiniert. | M | M2 |
| RT-8 | **RNG-Streams:** seedbare, benannte Zufallsströme (Gameplay, KI, Effekte), unabhängig voneinander; `math/deterministic.hpp` nutzen, wo Weltzustand berührt wird. | Replay mit gleichem Seed und gleichen Eingaben ergibt gleichen Zustands-Hash ([QS-4](#qs-4)). | M | M1 |
| RT-9 | **Eingabe-Abstraktion:** Rohgeräte (Tastatur, Maus, Gamepad) → **Aktionen** (Knopf, Achse, 2D-Achse) → Kontexte (Spiel, Menü, Dialog); Rebinding mit Speichern; Deadzones; Text-Eingabe getrennt. | Spiel fragt nur Aktionen ab. Rebinding ohne Neustart. | M | M1 |
| RT-10 | **Gamepad-Unterstützung:** Verbinden/Trennen, Knöpfe, Achsen, Trigger. FuhGLCore hat laut README keine dokumentierte Gamepad-API; Weg klären: Upstream-Erweiterung in FuhGLCore **oder** eigene Plattform-Backends (XInput/evdev/IOKit) hinter `platform::Gamepad`. | Ein Gamepad steuert Figur und Menü auf allen drei Plattformen. | S | M4 |
| RT-11 | **Cursor-Modi:** frei, versteckt, gefangen (Relative Maus) für Ego-/Third-Person-Kamera. Falls FuhGLCore das nicht anbietet → Upstream-Bedarf ([U-6](#8-anforderungen-an-fuhglgraphics-upstream)). | Relative Mausbewegung ohne Randanschlag. | M | M1 |
| RT-12 | **Fenster-Optionen:** Vollbild, rahmenloses Fenster, VSync, Auflösung, Render-Skalierung (vorhandenes Upscaling), Persistenz der Einstellungen. | Wechsel zur Laufzeit ohne Neustart, soweit FuhGLCore es erlaubt; sonst dokumentierte Einschränkung. | S | M4 |
| RT-13 | **Virtuelles Dateisystem (VFS):** Mount-Punkte (Projektordner, Pakete, Nutzerdaten), einheitliche Pfade, plattformgerechte Nutzerdaten-Verzeichnisse. | Spiel läuft aus Ordner und aus Paket mit identischem Code. | M | M3 |

### 6.2 Entities und Komponenten

**Problem.** Der Szenengraph hat Render-Komponenten. Gameplay braucht Zustände (Leben, Inventar, KI-Zustand,
Trigger), die nicht in den Renderer gehören, und viele Objekte (Hunderte NPCs, Projektile). Gleichzeitig
dürfen Transform und Hierarchie **nicht** doppelt geführt werden (P3).

**Entschieden ([ADR 001](adr/001-entity-registry.md)):** ein leichtgewichtiges Entity-Component-System
mit Sparse Sets; `Transform` ist **kein** Spiel-Komponent, sondern kommt aus dem `scene::Node`; Entities, die
sichtbar sind, tragen eine `SceneBinding`-Komponente (Handle auf den Node).

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| <a id="sys-1"></a>SYS-1 | **Entity-Registry** (Erzeugen, Zerstören, Handles mit Generation), typisierte Komponenten-Speicher, Abfragen über Komponentenmengen. | 100 000 Entities mit 3 Komponenten: Iteration < 1 ms (Messung auf Referenzhardware). | M | M2 |
| SYS-2 | **Systeme** mit expliziter Reihenfolge und Phase (Fixed, Variable, Render-Sync); Systeme deklarieren gelesene/geschriebene Komponenten (Grundlage für Parallelisierung). | Reihenfolge ist deterministisch und im Debug-Overlay sichtbar. | M | M2 |
| <a id="sys-3"></a>SYS-3 | **Szenen-Anbindung:** `SceneBinding` verbindet Entity ↔ `scene::Node`. Datenfluss **einseitig** Gameplay → Node (Transform), Interpolation zwischen Fixed Steps. Zerstören des Entities entfernt den Node und umgekehrt. | Kein zweiter Hierarchiebaum; Szenen-Queries (`scene_find` o. Ä.) finden Gameplay-Objekte. | M | M2 |
| SYS-4 | **Prefabs:** Entity + Node-Teilbaum + Komponentenwerte als Datei (JSON); Varianten (Overrides); instanziierbar zur Laufzeit und im Editor. | Prefab „Wache" wird 200× ohne Frame-Spike instanziiert (Pool). | M | M3 |
| SYS-5 | **Komponenten-Reflexion:** Name, Felder, Typ, Bereich, Standardwert → Grundlage für Serialisierung, Inspector, MCP-Tools und Hot Reload. | Eine neue Komponente erscheint ohne Editor-Code im Inspector. | M | M3 |
| SYS-6 | **Serialisierung** von Entities/Komponenten in dasselbe JSON-Umfeld wie `.fasset` (erweitert, nicht ersetzt); Versionierung mit Migration. | Alte Datei lädt nach Komponenten-Änderung mit definierter Migration. | M | M3 |
| SYS-7 | **Objekt-Pools** für häufige Objekte (Projektile, Partikel-Treffer, Audio-Instanzen). | Keine Allokation pro Treffer im Steady State. | S | M4 |
| SYS-8 | **Instanziertes Massen-Rendering:** viele gleiche Entities (Menge, Tiere, Gras) nutzen `InstanceBatch` statt einen Node pro Entity. | 5 000 sichtbare NPCs ohne 5 000 Szenenknoten. | S | M6 |

### 6.3 Kollision und Physik

FuhGlGraphics liefert Terrain-Höhen (`GeneratedWorld::heightAt`), Häuser-Footprints, Straßen und
Mesh-Daten (`MeshEntry::meshData`), aber keine Kollisionsabfragen außer Strahl gegen Dreiecke (Picking).

**Staffelung:** erst Kollision und Charakter-Bewegung (M2), dann optionale Rigid-Body-Dynamik (M4), siehe
[E-2](#9-offene-entscheidungen). Das vorgezogene M4-Paket [3D-Physik-Ausbau](concepts/physics-engine.md)
plant die erweiterte Physik hinter einer Engine-eigenen Backend-Schnittstelle.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| PHY-1 | **Kollisionsformen:** AABB, Sphäre, Kapsel, konvexe Hülle, Dreiecksnetz (statisch), Heightfield. | Unit-Tests je Paar (Überlappung, Tiefe, Normale) ohne GL. | M | M2 |
| PHY-2 | **Abfragen:** Raycast, Spherecast/Capsulecast, Overlap (Box/Sphäre/Kapsel), nächster Punkt; Filter über Layer-Masken. | Raycast gegen 10 000 statische Objekte < 0,05 ms im Mittel (Broadphase). | M | M2 |
| PHY-3 | **Broadphase:** räumliche Struktur (BVH oder Grid) für statische und dynamische Objekte getrennt. | Einfügen/Entfernen eines Chunks ohne vollständigen Neuaufbau. | M | M2 |
| PHY-4 | **Terrain-Kollision** direkt aus der Heightmap der `GeneratedWorld` (identische Semantik wie `heightAt`), Wasserlinie und Neigung abfragbar (z. B. „zu steil", „Wasser"). | Figur steht exakt auf dem sichtbaren Terrain; kein Einsinken an LOD-Grenzen. | M | M2 |
| <a id="phy-5"></a>PHY-5 | **Chunk-gebundene Kollisionsdaten:** Kollisionsgeometrie für Häuser, Brücken, Straßen-Rampen, große Felsen/Bäume wird im selben Worker-Lauf wie `ChunkData` gebaut und zusammen mit dem Chunk aktiv/inaktiv. Ohne geladenen Chunk gilt Terrain-Heightfield als Rückfall (nie durch die Welt fallen). | Schnelles Fliegen/Teleportieren: keine Figur fällt durch Boden oder Häuser, wenn Chunk noch lädt (Figur wartet oder bleibt auf Heightfield). | M | M2 |
| PHY-6 | **Character Controller:** Kapsel, Treppen/Stufen, Rampen, maximale Neigung, Rutschen, Springen, Schweben/Schwimmen (Wasser aus Hydrologie), Boden-Haftung auf bewegten Plattformen. | Referenz-Parcours (Treppe, Rampe, Brücke, Hang) bestehbar; kein Hängenbleiben an Kanten. | M | M2 |
| PHY-7 | **Trigger/Sensoren** (Überlappung ohne Reaktion) mit Enter/Stay/Exit-Events. | Trigger-Volumen löst genau einmal Enter/Exit aus. | M | M4 |
| PHY-8 | **Treffer-Abfragen für Nahkampf/Projektile:** Hitboxen an Knochen (aus Skelett), Zeitfenster aus Animations-Events ([ANI-4](#65-animation)). | Axt-/Schwerthieb trifft nur im Animationsfenster. | S | M4 |
| PHY-9 | **Rigid Bodies:** Masse, Reibung, Restitution, Gelenke (min. Scharnier/Feder), Schlafzustand, Kollisions-Callbacks. Entscheidung: eigene Minimal-Lösung **oder** Adapter zu einer bewährten Bibliothek (Bullet als Standard der neuen Welt, siehe [ADR 006](adr/006-physics-backend.md)) hinter `physics::World`-Schnittstelle. | 500 aktive Körper stabil bei 60 Hz; kein Durchtunneln bei schnellen Objekten (CCD). | S | M4 |
| PHY-10 | **Ragdolls** aus dem Skelett der Charakter-Pipeline (Todes-Variante „physikalisch"). | Figur fällt plausibel, ohne Gliederzittern. | K | M4 |
| PHY-11 | **Wetter-/Simulationskopplung:** Reibung auf nasser Fläche (`surfaceWet`), Feuerzellen als Schadens-/Blockierzonen. | Gleiche Figur rutscht im Regen messbar mehr (konfigurierbar). | K | M8 |
| PHY-12 | **Debug-Darstellung** aller Formen, Kontakte, Raycasts ([DBG-3](#612-debug--und-profiling-werkzeuge)). | Per CVar zuschaltbar. | M | M2 |
| PHY-13 | **Determinismus:** Physik-Schritt ist bei gleichem Eingang bit-identisch auf derselben Plattform; plattformübergreifend, wenn Mathe über `dmath` läuft (Ziel, kein Muss). | Replay-Test ([QS-4](#qs-4)) besteht auf CI-Plattform. | S | M4 |

### 6.4 Audio

FuhGlGraphics hat kein Audio. Die Welt liefert aber gute Auslöser: Wetter (Regen, Donner), Feuerzellen,
Wasser, Biome, Siedlungen, Tageszeit.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| AUD-1 | **Ausgabe-Backend** auf Windows/Linux/macOS. Entscheidung per ADR ([E-3](#9-offene-entscheidungen)): eigene Backends (WASAPI/ALSA·PulseAudio/CoreAudio) **oder** eine einzelne eingebettete Bibliothek (z. B. miniaudio, Public Domain/MIT-0) hinter `audio::Device`. | Ton auf allen drei Plattformen; Gerätewechsel zur Laufzeit überlebt. | M | M4 |
| AUD-2 | **Formate:** WAV (PCM), OGG Vorbis oder Opus für Musik/Langes; Dekodierung im Job-System; Streaming für lange Dateien, Vollladen für kurze. | Eine 5-Minuten-Musik belegt < 2 MB RAM (Streaming). | M | M4 |
| AUD-3 | **Mixer:** Busse (Master, Musik, Effekte, Sprache, Umgebung), Lautstärke, Stummschalten, Ducking, einfache Effekte (Tiefpass, Hall). | Lautstärke je Bus per CVar/Menü. | M | M4 |
| AUD-4 | **3D-Audio:** Listener (Kamera/Figur), Emitter mit Abstandsdämpfung, Kegel, Doppler, Panning (mind. Stereo; Surround optional); Okklusion über Kollisions-Raycast ([PHY-2](#63-kollision-und-physik)). | Quelle hinter einer Hauswand klingt gedämpft. | M | M4 |
| AUD-5 | **Welt-gebundene Klangquellen:** Regen/Wind/Donner aus `WeatherSystem`; Feuer aus `FireSource`/Brandzellen; Wasser aus Flüssen/Seen/Meer; Ambiente nach Biome/Tageszeit. | Regen-Lautstärke folgt `SimInputs::rain`; Donner folgt dem Blitz mit physikalischer Verzögerung. | S | M7 |
| AUD-6 | **Voice-Management:** maximale gleichzeitige Stimmen, Priorität, Culling nach Hörbarkeit. | 200 Quellen in der Szene, ≤ 48 Stimmen aktiv, keine Knackser. | M | M4 |
| AUD-7 | **Sound-Assets als Einträge der `AssetDatabase`** (stabile IDs, Import-Einstellungen, Hot Reload). | Datei ersetzen → neuer Klang ohne Neustart (Editor). | S | M7 |
| AUD-8 | **Audio-Events/Banken:** benannte Events (z. B. „axt_treffer") mit Variantenauswahl, Pitch-/Lautstärke-Streuung, Cooldown. | Gleicher Treffer klingt nicht dreimal identisch hintereinander. | S | M7 |
| AUD-9 | **Latenz** Eingabe → Ton ≤ 50 ms (Ziel), Aussetzer-frei bei Frame-Spikes bis 100 ms (eigener Audio-Thread). | Messung mit Testsignal. | S | M4 |

### 6.5 Animation

Bestand: ein Clip pro Player, nur TRS, keine Übergänge. Die Charakter-Pipeline hat Clips (`idle`, `walk`,
`run`, bei Zombies `attack`). Ein Spiel braucht Übergänge, Schichten, Ereignisse und Bodenanpassung.

**Aufteilung:** Mischen von Posen (Primitive) gehört nach **FuhGlGraphics `anim/`**, weil dort Skinning und
Skelette liegen ([U-4](#8-anforderungen-an-fuhglgraphics-upstream)). Zustandsmaschine/Graph, Events und
Gameplay-Anbindung gehören nach **FuhGameEngine `animation`**.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| ANI-1 | **Pose-Blending:** Überblenden von ≥ 2 Clips (slerp/lerp), additive Clips, Gewichte pro Knochen-Maske (Oberkörper/Unterkörper). | Lauf-Übergang ohne Sprung; Angriff nur auf Oberkörper-Maske, Beine laufen weiter. | M | M7 |
| ANI-2 | **Animations-Zustandsmaschine:** Zustände, Übergänge mit Bedingungen (Parameter: Float/Bool/Trigger), Übergangsdauer, Unterbrechbarkeit, Ein-/Ausstieg. | Figur wechselt `idle ↔ walk ↔ run` allein über den Parameter `speed`. | M | M7 |
| ANI-3 | **Blend Spaces 1D/2D** (z. B. Geschwindigkeit × Drehrate, Richtung beim Strafen). | Seitwärts-Laufen blendet zwischen vier Clips. | S | M7 |
| <a id="ani-4"></a>ANI-4 | **Animations-Events:** benannte Marker auf der Zeitachse (Schritt, Treffer-Fenster Anfang/Ende, Sound, Partikel). Löst Gameplay-Callbacks aus. | Schrittgeräusch passt zum Fußaufsatz; Treffer-Fenster liegt im Hieb. | M | M7 |
| ANI-5 | **Root Motion** (optional pro Clip): Bewegung aus der Animation an den Character Controller übergeben. | Ausfallschritt bewegt die Figur exakt um die Clip-Strecke. | S | M7 |
| ANI-6 | **Einmal-Aktionen:** Angriff (z. B. Hieb von oben/unten), Treffer-Reaktion, Tod (mehrere Varianten, z. B. schnell/theatralisch) mit Rückkehr oder Endzustand; Abbruch- und Warteschlangenregeln. | Zwei Todesvarianten abwechselnd/zufällig (seedbar, [RT-8](#61-laufzeit-kern)) wählbar; kein Rückfall in Idle nach Tod. | M | M7 |
| ANI-7 | **Retargeting:** Clips über Skelette/Proportionen übertragen (Charakter-Pipeline hat Joint-Retargeting für Morphs; auf Clips ausweiten, damit eine Animationsbibliothek für alle Figuren gilt, z. B. Mensch → Ritter/Henker/Zauberer). | Ein „walk"-Clip passt ohne Fußgleiten auf zwei verschieden große Figuren. | S | M7 |
| ANI-8 | **Fuß-IK am Terrain/Treppen** (Boden aus Raycast/Heightfield), Blick-IK (Kopf folgt Ziel). | Füße stehen auf Hang und Stufe; kein Schweben. | S | M7 |
| ANI-9 | **Animations-Level-of-Detail:** weit entfernte Figuren aktualisieren seltener oder vereinfacht (Hand in Hand mit Charakter-LODs). | 200 Figuren in Sichtweite halten das Frame-Budget ([NF-1](#7-nicht-funktionale-anforderungen)). | M | M7 |
| ANI-10 | **Animations-Assets:** Clips aus glTF **und** als eigenes Format; Speichern der Charakter-/Animationsdaten in einem gängigen Format (glTF/GLB, vorhandener Exporter). | Figur + Clips als GLB exportieren und wieder importieren, Animationen identisch. | M | M7 |
| ANI-11 | **Debug:** aktueller Zustand, Parameter, Gewichte, Knochen und Hitboxen im Overlay. | Per CVar. | S | M7 |

### 6.6 KI und Navigation

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| AI-1 | **Navigationsnetz aus handgebauten, generierten und hybriden Levels:** Begehbarkeit aus Level-Meshes und optional aus Heightmap (Neigung), Wasser (Hydrologie), Hindernissen (Häuser-Footprints, Felsen, Bäume), Straßen/Brücken (bevorzugt, Brücken als Verbindung). Gekachelt, damit es mit Chunks gestreamt werden kann. | Kein NPC läuft in Wasser/Fels; Brücken werden benutzt. | M | M6 |
| AI-2 | **Pfadsuche:** A\* auf Navmesh/Grid, Pfadglättung (Funnel), Kosten pro Oberfläche (Straße billig, Gelände teuer), Hierarchie für lange Strecken. | 100 Pfade/Frame im Budget ([NF-1](#7-nicht-funktionale-anforderungen)); Pfad quer durch die Karte < 5 ms (asynchron). | M | M6 |
| <a id="ai-3"></a>AI-3 | **Nav-Kacheln pro Chunk** werden im Worker gebaut (wie [PHY-5](#63-kollision-und-physik)); nicht geladene Bereiche sind „unbekannt" und blockieren nicht ohne Not (grober Weltgraph als Rückfall). | Ein NPC kann von Stadt A nach Stadt B laufen, auch wenn dazwischen Chunks entladen sind (grober Pfad, feines Nachziehen). | M | M6 |
| AI-4 | **Dynamische Hindernisse** (Türen, gefällte Bäume, Feuer): Nav-Kacheln lokal neu bauen oder Kosten ändern. | Brennende Zellen aus `WorldSimulation` werden umgangen. | S | M6 |
| AI-5 | **Bewegung:** Pfadfolge, lokale Ausweichung/Steering (Separation, Hindernisvermeidung), Ankunft, Geschwindigkeits-Abstimmung mit Animation. | 100 NPCs in einer Stadt blockieren sich nicht dauerhaft. | M | M6 |
| AI-6 | **Wahrnehmung:** Sicht (Kegel + Raycast), Gehör (Audio-Ereignisse mit Lautstärke), Gedächtnis (letzte bekannte Position). | NPC reagiert auf Lärm, nicht durch Wände auf Sicht. | S | M6 |
| AI-7 | **Entscheidungsfindung:** Behavior Trees **und/oder** Utility AI **und/oder** Zustandsmaschinen (eine Technik zuerst, [E-6](#9-offene-entscheidungen)), deterministisch bei gleichem Seed. | Wache patrouilliert, bemerkt, verfolgt, kehrt zurück. | M | M6 |
| AI-8 | **Bevölkerung aus der Welt:** `planSpawns()` liefert Orte und Prototypen; die Engine macht daraus Entities mit Tagesablauf (Dorfbewohner), Wildtiere nach Biome. | Spawn-Plan eines Seeds ergibt beim Laden dieselben NPCs an denselben Orten. | S | M6 |
| AI-9 | **LOD der KI:** weit entfernte NPCs vereinfacht/abstrakt simuliert (nur Position), nahe voll. | 2 000 NPCs in der Welt, ≤ 100 voll aktiv. | S | M6 |
| AI-10 | **Debug:** Navmesh, Pfade, Wahrnehmungskegel, Baum-/Zustandsanzeige. | Per CVar ([DBG-3](#612-debug--und-profiling-werkzeuge)). | M | M6 |

### 6.7 Gameplay-Framework und Scripting

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| GP-1 | **Spielzustand:** Zustandsmaschine auf oberster Ebene (Start-Menü, Laden, Spiel, Pause, Tod/Ende), Übergänge mit Ladebildschirm. | Jeder Zustand startet/stoppt seine Systeme sauber (kein Leck beim Wechsel). | M | M1 |
| GP-2 | **Asynchrone Weltgenerierung mit Fortschritt:** `generateWorld()` läuft im Hintergrund, Fortschritt je `WorldStage` (Terrain … Life), abbrechbar; dann `WorldStreamer::preload()`. Gemessen in FuhGlGraphics: ~0,75 s CPU für eine Standardwelt auf 2 Kernen, deshalb Ladebalken statt Einfrieren. | Fenster bleibt bedienbar; Abbruch räumt vollständig auf. | M | M2 |
| GP-3 | **Level-Definition als Datensatz:** authored, procedural oder hybrid; bei generierten Welten Seed + `WorldGenParams` + Epoche + Spielregeln. Anzeige/Prüfung von `worldHash` gegen Erwartung. | Gleiche Definition → gleicher Hash ([QS-4](#qs-4)); Abweichung benennt die Stufe. | M | M2 |
| GP-4 | **Trigger/Zonen/Quests-Grundgerüst:** Bedingung → Aktion, Ereignisse, einfache Ziel-Zustände. Kein vollständiges Quest-System im ersten Wurf. | Betreten einer Zone löst Ereignis aus; persistenter Zustand folgt in M9. | S | M5 |
| GP-5 | **Gameplay-Werte/Attribute:** Leben, Schaden, Effekte mit Dauer; Datengetriebene Tabellen (JSON) für Balancing. | Wert in Datei ändern → ohne Neubau wirksam (Hot Reload). | S | M8 |
| GP-6 | **Welt wirkt aufs Spiel:** Wetter/Tageszeit/Feuer beeinflussen Sicht, Schaden, Bewegung, KI (z. B. Feuer verletzt, Regen löscht, Nacht verringert Sichtweite). Zugriff über Abfrage-API: `world.sampleFire(x,z)`, `sampleMoisture`, `weather()`. | Jede Kopplung ist per Datei konfigurierbar und aus. | S | M8 |
| GP-7 | **Spieler beeinflusst Welt:** Gameplay-Eingriffe in die Simulation (Feuer legen, Vegetation entfernen), die auch im Spielstand stehen. | Eingriff verändert Simulationszustand; Spielstand-Roundtrip folgt in M9. | K | M8 |
| GP-8 | **Scripting-Anbindung:** Gameplay-Logik in C++ (nativ, Hot-Reload als Shared Library, optional) und optional eine eingebettete Skriptsprache (z. B. Lua) hinter einer Schnittstelle. Entscheidung per ADR ([E-4](#9-offene-entscheidungen)). C++-Registrierung vertrauenswürdig; optionale Fremd-Skripte nur mit geeigneter Sicherheits-Sandbox. | Beispiel-Gameplay (NPC-Verhalten, Tür, Falle) in Skript **oder** nativ ohne Engine-Neubau änderbar. | S | M5 |
| GP-9 | **Mod-Fähigkeit** (optional): Pakete nachladen, Prioritäten, keine Dateizugriffe außerhalb des VFS. | Ein Mod-Paket ersetzt ein Material, ohne das Spiel zu verändern. | K | M9 |
| GP-10 | **Achievements/Statistiken/Plattform-Dienste** (z. B. Steam) nur als optionale Adapter. | Spiel startet ohne Adapter vollständig. | K | M10 |
| GP-11 | **Visuelles Scripting:** versionierte, typisierte Graph-Daten (Event → Control Flow → Aktion), deterministische Ausführungsreihenfolge, native Registrierungs-API, keine UI-Abhängigkeit in der Runtime. | Graph mit Verzweigung und Timer liefert bei Headless-Replay dieselben Ereignisse wie im Editor. | M | M5 |
| GP-12 | **Graph-Validierung:** Typen, Pflichtverbindungen, fehlende Knoten/Assets, ungültige Zyklen, begrenzte Schritte je Tick und Diagnose mit Knoten-ID; nicht vertrauenswürdige Daten führen keinen beliebigen nativen Code aus. | Fehlergraph wird verständlich abgelehnt; Endlosschleife blockiert keinen Frame. | M | M5 |
| GP-13 | **Graph-Debugging:** Breakpoint, Watch, Step, Ereignisprotokoll; Editor und Player verwenden denselben Graph-Interpreter. | Graph kann ohne Rendering getestet und im Play-Modus schrittweise verfolgt werden. | M | M5 |

### 6.8 Speichern und Laden

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| SAV-1 | **Spielstand = Projekt-/Level-Referenzen + veränderlicher Zustand.** Handgebaute Levels werden über versionierte Asset-IDs geladen; generierte Welten werden aus Seed/Parametern **neu erzeugt** und per `worldHash` geprüft; gespeichert werden Entities, Spieler, Inventar/Attribute, Simulationsfelder (Feuchte, Vegetation, Feuer, Brandnarben), Wetterzustand, Uhrzeit, RNG-Zustände, Quest-/Trigger-Zustand. | Laden stellt Zustand bit-gleich her ([QS-4](#qs-4)); Datei ist klein (kein Terrain). | M | M9 |
| SAV-2 | **Versionierung:** Spielstand-Format mit Versionsnummer + Migrationen; Warnung bei abweichender Engine-/Welt-Version (Voraussetzung: [U-2](#8-anforderungen-an-fuhglgraphics-upstream)). | Alter Spielstand lädt oder meldet verständlich, warum nicht. | M | M9 |
| SAV-3 | **Robustheit:** atomares Schreiben (temp + umbenennen), Prüfsumme, Backup der letzten Version, Slot-Verwaltung, Autosave. | Absturz während Speichern zerstört den alten Stand nicht. | M | M9 |
| SAV-4 | **Zustand der Simulation serialisierbar** (Felder von `WorldSimulation`; heute nur `hash()`, keine Serialisierung belegt, [U-3](#8-anforderungen-an-fuhglgraphics-upstream)). | Roundtrip ergibt gleichen `hash()`. | M | M9 |
| SAV-5 | **Welt-Parameter-Serialisierung** (`WorldGenParams` ↔ JSON, steht in FuhGlGraphics-Roadmap Phase 3) ([U-1](#8-anforderungen-an-fuhglgraphics-upstream)). | Roundtrip ergibt gleichen `worldHash`. | M | M3 |
| SAV-6 | **Screenshot/Thumbnail** pro Slot. | Anzeige im Lade-Menü. | S | M9 |

### 6.9 Kamera, UI und HUD

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| CAM-1 | **Kamerasystem:** Ego, Third-Person (Federarm, Kollision gegen Wände), Orbit, Frei, Iso (FuhGLCore hat `FirstPersonCamera`, `FreeCamera`, `IsometricCamera`); Überblendungen, Schütteln, FOV-Effekte. | Wechsel Ego↔Third-Person ohne Sprung; Kamera durchdringt keine Wand. | M | M4 |
| CAM-2 | **Kamera-Hilfen:** Ziel-Lock, Kinematik-Pfade (Kamerafahrt als Daten), Spline-Pfade. | Kamerafahrt reproduzierbar abspielbar. | K | M7 |
| HUD-1 | **Spiel-UI auf `fuhglgraphics/ui`:** Lebensanzeige, Text, Symbole, Karte/Kompass, Untertitel, Ladebalken, Dialoge; Skalierung (DPI/Auflösung), Anker/Layout. | HUD skaliert von 720p bis 4K ohne Layoutfehler. | M | M7 |
| HUD-2 | **Menüs:** Hauptmenü, Pause, Einstellungen (Grafik, Audio, Steuerung, Sprache), Navigation per Maus/Tastatur/Gamepad. | Komplett ohne Maus bedienbar. | M | M7 |
| HUD-3 | **Lokalisierung:** `ui::i18n` nutzen; Schriften mit Umlauten/Erweiterungen; Sprache wechselbar zur Laufzeit. | Deutsch/Englisch zur Laufzeit umschaltbar. | S | M7 |
| HUD-4 | **Welt-Raum-UI** (Namensschilder, Lebensbalken über Köpfen, Wegmarken). | Verdeckung durch Welt korrekt. | S | M7 |
| HUD-5 | **Minimap/Weltkarte** aus Level-Geometrie, Raumgraph oder optional aus Heightmap/Klima/Straßen der `GeneratedWorld`. | Karte zeigt Dungeonräume oder Fluss, Straße und Stadt des aktuellen Seeds. | S | M7 |
| GFX-1 | **Qualitätsstufen** (Low/Med/High/Ultra) als Presets über die vorhandenen 34 Effekte, Schattenauflösung, Streaming-Radius, Vegetationsdichte; automatische Anpassung nach Frame-Zeit optional. | Preset-Wechsel zur Laufzeit; „Low" läuft auf GL 3.3 mit llvmpipe-Referenz stabil. | M | M4 |
| GFX-2 | **Spiel-Effekte-API:** Partikel/Decals/Licht/Feuer aus Gameplay auslösen (Treffer, Fußspuren, Explosion) mit Pooling. | Treffer erzeugt Funken + Decal ohne Allokation im Steady State. | M | M7 |
| VFX-1 | **Wiederverwendbare VFX-Assets:** versioniertes, genreunabhängiges Format mit stabilen IDs, mehreren Effekt-Schichten (Emitter, Mesh/Trail, Licht, Decal, Sound), Abhängigkeiten über die AssetDatabase; auf Weltpositionen oder Objekt-/Skelett-Anker bindbar. | Effekt speichern, duplizieren, in zwei verschiedenen Projekten wiederverwenden, unverändert exportieren und im Player laden; Fehler und fehlende Assets verständlich melden. | M | M7 |
| VFX-2 | **Effekt-Baukasten:** Emitterformen, Spawnrate/Bursts (höchstens 16 einmalige Geburtenanforderungen je Partikelschicht und Zyklus, relative Sekunden und ganzzahlige Anzahl; grafische Liste zum Einfügen, Ändern und Entfernen), Dauer, Schleifen, Lebensdauer, Bewegung/Wirbel, Farb-/Größen-/Deckkraft-/Emissionskurven (RGB-Faktoren, Größe und Deckkraft über individuelles Partikelalter, Emission über Schichtzeit), Textur/Material, additive/Alpha-Mischung, animierte Sprites; mehrschichtige Effekte mit zeitgesteuerten Phasen (Aufladen, Auslösen, Einschlag, Ausklingen). | Eigene Feuerfontäne und spektakulärer Magie-Effekt aus mehreren Schichten ohne C++ erstellen; Vorschau und Spiel nutzen dasselbe Asset. | M | M7 |
| VFX-3 | **Erweiterte Darstellung:** Trails/Ribbons, Strahlen, Funken, Rauch, leuchtende Meshes/Runen, Lichtpulse, Bloom über vorhandenen Renderer, optional Verzerrung, volumetrische Darstellung und Kamerarückmeldung. Fähigkeiten werden pro Hardware-Tier geprüft; Effekte dürfen frei kombiniert werden. Statische Strahlen und Pfade verwenden dieselbe begrenzte Ribbon-Geometrie im Forward- und Deferred-Renderer; Trail-Schichten sind direkt per GUI/MCP mit einem sichtbaren Zweipunkt-Pfad anlegbar; ihre lokalen XYZ-Punkte, Breite und Mischung sind über dieselbe validierte grafische Rezept-Punktliste änderbar. Importierte statische Mesh-Geometrie wird geprüft, begrenzt und dedupliziert; im expliziten Cache-Modus über dieselbe Forward-Pipeline in der ungespeicherten Vorschau, Editor-Play und im Standard-Player sichtbar. Auch im High-/Deferred-Player sichtbar (derselbe Adapter, ohne Schattenwurf). Importierte Textur-Packs werden im Cache-Modus vor der Nutzung auf Format, Abmessungen und Bytebudget geprüft. Importierte Partikel-Sprites und statische Ribbons modulieren Farbe und Deckkraft im vorhandenen Forward-/Deferred-Shader; höchstens 16 Texturen und 32 MiB RGBA8 je Renderer, Rückfall untexturiert. Neue Asset-Zuweisungen über den gemeinsamen Rezept-Patch müssen zum Quelltyp der Schicht passen; der Importkatalog prüft weiterhin die tatsächlichen Daten. Eine grafische Auswahl listet passende registrierte IDs für Partikel, Ribbons, Mesh- und Decal-Schichten; optionale Texturen sind entfernbar, Mesh- und Decal-Referenzen bleiben Pflicht. Neue Decal-Schichten werden über GUI/MCP mit einer kompatiblen registrierten Bild-ID in einem validierten Schritt angelegt, ohne Import oder Dateischreibvorgang bis Save. Importierte Mesh-Materialdaten werden aus dem vorhandenen FGGX-Trailer anhand primitiver Zuordnung, Bildgrößen, Faktoren und eigener Byte-Grenze geprüft; Opake Basisfarbe, Emissiv-, Rauheits- und Metallfaktoren werden je Primitive über das bestehende Material-Preset dargestellt; fehlende oder nicht unterstützte Materialien nutzen die bisherige Schichtfarbe. Opake Base-Color-Texturen nutzen dieselbe Material-Pipeline und ein separates Budget von 32 RGBA8-Bildern/8 MiB je Mesh-Adapter; bei Fehlern bleiben die Materialfaktoren sichtbar. Opake Normalmaps mit Standardstärke 1 verwenden den bestehenden Normalmap-Pfad (High/Deferred bzw. ForwardLook mit aktivem Relief), gemeinsam mit Base-Color im selben Bildbudget; fehlende oder nicht unterstützte Karten ändern die Geometrie nicht. Decal-Schichten liefern im Cache-Modus maximal 16 GL-freie G8-Boxen mit Textur-Lease, getönter Farbe und gekappter Deckkraft; ohne Textur oder bei Null-Deckkraft keine Box. Der opt-in-GPU-Adapter bindet gültige Texturen aus demselben 16-Bilder-/32-MiB-Cache wie Partikel/Ribbons; fehlende oder überzählige Ressourcen werden nicht gezeichnet. Der High-Player übergibt die geliehenen Deskriptoren an den bestehenden G8-Pass; Material-ID 0 bleibt ausgeschlossen. Der Partikel-Grafikschalter steuert auch Decals; Standard und Editor Forward überspringen sie, ohne Texturen zu belegen. Die übrigen glTF-Karten (Verdeckung, Rauheit, Metall, Leuchten) wirken auf der hohen Stufe je Bildpunkt, sonst als Mittelwert; `MASK` und `BLEND` werden ausgeschnitten. Ein Kamera-Ruck ist eine eigene Schicht und abschaltbar. Räumliches Feuer und flimmernde Luft sind eigene Schichten der hohen Stufe, sonst brennt eine Partikelflamme. | Beispiel-Zauber mit Aufladung, Geschoss, leuchtender Einschlagwelle und Funken; alternatives Beispiel Maschinenfunken oder Lagerfeuer. Visuelle Abnahme anhand echter Bilder/Videos; keine Genre-Abhängigkeit. | S | M7 |
| VFX-4 | **Laufzeit und Gameplay-Bindung:** Start/Stop, Loop, Instanzen, Pooling, parameterisierte Ereignisbindung an Spielregeln, Animation/Marker, Orte und Objekte. VFX sind visuelle Rückmeldung, nicht Quelle von Schaden oder Gameplay-Kollision; Abbau beim Stop/Levelwechsel und begrenzte Lebensdauer. | Regel oder Animationsmarker startet Effekt und Sound; gleicher Spielzustand bei ausgeschalteten Effekten, reproduzierbarer Headless-Ereignistest und Stop/Levelwechsel ohne verbliebene Instanz. | M | M7 |
| VFX-5 | **Budgets und Zugänglichkeit:** begrenzte Partikel/Instanzen/Lichter/Overdraw, LOD und Messwerte für Frame-Zeit/RAM; GPU-Pfade optional, CPU-/vereinfachte Rückfälle für Pi 5 und WebGL 2; einstellbare Intensität, Kamerawackeln und Blitz-/Flackerreduktion. | Referenzszene mit vielen gleichzeitigen Effekten auf High und Low unter dokumentierten Budgets prüfen; Spielregeln bleiben identisch, fehlende Grafikfähigkeiten führen zu einem verständlichen Rückfall. | M | M7 |

### 6.10 Content- und Asset-Pipeline

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| CON-1 | **Level/Szenen:** Szene + Entities + optionale Generator-Definition als ladbare Einheit; handgebaut, generiert oder hybrid; additives Laden und Streaming-Übergänge optional. | Hauptmenü → Spielwelt → Zurück ohne Leck. | M | M3 |
| CON-2 | **Asset-Datenbank-Erweiterung:** Typen für Audio, Prefab, Animations-Graph, UI-Layout, Lokalisierung, Konfiguration (stabile IDs, Abhängigkeiten, Import-Einstellungen). | Abhängigkeitsgraph zeigt, was ein Prefab braucht. | M | M3 |
| CON-3 | **Hot Reload** für Shader (vorhanden), Texturen, Modelle, Audio, Prefabs, Konfig, Skripte. | Änderung auf Platte → < 1 s im laufenden Spiel sichtbar. | S | M3 |
| CON-4 | **Packaging (Cook):** Assets für Release verarbeiten (Textur-Kompression soweit unterstützt, Mesh-Packs vorhanden `mesh_pack`), in Paketdateien mit Index und Prüfsumme; Lade-Reihenfolge/Priorität. | Spiel startet aus einem einzigen Paketordner ohne Quell-Assets. | M | M10 |
| CON-5 | **Prozedurale Assets bleiben prozedural:** Seed + Parameter (Welten, Charaktere, Pflanzen) werden als Daten gespeichert, nicht als erzeugte Meshes, wenn deterministisch reproduzierbar; Cache (`asset_cache`) nutzen. | Charakter-Variante aus Seed identisch zwischen Editor und Spiel. | S | M3 |
| CON-6 | **Texturformate/Kompression je Tier** ([TIER-8](#43-zielplattformen-und-hardware-tiers)): BC7/BC5 für Desktop (Charakter-Pipeline beschreibt BC-Descriptoren), ETC2/ASTC für ARM/GLES nach Geräteprüfung; Decoder-Grenzen von FuhGlGraphics (kein Adam7/progressives JPEG) im Import-Hinweis. | Import meldet unterstützte/nicht unterstützte Formate verständlich; Cook erzeugt Varianten je Tier. | M | M10 |
| CON-7 | **Eigenes Spiel-Format-Versionierung:** Jede persistierte Datei trägt Formatversion. | Siehe SYS-6/SAV-2. | M | M3 |

### 6.11 Editor und MCP

FuhGameEditor ist ab M3 ein zentraler Liefergegenstand. Er erweitert die vorhandenen FuhGlGraphics-Bausteine,
statt einen zweiten Szenengraphen oder eine zweite Asset-Datenbank aufzubauen. Kern-Workflow:
Projekt anlegen/öffnen → Asset importieren → Level/Prefab bearbeiten → Play → speichern/exportieren.
Fach-Editoren werden mit den zugehörigen Subsystemen schrittweise ergänzt
([Konzept und Verantwortungsgrenzen](concepts/editor.md)).

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| ED-1 | **Play-Modus:** Spiel im Editor-Viewport starten/pausieren/einzelschritt/stoppen; Zustand beim Stoppen verwerfen oder übernehmen. | Änderungen im Play-Modus verändern die Editor-Szene nicht (außer bewusst). | M | M3 |
| ED-2 | **Entity-Inspector** auf Basis der Komponenten-Reflexion ([SYS-5](#62-entities-und-komponenten)); Prefab-Bearbeitung, Overrides, Varianten. | Neues Prefab ohne C++-Änderung erstellbar. | M | M3 |
| ED-3 | **Game-Commands:** Erzeugen/Löschen/Ändern von Entities und Komponenten, Prefab-Instanzierung, Welt-Definition setzen — als `command::Command` mit Undo, Log, Replay-JSON. | Alle Editor-Aktionen sind undo-/redo-fähig und im Log. | M | M3 |
| ED-4 | **MCP-Tools für Spielzustand:** M3: `game_play/pause/step`, `entity_*`, `world_set`; fachliche Abfragen (`physics_raycast`, `nav_path`, `audio_play`, `save/load`) folgen mit den jeweiligen Modulen. Mutationen über dieselbe Command-Schicht wie ED-3; ehrliche Antworten, wenn ein Host etwas nicht gebunden hat (wie `sim_stats` → „no simulation in host"). | Ein MCP-Client baut eine Mini-Szene und startet Play; registrierte fachliche Tools liefern validierte Ergebnisse. | S | M3 |
| ED-5 | **Weltgenerator-Panels** (vorhanden) mit Gameplay-Overlays: Navmesh, Spawn-Plan, Kollision, Triggers. | Overlays zuschaltbar. | S | M3 |
| ED-6 | **Gizmos für Trigger/Volumen/Wegpunkte/Patrouillen.** | Wegpunkt mit Gizmo verschiebbar, undo-fähig. | S | M3 |
| ED-7 | **Editor als separate Anwendung** `fuhgame_editor`, nicht als Fork von `tools/editor`: bindet `EditorDocument`, UI, Gizmo aus FuhGlGraphics ein. | Änderungen in FuhGlGraphics-Editor-Bausteinen wirken ohne Kopie. | M | M3 |
| ED-8 | **Projektverwaltung:** neues/importiertes Projekt, Manifest mit stabiler Projekt-ID, Engine-/Formatversion, Startlevel, Modul- und Asset-Referenzen, plattformneutralen relativen Pfaden. | Neues leeres Projekt öffnen, schließen und identisch wieder öffnen; ungültige Referenzen werden gemeldet. | M | M3 |
| ED-9 | **Level-Editor:** Hierarchie, Viewport, Auswahl, Transform-Gizmos, Raster, Duplizieren, modulare Levelteile, Licht/Kamera, Transform-Undo. | Handgebauter Raum mit Tür, Spawn und Kamera lässt sich ohne C++ erstellen und im Play-Modus starten. | M | M3 |
| ED-10 | **Generator-Werkzeuge:** vorhandene Weltgenerator-Panels plus deterministischer Raum-/Dungeon-Graph, Module, Verbindungsregeln, Seed, Vorschau, Validierung und manuelle Overrides. | Mehrere Seeds ergeben verbundene Räume; gleiche Einstellungen liefern gleichen Graph; handgebauter Bossraum ist integrierbar. | M | M3 |
| ED-11 | **Visueller Logikeditor:** typisierte Pins, Events, Bedingungen, Aktionen, Variablen, Untergraphen, Such-/Fehleransicht, Breakpoints und schrittweiser Test. Siehe GP-11 bis GP-13. | Tür mit Schalter und Timer rein visuell erstellen, debuggen, speichern und im Player ausführen. | M | M5 |
| ED-12 | **Animationseditor:** Clip-Vorschau, Zustände, Übergänge, Marker und Parameter, Skeleton-Inspektor. | Zwei Clips und Treffer-Marker ohne C++ verbinden; Laufzeit nutzt gespeicherten Graph. | M | M7 |
| ED-13 | **UI-Editor:** Hierarchie, Layout/Anker, Styles, Datenbindungen, Interaktionsnavigation und Auflösungs-/Lokalisierungsvorschau. | HUD visuell erstellen, bei 720p und 1080p prüfen und unverändert im Player laden. | M | M7 |
| ED-14 | **Universeller Effekt-/Audioeditor:** Live-3D-Vorschau mit Abspielen/Pause/Neustart/Scrubbing, Effekt-Baukasten mit Vorlagen und Reglern für Einsteiger, frei kombinierbare Schichten und Zeitachsen/Kurven für Experten, Sound- und Ereignisbindung, Undo/Redo, GUI und MCP über gemeinsame validierte Commands; VFX-1–VFX-5. Keine Beschränkung auf Zauber, kein zweiter Renderer. | Kind kann eine vorhandene Feuer-Vorlage ändern und im Spiel auslösen; Experte baut einen eigenen mehrphasigen Effekt ohne C++; Speichern/Öffnen/Undo/Redo, MCP und Export getestet; Low-Preset zeigt dokumentierten Rückfall. Zwischenabnahme B.2.1: registriertes Rezept/Schicht per GUI auswählen, Werte und Farbe validiert ändern, Undo/Redo, Speichern/Verwerfen und Neustart im Player. B.2.2: Feuer und Funken aus Vorlage mit eindeutiger Kennung anlegen, keine vorhandenen Dateien überschreiben, Registrierung rückgängig machen, speichern und im Player starten. B.2.3: eigene Partikel-/Lichtschichten hinzufügen, entfernen und ordnen, ungültige Kennungen abweisen, Undo/Redo und Save/Reload mit Player-Abnahme. B.3: ungespeicherten Entwurf auf isolierter Bühne abspielen, pausieren, weiterlaufen lassen, neu starten und stoppen; feste Einzelschritte, automatische Aktualisierung bei gültiger Änderung, kein Dateischreiben, echte Editor-/Player-Pixel. C.1: mehrere Schichtfenster, Dauer und Wiederholung per grafischer Zeitachse und validiertem Command ändern; ungültige Verkürzung abweisen, Undo/Redo und getrennte Phasen in Vorschau/Player prüfen. C.2: beliebige Vorschauzeit innerhalb der Dauer eingeben, vorwärts/rückwärts mit begrenztem Replay springen, dieselben Pixel reproduzieren, keine Dateiänderungen. C.3.1: optionale Lichtintensitätskurve mit 2 bis 16 normierten Stützpunkten validiert bearbeiten, Undo/Redo, Roundtrip und sichtbare Lichtphasen prüfen; C.3.2: Lichtkurven über eine grafische Seite mit Punktwahl, Einfügen/Entfernen und präzisen Zeit-/Stärkewerten bearbeiten, Puls/konstante Stärke wählen, ungültige Reihenfolge abweisen, Undo/Redo, echte Vorschau-/Player-Pixel und gespeicherte Kurve prüfen; C.3.3: optionale Emissionskurve für Partikelschichten validieren, über das Schichtfenster interpolieren und die Geburtenrate im bestehenden Budget skalieren; unveränderte Standardrezepte, Undo/Redo, echte Vorschau-/Player-Pixel und Roundtrip prüfen. C.3.4: Emissionskurve auf gemeinsamer grafischer Kurvenseite mit Ansteigen-/Konstantvorlage, Punktwahl und präzisen Zeit-/Ratenwerten bearbeiten; ungültige Reihenfolge abweisen, Undo/Redo, echte Vorschau-/Player-Pixel, Save/Reopen und unveränderte Lichtschicht prüfen. Weitere Partikelkurven folgen. | M | M7 |
| ED-15 | **Gameplay-Dateneditoren:** registrierte Schemata für Fähigkeiten, Items, Beutetabellen, Quests, Gegner, Dialog, Ressourcen. | Neue Beutetabelle und Fähigkeit ohne Kernänderung anlegen, Referenzen und Werte validieren. | M | M8 |
| ED-16 | **Editor-Diagnostik und sichere Play-Sitzung:** Projekt- und Runtime-World getrennt, Commands transaktional, Dirty-State, fehlende Assets klar markieren, keine stillen Datenverluste. | Stop nach Tests verändert Originaldateien nicht; Undo/Redo und fehlerhafte Importdatei sind getestet. | M | M3 |
| ED-17 | **Erweiterbare Werkzeugregistrierung:** zusätzliche Inspector-Felder, Importer, Graph-Knoten und Panels über dokumentierte Registrierung; Native Code nur aus vertrauenswürdigen Modulen. | Testmodul registriert ein Feld und einen Knoten; der Kern kennt das Modul nicht. | S | M5 |
| ED-18 | **Build-/Export-Panel:** Zielplattform, Grafikprofil, Startlevel, Modul-/Asset-Abhängigkeiten, Build-Log und Lizenzhinweise. | Ein Projekt aus dem Editor als eigenständiges Spiel exportieren und ohne Editor starten. | M | M10 |

### 6.12 Debug- und Profiling-Werkzeuge

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| DBG-1 | **In-Game-Konsole** mit CVars (Typ, Standard, Persistenz) und Kommandos; Befehle lassen sich per Datei/CLI/MCP aufrufen. | `phys.debug 1` schaltet Kollisionsdarstellung. | M | M2 |
| DBG-2 | **CPU-Profiler:** Scopes pro System/Job, Frame-Graph, Export (JSON/Chrome-Trace); GPU-Seite aus `GpuProfiler`/Render Graph. | Pro Frame sieht man CPU- und GPU-Zeit je System. | M | M2 |
| <a id="dbg-3"></a>DBG-3 | **Debug-Draw:** Linien, Boxen, Sphären, Kapseln, Text im Weltraum; deaktivierbar im Release. | Kostenlos (kein Overhead), wenn aus. | M | M2 |
| DBG-4 | **Overlay:** FPS, Frame-Zeit, Speicher, Entity-Zahl, Streaming-Telemetrie (`WorldStreamer::stats()`), Jobs, Audio-Stimmen. | Alle Werte aus echten Zählern, keine Platzhalter. | M | M2 |
| DBG-5 | **Frame-Capture/Screenshot** (Headless-fähig), Zeitlupe, Einzelbild. | Wiederholbarer Screenshot einer Szene per CLI (vorhandene `screenshot`-Beispiele). | S | M2 |
| DBG-6 | **Absturzbehandlung:** Mini-Dump/Stacktrace, Log-Anhang, freundliche Fehlermeldung; optional Upload nur mit Zustimmung. | Absichtlicher Absturz erzeugt auswertbaren Bericht. | S | M10 |
| DBG-7 | **Speicher-/Ressourcen-Berichte** (Vorhandenes `GpuResourceRegistry` erweitern um CPU-Seite). | Bericht nennt größte Verbraucher. | S | M4 |

### 6.13 Build, Paketierung, Distribution

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| BLD-1 | **Player-Executable** (`fuhgame_player`): lädt Paket + Spiel-Modul/Skripte, ohne Editor. | Spiel läuft ohne Editor-Code im Binary. | M | M10 |
| BLD-2 | **Build-Konfigurationen:** Debug, Release, Shipping (ohne Debug-Draw/Konsole, optional ohne MCP). | Shipping-Binary enthält keine Debug-Werkzeuge. | M | M10 |
| BLD-3 | **CMake-Presets** für Windows/Linux/macOS und Headless-CI. | `cmake --preset linux-release` genügt. | S | M1 |
| BLD-4 | **Release-Artefakte:** ZIP/AppImage/DMG/Installer; Versionsnummer + Build-ID im Log und Crash-Bericht. | CI erzeugt Artefakt je Plattform. | S | M10 |
| BLD-5 | **Spiel-Template:** Minimal-Repo/Ordner mit CMake, Beispiel-Spiel, Paketierung (`fuhgame_new_project`). | Neues Spiel in < 10 Minuten bauen. | S | M3 |

### 6.14 Netzwerk (optional)

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| <a id="net-1"></a>NET-1 | Netzwerk als optionales Modul ab M9; Einzelspieler bleibt ohne Netzwerk lauffähig. Architektur-Entscheidungen (Fixed Step, Determinismus, Handles, Command-Replay) bleiben so, dass **Lockstep/Rollback** oder **Server-Autorität** später möglich ist. Generierte Welt ist per Seed teilbar; handgebaute Levels über versionierte Content-Hashes (nur Parameter übertragen, Welt auf Clients erzeugen, `worldHash` abgleichen). Genre-Bezug: Strategie → **Lockstep** (deterministische Simulation, Befehle als Eingabe, Zustands-Hash je Tick); Shooter → Server-Autorität mit Client-Prediction und Lag-Kompensation. | K | M9 |

### 6.15 Genre-Bausteine

**Prinzip (P9):** Der Kern bleibt genre-neutral. Jedes Genre bekommt ein **optionales Modul** mit Bausteinen; gemeinsame
Bausteine liegen in `gameplay`. Ein Spiel linkt nur, was es braucht (Binärgröße, Startzeit, Speicher).

Wie stark ein Genre welches Kern-Subsystem fordert (●●● hoch, ●● mittel, ● gering, – nicht nötig):

| Subsystem | Action-RPG | Shooter | Adventure | Aufbau-Strategie |
| --- | --- | --- | --- | --- |
| Kollision / Character Controller | ●●● | ●●● | ●● | ● (Gelände-Picking) |
| Animation (Zustände, Events, IK) | ●●● | ●●● | ●●● | ● |
| KI / Navigation | ●●● | ●●● | ●● | ●●● (Masse) |
| Massen-Entities | ●● | ● | ● | ●●● |
| Kamera | Third-Person / Iso | Ego | Ego / Third / fest | RTS von oben |
| Eingabe-Latenz | ●● | ●●● | ● | ● |
| Netzwerk | optional | oft | selten | optional (Lockstep) |
| Dialog / Quests | ●● | ● | ●●● | ● |
| Wirtschaft / Simulation | ● | – | ● | ●●● |
| Spielstand-Größe | ●● | ● | ●●● | ●●● |

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| GEN-1 | **Genre-Module als eigene CMake-Ziele**; der Layering-Guard verbietet Kante Kern → Genre. | Spiel ohne Shooter-Code linkt kein Shooter-Modul. | M | M3 |
| GEN-2 | **Gemeinsame Bausteine** in `gameplay`: Interaktionsfokus (Raycast-Ziel, Prompt), Attribute und Effekte ([GP-5](#67-gameplay-framework-und-scripting)), Inventar-Datenmodell (Slots, Stapel, Gewicht), Dialoggraph, Spielerbefehle als `command::Command`, Sequencer (Timeline), Kamera-Rigs ([CAM-1](#69-kamera-ui-und-hud)). | Jeder Baustein hat ein Beispiel und Unit-Tests ohne GL. | M | M8 |
| GEN-D | **Mini-Demo je Genre** (`examples/genre_*`) als Abnahme und Benchmark; eigenständige Originalinhalte, beide Referenzprojekte über den Editor/Player erstellt, jeweils mit Tier-L-Lauf. | Vier Demos laufen auf Tier L und M; Messwerte in `docs/benchmarks.md`. | M | M10 |
| GEN-R1 | **Action-RPG – Fähigkeiten:** datengetriebene Abilities (Kosten, Abklingzeit, Ziel, Wirkung, Kanalisierung). | Neue Fähigkeit nur per Datei, ohne C++-Änderung. | M | M8 |
| GEN-R2 | **Werte und Fortschritt:** Basiswerte, additive/multiplikative Modifikatoren mit Stapelregeln, XP, Stufen, Talente. | Modifikator-Reihenfolge ist definiert und getestet. | M | M8 |
| GEN-R3 | **Beute und Ausrüstung:** Tabellen, Seltenheit, Affixe; Würfe deterministisch per RNG-Stream ([RT-8](#61-laufzeit-kern)). | Gleicher Seed → gleiche Beute. | S | M8 |
| GEN-R4 | **Nahkampf:** Kombos, Treffer-Fenster ([ANI-4](#65-animation), [PHY-8](#63-kollision-und-physik)), Lock-on, Rückstoß/Betäubung, Ausweichen, Blocken. | Kampf-Test: Treffer nur im Fenster, Block reduziert Schaden. | M | M8 |
| GEN-R5 | **Iso-/Third-Person-Kamera und Klick-Bewegung** über Navmesh ([AI-2](#66-ki-und-navigation)). | Klick auf Gelände → Figur läuft hin, umgeht Hindernisse. | S | M6 |
| GEN-S1 | **Shooter – Waffen:** Hitscan und Projektile (Geschwindigkeit, Fall, Durchschlag), Feuermodi, Magazin/Nachladen, Rückstoß und Streuung (seedbar, deterministisch). | Gleiche Eingaben → gleiche Trefferbilder im Replay. | M | M8 |
| GEN-S2 | **Trefferzonen und Schadensmodell** (Hitboxen am Skelett, Rüstung), Rückmeldung (Hitmarker, Einschuss-Decals über [GFX-2](#69-kamera-ui-und-hud)). | Kopftreffer ≠ Beintreffer. | M | M8 |
| GEN-S3 | **Eingabe-Latenz:** Rohmaus, Blickrichtung wird pro Frame ausgewertet (nicht erst im Fixed Step), keine erzwungene Glättung; Eingabe → Bild ≤ 2 Frames (Tier L: ≤ 3). | Messung mit Testaufbau, Wert im Benchmark. | M | M8 |
| GEN-S4 | **Waffen-Darstellung (Viewmodel)** mit eigenem Sichtfeld und Tiefenbereich, ohne Wanddurchdringung. | Waffe schneidet nie durch Wände. | S | M8 |
| GEN-S5 | **Deckungs- und Sicht-KI**, Geräusch-Wahrnehmung ([AI-6](#66-ki-und-navigation)). | Gegner nutzt Deckung, reagiert auf Schüsse. | S | M8 |
| GEN-A1 | **Adventure – Dialoge:** Graph mit Bedingungen, Variablen, Sprechern, Lokalisierung ([HUD-3](#69-kamera-ui-und-hud)), Untertiteln und Sprachausgabe-Synchronisierung. | Verzweigter Dialog ist komplett aus Daten aufgebaut. | M | M8 |
| GEN-A2 | **Interaktion und Inventar:** Fokusobjekte, Kontextaktionen, Kombinieren, Hinweise. | Gegenstand aufnehmen, kombinieren, benutzen. | M | M8 |
| GEN-A3 | **Welt-Flags und Rätselzustand** (persistent im Spielstand, [SAV-1](#68-speichern-und-laden)) mit Bedingungen. | Zustand reagiert auf Bedingungen; Save/Load-Abnahme in M9. | M | M8 |
| GEN-A4 | **Sequencer/Cutscenes:** Timeline für Kamera, Animation, Audio, Events und Dialog; überspringbar; deterministisch. | Cutscene läuft frame-genau gleich bei jedem Start. | S | M8 |
| GEN-A5 | **Journal/Quest-Log**, Speichern jederzeit oder per Checkpoint. | Quest-Zustand im Log sichtbar; Save/Load-Abnahme in M9. | S | M8 |
| GEN-A6 | **Kamera-Volumen** für feste oder geführte Kameras je Zone. | Kamerawechsel ohne Sprung. | S | M8 |
| GEN-T1 | **Aufbau-Strategie – RTS-Kamera:** Verschieben, Zoomen, Drehen, Randscroll, an Gelände gebunden; Picking auf dem Gelände (Heightfield, [PHY-4](#63-kollision-und-physik)). | Klick trifft den sichtbaren Geländepunkt auch an LOD-Grenzen. | M | M8 |
| GEN-T2 | **Auswahl und Befehle:** Klick-, Rahmen- und Gruppenauswahl, Befehlswarteschlange. **Alle Spielerbefehle laufen als `command::Command`** (Log, Replay, Undo wo sinnvoll, MCP). | Eine Partie lässt sich aus dem Befehlslog exakt wiedergeben. | M | M8 |
| GEN-T3 | **Massen-Einheiten:** Ziel (vorläufig) Tier M 5 000, Tier L 1 000 aktive Einheiten; ECS, Instanzierung ([SYS-8](#62-entities-und-komponenten)), KI-LOD ([AI-9](#66-ki-und-navigation)), Flowfields/Gruppenbewegung statt Einzelpfaden, aggressives Animations-LOD ([ANI-9](#65-animation)). | Benchmark erreicht die Zahlen im Frame-Budget. | M | M8 |
| GEN-T4 | **Bauen:** Raster/Platzierung auf Gelände (Neigung, Wasser, Footprint-Kollision, Einrasten, Drehung), Wegenetz bauen, Gelände anpassen (vorhandene Terrain-Commands der FuhGlGraphics-Schicht nutzen). | Ungültige Platzierung wird erkannt und begründet. | M | M8 |
| GEN-T5 | **Wirtschaftssimulation:** Ressourcen, Produktionsketten, Logistik als **deterministische Tick-Simulation**, unabhängig vom Rendering, Tickrate 5–20 Hz (schont die CPU), Zeitskalierung 0×–8× ([RT-2](#61-laufzeit-kern)). | Gleiche Befehle → gleicher Wirtschaftszustand-Hash. | M | M8 |
| GEN-T6 | **Sichtbarkeit/Nebel des Krieges**, Minimap ([HUD-5](#69-kamera-ui-und-hud)). | Entdecktes Gebiet bleibt sichtbar; Persistenz-Abnahme in M9. | S | M8 |
| GEN-T7 | **Weltsimulation als Spielmechanik** (Wetter, Feuer, Vegetation, Ernte) über die vorhandene `WorldSimulation`. | Feuer breitet sich auf Gebäude/Felder aus (konfigurierbar). | S | M8 |
| GEN-T8 | **Große Spielstände** asynchron und komprimiert speichern, ohne Frame-Spitze. | Speichern mit 5 000 Einheiten ohne Ruckler > 50 ms. | M | M9 |
| GEN-T9 | **Render-on-Demand in Pause und bei statischer Szene** ([ECO-3](#616-ressourcenschonung)). | Pausierte Partie verbraucht ≈ Leerlauf. | M | M8 |
| GEN-R6 | **Modularer Dungeon:** Raum-/Korridormodule, Portale, Spawn-/Encounter-Regeln, Exit, optionale Schlüssel und Bossraum als Daten; kein bestimmter Weltgenerator vorausgesetzt. | Ein reproduzierbarer, zusammenhängender Dungeon wird im Editor erzeugt und als Level geladen. | M | M3 |
| GEN-R7 | **Encounter und Bossregeln:** optionale Gegnerwellen, Zustandsphasen, Telegraphie, Belohnung und Reset; Logikgraph oder native Module. | Beispielraum schließt nach Trigger, öffnet nach Sieg; Boss wechselt bei definierter Bedingung Phase. | S | M8 |
| GEN-R8 | **Inventar und Ausrüstung als Bausteine:** Slots, Stapeln, Ausrüstungsrestriktionen, Stats, Beute/Handel, UI-Bindings. | Ausrüstung verändert Attribute, Beute und Inventar überleben Spielstand-Roundtrip (M9). | M | M8 |
| GEN-R9 | **Eigene Action-RPG-Referenz:** isometrisches Hack-and-Slay mit Originalinhalten, Maus-Bewegung und aktiven Fähigkeiten, modularer Dungeon, Gegner, Beute, HUD. | Kernloop im Editor erstellt und im Player reproduzierbar; Export/Performance-Abnahme M10. | M | M8 |

### 6.16 Ressourcenschonung

Querschnittsanforderung für alle Module (P8). Ziel: Das Spiel nutzt nur so viel Hardware, wie die Darstellung und das
Gameplay gerade brauchen. Gilt besonders für Tier L, hilft aber auch Notebooks, Akku und Lüfterlärm.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| ECO-1 | **Frame-Limiter:** konfigurierbare Obergrenze, VSync standardmäßig an; Warten per Schlaf, nur das letzte Stück (≤ 0,5 ms) per kurzer aktiver Wartezeit; **keine Busy-Loops**. | Im Hauptmenü < 10 % eines Kerns auf Tier L (vorläufig). | M | M1 |
| ECO-2 | **Fokus/Minimiert:** ohne Fokus ≤ 15 FPS (konfigurierbar); minimiert: kein Rendering, Simulation pausiert oder mit stark reduzierter Rate, Audio optional stumm. | Minimiertes Spiel zeigt im Task-Manager ≈ 0 % GPU, geringe CPU. | M | M2 |
| ECO-3 | **Render-on-Demand:** Szenen ohne Änderung (Menüs, Pause, Strategie-Pause, Editor) rendern nur bei Änderung oder Eingabe; sonst wird das letzte Bild wiederverwendet. | Pausiertes Spiel: GPU- und CPU-Last nahe Leerlauf. | M | M2 |
| ECO-4 | **Adaptive Qualität:** Frame-Zeit-Regler mit dynamischer Render-Skalierung (vorhandenes Upscaling) und Stufen für Schattenqualität, Streaming-Radius, Vegetationsdichte, Partikel; Hysterese gegen Flackern; abschaltbar. | Künstliche Last senkt Auflösung statt FPS; Qualität erholt sich danach. | M | M4 |
| ECO-5 | **Thermik und Drosselung:** Unterspannung/Thermal-Throttling erkennen (z. B. Pi: Systemschnittstellen; Notebook: Akkubetrieb) und Qualität oder FPS-Obergrenze senken; Schnittstellen je Plattform prüfen. | Drosselung löst eine Stufe Qualitätsabsenkung aus und wird geloggt. | S | M4 |
| ECO-6 | **Eigene Tickraten je System** (z. B. KI 10–20 Hz, Wirtschaft 5–20 Hz, Welt-Simulation wie bisher 2 Hz, 3D-Audio ca. 30 Hz, Sichtprüfungen gestaffelt) und **Schlafen außerhalb der Reichweite** (Physik-Sleep, KI-/Animations-LOD, Aktivität nur in geladenen Chunks). | Anzahl aktiver Objekte und CPU-Zeit sinken mit Entfernung; Test im Benchmark. | M | M4 |
| ECO-7 | **Speicher:** Frame-/Arena-Allokatoren, Pools, keine Allokation pro Frame im Steady State ([NF-4](#7-nicht-funktionale-anforderungen)); komprimierte Texturen; Streaming statt Vorhalten; Budget je Tier (Tier L vorläufig: Engine + Spiel ≤ 2 GB RSS). | Speicherbericht ([DBG-7](#612-debug--und-profiling-werkzeuge)) nennt Verbraucher; Budget wird in CI geprüft. | M | M2 |
| ECO-8 | **CPU-Effizienz:** datenorientiert (SoA, dichte Arrays, Hot/Cold-Trennung); SIMD über eine **portable Schicht** mit Laufzeitwahl (SSE2/AVX2 ↔ NEON ↔ skalar). Weltrelevante Berechnungen liefern in allen Pfaden **identische** Ergebnisse (Determinismus, [QS-4](#qs-4)). | Skalar-, SSE- und NEON-Pfad liefern identische Hashes in Unit-Tests. | M | M4 |
| ECO-9 | **Threads:** Worker = Kerne − 1 (Tier L: 3), schlafen ohne Last (Bedingungsvariable, kein Spin), keine erzwungene Affinität; Audio-Thread schläft bis zum nächsten Puffer. | Leerlauf ohne Wake-up-Sturm (Wake-ups/s im Overlay). | M | M2 |
| ECO-10 | **GPU-Budgets** je Tier: Draw-Calls, Zustandswechsel, Overdraw, Render-Target-Formate und -Größen; Instanzierung/Batching, Culling (vorhanden), Effekte in halber Auflösung; **Speicherbandbreite beachten** (Tier L teilt RAM mit der CPU). | Profiler zeigt Budgets je Pass; Überschreitung wird im Benchmark rot. | M | M2 |
| ECO-11 | **Shader-/Pipeline-Cache auf Platte** (Programm-Binärdateien, wenn der Treiber sie anbietet), Vorkompilieren beim Laden, gebündeltes Schreiben. | Zweiter Start ohne Shader-Ruckler. | M | M4 |
| ECO-12 | **Speichermedium schonen** (microSD/SSD): kein Dauer-Logging auf Platte (Ringpuffer im RAM, Schreiben bei Ereignis oder gepuffert), Autosave-Intervall konfigurierbar, Weltcache nur einmal schreiben, atomare Schreibvorgänge ([SAV-3](#68-speichern-und-laden)), keine Temp-Dateien pro Frame; Assets als Pakete mit sequentiellem Lesen. | Eine Stunde Spielzeit schreibt höchstens die konfigurierten Autosaves und Logs (gemessen). | M | M9 |
| ECO-13 | **Weltgenerierung skalierbar:** Weltgröße, Auflösung und Dichte als Tier-Parameter; Ergebnis-Cache (Hash als Schlüssel, optional); Fortschritt und Abbruch ([GP-2](#67-gameplay-framework-und-scripting)). Referenz: ca. 0,75 s CPU für eine Standardwelt auf 2 Kernen (x86, in FuhGlGraphics gemessen); Wert für Pi 4 wird im Spike gemessen. | Tier-L-Standardwelt in vertretbarer Zeit mit Ladebalken (Ziel ≤ 15 s, vorläufig). | M | M2 |
| ECO-14 | **Audio sparsam:** Stimmen-Limit je Tier (Tier L: 24), Dekodierung vorab oder Streaming mit kleinem Puffer, keine teuren Effekte auf Tier L. | Audio-Last im Profiler; Limit wird eingehalten. | S | M4 |
| ECO-15 | **Messbarkeit:** CPU-Zeit je System und Frame, Wake-ups/s, Leerlauf-Last, Speicher, GPU-Zeit je Pass im Overlay **und** in CI-Benchmarks; Budgets sind Tests, keine Wünsche ([QS-9](#qs-9)). | Budgetverletzung bricht den Benchmark-Lauf. | M | M2 |
| ECO-16 | **Eco-Modus** in den Einstellungen (30-FPS-Obergrenze, reduzierte Effekte, kleinerer Streaming-Radius); Standard-Preset passend zum erkannten Tier. | Umschalten zur Laufzeit ohne Neustart. | S | M4 |
| ECO-17 | **Kosten-Deklaration:** Jede neue Systemfunktion nennt im Doku-Kommentar Kosten (CPU/Speicher/GPU) und Skalierung (pro Entity, pro Chunk, O(n)). | Review-Checkliste; Doxygen-Check in CI. | S | M2 |
| ECO-18 | **Kompilierung:** `-O2`/`-O3`, LTO für Release, Strip von Symbolen im Shipping; ARM64-Baseline `armv8-a` ([RB-9](#41-technik)). | Binärgröße und Startzeit stehen im Benchmark-Bericht. | S | M10 |

---

## 7. Nicht-funktionale Anforderungen

Alle Zahlen sind **vorläufig**, bis die Messungen auf den Referenzgeräten ([TIER-6](#43-zielplattformen-und-hardware-tiers)) vorliegen; die Tiers selbst sind in [4.3](#43-zielplattformen-und-hardware-tiers) festgelegt ([E-7](#9-offene-entscheidungen)).

| ID | Anforderung | Messung |
| --- | --- | --- |
| NF-1 | **Frame-Budget je Tier** (Tier-Definition in [4.3](#43-zielplattformen-und-hardware-tiers)): **Tier M** 60 FPS (16,6 ms) in der Referenzszene (Stadt + Wald + Wetter, 100 NPCs), CPU-Anteile vorläufig Gameplay+KI ≤ 3 ms, Physik ≤ 2 ms, Animation ≤ 2 ms, Audio ≤ 0,5 ms, Rest Render-Seite. **Tier L** 30 FPS (33,3 ms) in einer abgespeckten Referenzszene (Dorf + Wald, 30 NPCs, Low-Preset), Anteile nach Pi-4-Spike. **Tier H** 60+ FPS mit allen Effekten. | DBG-2/DBG-4, automatisierter Benchmark je Tier. |
| NF-2 | **Frame-Stabilität:** kein Frame > 33 ms im Steady State; Streaming-Uploads budgetiert (`uploadBudgetMs`). 99-Perzentil dokumentiert. | Frame-Zeit-Log. |
| NF-3 | **Ladezeit:** Spielstart bis Menü ≤ 5 s; Welt „Standardgröße" ≤ 10 s bis spielbar (Generierung ≈ 0,75 s CPU in FuhGlGraphics gemessen, Rest Streaming). | Zeitmessung je Stufe. |
| NF-4 | **Speicher:** Laufzeit-Budget je Subsystem; keine Allokation pro Frame im Steady State (Gameplay, Physik, Audio, KI). | Allocation-Zähler in Debug-Builds. |
| NF-5 | **Determinismus:** Weltzustand und Simulation reproduzierbar (Seed, `worldHash`, `WorldSimulation::hash()`); Replay-Tests ([QS-4](#qs-4)). | Golden Hashes in CI. |
| NF-6 | **Portabilität:** Windows, Linux (x86-64 und ARM64), macOS; GL-3.3-Basis, 4.3-Features abgesichert; macOS bis GL 4.1; Tier L zusätzlich GL 3.1 / GLES 3.1 ([TIER-4](#43-zielplattformen-und-hardware-tiers)). | CI-Matrix inklusive ARM64. |
| NF-7 | **Skalierung:** Kern-Anzahl nutzen (Jobs); sinnvoll auf 2 Kernen (CI-Referenz), besser auf 8. | Benchmarks mit 2/4/8 Threads. |
| NF-8 | **Robustheit:** keine Ausnahmen als Kontrollfluss; Fehler als `bool` + Text; Eingabedateien (Spielstände, Pakete, Mods) werden validiert, nie blind vertraut (Größen, Indizes, Versionen). | Fuzz-Tests für Parser/Paketleser. |
| NF-9 | **Sicherheit:** Hardening-Flags aus FuhGlGraphics übernehmen; Skripte/Mods sandboxed ([GP-8](#67-gameplay-framework-und-scripting)); MCP-Server in Shipping standardmäßig aus. | Review + Test. |
| NF-10 | **Wartbarkeit:** Layering-Guard, Doc-Link-Check, Doxygen-Kommentare, ein Test pro Anforderung (mind. `unit`). | CI. |
| NF-11 | **Dokumentation:** je Modul eine Seite im Muster von FuhGlGraphics (*Warum, Wie, Beispiel, Grenzen, Quelle*), Tutorials (neues Projekt, erster Raum, Prefab, Play-Modus, Logikgraph, Action-RPG, Kollision, Audio, NPC, Speichern, Paketieren). | `docs/` + Link-Check. |
| NF-12 | **API-Stabilität:** vor 1.0 keine Garantie, aber Änderungen im CHANGELOG; ab 1.0 SemVer. | CHANGELOG. |
| NF-13 | **Barrierefreiheit (Spiel):** skalierbare Schrift, Rebinding, Untertitel, Farbfehlsichtigkeits-sichere Standardfarben im UI. | Checkliste. |
| NF-14 | **Leerlauf-Effizienz:** Menü, Pause und Hintergrund verbrauchen nahezu keine Ressourcen ([ECO-1](#616-ressourcenschonung)–[ECO-3](#616-ressourcenschonung)); Wake-ups/s und Idle-CPU sind Kennzahlen. | Benchmark „Idle" je Tier. |
| NF-15 | **Tier-Kompatibilität:** Jedes Release läuft auf den Referenzgeräten von Tier L und M ohne manuelle Eingriffe; Abweichungen stehen in den Release-Notes. | Release-Checkliste. |

---

## 8. Anforderungen an FuhGlGraphics (Upstream)

Dinge, die in **FuhGlGraphics** geändert/ergänzt werden sollten (statt sie in FuhGameEngine zu duplizieren).
Die ersten drei stehen dort teils schon in der Roadmap.

| ID | Bedarf | Begründung | Dringlichkeit |
| --- | --- | --- | --- |
| <a id="u-1"></a>U-1 | **JSON-Round-Trip für `WorldGenParams`** (steht in FuhGlGraphics-Roadmap Phase 3) | Spielstände und Welt-Definitionen ([SAV-5](#68-speichern-und-laden), [GP-3](#67-gameplay-framework-und-scripting)) | vor M2 |
| <a id="u-2"></a>U-2 | **Welt-Versionskonstante** neben dem Golden Hash (Roadmap Phase 3) | Spielstand erkennt „Generator hat sich geändert" ([SAV-2](#68-speichern-und-laden)) | vor M9 |
| <a id="u-3"></a>U-3 | **Serialisierung/Deserialisierung von `WorldSimulation`-Zustand** und Wetter-Zustand; Roadmap Phase 4 (ein Besitzer für `WorldSimulation` + `SimulationRuntime`) | Speichern/Laden ([SAV-4](#68-speichern-und-laden)); Simulation als Gameplay-Quelle ([GP-6](#67-gameplay-framework-und-scripting)) | vor M9 |
| <a id="u-4"></a>U-4 | **Animation:** Pose-Mischen (Gewichte, additive Clips, Knochenmasken) und mehr als ein aktiver Clip pro Player; Event-Marker an Clips | Voraussetzung für [ANI-1](#65-animation)–[ANI-4](#65-animation) | vor M7 |
| U-5 | **Abfrage-Schnittstellen der Welt für Gameplay:** `GeneratedWorld` bietet Höhe, aber für Gameplay zusätzlich: Oberflächentyp (Straße/Wasser/Fels/Gras), Neigung, Wasser-Tiefe, Footprint-Abfragen im Raum; ohne GL. | Terrain-Kollision, KI-Navigation, Audio-Oberflächen | vor M2 |
| <a id="u-6"></a>U-6 | **FuhGLCore:** Cursor-Capture/Relative Maus, Gamepad, Fensteroptionen (Vollbild/VSync) prüfen und ggf. ergänzen | [RT-10](#61-laufzeit-kern), [RT-11](#61-laufzeit-kern), [RT-12](#61-laufzeit-kern) | vor M1 |
| U-7 | **Chunk-Erweiterungspunkt im `WorldStreamer`:** Callback/Interface, damit ein Fremdmodul pro Chunk eigene Daten (Kollision, Navmesh) im Worker erzeugt und beim Attach/Detach aktiviert/deaktiviert wird. | [PHY-5](#63-kollision-und-physik), [AI-3](#66-ki-und-navigation) — ohne diesen Punkt müsste FuhGameEngine den Streamer duplizieren | vor M2 |
| U-8 | **Szenen-Handle-Stabilität:** `scene::Node` per stabiler ID/Handle ansprechbar, nicht nur per Zeiger/Name/Pfad; Benachrichtigung beim Löschen. | [SYS-3](#62-entities-und-komponenten) | vor M2 |
| U-9 | **Dokumentierte Frame-Hooks** im Renderer/Scene (vor `fillFrame`, nach Render) und ein API-Stabilitäts-Versprechen (Compatibility-Header, wie FuhGlGraphics es bereits für Änderungen vorsieht). | FuhGameEngine hängt an Schnittstellen, die sich ändern dürfen | laufend |
| U-10 | **Lizenzlage klären** ([LIC-1](#lic-1)). | Rechtssicherheit für Spiele | vor M0 |
| <a id="u-11"></a>U-11 | **Low-Tier-Renderpfad** in FuhGlGraphics: Vorwärts-Renderer, schmale Render-Ziel-Formate, GLSL-Untermenge für GL 3.1 und GLES 3.1, Effekt-Freigabe nach **Tier/Fähigkeit** statt nur nach GL-Version; kein Compute-/SSBO-Zwang. | [TIER-4](#43-zielplattformen-und-hardware-tiers), Pi 4 | vor M2 |
| <a id="u-12"></a>U-12 | **FuhGLCore:** ARM64-Linux bauen und testen; Kontext mit GL 3.1 **oder** OpenGL ES 3.1 anfordern können (EGL); Fenster/Eingabe auf Pi OS (X11 und Wayland). | Pi 4 startet überhaupt | vor M1 |
| U-13 | **Weltgenerierung skalierbar:** Parameter für Weltgröße, Auflösung und Dichte mit dokumentierten Kosten; Fortschritt je Stufe und Abbruch (`stopAfter` existiert, Abbruch während einer Stufe nicht belegt); Messung auf ARM. | [ECO-13](#616-ressourcenschonung), [GP-2](#67-gameplay-framework-und-scripting) | vor M2 |
| U-14 | **CPU-Pfade portabel:** Audit aller SIMD-/Intrinsics-Pfade (im Charakter-Morphing sind SSE2/AVX2/NEON vorhanden), skalarer Fallback mit identischem Ergebnis; Simulation und Weltgenerator mit `-ffp-contract=off` auch auf ARM bit-gleich zum x86-Golden-Hash prüfen. | [ECO-8](#616-ressourcenschonung), [RB-10](#41-technik) | vor M4 |
| U-15 | **Inaktive Bereiche schlafen lassen:** `WorldSimulation` und Streamer bieten Teilbereichs-Updates bzw. Aktivitäts-Callbacks (heute ein Gitter für die ganze Welt). | [ECO-6](#616-ressourcenschonung) | vor M6 |
| U-16 | **Prozedurale Dungeon-/Innenraum-Bausteine:** Raumgraph, Portale, modulare Geometrie, Seed + Version, authored Overrides, Bounds/Sockets/Oberflächen; ohne Gameplay-Abhängigkeit. FuhGlGraphics PA-1. | ED-10, GEN-R6, CON-1; später AI-1 | in M3 |
| U-17 | **Standalone Epochen-Objekte:** Antique, Medieval, Modern als Startprofile, modular erweiterbare Epochen/Stile; Möbel, Behälter, Architekturteile, Beleuchtung, Werkstatt/Umgebung; Materialien, Größen, Verschleiß, LODs, Pivot/Sockets. FuhGlGraphics PA-2. | ED-10, CON-2; unabhängig vom Seed einer Außenwelt | in M3 |
| U-18 | **Generator-/Asset-Katalog und gemeinsame Preview-/Command-Schnittstellen:** stabile IDs, validierte Parameter, Generatorversion, AssetDatabase-Cache, Roundtrip und Mesh-/Asset-Export. FuhGlGraphics PA-3/PA-4. | ED-8–ED-10, CON-2, CON-5; CPU-/GL-3.1-Pfad (GLSL 1.40), Pi 5 | in M3 |

Gemeinsamer Content-Plan: [FuhGlGraphics Roadmap](https://github.com/FuhMhanShu/FuhGlGraphics/blob/main/docs/project/roadmap.md).
Die Grafikbibliothek erzeugt Geometrie, Materialien, Raumverbindungen und semantische Daten;
FuhGameEngine materialisiert daraus Kollisions-/Nav-Daten, Prefabs und Gameplay-Entities,
definiert Loot, Gegner, Türen und Regeln. Kein Upstream-Modul hängt von FuhGameEngine ab.

Jeder Upstream-Punkt wird dort als eigenes Issue/PR geführt; FuhGameEngine pinnt eine FuhGlGraphics-Version
(Tag/Commit), bis der Punkt gemergt ist.

Der Weg zum Raspberry Pi (U-11 bis U-14) ist in [8.1](#81-portierungsplan-raspberry-pi) ausgearbeitet.

### 8.1 Portierungsplan Raspberry Pi

Ziel: FuhGlGraphics und FuhGLCore laufen auf dem Raspberry Pi 5 im Low-Preset ([TIER-4](#43-zielplattformen-und-hardware-tiers)).
Der Plan gehört in die Repos **FuhGLCore** und **FuhGlGraphics**; FuhGameEngine liefert nur die Anforderung und den Spike-Bericht.

**Historische Befunde im Code** (Stand: 2026-12-07; aktueller Pi-5-Nachweis siehe [Hardwarebericht](spikes/pi5.md))

| Befund | Fundstelle |
| --- | --- |
| Fenster fordert per Voreinstellung **GL 3.3 Core** an (`glMajor = 3`, `glMinor = 3`, `coreProfile`); Win32/GLX/EGL reichen die Werte durch | FuhGLCore `include/fuhgl/window.hpp`, `src/platform/window_*.cpp` |
| EGL-Pfad bindet **Desktop-GL** (`EGL_OPENGL_API`, `EGL_OPENGL_BIT`), nicht OpenGL ES | FuhGLCore `src/platform/window_egl.cpp` |
| Keinerlei ARM/aarch64-Bezug; CI nur `ubuntu-latest`, `windows-latest`, `macos-latest` (x86-64 bzw. Apple) | FuhGLCore `.github/workflows/build.yml`, Suche im Repo |
| **36 Shader `#version 330 core`** und 10 `#version 430 core` in FuhGlGraphics; 29 bzw. 1 in FuhGLCore | `shaders/`, `src/` |
| Compute/SSBO nur in Partikeln (`emit`, `integrate`), Charakter (`morph`, `pose_driver`, `skin.vert`) und `gbuffer_skin.vert` | FuhGlGraphics `shaders/` |
| GL-4.3-Schalter mit **CPU-Rückfall** existieren bereits (Partikel, GPU-Skinning, Instanz-Culling) | `particle_system.cpp:97`, `gpu_skinner.cpp:18`, FuhGLCore `culling.cpp:70` |
| **RGBA16F** als Render-Ziel an rund 30 Stellen im Deferred-Renderer, dazu RGBA32F, Light-Probes und Sim-Felder | `deferred_renderer.cpp`, `light_probes.cpp`, `sim_fields.cpp` |
| GPU-Profiler nutzt Timer-Queries (`glQueryCounter`, `GL_TIMESTAMP`) | `gpu_profiler.cpp` |
| Effekt-Freigabe ist eine reine Funktion `effectSupported(Effect, glMajor, glMinor)` | `render/effects.hpp` |
| FuhGLCore hat bereits einen **`ForwardRenderer`** (RGBA8 + Tiefe, Schattenkarte, Nebel, optional IBL-Umgebungslicht) | FuhGLCore `include/fuhgl/render/forward_renderer.hpp` |
| Baseline ist dokumentiert als „OpenGL 3.3 core" | FuhGLCore `docs/REQUIREMENTS.md` Abschnitt 5 |

**Schritte** (Aufwand ist eine **Schätzung ohne Messung**: S = Tage, M = ein bis zwei Wochen, L = mehrere Wochen)

| ID | Schritt | Inhalt | Aufwand | MS | Abnahme |
| --- | --- | --- | --- | --- | --- |
| PI-1 | **Spike** (Pi 5 erledigt: `docs/spikes/pi5.md`; Pi 4 optional, sehr niedrige Priorität: `docs/spikes/pi4.md`) | Auf Pi OS (64 Bit) bauen; `unit`-Tests und Headless-Weltgenerierung laufen lassen, Zeit messen; `queryDeviceInfo().report()` ausgeben (Renderer, GL-/GLSL-Version, Extensions); prüfen: GL-3.1-Kontext, **RGBA16F-Render-Ziel vollständig?**, Instanced Arrays, Sampler-Objekte, Timer-Queries, ETC2/ASTC/BC, `ForwardRenderer`-Beispiele (`triangle`, `showcase`, `shadows`). Zum Testen darf ein Mesa-Versions-Override eingesetzt werden (nur Diagnose, nie Zielzustand; Wirkung auf V3D **ungeprüft**). | S | M0 | Bericht mit Messwerten und Empfehlung für [E-11](#e-11) |
| PI-2 | **Plattform/Kontext** (FuhGLCore) | ARM64-Build ohne `-march=native` und ARM64-CI; Fensterklasse mit **Versions-Rückfallkette** (3.3 Core → 3.1); Wayland und X11 auf Pi OS testen; Fähigkeits-Flags in `queryDeviceInfo()` ergänzen (Float-Render-Ziele, Instanced Arrays, Timer-Query, Kompressionsformate). GLES (`EGL_OPENGL_ES_API`) **nur**, wenn der Spike es verlangt. | S–M | M1 | `triangle` und `showcase` laufen auf dem Pi 5 |
| PI-3 | **Shader-Dialekt** (FuhGLCore + FuhGlGraphics) | Shader-Bibliothek erzeugt aus einer Quelle Varianten **GLSL 3.30 / 1.40 (bzw. 3.10 es)**: Präambel mit Makros für `layout(location)` (3.1: Attribut-/Fragment-Ausgabe-Bindungen vor dem Linken setzen), Präzisionsangaben für ES, Versions-Zeile. Compute-Shader (`430`) bleiben auf Tier L aus. **CI-Test:** alle Shader-Varianten kompilieren headless (llvmpipe), ohne Pi. | M | M2 | Alle Low-Tier-Shader kompilieren in der 1.40-Variante in CI |
| PI-4 | **Low-Tier-Renderer** (FuhGlGraphics, baut auf FuhGLCore `ForwardRenderer`) | Schmale Schnittstelle (z. B. `IFrameRenderer`), die `DeferredRenderer` und neuen `LowRenderer` bedient; **dieselben `FrameData`**, damit Szene, Streaming, Wetter, Editor und MCP unverändert bleiben. Passes: eine Schattenkaskade (nur Sonne), Himmel, Gelände + Instanzen + Häuser (CPU-Culling, vorhanden), einfaches Wasser (Farbe, Fresnel, Flowmap-Normalen, **ohne** Reflexion/Refraktion), Partikel (CPU-Pfad), Nebel, Tonemap + FXAA. Ziele **RGBA8** (schmale Float-Formate nur, wenn der Spike sie bestätigt); wenige, feste Lichter statt Cluster; keine SSAO/SSR/GI/Volumetrics/TAA/Decals. `effectSupported(...)` wird um **Tier/Fähigkeiten** statt nur GL-Version erweitert. Timer-Queries im Profiler optional. | L | M2 | Referenzszene ≥ 30 FPS auf dem Pi 5 ([TIER-4](#43-zielplattformen-und-hardware-tiers)); Gameplay-Hash unverändert ([TIER-3](#43-zielplattformen-und-hardware-tiers)) |
| PI-5 | **Inhalt skalieren** | Parameter für Weltgröße, Auflösung, Dichte, Streaming-Radius, LOD-Distanzen, Texturgrößen je Tier ([ECO-13](#616-ressourcenschonung), [U-13](#8-anforderungen-an-fuhglgraphics-upstream)); Texturformate je Gerät ([TIER-8](#43-zielplattformen-und-hardware-tiers)); `uploadBudgetMs` und Chunk-Größe für den Pi abstimmen. | S–M | M2 | Standardwelt in vertretbarer Zeit, Streaming ohne Ruckler |
| PI-6 | **CI und Benchmarks** | ARM64-Runner (gehostet und eigener Pi 5; Pi 4 optional): Build, `unit`-Tests, Golden-Hash `worldHash` und Simulation **gleich zu x86**, Frame-Zeit der Referenzszene, Idle-Last ([QS-9](#qs-9), [QS-10](#qs-9)). | S | M0–M2 | Hashes stimmen auf x86 und ARM überein |
| PI-7 | *Optional, später:* **GLES-3.1-Backend** und **Compute auf ES 3.1** | Nur falls Desktop-GL 3.1 auf dem Pi unzuverlässig ist: `EGL_OPENGL_ES_API`, `#version 310 es`, Funktionstabellen für GLES. Danach die Compute-Pfade (Partikel, Skinning, Culling) auf `310 es` portieren, **wenn** Messungen einen Vorteil gegenüber den CPU-Pfaden zeigen. | L | nach M2 | Entscheidung per ADR |

**Entscheidungsregel nach dem Spike:** Reicht ein GL-3.1-Kontext mit den benötigten Extensions und läuft der `ForwardRenderer` stabil,
dann **PI-2 bis PI-6 auf Desktop-GL 3.1** (Pfad (a) aus [E-11](#e-11)). Sonst zuerst PI-7 vorziehen (Pfad (b)).

**Ungeprüfte Annahmen** (der Spike muss sie bestätigen oder widerlegen)

| Annahme | Folge, wenn falsch |
| --- | --- |
| Mesa V3D stellt GL 3.1 plus die nötigen Extensions (Instanced Arrays, Sampler-Objekte, Timer-Queries) zur Verfügung | Mehr Arbeit in PI-2/PI-3 oder früher Wechsel auf GLES (PI-7) |
| RGBA16F bzw. R11G11B10F sind als Render-Ziel nutzbar | Low-Renderer bleibt strikt bei RGBA8; Himmel/Tonemapping brauchen angepasste Kurven |
| VideoCore ist ein kachelbasierter Renderer, daher sind Render-Ziel-Wechsel und Lesen/Schreiben der Tiefe zwischen Passes teuer | Passes zusammenlegen, Blits vermeiden (Blit im Deferred-Renderer entfällt im Low-Pfad) |
| Weltgenerierung braucht auf dem Pi 4 ein Mehrfaches der ca. 0,75 s (2 Kerne, x86) | Weltgröße je Tier ([PI-5](#81-portierungsplan-raspberry-pi)) und Ladebalken ([GP-2](#67-gameplay-framework-und-scripting)) |
| CPU-SIMD außerhalb des Charakter-Morphings ist portabel | Audit und skalare Pfade ([U-14](#8-anforderungen-an-fuhglgraphics-upstream)) |
| Determinismus (`-ffp-contract=off`) hält auf ARM | Abweichende Hashes; Ursache suchen ([R-14](#11-risiken)) |

---

## 9. Offene Entscheidungen

Jede Entscheidung wird als kurzer **ADR** (`docs/adr/NNNN-titel.md`: Kontext, Optionen, Entscheidung, Folgen) festgehalten.

| ID | Frage | Optionen | Empfehlung (vorläufig) |
| --- | --- | --- | --- |
| E-1 | Gameplay-Daten: ECS oder Komponenten am `scene::Node`? | (a) Sparse-Set-ECS + `SceneBinding`; (b) Komponenten direkt am Node erweitern; (c) beides gemischt | **(a)**: Gameplay-Daten dicht und massentauglich, Node bleibt einziger Hierarchiebaum. (b) würde Render-Komponenten mit Spielzuständen mischen und viele Objekte teuer machen. |
| E-2 | Physik: eigene oder Bibliothek? | (a) eigene Kollision + Charakter-Controller, Rigid Bodies später; (b) sofort Jolt/Bullet hinter Schnittstelle; (c) nur eigene, nie Rigid Bodies | **(a)**: passt zur Zero-Dependency-Linie; Kollision/Controller sind für Weltspiele zentral und eng an Streaming/Terrain gebunden. Rigid Bodies über Adapter: [ADR 006](adr/006-physics-backend.md) legt Bullet als Standard-Backend der neuen Schnittstelle fest; bestehende Runtime migriert nach Abnahme. |
| E-3 | Audio-Backend | (a) eigene Plattform-Backends; (b) miniaudio (einzelne Header-Datei, Public Domain/MIT-0); (c) OpenAL Soft | **(b)**: spart Plattformarbeit, minimal, hinter `audio::Device` austauschbar. |
| E-4 | Gameplay-Sprache | (a) nur C++ (optional Hot-Reload als DLL); (b) + Lua; (c) + andere Sprache | **C++ zuerst; typisierte visuelle Logik ab M5 verpflichtendes Werkzeug.** Lua bleibt optionale Brücke per ADR, falls Mods/Iteration es verlangen. |
| E-5 | Takt von Gameplay und Welt-Simulation | (a) getrennt (Welt 0,5 s, Gameplay z. B. 60 Hz); (b) gemeinsam | **(a)**. |
| E-6 | KI-Entscheidungsmodell | Behavior Tree / Utility AI / Zustandsmaschine | **Behavior Tree** + einfache Zustandsmaschinen für Animation; Utility später. |
| E-7 | Referenzhardware und Zielgröße | Vorgabe: ca. 6 Jahre alte PCs (Tier M) und Raspberry Pi 5 (Tier L; Pi 4 optional) | **Entschieden in Grundzügen** ([4.3](#43-zielplattformen-und-hardware-tiers)); konkrete Referenzgeräte, größte Welt und max. NPCs je Tier noch festzulegen ([TIER-6](#43-zielplattformen-und-hardware-tiers)). |
| E-8 | Genre des Vertical Slice | Action-RPG, Shooter, Adventure, Aufbau-Strategie (Vorgabe: alle vier unterstützen) | **Zwei komplementäre Referenzen:** Third-Person-Seed-Welt als Techniktest (M2), eigenständiges isometrisches Dungeon-Action-RPG als Editor-/Gameplay-Abnahme (M8/M10); weitere Genres über Mini-Demos ([GEN-D](#615-genre-bausteine)). |
| E-9 | Lizenz | siehe [LIC-1](#lic-1) | Entschieden in [ADR 007](adr/007-lizenz-polyform.md). |
| E-10 | Plattform-Reihenfolge | Windows/Linux zuerst, macOS nachziehen? | Alle drei plus Linux-ARM64 in CI von Anfang an (wie FuhGlGraphics), Gamepad zuerst auf einer. |
| <a id="e-11"></a>E-11 | **Weg zum Raspberry Pi 4** (sehr niedrige Priorität, eventuell gestrichen) | (a) Low-Tier-Vorwärtsrenderer auf GL 3.1/GLES 3.1 in FuhGlGraphics; (b) GLES-3.1-Backend in FuhGLCore plus Low-Tier-Renderer; (c) Vulkan (verletzt Nicht-Ziel); (d) nur Software-Rendering/GL-Versions-Überschreibung als Notlösung | Pi 5 bestätigt Desktop-GL 3.1 und Forward-Rendering und ist die Referenz. Der Pi-4-Spike ist optional. Danach **(a)**, wenn Desktop-GL 3.1 genügt, sonst **(b)**. (d) nur zum Testen, nicht als Zielzustand. |
| E-12 | Schnitt der Genre-Module | ein „Gameplay-Toolkit" oder je Genre ein Modul | Je Genre ein Modul, gemeinsame Bausteine in `gameplay` ([GEN-1](#615-genre-bausteine), [GEN-2](#615-genre-bausteine)). |
| E-13 | Editor- und Runtime-Grenze | eigener Szenengraph, Fork oder Erweiterung des vorhandenen Editors | **Erweiterung**, getrennte Play-Sitzung und unabhängiger Player; siehe [ADR 004](adr/004-editor-first.md). |

---

## 10. Meilensteine

Die verbindliche Lieferreihenfolge und Abnahme stehen in der [Roadmap](roadmap.md).
Jeder Meilenstein liefert lauffähige Beispiele, grüne CI, dokumentierte Grenzen und ab M3
eine passende Editor- oder Datenoberfläche. M0/M1 sind vorhandene Grundlagen, keine pauschal vollständig
abgenommenen Meilensteine; M2 läuft. Der Pi 4 hat sehr niedrige Priorität und ist kein Abnahmepunkt;
er wird eventuell gestrichen.

| MS | Schwerpunkt | Abnahme (Kurzfassung) |
| --- | --- | --- |
| M0 | Gerüst und Plattform | Installierbares CMake-Paket und plattformübergreifende CI |
| M1 | Laufzeit | Fenster/Headless, Fixed Step, Eingabe, Konfiguration, RNG |
| M2 | Welt, Charaktere, Kollision | Begehbare Seed-Welt und statischer Referenzparcours, Pi-5-Smoke (Pi 4 optional) |
| M3 | FuhGameEditor und Content | Neues Projekt, Level/Prefab, Asset-Import, Generator/Overrides, isoliertes Play, Undo/Redo |
| M4 | Physik, Eingabe, Kameras, Audio | Dynamische Objekte, Iso-/Ego-/Third-Person-Rigs, Interaktionen und Audio-Grundlage |
| M5 | Scripting und Logikeditor | Native API und typisierte visuelle Tür-/Timer-Logik mit Headless-Ausführung |
| M6 | KI und Navigation | Klick-Bewegung, NPCs und Navigation in authored/prozeduralen Levels |
| M7 | Fach-Editoren | UI, Animation, Effekte und Audio-Assets erstellen, testen und wiederverwenden |
| M8 | Modulare Gameplay-Systeme | Eigenständiges isometrisches Action-RPG mit Beute, Fähigkeiten, Gegnern und HUD; Genre-Bausteine |
| M9 | Persistenz und optionales Netzwerk | Spielstände, Migrationen, optionale Koop-/Netzwerkadapter und Replays |
| M10 | Projektvorlagen, Export, Release | Eigenständige Spiele ohne Editor aus mehreren Genres bauen und auf Zielplattformen testen |

**Zwei Referenzprojekte, keine Einschränkung des Kerns:** Die offene Seed-Welt bleibt ein
Streaming-/Physik-/Hardwaretest. Ein eigenständiges isometrisches Dungeon-Action-RPG mit eigenen
Inhalten dient der Abnahme des Editor-Workflows. Beide nutzen dieselben Level-/Prefab-/Entity-APIs;
ein Shooter, Adventure und Aufbau-Strategiespiel prüfen den modularen Zuschnitt zusätzlich.
Ausführliche Kriterien und Abhängigkeiten siehe [Referenzprojekte](reference-projects.md).

---

## 11. Risiken

| # | Risiko | Wirkung | Gegenmaßnahme |
| --- | --- | --- | --- |
| R-1 | **Lizenzhinweise bei Weitergabe** | Spiele-Autoren sind sich der Bedingungen nicht bewusst | [LICENSE](../LICENSE) und [Drittlizenzen](../THIRD_PARTY.md) mitliefern |
| R-2 | **Streaming ↔ Kollision/KI** (Chunk lädt noch, Figur fällt durch Welt) | Spielbarkeit | [PHY-5](#63-kollision-und-physik), Heightfield-Rückfall, Figur wartet auf Chunk; [U-7](#8-anforderungen-an-fuhglgraphics-upstream) |
| R-3 | **Zweiter Szenengraph durch die Hintertür** | Doppelte Wahrheit, Synchronisationsfehler | P3, [SYS-3](#62-entities-und-komponenten) einseitiger Fluss, Review-Regel |
| R-4 | **Umfang** (Physik, Audio, Animation, KI sind jeweils große Gebiete) | Nichts wird fertig | Meilensteine mit Exit-Kriterien; „eigene Minimal-Lösung zuerst"; Nicht-Ziele |
| R-5 | **macOS ≤ GL 4.1** | Compute-Features (GPU-Skinning, Partikel, Culling) fehlen | Fallbacks (existieren zum Teil), Qualitätsstufen, CI auf macOS |
| R-6 | **Upstream-Änderungen in FuhGlGraphics** brechen FuhGameEngine | Dauer-Reparatur | Version pinnen, [U-9](#8-anforderungen-an-fuhglgraphics-upstream), kleine Adapter-Schicht |
| R-7 | **Determinismus** durch Threads/Fließkomma gefährdet | Spielstand/Replay inkonsistent | feste Reihenfolgen, `-ffp-contract=off`, `dmath`, Hash-Tests in CI |
| R-8 | **Zyklen im FuhGlGraphics-Layering** (elf Module bilden eine starke Zusammenhangskomponente laut dessen Architektur-Doku) | Hängt FuhGameEngine an einen großen Knoten | Nur an öffentliche Header binden, Guard in FuhGameEngine, Roadmap Phase 2 beobachten |
| R-9 | **Gamepad/Cursor-Capture** fehlen in FuhGLCore (laut README nicht dokumentiert) | Eingabe-Meilenstein verzögert | [U-6](#8-anforderungen-an-fuhglgraphics-upstream) früh klären |
| R-10 | **Bus-Faktor 1** | Fortschritt hängt an einer Person | Gute Doku, ADRs, Tests, Automatisierung (MCP/CI) |
| <a id="r-11"></a>R-11 | **Pi 4 bietet nur GLES 3.1 bzw. nicht-konformes GL 3.1**, der vollständige Low-Tier-Pfad und Pi 4 sind noch nicht abgenommen | Die ARM-Zielplattform läuft nicht, oder nur mit großem Umbau am Renderer | **Pi-5-Befund vorhanden; Pi 4 nur optional** ([E-11](#e-11)); Low-Tier-Renderpfad ([U-11](#u-11)); Tier-L-Gameplay unabhängig von Optik halten (P10) |
| R-12 | **Zielbreite** (vier Genres + alte Hardware + ARM) lässt den Umfang explodieren | Nichts wird fertig | Genre-neutraler Kern, zwei kleine komplementäre Referenzen, Genre-Module opt-in, Mini-Demos statt vollständiger Spiele, Tier-Matrix ([TIER-2](#43-zielplattformen-und-hardware-tiers)) |
| R-13 | **Leistungsannahmen für Tier L (Pi 5) sind unvollständig gemessen** (Frame-Zeit, Weltgenerierung, Speicherbandbreite) | Budgets in diesem Dokument sind zu optimistisch | Zahlen bis zum Spike als vorläufig kennzeichnen; ARM-Benchmarks in CI ([QS-9](#qs-9)) |
| R-14 | **Determinismus über x86 und ARM** (FMA, Compiler, SIMD-Pfade) | Gleicher Seed, anderer Hash | `-ffp-contract=off` überall, `dmath`, Golden-Hash-Test auf ARM ([U-14](#8-anforderungen-an-fuhglgraphics-upstream)) |
| R-15 | **Verschleiß von microSD/SSD** durch häufiges Schreiben | Defekte Datenträger beim Nutzer | [ECO-12](#616-ressourcenschonung), Schreibmengen messen |
| R-16 | **Editor wird zu spät oder zu groß** | Systeme nur per C++ nutzbar oder kein nutzbares Werkzeug | M3 mit kleinem Projekt-zu-Play-Workflow; Fach-Editoren iterativ, gemeinsame Runtime-Daten, bestehende UI/Commands wiederverwenden. |
| R-17 | **Logikgraphen oder Prefabs führen zu unklaren Formaten** | nicht reproduzierbare Projekte und verlorene Änderungen | versionierte Schemata, Validierung, isoliertes Play, deterministische Graph-Laufzeit, Roundtrip-Tests. |

---

## 12. Anhang

### 12.1 Qualitätssicherung

| ID | Anforderung |
| --- | --- |
| <a id="qs-1"></a>QS-1 | **Layering-Guard** (Python wie `check_layering.py`) mit Baseline, in CI; neue Modul-Kante bricht den Build. |
| QS-2 | **Testlabels** wie bei FuhGlGraphics: `unit` (ohne GL, ohne Fenster), `gl_context` (Headless GL), `replay` (deterministische Läufe), `bench` (Benchmarks, nicht blockierend). |
| QS-3 | **Jede Anforderung mit Akzeptanzkriterium** hat mindestens einen Test oder ein dokumentiertes manuelles Prüfverfahren; die Rückverfolgbarkeit (Anforderung → Test) wird in `docs/traceability.md` gepflegt. |
| <a id="qs-4"></a>QS-4 | **Replay-Tests:** Eingabe-Aufzeichnung (+ Seed, Welt-Definition) wird wiedergegeben; am Ende stimmen `worldHash`, `WorldSimulation::hash()` und ein Entity-Zustands-Hash mit dem erwarteten Wert überein. Golden Hashes liegen im Repo. |
| QS-5 | **Sanitizer-Läufe** (ASan/UBSan, TSan für Jobs) auf Linux in CI. |
| QS-6 | **Fuzzing** der Datei-Parser (Spielstand, Paket, Prefab, Konfig). |
| QS-7 | **Screenshot-Regression** (vorhandene Vorgehensweise in FuhGlGraphics) für Referenzszenen, Toleranz definiert. |
| QS-8 | **Doc-Link-Check** und Beispiele werden in CI gebaut (kein toter Beispielcode). |
| <a id="qs-9"></a>QS-9 | **ARM64 und Benchmarks in CI:** Build und `unit`-Tests auf einem Linux-ARM64-Runner (gehostet oder eigener Pi), Benchmark-Läufe (Frame-Zeit, Idle-Last, Speicher, Weltgenerierung) mit Schwellwerten je Tier; Regressionen schlagen fehl. Gehostete Linux-ARM64-CI vorhanden; echte GPU-Messungen auf dem Pi-5-Runner separat. |
| QS-10 | **Determinismus über Architekturen:** Golden-Hash-Tests (`worldHash`, Simulation, Replay) laufen auf x86-64 **und** ARM64 und müssen übereinstimmen. |

### 12.2 Geplante Verzeichnisstruktur (nicht Ist-Bestand)

```
FuhGameEngine/
├─ CMakeLists.txt             CMakePresets.json
├─ LICENSE                    THIRD_PARTY.md        CHANGELOG.md        CLAUDE.md
├─ include/fuhgame/{core,platform,entity,physics,audio,animation,ai,gameplay,genre,ui,content,scripting,tools}/
├─ src/{core,platform,entity,physics,audio,animation,ai,gameplay,genre,ui,content,scripting,tools}/
├─ editor/                    fuhgame_editor (nutzt FuhGlGraphics editor/ + ui/)
├─ player/                    fuhgame_player
├─ examples/                  hello_world, walk_world, genre_* (geplant)
├─ tests/                     unit/ gl_context/ replay/ bench/
├─ tools/                     check_layering.py  check_doc_links.py  cook/
├─ docs/                      requirements.md  roadmap.md  adr/  concepts/  reference-projects.md  traceability.md
└─ .github/workflows/ci.yml
```

`CLAUDE.md` für dieses Repo übernimmt die Arbeitsregeln von FuhGlGraphics (C++17, nichts neu bauen, was
existiert, Stand gegen den Code abgleichen) und ergänzt: Gameplay-Daten nie in `scene::`-Komponenten, Weltzustand nur
deterministisch.

### 12.3 Glossar

| Begriff | Bedeutung |
| --- | --- |
| ADR | Architecture Decision Record, kurze Entscheidungsnotiz |
| CVar | Konsolenvariable (Einstellung zur Laufzeit) |
| ECS | Entity-Component-System |
| Fixed Step | Feste Zeitschritt-Länge für reproduzierbare Logik |
| Chunk | Weltausschnitt, den `WorldStreamer` lädt/entlädt |
| `worldHash` | Fingerabdruck einer generierten Welt, je Stufe |
| Navmesh | Begehbarkeitsnetz für Pfadsuche |
| CCD | Continuous Collision Detection (verhindert Durchtunneln) |
| Cook | Assets für die Auslieferung verarbeiten/packen |
| MCP | Model Context Protocol (KI-Steuerung der Engine) |
| Prefab | Wiederverwendbare Entity-/Szenenvorlage mit Komponenten, Varianten und Overrides |
| Authoring | Erstellen und Bearbeiten von Spielinhalten im Editor vor der Laufzeit |
| Logikgraph | Typisierte Ereignis-/Aktionsstruktur, unabhängig vom Editor ausführbar |
| Vertical Slice | Kleinste vollständige, spielbare Fassung aller Kernsysteme |

### 12.4 Quellen (FuhGlGraphics)

`README.md`, `CLAUDE.md`, `LICENSE`, `CMakeLists.txt`, `docs/concepts/engine-overview.md`,
`docs/concepts/architecture.md`, `docs/concepts/scene-system.md`, `docs/concepts/animation.md`,
`docs/concepts/assets.md`, `docs/concepts/simulation.md`, `docs/concepts/editor.md`,
`docs/world/characters.md`, `docs/world/streaming.md`, `docs/project/requirements.md`,
`docs/project/roadmap.md`, `include/fuhglgraphics/scene/*`, `procedural/spawn.hpp`, `ui/window_input.hpp`;
FuhGLCore-README (Fenster-Backends, GL-Versionen).
Raspberry Pi 4/5 und Mesa V3D: <https://docs.mesa3d.org/drivers/v3d.html> (konformer GLES-3.1-Treiber),
<https://blogs.igalia.com/itoral/2020/01/17/raspberry-pi-4-v3d-driver-gets-opengl-es-3-1-conformance/>,
XDC 2023 „Ongoing challenges in the Raspberry Pi driver stack" (Desktop-GL 3.1 nicht konform).
