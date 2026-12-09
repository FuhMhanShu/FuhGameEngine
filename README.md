# FuhGameEngine

A game engine based on [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics).

**Ziele:** genre-neutral (Action-RPG, Shooter, Adventure, Aufbau-Strategie), lauffähig auf rund sechs Jahre alter
Hardware und auf ARM (Raspberry Pi 4 oder höher), grundsätzlich hardwareschonend.

**Status:** M0 in Arbeit. Die C++17-Bibliothek lässt sich als CMake-Paket installieren und über ein eigenständiges Beispiel ohne Grafikfenster prüfen. Die Anforderungen stehen in [docs/requirements.md](docs/requirements.md) (Entwurf v0.3, Deutsch).

> **Offene Hürde:** Der Raspberry Pi 4 bietet OpenGL ES 3.1 bzw. nicht-konformes Desktop-GL 3.1, FuhGlGraphics verlangt
> GL 3.3 Core. Siehe [Anforderungen, Abschnitt 4.3](docs/requirements.md#43-zielplattformen-und-hardware-tiers).

> **Lizenzhinweis:** FuhGlGraphics steht unter einer Source-Available-Lizenz (kommerzielle Nutzung nur nach
> Vereinbarung, Attribution Pflicht). Sie gilt auch für Spiele, die FuhGameEngine nutzen. Siehe
> [Anforderungen, Abschnitt 4.2](docs/requirements.md#42-lizenz-klärung-nötig--siehe-lic-1).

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
