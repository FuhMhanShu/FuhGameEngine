# FuhGameEngine

A game engine based on [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics).

**Ziele:** genre-neutral (Action-RPG, Shooter, Adventure, Aufbau-Strategie), lauffähig auf rund sechs Jahre alter
Hardware und auf ARM (Raspberry Pi 4 oder höher), grundsätzlich hardwareschonend.

**Status:** M2-Grundlagen in Arbeit (ECS, erste Kollision und begehbare Seed-Welt). Die C++17-Bibliothek lässt sich als CMake-Paket installieren; die Pi-5-Weltdemo ist mit GL 3.1 hardwaregeprüft, die Pi-4-Abnahme bleibt offen. Die Anforderungen stehen in [docs/requirements.md](docs/requirements.md) (Entwurf v0.3, Deutsch).

> **Offene Hürde:** Der Raspberry Pi 4 bietet OpenGL ES 3.1 bzw. nicht-konformes Desktop-GL 3.1, FuhGlGraphics verlangt
> GL 3.3 Core. Siehe [Anforderungen, Abschnitt 4.3](docs/requirements.md#43-zielplattformen-und-hardware-tiers).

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


`--human` ersetzt den Platzhalter durch eine bekleidete, aus dem Seed
generierte Spielfigur. CPU-Skinning übernimmt den vorhandenen Human-Generator,
Rig und Gangzyklus aus FuhGlGraphics, ohne Compute-Shader. Animation und
Blickrichtung richten sich nach tatsächlich zurückgelegter Strecke; Stillstand
und Sprünge blenden in die Standpose. Die Kollisionsform bleibt unverändert.
Eine exakte Fußplatzierung auf unebenen Oberflächen und eigene Sprungclips
sind noch offen. Pi-5-Messungen für die Figur stehen aus.
