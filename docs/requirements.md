# FuhGameEngine – Anforderungen

Status: **Entwurf v0.1** (2026-12-07) – zur Abstimmung mit dem Maintainer.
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
Meilenstein (M0–M6, siehe [Abschnitt 10](#10-meilensteine)).

---

## 1. Zweck und Leitprinzipien

**Zweck.** FuhGameEngine macht aus FuhGlGraphics (Rendering, prozedurale Welt, Simulation, Editor, MCP) eine
Engine, mit der man ein **Spiel** baut: Eingabe, Spielschleife, Entities, Kollision/Physik, Audio, Animation,
KI, Speichern/Laden, Paketierung. FuhGlGraphics bleibt die Grafik- und Weltschicht; FuhGameEngine liegt
**darüber**.

**Identität (aus FuhGlGraphics übernommen):** *„A seed becomes a living world."* Das ist der Unterschied zu
Standard-Engines und bestimmt die Prioritäten: Die Engine muss mit **generierten, gestreamten, simulierten**
Welten umgehen können, nicht nur mit handgebauten Levels.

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

**Nicht-Ziele**

- Kein zweites Rendering-Backend (Vulkan, DirectX, Metal). FuhGlGraphics schließt das aus; OpenGL ≥ 3.3 bleibt Basis.
- Kein eigener Szenengraph, kein eigenes Mathe-/Fenster-/GL-Layer (kommt aus FuhGlGraphics/FuhGLCore).
- Kein Konsolen-Support (Switch/PlayStation/Xbox) im ersten Wurf.
- Kein generischer Universal-Editor („IDE"); der Editor bleibt minimal wie in FuhGlGraphics.
- Kein Mehrspieler im ersten Wurf ([NET-1](#614-netzwerk-optional)).
- Kein visuelles Scripting (Blueprints o. Ä.).

---

## 2. Ausgangslage: Was FuhGlGraphics schon kann

Bestandsaufnahme, damit niemand etwas doppelt baut. Pfade beziehen sich auf FuhGlGraphics.

| Bereich | Vorhanden | Wo |
| --- | --- | --- |
| **Rendering** | Deferred-PBR-Renderer, Render Graph (~25 Passes, pro Pass CPU/GPU-Zeit und VRAM), 34 Effekte: IBL, kaskadierte und Punkt-Schatten, SSAO/HBAO, SSR, Screen-Space-GI, TAA + Upscaling, Volumetrics, Wasser, Feuer, Glas, Partikel, Decals, Post | `include/fuhglgraphics/render/`, `docs/rendering/` |
| **GPU-getriebene Instanzen** | Culling + LOD + Indirect Draw für Vegetation/Props/Häuser (GL ≥ 4.3 Compute; GL 3.3: CPU-Fallback) | `render/instance_batch.hpp` |
| **Szene** | `scene::Scene`, `Node` (TRS, Hierarchie, Komponenten), Komponenten für Mesh, Licht, Kamera, Partikel, Animation, Probes, Decals, Wasser, Feuer, Glas, Wetter, Terrain; flache `RuntimeView` (Pre-Order) | `scene/` |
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
| **Plattform (via FuhGLCore)** | Windows (Win32/WGL), Linux (X11/GLX, EGL/Wayland/headless), macOS (Cocoa); GL 3.3 Core Basis, macOS bis GL 4.1 | FuhGLCore |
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
| Play-Modus im Editor, Entity-Inspector | Editor bearbeitet nur die Szene | [6.11](#611-editor-und-mcp) |
| Debug-Werkzeuge (Konsole/CVars, Debug-Draw, CPU-Profiler) | Debug-HUD, GPU-Profiler | [6.12](#612-debug--und-profiling-werkzeuge) |
| Release-Build, Installer, Crash-Handling | nur Bibliotheks-Install | [6.13](#613-build-paketierung-distribution) |
| Job-System / Task-Parallelität | nur Worker-Threads im Streamer | [6.1](#61-laufzeit-kern) |

---

## 4. Rahmenbedingungen

### 4.1 Technik

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| RB-1 | **C++17**, nicht höher (wie FuhGlGraphics). | M | M0 |
| RB-2 | CMake ≥ 3.20. Einbindung von FuhGlGraphics in dieser Reihenfolge (analog zu dessen FuhGLCore-Auflösung): `-DFUHGAME_FUHGLGRAPHICS_DIR=<pfad>` → `find_package(FuhGlGraphics)` → `FetchContent` von GitHub (Tag/Commit pinnbar). | M | M0 |
| RB-3 | Ziel `FuhGameEngine::fuhgameengine` (+ Ziele je Modul, siehe [5.2](#52-module)); Installation mit `find_package(FuhGameEngine)`. | M | M0 |
| RB-4 | Plattformen: Windows, Linux, macOS (wie CI von FuhGlGraphics). Auf macOS **kein** GL ≥ 4.3 (Compute): Features mit GL-4.3-Pflicht brauchen einen Fallback oder werden dort sauber deaktiviert. | M | M1 |
| RB-5 | Headless-Betrieb (EGL surfaceless, Mesa llvmpipe) für CI, Screenshots und Replay-Tests. | M | M1 |
| RB-6 | Keine Drittanbieter-Bibliotheken ohne ADR (Architecture Decision Record, [Abschnitt 9](#9-offene-entscheidungen)). Wenn doch: nur hinter einer eigenen Schnittstelle, per CMake-Option abschaltbar, mit Lizenzprüfung. | M | M0 |
| RB-7 | Compiler-Warnungen wie bei FuhGlGraphics (`-Wall -Wextra -Wpedantic`), Hardening-Flags übernehmen, `-ffp-contract=off` für alles, was den Weltzustand berührt. | M | M0 |
| RB-8 | Qt-frei. | M | M0 |

### 4.2 Lizenz (Klärung nötig – siehe [LIC-1](#lic-1))

FuhGameEngine steht unter **MIT**. FuhGlGraphics steht unter einer **Source-Available-Lizenz**
(„FuhGlGraphics Source-Available License v1.0"): kostenlos für Hobby, Lernen, Forschung und
nicht-kommerzielle Projekte; **kommerzielle Nutzung braucht vorab eine Vereinbarung**; öffentliche Produkte
müssen „Powered by FuhGlGraphics by FuhMhanShu" mit Link nennen. Als „Product" zählt ausdrücklich auch ein
*Framework oder eine Engine*, die FuhGlGraphics einbindet.

Folge: Die MIT-Lizenz von FuhGameEngine kann die Bedingungen von FuhGlGraphics nicht aufheben. Ein Spiel, das
FuhGameEngine nutzt, nutzt damit auch FuhGlGraphics und unterliegt dessen Bedingungen.

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| <a id="lic-1"></a>LIC-1 | Der Maintainer entscheidet die Lizenzlage und dokumentiert sie in `LICENSE`/`README`: (a) FuhGameEngine übernimmt dieselben Bedingungen wie FuhGlGraphics, (b) FuhGameEngine bleibt MIT und weist deutlich auf die abhängige Lizenz hin, (c) beides wird neu geordnet. Bis dahin steht im README ein Hinweis. (Das ist keine Rechtsberatung.) | M | M0 |
| LIC-2 | Attribution „Powered by FuhGlGraphics by FuhMhanShu" ist im Player automatisch im Abspann/Info-Bildschirm-Template vorgesehen und abschaltbar nur nach schriftlicher Vereinbarung. | S | M5 |
| LIC-3 | Jede neue Drittanbieter-Abhängigkeit hat eine eingetragene Lizenz (`THIRD_PARTY.md`), kompatibel mit LIC-1. | M | M0 |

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
   ├─ ui          Spiel-HUD-Bausteine, Menüs (setzt auf fuhglgraphics/ui)
   ├─ content     Pakete, Prefabs, Levels, Hot Reload (setzt auf AssetDatabase)
   ├─ tools       Konsole/CVars, Debug-Draw, CPU-Profiler, Replay
   └─ editor      Play-Modus, Entity-Inspector (setzt auf tools/editor + EditorDocument)
   ▼
Spiel (eigenes Repo/Ziel)
```

**Regeln**

- Abhängigkeiten zeigen nur nach unten. Ein Layering-Guard wie `tools/check_layering.py` mit Baseline gehört
  von Anfang an dazu ([QS-1](#qs-1)).
- Reine Logik ist GL-frei und ohne Fenster testbar (so wie `weather`, `world/simulation`, `procedural`).
- GL-Aufrufe nur auf dem GL-Thread. Alles andere darf in Jobs laufen.
- Subsysteme sind einzeln nutzbar. Wer nur Kollision will, linkt nur `fuhgame::physics`.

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
| `ui` | `fuhgame::ui` | core, platform, FuhGlGraphics `ui` |
| `content` | `fuhgame::content` | core, FuhGlGraphics `assets`, `io` |
| `tools` | `fuhgame::tools` | core, ui |
| `editor` | `fuhgame::editor` (ausführbar) | alle, FuhGlGraphics `editor`, `mcp` |
| Umbrella | `fuhgame::engine` | alle Laufzeitmodule |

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
Render           Scene::fillFrame → DeferredRenderer → UI/HUD → Present  (bestehend)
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
| RT-10 | **Gamepad-Unterstützung:** Verbinden/Trennen, Knöpfe, Achsen, Trigger. FuhGLCore hat laut README keine dokumentierte Gamepad-API; Weg klären: Upstream-Erweiterung in FuhGLCore **oder** eigene Plattform-Backends (XInput/evdev/IOKit) hinter `platform::Gamepad`. | Ein Gamepad steuert Figur und Menü auf allen drei Plattformen. | S | M3 |
| RT-11 | **Cursor-Modi:** frei, versteckt, gefangen (Relative Maus) für Ego-/Third-Person-Kamera. Falls FuhGLCore das nicht anbietet → Upstream-Bedarf ([U-6](#8-anforderungen-an-fuhglgraphics-upstream)). | Relative Mausbewegung ohne Randanschlag. | M | M1 |
| RT-12 | **Fenster-Optionen:** Vollbild, rahmenloses Fenster, VSync, Auflösung, Render-Skalierung (vorhandenes Upscaling), Persistenz der Einstellungen. | Wechsel zur Laufzeit ohne Neustart, soweit FuhGLCore es erlaubt; sonst dokumentierte Einschränkung. | S | M4 |
| RT-13 | **Virtuelles Dateisystem (VFS):** Mount-Punkte (Projektordner, Pakete, Nutzerdaten), einheitliche Pfade, plattformgerechte Nutzerdaten-Verzeichnisse. | Spiel läuft aus Ordner und aus Paket mit identischem Code. | M | M4 |

### 6.2 Entities und Komponenten

**Problem.** Der Szenengraph hat Render-Komponenten. Gameplay braucht Zustände (Leben, Inventar, KI-Zustand,
Trigger), die nicht in den Renderer gehören, und viele Objekte (Hunderte NPCs, Projektile). Gleichzeitig
dürfen Transform und Hierarchie **nicht** doppelt geführt werden (P3).

**Vorschlag (zur Entscheidung, [E-1](#9-offene-entscheidungen)):** ein leichtgewichtiges Entity-Component-System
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
| SYS-8 | **Instanziertes Massen-Rendering:** viele gleiche Entities (Menge, Tiere, Gras) nutzen `InstanceBatch` statt einen Node pro Entity. | 5 000 sichtbare NPCs ohne 5 000 Szenenknoten. | S | M5 |

### 6.3 Kollision und Physik

FuhGlGraphics liefert Terrain-Höhen (`GeneratedWorld::heightAt`), Häuser-Footprints, Straßen und
Mesh-Daten (`MeshEntry::meshData`), aber keine Kollisionsabfragen außer Strahl gegen Dreiecke (Picking).

**Staffelung:** erst Kollision und Charakter-Bewegung (M2), dann optionale Rigid-Body-Dynamik (M5), siehe
[E-2](#9-offene-entscheidungen).

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| PHY-1 | **Kollisionsformen:** AABB, Sphäre, Kapsel, konvexe Hülle, Dreiecksnetz (statisch), Heightfield. | Unit-Tests je Paar (Überlappung, Tiefe, Normale) ohne GL. | M | M2 |
| PHY-2 | **Abfragen:** Raycast, Spherecast/Capsulecast, Overlap (Box/Sphäre/Kapsel), nächster Punkt; Filter über Layer-Masken. | Raycast gegen 10 000 statische Objekte < 0,05 ms im Mittel (Broadphase). | M | M2 |
| PHY-3 | **Broadphase:** räumliche Struktur (BVH oder Grid) für statische und dynamische Objekte getrennt. | Einfügen/Entfernen eines Chunks ohne vollständigen Neuaufbau. | M | M2 |
| PHY-4 | **Terrain-Kollision** direkt aus der Heightmap der `GeneratedWorld` (identische Semantik wie `heightAt`), Wasserlinie und Neigung abfragbar (z. B. „zu steil", „Wasser"). | Figur steht exakt auf dem sichtbaren Terrain; kein Einsinken an LOD-Grenzen. | M | M2 |
| <a id="phy-5"></a>PHY-5 | **Chunk-gebundene Kollisionsdaten:** Kollisionsgeometrie für Häuser, Brücken, Straßen-Rampen, große Felsen/Bäume wird im selben Worker-Lauf wie `ChunkData` gebaut und zusammen mit dem Chunk aktiv/inaktiv. Ohne geladenen Chunk gilt Terrain-Heightfield als Rückfall (nie durch die Welt fallen). | Schnelles Fliegen/Teleportieren: keine Figur fällt durch Boden oder Häuser, wenn Chunk noch lädt (Figur wartet oder bleibt auf Heightfield). | M | M2 |
| PHY-6 | **Character Controller:** Kapsel, Treppen/Stufen, Rampen, maximale Neigung, Rutschen, Springen, Schweben/Schwimmen (Wasser aus Hydrologie), Boden-Haftung auf bewegten Plattformen. | Referenz-Parcours (Treppe, Rampe, Brücke, Hang) bestehbar; kein Hängenbleiben an Kanten. | M | M2 |
| PHY-7 | **Trigger/Sensoren** (Überlappung ohne Reaktion) mit Enter/Stay/Exit-Events. | Trigger-Volumen löst genau einmal Enter/Exit aus. | M | M3 |
| PHY-8 | **Treffer-Abfragen für Nahkampf/Projektile:** Hitboxen an Knochen (aus Skelett), Zeitfenster aus Animations-Events ([ANI-4](#65-animation)). | Axt-/Schwerthieb trifft nur im Animationsfenster. | S | M4 |
| PHY-9 | **Rigid Bodies:** Masse, Reibung, Restitution, Gelenke (min. Scharnier/Feder), Schlafzustand, Kollisions-Callbacks. Entscheidung: eigene Minimal-Lösung **oder** Adapter zu einer bewährten Bibliothek (z. B. Jolt) hinter `physics::World`-Schnittstelle. | 500 aktive Körper stabil bei 60 Hz; kein Durchtunneln bei schnellen Objekten (CCD). | S | M5 |
| PHY-10 | **Ragdolls** aus dem Skelett der Charakter-Pipeline (Todes-Variante „physikalisch"). | Figur fällt plausibel, ohne Gliederzittern. | K | M5 |
| PHY-11 | **Wetter-/Simulationskopplung:** Reibung auf nasser Fläche (`surfaceWet`), Feuerzellen als Schadens-/Blockierzonen. | Gleiche Figur rutscht im Regen messbar mehr (konfigurierbar). | K | M5 |
| PHY-12 | **Debug-Darstellung** aller Formen, Kontakte, Raycasts ([DBG-3](#612-debug--und-profiling-werkzeuge)). | Per CVar zuschaltbar. | M | M2 |
| PHY-13 | **Determinismus:** Physik-Schritt ist bei gleichem Eingang bit-identisch auf derselben Plattform; plattformübergreifend, wenn Mathe über `dmath` läuft (Ziel, kein Muss). | Replay-Test ([QS-4](#qs-4)) besteht auf CI-Plattform. | S | M4 |

### 6.4 Audio

FuhGlGraphics hat kein Audio. Die Welt liefert aber gute Auslöser: Wetter (Regen, Donner), Feuerzellen,
Wasser, Biome, Siedlungen, Tageszeit.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| AUD-1 | **Ausgabe-Backend** auf Windows/Linux/macOS. Entscheidung per ADR ([E-3](#9-offene-entscheidungen)): eigene Backends (WASAPI/ALSA·PulseAudio/CoreAudio) **oder** eine einzelne eingebettete Bibliothek (z. B. miniaudio, Public Domain/MIT-0) hinter `audio::Device`. | Ton auf allen drei Plattformen; Gerätewechsel zur Laufzeit überlebt. | M | M3 |
| AUD-2 | **Formate:** WAV (PCM), OGG Vorbis oder Opus für Musik/Langes; Dekodierung im Job-System; Streaming für lange Dateien, Vollladen für kurze. | Eine 5-Minuten-Musik belegt < 2 MB RAM (Streaming). | M | M3 |
| AUD-3 | **Mixer:** Busse (Master, Musik, Effekte, Sprache, Umgebung), Lautstärke, Stummschalten, Ducking, einfache Effekte (Tiefpass, Hall). | Lautstärke je Bus per CVar/Menü. | M | M3 |
| AUD-4 | **3D-Audio:** Listener (Kamera/Figur), Emitter mit Abstandsdämpfung, Kegel, Doppler, Panning (mind. Stereo; Surround optional); Okklusion über Kollisions-Raycast ([PHY-2](#63-kollision-und-physik)). | Quelle hinter einer Hauswand klingt gedämpft. | M | M3 |
| AUD-5 | **Welt-gebundene Klangquellen:** Regen/Wind/Donner aus `WeatherSystem`; Feuer aus `FireSource`/Brandzellen; Wasser aus Flüssen/Seen/Meer; Ambiente nach Biome/Tageszeit. | Regen-Lautstärke folgt `SimInputs::rain`; Donner folgt dem Blitz mit physikalischer Verzögerung. | S | M4 |
| AUD-6 | **Voice-Management:** maximale gleichzeitige Stimmen, Priorität, Culling nach Hörbarkeit. | 200 Quellen in der Szene, ≤ 48 Stimmen aktiv, keine Knackser. | M | M3 |
| AUD-7 | **Sound-Assets als Einträge der `AssetDatabase`** (stabile IDs, Import-Einstellungen, Hot Reload). | Datei ersetzen → neuer Klang ohne Neustart (Editor). | S | M4 |
| AUD-8 | **Audio-Events/Banken:** benannte Events (z. B. „axt_treffer") mit Variantenauswahl, Pitch-/Lautstärke-Streuung, Cooldown. | Gleicher Treffer klingt nicht dreimal identisch hintereinander. | S | M4 |
| AUD-9 | **Latenz** Eingabe → Ton ≤ 50 ms (Ziel), Aussetzer-frei bei Frame-Spikes bis 100 ms (eigener Audio-Thread). | Messung mit Testsignal. | S | M4 |

### 6.5 Animation

Bestand: ein Clip pro Player, nur TRS, keine Übergänge. Die Charakter-Pipeline hat Clips (`idle`, `walk`,
`run`, bei Zombies `attack`). Ein Spiel braucht Übergänge, Schichten, Ereignisse und Bodenanpassung.

**Aufteilung:** Mischen von Posen (Primitive) gehört nach **FuhGlGraphics `anim/`**, weil dort Skinning und
Skelette liegen ([U-4](#8-anforderungen-an-fuhglgraphics-upstream)). Zustandsmaschine/Graph, Events und
Gameplay-Anbindung gehören nach **FuhGameEngine `animation`**.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| ANI-1 | **Pose-Blending:** Überblenden von ≥ 2 Clips (slerp/lerp), additive Clips, Gewichte pro Knochen-Maske (Oberkörper/Unterkörper). | Lauf-Übergang ohne Sprung; Angriff nur auf Oberkörper-Maske, Beine laufen weiter. | M | M3 |
| ANI-2 | **Animations-Zustandsmaschine:** Zustände, Übergänge mit Bedingungen (Parameter: Float/Bool/Trigger), Übergangsdauer, Unterbrechbarkeit, Ein-/Ausstieg. | Figur wechselt `idle ↔ walk ↔ run` allein über den Parameter `speed`. | M | M3 |
| ANI-3 | **Blend Spaces 1D/2D** (z. B. Geschwindigkeit × Drehrate, Richtung beim Strafen). | Seitwärts-Laufen blendet zwischen vier Clips. | S | M4 |
| <a id="ani-4"></a>ANI-4 | **Animations-Events:** benannte Marker auf der Zeitachse (Schritt, Treffer-Fenster Anfang/Ende, Sound, Partikel). Löst Gameplay-Callbacks aus. | Schrittgeräusch passt zum Fußaufsatz; Treffer-Fenster liegt im Hieb. | M | M3 |
| ANI-5 | **Root Motion** (optional pro Clip): Bewegung aus der Animation an den Character Controller übergeben. | Ausfallschritt bewegt die Figur exakt um die Clip-Strecke. | S | M4 |
| ANI-6 | **Einmal-Aktionen:** Angriff (z. B. Hieb von oben/unten), Treffer-Reaktion, Tod (mehrere Varianten, z. B. schnell/theatralisch) mit Rückkehr oder Endzustand; Abbruch- und Warteschlangenregeln. | Zwei Todesvarianten abwechselnd/zufällig (seedbar, [RT-8](#61-laufzeit-kern)) wählbar; kein Rückfall in Idle nach Tod. | M | M3 |
| ANI-7 | **Retargeting:** Clips über Skelette/Proportionen übertragen (Charakter-Pipeline hat Joint-Retargeting für Morphs; auf Clips ausweiten, damit eine Animationsbibliothek für alle Figuren gilt, z. B. Mensch → Ritter/Henker/Zauberer). | Ein „walk"-Clip passt ohne Fußgleiten auf zwei verschieden große Figuren. | S | M4 |
| ANI-8 | **Fuß-IK am Terrain/Treppen** (Boden aus Raycast/Heightfield), Blick-IK (Kopf folgt Ziel). | Füße stehen auf Hang und Stufe; kein Schweben. | S | M4 |
| ANI-9 | **Animations-Level-of-Detail:** weit entfernte Figuren aktualisieren seltener oder vereinfacht (Hand in Hand mit Charakter-LODs). | 200 Figuren in Sichtweite halten das Frame-Budget ([NF-1](#7-nicht-funktionale-anforderungen)). | M | M5 |
| ANI-10 | **Animations-Assets:** Clips aus glTF **und** als eigenes Format; Speichern der Charakter-/Animationsdaten in einem gängigen Format (glTF/GLB, vorhandener Exporter). | Figur + Clips als GLB exportieren und wieder importieren, Animationen identisch. | M | M3 |
| ANI-11 | **Debug:** aktueller Zustand, Parameter, Gewichte, Knochen und Hitboxen im Overlay. | Per CVar. | S | M3 |

### 6.6 KI und Navigation

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| AI-1 | **Navigationsnetz aus der generierten Welt:** Begehbarkeit aus Heightmap (Neigung), Wasser (Hydrologie), Hindernissen (Häuser-Footprints, Felsen, Bäume), Straßen/Brücken (bevorzugt, Brücken als Verbindung). Gekachelt, damit es mit Chunks gestreamt werden kann. | Kein NPC läuft in Wasser/Fels; Brücken werden benutzt. | M | M4 |
| AI-2 | **Pfadsuche:** A\* auf Navmesh/Grid, Pfadglättung (Funnel), Kosten pro Oberfläche (Straße billig, Gelände teuer), Hierarchie für lange Strecken. | 100 Pfade/Frame im Budget ([NF-1](#7-nicht-funktionale-anforderungen)); Pfad quer durch die Karte < 5 ms (asynchron). | M | M4 |
| <a id="ai-3"></a>AI-3 | **Nav-Kacheln pro Chunk** werden im Worker gebaut (wie [PHY-5](#63-kollision-und-physik)); nicht geladene Bereiche sind „unbekannt" und blockieren nicht ohne Not (grober Weltgraph als Rückfall). | Ein NPC kann von Stadt A nach Stadt B laufen, auch wenn dazwischen Chunks entladen sind (grober Pfad, feines Nachziehen). | M | M4 |
| AI-4 | **Dynamische Hindernisse** (Türen, gefällte Bäume, Feuer): Nav-Kacheln lokal neu bauen oder Kosten ändern. | Brennende Zellen aus `WorldSimulation` werden umgangen. | S | M5 |
| AI-5 | **Bewegung:** Pfadfolge, lokale Ausweichung/Steering (Separation, Hindernisvermeidung), Ankunft, Geschwindigkeits-Abstimmung mit Animation. | 100 NPCs in einer Stadt blockieren sich nicht dauerhaft. | M | M4 |
| AI-6 | **Wahrnehmung:** Sicht (Kegel + Raycast), Gehör (Audio-Ereignisse mit Lautstärke), Gedächtnis (letzte bekannte Position). | NPC reagiert auf Lärm, nicht durch Wände auf Sicht. | S | M4 |
| AI-7 | **Entscheidungsfindung:** Behavior Trees **und/oder** Utility AI **und/oder** Zustandsmaschinen (eine Technik zuerst, [E-6](#9-offene-entscheidungen)), deterministisch bei gleichem Seed. | Wache patrouilliert, bemerkt, verfolgt, kehrt zurück. | M | M4 |
| AI-8 | **Bevölkerung aus der Welt:** `planSpawns()` liefert Orte und Prototypen; die Engine macht daraus Entities mit Tagesablauf (Dorfbewohner), Wildtiere nach Biome. | Spawn-Plan eines Seeds ergibt beim Laden dieselben NPCs an denselben Orten. | S | M5 |
| AI-9 | **LOD der KI:** weit entfernte NPCs vereinfacht/abstrakt simuliert (nur Position), nahe voll. | 2 000 NPCs in der Welt, ≤ 100 voll aktiv. | S | M5 |
| AI-10 | **Debug:** Navmesh, Pfade, Wahrnehmungskegel, Baum-/Zustandsanzeige. | Per CVar ([DBG-3](#612-debug--und-profiling-werkzeuge)). | M | M4 |

### 6.7 Gameplay-Framework und Scripting

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| GP-1 | **Spielzustand:** Zustandsmaschine auf oberster Ebene (Start-Menü, Laden, Spiel, Pause, Tod/Ende), Übergänge mit Ladebildschirm. | Jeder Zustand startet/stoppt seine Systeme sauber (kein Leck beim Wechsel). | M | M1 |
| GP-2 | **Asynchrone Weltgenerierung mit Fortschritt:** `generateWorld()` läuft im Hintergrund, Fortschritt je `WorldStage` (Terrain … Life), abbrechbar; dann `WorldStreamer::preload()`. Gemessen in FuhGlGraphics: ~0,75 s CPU für eine Standardwelt auf 2 Kernen, deshalb Ladebalken statt Einfrieren. | Fenster bleibt bedienbar; Abbruch räumt vollständig auf. | M | M2 |
| GP-3 | **Welt-Definition als Datensatz:** Seed + `WorldGenParams` + Epoche + Spielregeln. Anzeige/Prüfung von `worldHash` gegen Erwartung. | Gleiche Definition → gleicher Hash ([QS-4](#qs-4)); Abweichung benennt die Stufe. | M | M2 |
| GP-4 | **Trigger/Zonen/Quests-Grundgerüst:** Bedingung → Aktion, Ereignisse, einfache Ziel-Zustände. Kein vollständiges Quest-System im ersten Wurf. | Betreten einer Zone löst Ereignis aus; Zustand wird gespeichert. | S | M4 |
| GP-5 | **Gameplay-Werte/Attribute:** Leben, Schaden, Effekte mit Dauer; Datengetriebene Tabellen (JSON) für Balancing. | Wert in Datei ändern → ohne Neubau wirksam (Hot Reload). | S | M4 |
| GP-6 | **Welt wirkt aufs Spiel:** Wetter/Tageszeit/Feuer beeinflussen Sicht, Schaden, Bewegung, KI (z. B. Feuer verletzt, Regen löscht, Nacht verringert Sichtweite). Zugriff über Abfrage-API: `world.sampleFire(x,z)`, `sampleMoisture`, `weather()`. | Jede Kopplung ist per Datei konfigurierbar und aus. | S | M5 |
| GP-7 | **Spieler beeinflusst Welt:** Gameplay-Eingriffe in die Simulation (Feuer legen, Vegetation entfernen), die auch im Spielstand stehen. | Entzündetes Feld brennt nach Laden weiter. | K | M5 |
| GP-8 | **Scripting-Anbindung:** Gameplay-Logik in C++ (nativ, Hot-Reload als Shared Library, optional) **und/oder** eine eingebettete Skriptsprache (z. B. Lua) hinter einer Schnittstelle. Entscheidung per ADR ([E-4](#9-offene-entscheidungen)). Sicherheits-Sandbox, wenn Skripte aus Mods stammen können. | Beispiel-Gameplay (NPC-Verhalten, Tür, Falle) in Skript **oder** nativ ohne Engine-Neubau änderbar. | S | M5 |
| GP-9 | **Mod-Fähigkeit** (optional): Pakete nachladen, Prioritäten, keine Dateizugriffe außerhalb des VFS. | Ein Mod-Paket ersetzt ein Material, ohne das Spiel zu verändern. | K | M6 |
| GP-10 | **Achievements/Statistiken/Plattform-Dienste** (z. B. Steam) nur als optionale Adapter. | Spiel startet ohne Adapter vollständig. | K | M6 |

### 6.8 Speichern und Laden

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| SAV-1 | **Spielstand = Welt-Definition + veränderlicher Zustand.** Die Welt wird aus Seed/Parametern **neu erzeugt** (nicht als Rohdaten gespeichert) und per `worldHash` geprüft; gespeichert werden Entities, Spieler, Inventar/Attribute, Simulationsfelder (Feuchte, Vegetation, Feuer, Brandnarben), Wetterzustand, Uhrzeit, RNG-Zustände, Quest-/Trigger-Zustand. | Laden stellt Zustand bit-gleich her ([QS-4](#qs-4)); Datei ist klein (kein Terrain). | M | M4 |
| SAV-2 | **Versionierung:** Spielstand-Format mit Versionsnummer + Migrationen; Warnung bei abweichender Engine-/Welt-Version (Voraussetzung: [U-2](#8-anforderungen-an-fuhglgraphics-upstream)). | Alter Spielstand lädt oder meldet verständlich, warum nicht. | M | M4 |
| SAV-3 | **Robustheit:** atomares Schreiben (temp + umbenennen), Prüfsumme, Backup der letzten Version, Slot-Verwaltung, Autosave. | Absturz während Speichern zerstört den alten Stand nicht. | M | M4 |
| SAV-4 | **Zustand der Simulation serialisierbar** (Felder von `WorldSimulation`; heute nur `hash()`, keine Serialisierung belegt, [U-3](#8-anforderungen-an-fuhglgraphics-upstream)). | Roundtrip ergibt gleichen `hash()`. | M | M4 |
| SAV-5 | **Welt-Parameter-Serialisierung** (`WorldGenParams` ↔ JSON, steht in FuhGlGraphics-Roadmap Phase 3) ([U-1](#8-anforderungen-an-fuhglgraphics-upstream)). | Roundtrip ergibt gleichen `worldHash`. | M | M2 |
| SAV-6 | **Screenshot/Thumbnail** pro Slot. | Anzeige im Lade-Menü. | S | M5 |

### 6.9 Kamera, UI und HUD

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| CAM-1 | **Kamerasystem:** Ego, Third-Person (Federarm, Kollision gegen Wände), Orbit, Frei, Iso (FuhGLCore hat `FirstPersonCamera`, `FreeCamera`, `IsometricCamera`); Überblendungen, Schütteln, FOV-Effekte. | Wechsel Ego↔Third-Person ohne Sprung; Kamera durchdringt keine Wand. | M | M2 |
| CAM-2 | **Kamera-Hilfen:** Ziel-Lock, Kinematik-Pfade (Kamerafahrt als Daten), Spline-Pfade. | Kamerafahrt reproduzierbar abspielbar. | K | M6 |
| HUD-1 | **Spiel-UI auf `fuhglgraphics/ui`:** Lebensanzeige, Text, Symbole, Karte/Kompass, Untertitel, Ladebalken, Dialoge; Skalierung (DPI/Auflösung), Anker/Layout. | HUD skaliert von 720p bis 4K ohne Layoutfehler. | M | M3 |
| HUD-2 | **Menüs:** Hauptmenü, Pause, Einstellungen (Grafik, Audio, Steuerung, Sprache), Navigation per Maus/Tastatur/Gamepad. | Komplett ohne Maus bedienbar. | M | M4 |
| HUD-3 | **Lokalisierung:** `ui::i18n` nutzen; Schriften mit Umlauten/Erweiterungen; Sprache wechselbar zur Laufzeit. | Deutsch/Englisch zur Laufzeit umschaltbar. | S | M4 |
| HUD-4 | **Welt-Raum-UI** (Namensschilder, Lebensbalken über Köpfen, Wegmarken). | Verdeckung durch Welt korrekt. | S | M4 |
| HUD-5 | **Minimap/Weltkarte** aus Heightmap/Klima/Straßen der `GeneratedWorld`. | Karte zeigt Fluss, Straße, Stadt des aktuellen Seeds. | S | M5 |
| GFX-1 | **Qualitätsstufen** (Low/Med/High/Ultra) als Presets über die vorhandenen 34 Effekte, Schattenauflösung, Streaming-Radius, Vegetationsdichte; automatische Anpassung nach Frame-Zeit optional. | Preset-Wechsel zur Laufzeit; „Low" läuft auf GL 3.3 mit llvmpipe-Referenz stabil. | M | M4 |
| GFX-2 | **Spiel-Effekte-API:** Partikel/Decals/Licht/Feuer aus Gameplay auslösen (Treffer, Fußspuren, Explosion) mit Pooling. | Treffer erzeugt Funken + Decal ohne Allokation im Steady State. | M | M3 |

### 6.10 Content- und Asset-Pipeline

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| CON-1 | **Level/Szenen:** Szene + Entities + Welt-Definition als ladbare Einheit; Additives Laden; Streaming-Übergänge. | Hauptmenü → Spielwelt → Zurück ohne Leck. | M | M3 |
| CON-2 | **Asset-Datenbank-Erweiterung:** Typen für Audio, Prefab, Animations-Graph, UI-Layout, Lokalisierung, Konfiguration (stabile IDs, Abhängigkeiten, Import-Einstellungen). | Abhängigkeitsgraph zeigt, was ein Prefab braucht. | M | M3 |
| CON-3 | **Hot Reload** für Shader (vorhanden), Texturen, Modelle, Audio, Prefabs, Konfig, Skripte. | Änderung auf Platte → < 1 s im laufenden Spiel sichtbar. | S | M4 |
| CON-4 | **Packaging (Cook):** Assets für Release verarbeiten (Textur-Kompression soweit unterstützt, Mesh-Packs vorhanden `mesh_pack`), in Paketdateien mit Index und Prüfsumme; Lade-Reihenfolge/Priorität. | Spiel startet aus einem einzigen Paketordner ohne Quell-Assets. | M | M5 |
| CON-5 | **Prozedurale Assets bleiben prozedural:** Seed + Parameter (Welten, Charaktere, Pflanzen) werden als Daten gespeichert, nicht als erzeugte Meshes, wenn deterministisch reproduzierbar; Cache (`asset_cache`) nutzen. | Charakter-Variante aus Seed identisch zwischen Editor und Spiel. | S | M4 |
| CON-6 | **Texturformate/Kompression:** Plan für BC7/BC5 (Charakter-Pipeline beschreibt BC-Descriptoren); Decoder-Grenzen von FuhGlGraphics (kein Adam7/progressives JPEG) im Import-Hinweis. | Import meldet unterstützte/nicht unterstützte Formate verständlich. | S | M5 |
| CON-7 | **Eigenes Spiel-Format-Versionierung:** Jede persistierte Datei trägt Formatversion. | Siehe SYS-6/SAV-2. | M | M3 |

### 6.11 Editor und MCP

Der vorhandene Editor ist bewusst minimal. FuhGameEngine erweitert ihn nur um das, was für Spielbau nötig ist.

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| ED-1 | **Play-Modus:** Spiel im Editor-Viewport starten/pausieren/einzelschritt/stoppen; Zustand beim Stoppen verwerfen oder übernehmen. | Änderungen im Play-Modus verändern die Editor-Szene nicht (außer bewusst). | M | M5 |
| ED-2 | **Entity-Inspector** auf Basis der Komponenten-Reflexion ([SYS-5](#62-entities-und-komponenten)); Prefab-Bearbeitung, Overrides, Varianten. | Neues Prefab ohne C++-Änderung erstellbar. | M | M5 |
| ED-3 | **Game-Commands:** Erzeugen/Löschen/Ändern von Entities und Komponenten, Prefab-Instanzierung, Welt-Definition setzen — als `command::Command` mit Undo, Log, Replay-JSON. | Alle Editor-Aktionen sind undo-/redo-fähig und im Log. | M | M5 |
| ED-4 | **MCP-Tools für Spielzustand:** `game_play/pause/step`, `entity_*`, `world_set`, `physics_raycast`, `nav_path`, `audio_play`, `save/load`. Gleiche Command-Schicht wie ED-3; ehrliche Antworten, wenn ein Host etwas nicht gebunden hat (wie `sim_stats` → „no simulation in host"). | Ein MCP-Client baut eine Mini-Szene, startet das Spiel, ruft Raycast und liest Ergebnis. | S | M5 |
| ED-5 | **Weltgenerator-Panels** (vorhanden) mit Gameplay-Overlays: Navmesh, Spawn-Plan, Kollision, Triggers. | Overlays zuschaltbar. | S | M5 |
| ED-6 | **Gizmos für Trigger/Volumen/Wegpunkte/Patrouillen.** | Wegpunkt mit Gizmo verschiebbar, undo-fähig. | S | M5 |
| ED-7 | **Editor als separate Anwendung** `fuhgame_editor`, nicht als Fork von `tools/editor`: bindet `EditorDocument`, UI, Gizmo aus FuhGlGraphics ein. | Änderungen in FuhGlGraphics-Editor-Bausteinen wirken ohne Kopie. | M | M5 |

### 6.12 Debug- und Profiling-Werkzeuge

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| DBG-1 | **In-Game-Konsole** mit CVars (Typ, Standard, Persistenz) und Kommandos; Befehle lassen sich per Datei/CLI/MCP aufrufen. | `phys.debug 1` schaltet Kollisionsdarstellung. | M | M2 |
| DBG-2 | **CPU-Profiler:** Scopes pro System/Job, Frame-Graph, Export (JSON/Chrome-Trace); GPU-Seite aus `GpuProfiler`/Render Graph. | Pro Frame sieht man CPU- und GPU-Zeit je System. | M | M2 |
| <a id="dbg-3"></a>DBG-3 | **Debug-Draw:** Linien, Boxen, Sphären, Kapseln, Text im Weltraum; deaktivierbar im Release. | Kostenlos (kein Overhead), wenn aus. | M | M2 |
| DBG-4 | **Overlay:** FPS, Frame-Zeit, Speicher, Entity-Zahl, Streaming-Telemetrie (`WorldStreamer::stats()`), Jobs, Audio-Stimmen. | Alle Werte aus echten Zählern, keine Platzhalter. | M | M2 |
| DBG-5 | **Frame-Capture/Screenshot** (Headless-fähig), Zeitlupe, Einzelbild. | Wiederholbarer Screenshot einer Szene per CLI (vorhandene `screenshot`-Beispiele). | S | M2 |
| DBG-6 | **Absturzbehandlung:** Mini-Dump/Stacktrace, Log-Anhang, freundliche Fehlermeldung; optional Upload nur mit Zustimmung. | Absichtlicher Absturz erzeugt auswertbaren Bericht. | S | M5 |
| DBG-7 | **Speicher-/Ressourcen-Berichte** (Vorhandenes `GpuResourceRegistry` erweitern um CPU-Seite). | Bericht nennt größte Verbraucher. | S | M4 |

### 6.13 Build, Paketierung, Distribution

| ID | Anforderung | Akzeptanzkriterium | Prio | MS |
| --- | --- | --- | --- | --- |
| BLD-1 | **Player-Executable** (`fuhgame_player`): lädt Paket + Spiel-Modul/Skripte, ohne Editor. | Spiel läuft ohne Editor-Code im Binary. | M | M5 |
| BLD-2 | **Build-Konfigurationen:** Debug, Release, Shipping (ohne Debug-Draw/Konsole, optional ohne MCP). | Shipping-Binary enthält keine Debug-Werkzeuge. | M | M5 |
| BLD-3 | **CMake-Presets** für Windows/Linux/macOS und Headless-CI. | `cmake --preset linux-release` genügt. | S | M1 |
| BLD-4 | **Release-Artefakte:** ZIP/AppImage/DMG/Installer; Versionsnummer + Build-ID im Log und Crash-Bericht. | CI erzeugt Artefakt je Plattform. | S | M6 |
| BLD-5 | **Spiel-Template:** Minimal-Repo/Ordner mit CMake, Beispiel-Spiel, Paketierung (`fuhgame_new_project`). | Neues Spiel in < 10 Minuten bauen. | S | M5 |

### 6.14 Netzwerk (optional)

| ID | Anforderung | Prio | MS |
| --- | --- | --- | --- |
| <a id="net-1"></a>NET-1 | Kein Netzwerk im ersten Wurf. Architektur-Entscheidungen (Fixed Step, Determinismus, Handles, Command-Replay) bleiben so, dass **Lockstep/Rollback** oder **Server-Autorität** später möglich ist. Welt ist per Seed teilbar (nur Parameter übertragen, Welt auf Clients erzeugen, `worldHash` abgleichen). | K | M6+ |

---

## 7. Nicht-funktionale Anforderungen

Alle Zahlen sind **vorläufig**, bis eine **Referenzhardware** festgelegt ist ([E-7](#9-offene-entscheidungen)).

| ID | Anforderung | Messung |
| --- | --- | --- |
| NF-1 | **Frame-Budget:** 60 FPS (16,6 ms) auf Referenzhardware in der Referenzszene (Stadt + Wald + Wetter, 100 NPCs). Vorschlag für CPU-Anteile: Gameplay+KI ≤ 3 ms, Physik ≤ 2 ms, Animation ≤ 2 ms, Audio ≤ 0,5 ms, Rest Render-Seite. | DBG-2/DBG-4, automatisierter Benchmark. |
| NF-2 | **Frame-Stabilität:** kein Frame > 33 ms im Steady State; Streaming-Uploads budgetiert (`uploadBudgetMs`). 99-Perzentil dokumentiert. | Frame-Zeit-Log. |
| NF-3 | **Ladezeit:** Spielstart bis Menü ≤ 5 s; Welt „Standardgröße" ≤ 10 s bis spielbar (Generierung ≈ 0,75 s CPU in FuhGlGraphics gemessen, Rest Streaming). | Zeitmessung je Stufe. |
| NF-4 | **Speicher:** Laufzeit-Budget je Subsystem; keine Allokation pro Frame im Steady State (Gameplay, Physik, Audio, KI). | Allocation-Zähler in Debug-Builds. |
| NF-5 | **Determinismus:** Weltzustand und Simulation reproduzierbar (Seed, `worldHash`, `WorldSimulation::hash()`); Replay-Tests ([QS-4](#qs-4)). | Golden Hashes in CI. |
| NF-6 | **Portabilität:** Windows/Linux/macOS; GL 3.3-Basis, 4.3-Features abgesichert; macOS bis GL 4.1. | CI-Matrix. |
| NF-7 | **Skalierung:** Kern-Anzahl nutzen (Jobs); sinnvoll auf 2 Kernen (CI-Referenz), besser auf 8. | Benchmarks mit 2/4/8 Threads. |
| NF-8 | **Robustheit:** keine Ausnahmen als Kontrollfluss; Fehler als `bool` + Text; Eingabedateien (Spielstände, Pakete, Mods) werden validiert, nie blind vertraut (Größen, Indizes, Versionen). | Fuzz-Tests für Parser/Paketleser. |
| NF-9 | **Sicherheit:** Hardening-Flags aus FuhGlGraphics übernehmen; Skripte/Mods sandboxed ([GP-8](#67-gameplay-framework-und-scripting)); MCP-Server in Shipping standardmäßig aus. | Review + Test. |
| NF-10 | **Wartbarkeit:** Layering-Guard, Doc-Link-Check, Doxygen-Kommentare, ein Test pro Anforderung (mind. `unit`). | CI. |
| NF-11 | **Dokumentation:** je Modul eine Seite im Muster von FuhGlGraphics (*Warum, Wie, Beispiel, Grenzen, Quelle*), Tutorials (Erste Figur laufen lassen, Kollision, Audio, NPC, Speichern, Paketieren). | `docs/` + Link-Check. |
| NF-12 | **API-Stabilität:** vor 1.0 keine Garantie, aber Änderungen im CHANGELOG; ab 1.0 SemVer. | CHANGELOG. |
| NF-13 | **Barrierefreiheit (Spiel):** skalierbare Schrift, Rebinding, Untertitel, Farbfehlsichtigkeits-sichere Standardfarben im UI. | Checkliste. |

---

## 8. Anforderungen an FuhGlGraphics (Upstream)

Dinge, die in **FuhGlGraphics** geändert/ergänzt werden sollten (statt sie in FuhGameEngine zu duplizieren).
Die ersten drei stehen dort teils schon in der Roadmap.

| ID | Bedarf | Begründung | Dringlichkeit |
| --- | --- | --- | --- |
| <a id="u-1"></a>U-1 | **JSON-Round-Trip für `WorldGenParams`** (steht in FuhGlGraphics-Roadmap Phase 3) | Spielstände und Welt-Definitionen ([SAV-5](#68-speichern-und-laden), [GP-3](#67-gameplay-framework-und-scripting)) | vor M2 |
| <a id="u-2"></a>U-2 | **Welt-Versionskonstante** neben dem Golden Hash (Roadmap Phase 3) | Spielstand erkennt „Generator hat sich geändert" ([SAV-2](#68-speichern-und-laden)) | vor M4 |
| <a id="u-3"></a>U-3 | **Serialisierung/Deserialisierung von `WorldSimulation`-Zustand** und Wetter-Zustand; Roadmap Phase 4 (ein Besitzer für `WorldSimulation` + `SimulationRuntime`) | Speichern/Laden ([SAV-4](#68-speichern-und-laden)); Simulation als Gameplay-Quelle ([GP-6](#67-gameplay-framework-und-scripting)) | vor M4 |
| <a id="u-4"></a>U-4 | **Animation:** Pose-Mischen (Gewichte, additive Clips, Knochenmasken) und mehr als ein aktiver Clip pro Player; Event-Marker an Clips | Voraussetzung für [ANI-1](#65-animation)–[ANI-4](#65-animation) | vor M3 |
| U-5 | **Abfrage-Schnittstellen der Welt für Gameplay:** `GeneratedWorld` bietet Höhe, aber für Gameplay zusätzlich: Oberflächentyp (Straße/Wasser/Fels/Gras), Neigung, Wasser-Tiefe, Footprint-Abfragen im Raum; ohne GL. | Terrain-Kollision, KI-Navigation, Audio-Oberflächen | vor M2 |
| <a id="u-6"></a>U-6 | **FuhGLCore:** Cursor-Capture/Relative Maus, Gamepad, Fensteroptionen (Vollbild/VSync) prüfen und ggf. ergänzen | [RT-10](#61-laufzeit-kern), [RT-11](#61-laufzeit-kern), [RT-12](#61-laufzeit-kern) | vor M1 |
| U-7 | **Chunk-Erweiterungspunkt im `WorldStreamer`:** Callback/Interface, damit ein Fremdmodul pro Chunk eigene Daten (Kollision, Navmesh) im Worker erzeugt und beim Attach/Detach aktiviert/deaktiviert wird. | [PHY-5](#63-kollision-und-physik), [AI-3](#66-ki-und-navigation) — ohne diesen Punkt müsste FuhGameEngine den Streamer duplizieren | vor M2 |
| U-8 | **Szenen-Handle-Stabilität:** `scene::Node` per stabiler ID/Handle ansprechbar, nicht nur per Zeiger/Name/Pfad; Benachrichtigung beim Löschen. | [SYS-3](#62-entities-und-komponenten) | vor M2 |
| U-9 | **Dokumentierte Frame-Hooks** im Renderer/Scene (vor `fillFrame`, nach Render) und ein API-Stabilitäts-Versprechen (Compatibility-Header, wie FuhGlGraphics es bereits für Änderungen vorsieht). | FuhGameEngine hängt an Schnittstellen, die sich ändern dürfen | laufend |
| U-10 | **Lizenzlage klären** ([LIC-1](#lic-1)). | Rechtssicherheit für Spiele | vor M0 |

Jeder Upstream-Punkt wird dort als eigenes Issue/PR geführt; FuhGameEngine pinnt eine FuhGlGraphics-Version
(Tag/Commit), bis der Punkt gemergt ist.

---

## 9. Offene Entscheidungen

Jede Entscheidung wird als kurzer **ADR** (`docs/adr/NNNN-titel.md`: Kontext, Optionen, Entscheidung, Folgen) festgehalten.

| ID | Frage | Optionen | Empfehlung (vorläufig) |
| --- | --- | --- | --- |
| E-1 | Gameplay-Daten: ECS oder Komponenten am `scene::Node`? | (a) Sparse-Set-ECS + `SceneBinding`; (b) Komponenten direkt am Node erweitern; (c) beides gemischt | **(a)**: Gameplay-Daten dicht und massentauglich, Node bleibt einziger Hierarchiebaum. (b) würde Render-Komponenten mit Spielzuständen mischen und viele Objekte teuer machen. |
| E-2 | Physik: eigene oder Bibliothek? | (a) eigene Kollision + Charakter-Controller, Rigid Bodies später; (b) sofort Jolt/Bullet hinter Schnittstelle; (c) nur eigene, nie Rigid Bodies | **(a)**: passt zur Zero-Dependency-Linie; Kollision/Controller sind für Weltspiele zentral und eng an Streaming/Terrain gebunden. Rigid Bodies bei Bedarf über Adapter. |
| E-3 | Audio-Backend | (a) eigene Plattform-Backends; (b) miniaudio (einzelne Header-Datei, Public Domain/MIT-0); (c) OpenAL Soft | **(b)**: spart Plattformarbeit, minimal, hinter `audio::Device` austauschbar. |
| E-4 | Gameplay-Sprache | (a) nur C++ (optional Hot-Reload als DLL); (b) + Lua; (c) + andere Sprache | **(a)** zuerst, **(b)** als optionale Brücke ab M5, falls Mods/Iteration es verlangen. |
| E-5 | Takt von Gameplay und Welt-Simulation | (a) getrennt (Welt 0,5 s, Gameplay z. B. 60 Hz); (b) gemeinsam | **(a)**. |
| E-6 | KI-Entscheidungsmodell | Behavior Tree / Utility AI / Zustandsmaschine | **Behavior Tree** + einfache Zustandsmaschinen für Animation; Utility später. |
| E-7 | Referenzhardware und Zielgröße | z. B. Mittelklasse-PC 4 Kerne, GL 4.3; größte Welt; max. NPCs | Vom Maintainer festzulegen; ohne sie bleiben [NF-1..4](#7-nicht-funktionale-anforderungen) vorläufig. |
| E-8 | Zielspiel/Genre für den Vertical Slice | Ego/Third-Person-Erkundung, Action/Nahkampf, Survival, Aufbau | Vom Maintainer festzulegen; bestimmt Priorität von Physik, KI, Kamera. |
| E-9 | Lizenz | siehe [LIC-1](#lic-1) | Vom Maintainer festzulegen. |
| E-10 | Plattform-Reihenfolge | Windows/Linux zuerst, macOS nachziehen? | Alle drei in CI von Anfang an (wie FuhGlGraphics), Gamepad zuerst auf einer. |

---

## 10. Meilensteine

Jeder Meilenstein endet mit einem **lauffähigen Beispiel**, grüner CI und aktualisierter Doku. Reihenfolge nach
dem Prinzip von FuhGlGraphics: erst Integration, dann Breite.

| MS | Ziel | Inhalt (Auswahl) | Exit-Kriterium |
| --- | --- | --- | --- |
| **M0** | Gerüst | Repo-Struktur, CMake + FetchContent von FuhGlGraphics, CI (Linux/Win/macOS), Layering-Guard, Lizenz-Entscheid ([LIC-1](#lic-1)), Doku-Gerüst, ADR-Vorlage | `cmake` baut ein leeres `fuhgame::engine`, CI grün, FuhGlGraphics-Version gepinnt |
| **M1** | Laufzeit | `Application`, Zeit/Fixed-Step, Log, Config, Eingabe-Aktionen, Cursor-Modus, Game-State, RNG | Beispiel „Hello World": Fenster, generierte Welt, Frei-Kamera mit Aktionen; Headless-Test läuft |
| **M2** | Figur in der Welt | Entities + `SceneBinding`, Kollision (Terrain + Häuser), Chunk-Kollision, Character Controller, Third-Person-Kamera, Job-System, Konsole/CVars, Profiler, Debug-Draw, asynchrone Weltgenerierung | Eine Figur läuft in einer aus Seed generierten Welt über Hang, Treppe, Brücke; fällt nie durch Boden; 60 FPS im Referenzszenario |
| **M3** | Leben | Audio (Mixer, 3D), Animation (Blending, Zustandsmaschine, Events, Einmal-Aktionen), Prefabs, Trigger, HUD-Grundlagen, Effekt-API | Figur mit Lauf/Angriff/Tod, Schritt- und Treffergeräusche, Prefab-NPC, HUD mit Lebensanzeige |
| **M4** | Spielbarkeit | Navmesh + Pfadsuche + KI, Speichern/Laden, Menüs, Qualitätsstufen, Wetter-/Feuer-Audio, VFS, Hot Reload, Attribute | **Vertical Slice:** Spieler erkundet Seed-Welt, NPCs patrouillieren/verfolgen, Speichern/Laden bit-gleich, Wetter wirkt aufs Spiel |
| **M5** | Werkzeuge + Auslieferung | Editor (Play-Modus, Entity-Inspector, Game-Commands, MCP-Tools), Packaging/Cook, Player, Shipping-Build, Rigid Bodies (falls gewählt), Massen-Rendering, Nav-Dynamik, Template | Neues Spiel aus Template bauen, paketieren, auf allen drei Plattformen starten |
| **M6** | Feinschliff | Mod-Fähigkeit, Release-Artefakte, Plattformdienste, Performance-Pässe, Dokumentationstiefe | Release-Kandidat 0.1 |

**Vertical-Slice-Definition (M4):** Start-Menü → Seed wählen → Welt entsteht mit Fortschrittsbalken → Figur im
Third-Person → Terrain, Häuser, Brücken, Wasser; Wetter/Tageszeit laufen; ein Blitz entzündet trockene
Vegetation; NPCs gehen Wegen nach und reagieren auf Spieler; Kampf mit Animationen und Ton; Speichern,
Beenden, Laden → identischer Zustand. In einem Epochen-Setting (z. B. Mittelalter) als Referenz.

---

## 11. Risiken

| # | Risiko | Wirkung | Gegenmaßnahme |
| --- | --- | --- | --- |
| R-1 | **Lizenzkonflikt** MIT ↔ Source-Available | Spiele-Autoren sind sich der Bedingungen nicht bewusst | [LIC-1](#lic-1) vor M0; deutlicher README-Hinweis |
| R-2 | **Streaming ↔ Kollision/KI** (Chunk lädt noch, Figur fällt durch Welt) | Spielbarkeit | [PHY-5](#63-kollision-und-physik), Heightfield-Rückfall, Figur wartet auf Chunk; [U-7](#8-anforderungen-an-fuhglgraphics-upstream) |
| R-3 | **Zweiter Szenengraph durch die Hintertür** | Doppelte Wahrheit, Synchronisationsfehler | P3, [SYS-3](#62-entities-und-komponenten) einseitiger Fluss, Review-Regel |
| R-4 | **Umfang** (Physik, Audio, Animation, KI sind jeweils große Gebiete) | Nichts wird fertig | Meilensteine mit Exit-Kriterien; „eigene Minimal-Lösung zuerst"; Nicht-Ziele |
| R-5 | **macOS ≤ GL 4.1** | Compute-Features (GPU-Skinning, Partikel, Culling) fehlen | Fallbacks (existieren zum Teil), Qualitätsstufen, CI auf macOS |
| R-6 | **Upstream-Änderungen in FuhGlGraphics** brechen FuhGameEngine | Dauer-Reparatur | Version pinnen, [U-9](#8-anforderungen-an-fuhglgraphics-upstream), kleine Adapter-Schicht |
| R-7 | **Determinismus** durch Threads/Fließkomma gefährdet | Spielstand/Replay inkonsistent | feste Reihenfolgen, `-ffp-contract=off`, `dmath`, Hash-Tests in CI |
| R-8 | **Zyklen im FuhGlGraphics-Layering** (elf Module bilden eine starke Zusammenhangskomponente laut dessen Architektur-Doku) | Hängt FuhGameEngine an einen großen Knoten | Nur an öffentliche Header binden, Guard in FuhGameEngine, Roadmap Phase 2 beobachten |
| R-9 | **Gamepad/Cursor-Capture** fehlen in FuhGLCore (laut README nicht dokumentiert) | Eingabe-Meilenstein verzögert | [U-6](#8-anforderungen-an-fuhglgraphics-upstream) früh klären |
| R-10 | **Bus-Faktor 1** | Fortschritt hängt an einer Person | Gute Doku, ADRs, Tests, Automatisierung (MCP/CI) |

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

### 12.2 Vorschlag Verzeichnisstruktur

```
FuhGameEngine/
├─ CMakeLists.txt             CMakePresets.json
├─ LICENSE                    THIRD_PARTY.md        CHANGELOG.md        CLAUDE.md
├─ include/fuhgame/{core,platform,entity,physics,audio,animation,ai,gameplay,ui,content,tools}/
├─ src/{core,platform,entity,physics,audio,animation,ai,gameplay,ui,content,tools}/
├─ editor/                    fuhgame_editor (nutzt FuhGlGraphics editor/ + ui/)
├─ player/                    fuhgame_player
├─ examples/                  01_hello_world … 08_vertical_slice
├─ tests/                     unit/ gl_context/ replay/ bench/
├─ tools/                     check_layering.py  check_doc_links.py  cook/
├─ docs/                      requirements.md  adr/  concepts/  tutorials/  traceability.md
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
| Vertical Slice | Kleinste vollständige, spielbare Fassung aller Kernsysteme |

### 12.4 Quellen (FuhGlGraphics)

`README.md`, `CLAUDE.md`, `LICENSE`, `CMakeLists.txt`, `docs/concepts/engine-overview.md`,
`docs/concepts/architecture.md`, `docs/concepts/scene-system.md`, `docs/concepts/animation.md`,
`docs/concepts/assets.md`, `docs/concepts/simulation.md`, `docs/concepts/editor.md`,
`docs/world/characters.md`, `docs/world/streaming.md`, `docs/project/requirements.md`,
`docs/project/roadmap.md`, `include/fuhglgraphics/scene/*`, `procedural/spawn.hpp`, `ui/window_input.hpp`;
FuhGLCore-README (Fenster-Backends, GL-Versionen).
