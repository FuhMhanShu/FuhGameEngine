# FuhGameEngine

Universelle C++17-Spieleentwicklungsumgebung auf Basis von
[FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics) und FuhGLCore.

**Ziel:** eigene Spiele verschiedener Genres entwickeln – Action-RPG, Shooter,
Adventure, Aufbau-Strategie und weitere – mit handgebauten, prozeduralen oder
hybriden Levels. Der Engine-Kern bleibt genre-neutral; optionale Module und
FuhGameEditor bilden eine durchgängige Entwicklungsumgebung. Ressourcenschonung
und ARM (Raspberry Pi 4 oder höher) bleiben Kernziele.

**Aktueller Stand:** M2-Grundlagen (ECS, erste Kollision, begehbare Seed-Welt)
sind auf dem Raspberry Pi 5 mit Desktop-GL 3.1 auf V3D funktional geprüft.
Die Bibliothek ist als CMake-Paket installierbar. Der Pi 4 und
vollständige Performance-Abnahmen bleiben offen. Projektmanifest, Prefab-Schemata und Level-Dokumente für M3 sind die Grundlagen; eine erste FuhGameEditor-Shell ist vorhanden,
visuelles Scripting, Fach-Editoren und Gameplay-Module sind geplant, nicht
bereits ausgelieferte Werkzeuge.

## Dokumentation und Entwicklungsplan

- [Roadmap M0–M10](docs/roadmap.md) – Prioritäten, Lieferkriterien und M3-Arbeitsfolge
- [Anforderungen v0.4](docs/requirements.md) – Architektur, IDs, Tests, Hardware-Tiers
- [FuhGameEditor](docs/concepts/editor.md) – Projekt-/Asset-/Level-/Prefab-Workflow und Fach-Editoren
- [Referenzprojekte](docs/reference-projects.md) – Seed-Welt, eigenständiges isometrisches Dungeon-Action-RPG und Genre-Proben
- [Test- und Abnahmenachweise](docs/traceability.md) – belegter Stand und offene Anforderungen
- [ADR 004](docs/adr/004-editor-first.md) – Entscheidung für frühe Werkzeuge und Genre-Neutralität

**Lizenz.** Seit der Lizenzumstellung gilt die [FuhGameEngine Source-Available License v1.0](LICENSE).
Für die Grafikbibliothek gelten deren eigene Hinweise. [Abhängigkeiten und Attribution](THIRD_PARTY.md)

Powered by FuhGameEngine by FuhMhanShu · [FuhGameEngine](https://github.com/FuhMhanShu/FuhGameEngine)

Powered by FuhGlGraphics by FuhMhanShu · [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics)

## Bauen und prüfen

Voraussetzungen sind CMake ab 3.20, ein C++17-Compiler und Git für den Download der Abhängigkeiten.
Die folgenden Shell-Befehle im Repository-Stamm ausführen:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
cmake --install build --config Release --prefix ./build/sdk
cmake -S examples/package_consumer -B build/consumer -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$PWD/build/sdk"
cmake --build build/consumer --config Release
ctest --test-dir build/consumer -C Release --output-on-failure
```

Der letzte Schritt startet ein separat gebautes Programm. Es liest die Versionen aus den gelinkten Bibliotheken und prüft die Engine-Version gegen die installierten Paketmetadaten.

Für die Entwicklung mit lokalen Quellen akzeptiert der erste Aufruf zusätzlich
`-DFUHGAME_FUHGLGRAPHICS_DIR=<absoluter Pfad>` und `-DFUHGLGRAPHICS_FUHGLCORE_DIR=<absoluter Pfad>`.
Ohne lokale Vorgabe sucht CMake zuerst nach installierten Paketen (bei Bedarf `CMAKE_PREFIX_PATH` setzen).
Für fehlende Pakete lädt es die in der [CMake-Konfiguration](CMakeLists.txt) festgelegten Git-Commits.
Bei getrennt installierten Abhängigkeiten müssen deren Installationspräfixe auch für das Beispiel auffindbar sein.

## Spieleinstellungen

Ein Spiel definiert seine Einstellungen als JSON-Objekt mit Standardwerten und übergibt es zusammen mit
`argc - 1` und `argv + 1` an `fuhgame::loadConfiguration` aus `<fuhgame/core/configuration.hpp>`.
Beispielsweise erlaubt `{"phys.debug":false,"audio.volume":1}` einen Spielstart mit
`./spiel --config einstellungen.json --set audio.volume=0.5`. Der Punkt gehört zum Namen der Einstellung.
Die JSON-Datei kann einzelne Werte setzen. Kommandozeilenwerte haben Vorrang. Unbekannte Namen, falsche
JSON-Typen und Lesefehler liefern eine Fehlermeldung. Bei einem fehlgeschlagenen Neuladen bleiben die
zuletzt übernommenen Einstellungen gültig.

## Erste Spielszene

`fuhgame_hello_world --seed 42` aus dem Build-Verzeichnis startet die Demo. Im Release-Build mit Visual Studio liegt sie unter `build/Release/`. Die Kamera fliegt mit W/A/S/D, Leertaste und linker Strg-Taste. Die Maus steuert die Blickrichtung. Escape beendet die Demo.

Die Szene zeigt das Terrain einer Seed-Welt. Die Engine verwendet den Weltgenerator und den Terrain-Mesh-Builder von FuhGlGraphics sowie den ForwardRenderer von FuhGLCore. Der Test `headless_application` prüft die Kamerabewegung bei 30, 60 und 144 FPS ohne Fenster. Für einen einzelnen Renderdurchlauf unterstützt das Beispiel `--once`.

[Pi-4-Prüfstand](docs/spikes/pi4.md) · [Pi-5-Hardwarebericht](docs/spikes/pi5.md) · [Entscheidungsvorlage](docs/adr/template.md)

## Gameplay-Entities

`fuhgame::entity::Registry` verwaltet generationengesicherte Handles, typisierte
Komponenten und dichte Mehrkomponenten-Abfragen. `SystemSchedule` ordnet feste,
variable und Render-Sync-Systeme. `SceneBindings` verknüpft sichtbare Entities
mit vorhandenen Szenenknoten, ohne einen zweiten Szenengraphen aufzubauen.
Die Synchronisation erfolgt zwischen Gameplay-Abfragen am Frame-Rand.
Siehe [ADR 001](docs/adr/001-entity-registry.md) für Lebensdauer und Grenzen.

## Begehbare Seed-Welt

`fuhgame_walk_world --seed 42` verwendet das ECS und den neuen Character Controller:
W/A/S/D laufen relativ zur Kamera; Leertaste springt, Maus dreht die Third-Person-Kamera,
Mausrad ändert deren Abstand und Escape beendet das Beispiel. Zwei sichtbare Boxen
zeigen Stufen- und Wandkollision. Der rote Platzhalter ist noch keine animierte Figur.
`--once` prüft die feste Spielsimulation und das Rendering des gebundenen Spielers.
Details und derzeitige Grenzen: [Kollisionsgrundlage](docs/adr/002-kinematic-character.md).


Mit `fuhgame_walk_world --seed 42 --streamed` werden Gebäude, Brücken,
Straßen, Felsen und Stadtflächen aus denselben Chunk-Daten wie die sichtbare
Geometrie kollidierbar. Ein Hintergrundjob bereitet den nächsten Chunk vor;
der Renderthread lädt ihn vollständig und aktiviert anschließend seine
Kollision. `--streamed --once` prüft die Variante auch unter Desktop-GL 3.1.
[ADR 003](docs/adr/003-streamed-collision.md) beschreibt die Grenzen.

## Player mit Geo-Welt

`fuhgame_player PROJECT_DIR` startet das Startlevel eines Projekts ohne Editor-Module. Er liest
dieselben Dokumente wie der Editor und baut die [Geo-Welt](docs/concepts/levels.md#geo-welt-v2)
des Levels (Gelände, Wasser, Straßen, Gebäude aus OpenStreetMap) mit `project::generateLevelWorld`.
Die Figur startet auf der nächsten Straße beim Platzierungspunkt mit der ID `spawn` (sonst bei
der Weltmitte). Steuerung wie in der begehbaren Seed-Welt. Kollision und Darstellung kommen aus
denselben gestreamten Chunks (`physics::StreamedScene`, etwa 128 m pro Chunk).

```sh
./build/fuhgame_player examples/geo_demo            # 195-m-Ausschnitt aus Plauen
./build/fuhgame_player examples/geo_demo --once     # Smoke-Test (CI, GL 3.1)
./build/fuhgame_player MeinProjekt --screenshot bild.ppm
```

Ein Level mit [Dungeon-Welt](docs/concepts/levels.md#dungeon-welt-v2) startet im Eingangsraum
eines generierten Dungeons (`fuhgame_player examples/dungeon_demo`); Böden und Wände kollidieren
als Dreiecke, Möbel und geschlossene Türen als Boxen. Taste E öffnet oder schließt die nächste Tür. Fackeln und Lampen
des Dungeons beleuchten die Szene; die Kamera blickt beim Start in die Spawn-Richtung. [Spawn-Regeln](docs/concepts/levels.md#spawn-regeln)
setzen Prefabs auf die Spawn-Sockel passender Räume.

Projekte mit eigener Geo-Welt entstehen im Editor mit `geo_import` und `project_save`. Ein Level
ohne Welt läuft auf einer flachen Grundfläche, die alle Platzierungen plus 32 Einheiten Rand
abdeckt (`runtime::buildPlayWorld`, z. B. `fuhgame_player examples/editor_demo`). Prefab-Platzierungen
werden materialisiert, haben aber noch keine sichtbaren Meshes. Im Editor startet „Play“
denselben Ablauf isoliert vom Dokument ([Play-Sitzung](docs/concepts/editor.md#play-sitzung)).

![Player in einem per geo_import geladenen Ausschnitt von Plauen](docs/images/m3-player-geo.png)

<sub>`fuhgame_player --screenshot` nach `geo_import` für `[12.125, 50.489, 12.145, 50.501]`, Zoom 15,
Grid 513 (1334 m Seitenlänge, Welt in 3,4 s gebaut), Mesa/EGL in einer Cloud-Sandbox. Die OSM-Daten
stammen aus der gespeicherten Overpass-Antwort in FuhGlGraphics (siehe [Editor](docs/concepts/editor.md#geo-import-overpass-api)).</sub>

Höhendaten: Terrain Tiles (AWS Open Data, Mapzen/Tilezen). Kartendaten © OpenStreetMap contributors, ODbL.



`--human` ersetzt den Platzhalter durch eine bekleidete, aus dem Seed
generierte Spielfigur. CPU-Skinning übernimmt den vorhandenen Human-Generator,
Rig und Gangzyklus aus FuhGlGraphics, ohne Compute-Shader. Animation und
Blickrichtung richten sich nach tatsächlich zurückgelegter Strecke; Stillstand
und Sprünge blenden in die Standpose. Die Kollisionsform bleibt unverändert.
Eine exakte Fußplatzierung auf unebenen Oberflächen und eigene Sprungclips
sind noch offen. Der gestreamte Avatar-Smoke auf Pi 5 ist bestanden; langfristige
Performance-Messungen stehen aus.

## Projektmanifest (M3)

Das [Projektmanifest v1](docs/concepts/project-manifest.md) speichert Projekt-ID,
Engine-Version, Startlevel, Modul- und Asset-Referenzen über dieselbe Headless-API
für Editor und Player. Der Loader validiert portable Pfade und versionierte Daten.
Die erste Editor-Shell nutzt dieses Manifest; weitere Projektfunktionen folgen.

## Komponenten und Prefabs (M3)

[Komponenten- und Prefab-Dokumente v1](docs/concepts/prefabs.md) unterstützen
versionierte Feldschemata, Standards, Varianten, logische Asset-Referenzen und
native ECS-Instanzen. Die Headless-Demos liefern reproduzierbare Entwicklungsnachweise.
Die Szenenmaterialisierung nutzt die vorhandenen `SceneBindings` und importierten
AssetDatabase-Daten; GPU-Fachadapter und Inspector-Oberfläche
bleiben weitere M3-Schritte.

## Level-Dokumente (M3)

[Level v1](docs/concepts/levels.md) speichert handgesetzte, generierte und
hybride Platzierungen mit stabilen IDs, Generatorversion, Seed und Overrides.
Der Startlevel wird über das Projektmanifest geladen und transaktional aus
Prefab-Dokumenten in die vorhandene Szene materialisiert. Fachgeneratoren
und weitere Editor-Funktionen folgen.

## FuhGameEditor (M3.4, erste Shell)

```sh
./build/fuhgame_editor examples/editor_demo
./build/fuhgame_editor --mcp examples/editor_demo
```

Projektbrowser, Platzhalter-3D-Viewport, Placement-Inspector, Manifest-Asset-Liste und dieselben validierten Commands für UI, Konsole und MCP. GL 3.3 für die GUI, kein GL-Kontext für MCP. Details und Grenzen: [Editor-Konzept](docs/concepts/editor.md).

