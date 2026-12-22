# Externe native Gameplay-Module (TD-01A)

Ein Spiel kann in einem eigenen Repository ein CMake-Projekt sein und
FuhGameEngine über `find_package(FuhGameEngine CONFIG REQUIRED)` sowie
`FuhGameEngine::fuhgameengine` einbinden. TD-01A macht die vorhandenen
ECS-, Prefab- und Fixed-Tick-Schnittstellen gemeinsam als opt-in Modul nutzbar.
Es gibt **keinen** dynamischen Plugin-Loader und keine
genregebundenen Komponenten im Engine-Kern.

## Zwei Ebenen: Dokument und vertrauenswürdiger Host

- `project.json` enthält beispielsweise `"modules": ["native.example-counter"]`.
  Der neue Namensraum `native.` kennzeichnet Module, die der Host explizit
  bereitstellen muss. Der übrige Teil der ID folgt den bestehenden ID-Regeln.
  Bisherige Moduleinträge ohne diesen Präfix bleiben Metadaten.
- Der externe C++-Host registriert das Modul **vor** der Sitzung über
  `project::NativeModuleCatalog::add` aus
  `<fuhgame/project/native_modules.hpp>`. Kein globales Register und kein
  Dateipfad, Bibliotheksname oder ausführbarer Text aus dem Manifest.
- Aktivierung in der Manifestreihenfolge komponiert zuerst isoliert die
  nativen Komponentenschemata und eine frische Systemliste. Fehlende Module,
  doppelte IDs, kollidierende Schema-/Systemnamen und ungültige Schemata
  werden mit Diagnose abgewiesen; beide bisherigen Ausgaben bleiben erhalten.
  Für gleiche Systemprioritäten gilt die bestehende Einfügereihenfolge des
  `SystemSchedule`. In TD-01A sind ausschließlich Fixed-Systeme erlaubt.

## Beispiel: separates Spiel

```cmake
cmake_minimum_required(VERSION 3.20)
project(MyGame LANGUAGES CXX)
find_package(FuhGameEngine CONFIG REQUIRED)
add_executable(my_game main.cpp)
target_link_libraries(my_game PRIVATE FuhGameEngine::fuhgameengine)
```

Der vollständige ausführbare Beispiel-Host
[`examples/package_consumer/native_module.cpp`](../../examples/package_consumer/native_module.cpp)
definiert eine eigene typisierte Counter-Komponente, deren Startwert in einem
normalen Prefab konfigurierbar ist. Eine native Factory erhält die durch die
vorhandene Schema-API normalisierten Felder, ein Fixed-System erhöht den
Wert. Aus dem Katalog entstehen zwei isolierte Sitzungen:

```cpp
fuhgame::project::NativeModuleCatalog catalog;
// register a NativeModule with its component schemas, factories and systems
// catalog.add(module, error); // false => report diagnostic, do not launch
fuhgame::editor::Session editor(catalog);
fuhgame::runtime::PlaySession game(catalog);
```

`editor.open(...)` materialisiert auch native Prefab-Komponenten, ohne deren
Systeme in der Bauansicht zu starten. `game_play` und `game_step` verwenden
die gleich registrierte PlaySession im Editor. Ein eigenständig verlinkter
Headless-Host kann dagegen direkt `game.start(...)` und `game.step(...)` aufrufen.
Der Hostkatalog wird beim Bau einer Sitzung kopiert und jede Aktivierung
erzeugt neue Schemas/Schedule/ECS-Instanzen. Der Fixed-Tick wird nach der
eingebauten Spielsimulation und Pose-Synchronisierung ausgeführt; er endet
bei Spielende oder Levelwechsel. Pause hält die automatischen Ticks an,
ein expliziter Debug-Schritt bleibt möglich.

Trusted C++-Callbacks müssen die Verträge der ECS-Registry und Prefab-Factories
einhalten. Eigene Laufzeitdaten liegen in den Modulkomponenten, nicht in
globalen oder geteilten Zuständen. Komponenten und eigene ECS-only-Entities
dürfen verändert werden, Engine-Entities und Engine-Komponenten dürfen nicht
entfernt oder verändert werden. Keine Registry-Referenzen über einen Callback
hinaus behalten; keine rekursiven Hostaufrufe. Ausnahmen in einem native
Fixed-System stoppen die angefangene Sitzung mit Diagnose, weil ein teilweise
ausgeführter Tick nicht atomar zurückgerollt werden kann.

## Noch offen (TD-01B und folgende Pakete)

- Der unveränderte Standard-Player und -Editor können keinen externen Code
  nachladen. Der Standard-Player lehnt native Modulprojekte ausdrücklich ab.
  Ein eigener grafischer Host und der gemeinsame vollständige Player-Adapter
  sind Folgeschritte; der native Headless-Editorhost unterstützt schon die
  üblichen Play-/Step-Commands, aber noch keinen generischen Modul-Inspector
  oder eigens registrierte MCP-Tools.
- Eigene Scene-/Render-/Input-Adapter, Ereignisse und Logikknoten sowie
  dynamische Prefab-/Collider-Instanziierung folgen (TD-01B/TD-02). Keine
  versteckten Änderungen an authored Levels oder neue Skript-Runtime.
- Custom-Moduldaten werden noch nicht serialisiert. `PlaySession::save/load`
  lehnt native Modulprojekte ab, statt eine unvollständige Speicherung
  vorzutäuschen. Restart/Levelwechsel erstellen den Modulzustand neu;
  `keepLevels` ist für native Moduldaten noch nicht implementiert.
  Der bisherige Standard-Export wird deshalb ebenfalls abgewiesen. Eigene
  grafische Player, Modulversionen/Save-Erweiterungen und Export-Abnahme
  folgen ausdrücklich in TD-01B bzw. M9/M10.
- Native C++-Code bedeutet Host-Vertrauen, keine Sandbox. Nur der Host darf
  registrieren; ein Projekt kann unbekannte Module weder laden noch ausführen.

## Tests und SDK-Abnahme

- `project_native_modules`: Opt-in, Legacy-IDs, ungültige Module,
  unbekannte/mehrfach angeforderte IDs, Kollisionen und atomare Aktivierung,
  Prefab-Defaults, getrennte Registries und reproduzierbare Systemreihenfolge.
- `runtime_native_module_host`: tatsächliche Level-Materialisierung durch
  einen verlinkten Editor-/Game-Host, Play/Step (MCP)/Pause/Restart, unveränderter
  Editorzustand, Ablehnung von unbekannten Modulen, unvollständigem Save/Load
  und Standard-Export; Ausnahme beendet den Run.
- `installed_native_module`: derselbe Host wird vom eigenständig konfigurierten
  CMake-Consumer gegen die installierten SDK-Header und Bibliotheken gebaut.

Nach dem Engine-Build:

```sh
ctest --test-dir build -R 'native_module' --output-on-failure
cmake --install build --prefix "$PWD/build/sdk"
cmake -S examples/package_consumer -B build/consumer -DCMAKE_PREFIX_PATH="$PWD/build/sdk"
cmake --build build/consumer
ctest --test-dir build/consumer --output-on-failure
```

TD-01A ist eine GL-freie Schnittstelle; es gibt noch keine neue visuelle
Editor-Funktion. Die Tests sind ihr reproduzierbarer Funktionsnachweis.
