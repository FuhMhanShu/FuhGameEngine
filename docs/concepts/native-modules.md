# Externe native Gameplay-Module (TD-01A/B.1/B.2a)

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
Systeme auf dem bearbeiteten Level zu starten. Nur die 3D-Ansicht lässt sie einen Tick
auf einer eigenen Kopie laufen, um Modelle zu finden ([Meshes](meshes.md#modulmodelle-in-bauansicht-und-spieltest)). `game_play` und `game_step` verwenden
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

## Grafischer SDK-Host (TD-01B.1)

Ein separates Spiel muss die Player- und Editor-Implementierung nicht kopieren.
Das zusätzliche installierte Target `FuhGameEngine::fuhgame_hosts` enthält beide
Desktop-Oberflächen; der reine Headless-SDK bleibt davon unabhängig.
Mit `-DFUHGAME_BUILD_DESKTOP_HOSTS=OFF` lässt sich die Bibliothek abwählen.

```cmake
find_package(FuhGameEngine CONFIG REQUIRED)
add_executable(my_game main.cpp)
target_link_libraries(my_game PRIVATE FuhGameEngine::fuhgame_hosts)
```

Der [vollständige Launcher](../../examples/package_consumer/desktop_module.cpp)
registriert die Counter-Factory und das Fixed-System und ruft anschließend
`fuhgame::host::runPlayer(argc, argv, std::move(catalog))` oder
`fuhgame::host::runEditor(...)` aus `<fuhgame/host/desktop.hpp>` auf dem
UI-Thread auf. Das optionale `NativeModule::readout` liefert vom Spiel
berechnete, rein lesende HUD-Zeilen aus einer konstanten Registry. Die
gemeinsame `NativeModuleRun`-Instanz pro Spielsitzung erstellt initial eine
Momentaufnahme und aktualisiert sie nach jedem Fixed-Tick. Maximal acht
Zeilen insgesamt, je höchstens 120 UTF-8-Bytes, keine Steuerzeichen.
Fehler werden mit Moduldiagnose gemeldet; der Host stoppt bei einem
fehlgeschlagenen Tick. MCP `game_state` liefert die identischen Zeilen
unter `nativeReadout`. Ohne Play-Modus läuft keine native Spiellogik.

Die [Modulwerkstatt](../../examples/native_modules_demo/project.json) beginnt
mit dem Prefab-Startwert 5. Nach genau 60 Ticks zeigt sie 65. Ein lokaler Build
enthält den Launcher als `fuhgame_native_demo`:

```sh
./build/fuhgame_native_demo examples/native_modules_demo
./build/fuhgame_native_demo --editor examples/native_modules_demo
./build/fuhgame_native_demo --editor --mcp examples/native_modules_demo
```

Echte Framebuffer-Aufnahmen des Beispiels nach 60 Fixed-Ticks
(Linux/Mesa, keine UI-Mockups):

![Native Modul-HUD im linkbaren Player](../images/tutorial/native-linked-player.png)

![Dasselbe Modul im pausierten Editor-Play-Modus](../images/tutorial/native-linked-editor.png)

Der unveränderte Standard-Player und -Editor bleiben eigenständige
Programme mit leerem Modul-Katalog. Sie lehnen unbekannte Modul-IDs ab,
anstatt Code aus Projektdateien zu laden. Speichern und Laden gibt es im Player, sobald
jedes Modul seinen Zustand mitnehmen kann (nächster Abschnitt); im Editor bleiben sie für native Module aus.


### Gezeichnetes HUD

`NativeModule::hud` beschreibt die Anzeige, der Player zeichnet sie (`<fuhgame/hud/game_hud.hpp>`): Vorräte mit Bildern, Uhr,
Betriebsarten als Reiter, ein Feld für die Auswahl, bis zu neun Karten, Warnung und Sprechblasen. Menü und Endmeldung sehen dann
genauso aus. Alle Teile sind freiwillig. **Bilder, Schrift, Farben und Texte gehören dem Spiel**, die Engine bringt nur einen neutralen
Stil und eine Pixelschrift mit.

![Beispielmodul mit neutralem Stil](../images/tutorial/native-linked-player.png)

```cpp
module.hud = [](const entity::Registry& registry) {
    hud::GameHud hud;
    hud.stocks = {{"game.wood", 0, {{0, "wood-1"}, {10, "wood-2"}}, ""}}; // Wert aus game.json, das Bild wächst mit
    hud.modes = {{"build", "hammer", "Bauen", "B"}, {"walk", "boot", "Laufen", "L"}};
    hud.actions = {{"shed", "shed", "Schuppen", "", {{"game.wood", "wood-1", 12}}}};
    hud.style.panel = {.99f, .94f, .82f, 1.f}; // eigener Stil
    hud.damageNumbers = true;
    return hud;
};
module.hudPictures = [] {
    return std::vector{hud::HudPainter().capsule({.2f, .6f}, {.8f, .5f}, .15f, .15f, {.5f, .3f, .2f}).picture("wood-1")};
};
module.hudFont = mygame::font; // freiwillig, siehe unten
```

| Schnittstelle | Aufgabe |
| --- | --- |
| `hud::GameHud` | Inhalt, jeden Tick neu beschrieben; optionales `reticle`-Bild in der Fenstermitte |
| `hud::HudStyle` | Farben, Kantenbreite, Ecken, Deckkraft, Schatten, Druckpunkte, Größe |
| `hud::HudPicture`, `HudPainter` | Bilder: fertiges RGBA bis 128 Pixel oder im Code gemalt |
| `hud::meshPicture(mesh, name, 128, shot)` | Bild aus einem 3D-Modell (`fuhgame/hud/mesh_picture.hpp`): füllt das Quadrat, Licht von links oben, Umriss in Tusche. `HudShot` wählt Blickrichtung, Drehung und Rand |
| `hud::HudFont` | Schrift als ein Bild mit Maßen. `python3 tools/make_hud_font.py SCHRIFT.ttf font.hpp mygame "Lizenzzeile"` macht daraus einen Header für dein Spiel. Die Lizenz der Schrift gehört in dein Projekt |
| `runtime::Command{"hud.<id>"}` | Ein Knopf wurde gedrückt. `engine.follow` ist belegt: Die Kamera folgt der Figur `runtime::Hero` |

- `HudButton::wait` dunkelt eine Karte ab, solange man warten muss, `tint` färbt sie ein, etwa nach Seltenheit. `GameHud::details` zeigt über den
  Karten bis zu acht Zeilen Text, `HudInfo::progress` einen zweiten, dünnen Balken.
- Klicks auf die Anzeige erreichen die Welt nicht. Zu teure Karten zeigen den Preis in `danger` und bleiben klickbar, damit das Spiel antworten kann.
- **Anleitung** (`GameHud::guide`, `HudGuide`): ein Feld unter der Uhr mit Bild, Titel, bis zu vier Zeilen und einer Reihe Striche für den
  Fortschritt. Für Tutorials und Aufträge; was ein Schritt ist und wann er erledigt ist, weiß nur das Spiel.
- **Ego-Ausrüstung** (`GameHud::viewModel = HudViewModel{"tool", 0, 3.14f, 1.f, .4f, 1.25f}`): Name und Frame aus dem bestehenden Modellkatalog, Drehung in Radiant, sichtbare Modellhöhe, relative Fensterhöhe und Seitenverhältnis. Der Desktop-Player zeichnet das Modell beleuchtet mit seiner vorhandenen FigureView wie die Inventarfigur, in einem begrenzten unteren rechten Ausschnitt. Kein Weltobjekt, keine physikalische oder Trefferwirkung, keine Klickfläche. Die Mitte bleibt frei; hinter anderen HUD-Inhalten. Nur nichtstrategische Ego-Kamera ohne Menü, Zwischenszene, Endbanner, Tafel, Inventar oder Gespräch. Ohne HUD oder unter OpenGL 3.3 wird nichts gezeichnet; die normale Spielsteuerung bleibt unverändert. Kein zweiter Welt-Renderer, keine Weltlicht-/Tiefen-Interaktion oder Kamera-Knochenanimation. Framewechsel wählt das Spiel.
- **Mittelmarkierung** (`GameHud::reticle = HudReticle{"sight", 28.f}`): eigenes quadratisches transparentes Bild aus `NativeModule::hudPictures`, exakt in der Fenstermitte, proportional zur HUD-Größe. Keine Eingabefläche, keine Auswirkung auf Weltabfrage oder Treffer; ohne Opt-in unsichtbar. Tafel, Inventar, Gespräch, Endbanner, Menü und Zwischenszene gehen vor. Das Beispielmodul zeigt eine auffällige Testmarkierung.
- **Messbalken** (`GameHud::meters`, `HudMeter`): links unter den Vorräten, je mit Bild, Titel, Balken und Text darin. Ist `value` 1, leuchtet der
  Rand. `buttons` stehen darunter, einer je Zeile, etwa eine Auswahl, sobald der Balken voll ist.
- **Minikarte** (`GameHud::map`, `HudMap`): unten rechts, Norden oben. Den Grund malt der Host einmal je Level aus dem Laufgitter: begehbar hell, Gebäude
  und Wasser dunkel. Das Spiel nennt Marken (Punkt, Quadrat, Pfeil mit Blickrichtung) an einer Platzierung oder einem Punkt der Welt.
  - **Sicht:** Marken mit `sight` sehen so weit, Marken mit `unseen` erscheinen nur, solange eine davon sie sieht. Häuser verdecken dabei nichts.
  - **Alarm:** `alert` lässt einen Kreis ausgehen, einmal je Sekunde und ohne Blitzen. Liegt die Stelle außerhalb, bleibt die Marke am Rand.
  - **Ausschnitt:** `fit` nennt Platzierungen, die alle darauf passen müssen, sonst gelten `middle` und `radius`.
  - **Knopf:** Mit `button.id` ist die ganze Karte ein Knopf, etwa um sie zu vergrößern. Ohne `id` fängt sie Klicks nur ab.
  - Wege aus `RoutePreview` erscheinen von selbst (`routes`). Von vielen gleichen Marken auf einem Fleck wird eine gezeichnet, darum kostet auch eine
    Menge mit Tausenden wenig.
- **Tafel** (`GameHud::board`, `HudBoard`): verdeckt die ganze Anzeige mit einem Bild, Marken darauf, gepunkteten Wegen, Überschriften und rechts einem
  Feld mit Text und bis zu vier Knöpfen. Für Reisekarte, Levelauswahl, Fähigkeitenbaum oder eine Seite Geschichte. Das Spiel sagt, wann sie offen ist
  und was ein Klick bedeutet; solange sie da ist, erreicht kein Klick die Welt. Große Bilder (bis 2048 Pixel je Seite) lädt `hud::loadHudPicture(datei, name)`
  in `hudPictures`. Die Welt läuft weiter; wer die Zeit anhalten will, tut das im Modul.
- **Inventar** (`GameHud::inventory`, `HudInventory`): links eine Figur oder ein Gegenstand mit Plätzen (`slots`, Lage in 0..1), rechts eine Tasche aus
  Fächern, darin Stücke mit `x`, `y`, `w`, `h`, darunter Summen und Knöpfe. `verdict` setzt einen Pfeil an das Stück: besser oder schlechter.
  Mit `hero` steht die Heldin selbst in 3D zwischen den Plätzen, [mit allem, was sie trägt](tragen.md).
  Ein Klick sendet `hud.<id>`, ein Rechtsklick `hud.<id>.alt`. Was angelegt, gestapelt oder verkauft wird, entscheidet das Spiel.
- **Karte zu jedem Knopf** (`HudButton::tip`): erscheint über oder unter dem Knopf, auf dem die Maus oder der Zeiger des Gamepads ruht. Gilt für Karten,
  Reiter, die Ecke und Messbalken. Dieselbe `HudTip` wie im Inventar, also auch mit Vergleich vorher und nachher. Ohne `tip` erscheint nichts.
- **Vergleichskarte** (`HudInventory::Item::tip`, `HudTip`): erscheint neben dem Stück unter der Maus und bleibt immer im Fenster. `card` ist das Stück,
  `other` das getragene, `changes` je Zeile vorher, nachher, Unterschied und zwei Längen auf demselben Balken; `verdict` färbt grün oder rot.
  Leere `before` und `after` bedeuten: kommt ganz dazu oder fällt ganz weg.
- **Schadenszahlen** (`GameHud::damageNumbers`): Der Player erkennt Treffer daran, dass Leben sinkt (`runtime::DamageNumbers`); Waffen müssen nichts melden.
  Stetiger Schaden wird zusammengezählt. `Obstacle::top` sagt, wie hoch die Zahl steht.
- `readout` bleibt der Klartext für Protokoll, Tests und Editor. Der Editor zeichnet das HUD noch nicht.
- Alles liegt in einer Textur und wird in einem Zug gezeichnet. Ein lauffähiges Beispiel ist `examples/package_consumer/desktop_module.cpp`.

## Zustand über Level und Spielstände

```cpp
module.state.save = [](const entity::Registry& registry, bool leaving, Json& state, std::string& reason) {
    if (!leaving && night(registry)) { reason = "Speichern geht nur am Tag"; return false; }
    state.obj["day"] = ...;   // ein JSON-Objekt, Aufbau bestimmt das Modul
    return true;
};
module.state.load = [](entity::Registry& registry, const Json& state) { ... };
```

- `save` läuft bei einem Levelwechsel (`leaving`, nicht ablehnbar) und bei F5. Mit `false` und `reason` sieht der Spieler den Grund, ohne
  `reason` fragt der Host im nächsten Tick noch einmal, zum Beispiel während eine Zahlung läuft.
- `load` läuft vor dem ersten Tick des neuen Levels. `runtime::CurrentLevel` nennt Level, Dungeon ja oder nein und den Ankunftsort.
- `runtime::TravelRequest{level, at}` wechselt das Level im nächsten Tick, nachdem Gutschriften und Zahlungen verbucht sind. Mit `fresh`
  beginnen Spielvariablen, Timer und Gegenstände neu, etwa nach einem Tutorial; `save` entscheidet, was vom Modul mitkommt.
- Der Zustand liegt in `GameState::modules` und steht im Spielstand unter `game.modules`. Das Projekt braucht dafür eine `game.json`.
- Erzeugte NPCs, Geschosse und Fallen speichert der Host nicht. Das Modul legt sie neu an oder speichert nur in ruhigen Momenten.
- `NativeModule::openDoors` öffnet in Dungeons alle Türen von Anfang an, denn ein `runtime::Hero` öffnet keine.
- Das zuletzt verlassene Level bleibt im Speicher, der Rückweg baut es nicht neu.

## Native Modulwerte bearbeiten (TD-01B.2a)

Wähle ein Objekt mit einer nativen Komponente aus und öffne **Modulwerte**
im Objekt-Inspector. Die Liste zeigt die Eigenschaften des gewählten Objekts,
nicht den laufenden ECS-Zustand. Wähle eine Eigenschaft, ändere ihren Wert und
klicke **Wert übernehmen**. Ein Stern kennzeichnet einen eigenen Wert; mit
**Bausteinwert verwenden** übernimmt das Objekt wieder seinen Prefab- bzw.
Variantenwert. Die ursprüngliche Asset-Datei und andere platzierte Kopien
bleiben unverändert.

![Echte Editor-Aufnahme mit einem eigenen Counter-Startwert von 25](../images/tutorial/native-module-inspector.png)

Die Bedienung verwendet für Boolean eine Checkbox, für Asset-IDs eine
Projektasset-Auswahl, für Vec3 drei Zahlenfelder und für Zahlen/Text ein
Eingabefeld. Vorhandene Schemagrenzen werden angezeigt und beim Übernehmen
verbindlich geprüft. Native Asset-ID-Felder sind logische, gültige Projekt-
referenzen (die Quelldatei muss existieren); Grafik-Importe werden nicht
automatisch angefordert.

Die GUI und MCP arbeiten mit demselben transaktionalen Level-Befehl:

```text
native_inspect {"id":"counter"}
native_set_field {"id":"counter","entity":"base","component":"example.counter","field":"initial","value":25}
native_set_field {"id":"counter","entity":"base","component":"example.counter","field":"initial","value":null}
```

Der zweite Befehl erzeugt einen eigenen Startwert, der dritte entfernt ihn.
Änderungen sind rückgängig/wiederholbar und in `command_batch` zulässig.
Ungültige, fremde oder doppelte Felder, falsche Typen und unbekannte Assets
werden abgewiesen. `project_save` speichert ausschließlich die Level-Änderung;
beim nächsten Spielstart im Editor oder Player wird der neue Wert verwendet.
Ein bereits laufendes Spiel bleibt davon unberührt. Es werden nur Felder
bereits vorhandener, explizit verlinkter Modulkomponenten bearbeitet; neue
Komponententypen kommen weiterhin über das Prefab.

## Noch offen (TD-01B und folgende Pakete)

- Eigene, vom Modul registrierbare MCP-Tools bleiben TD-01B.2b; die schema-basierten Level-Befehle stehen bereits zur Verfügung.
  Der Player und die Editor-PlaySession teilen die native Runtime, aber
  noch nicht den gesamten eingebauten Spiel-/Render-Loop.
- Eigene Scene-/Render-/Input-Adapter, Ereignisse und Logikknoten sowie
  dynamische Prefab-/Collider-Instanziierung folgen (TD-01B/TD-02). Keine
  versteckten Änderungen an authored Levels oder neue Skript-Runtime.
- `PlaySession::save/load` (Editor) lehnt native Modulprojekte weiter ab. Levelwechsel mit Modulzustand gehen auch dort.
  Der bisherige Standard-Export wird deshalb ebenfalls abgewiesen. Modulversionen/Save-Erweiterungen und Export-Abnahme
  folgen ausdrücklich in TD-01B bzw. M9/M10.
- Native C++-Code bedeutet Host-Vertrauen, keine Sandbox. Nur der Host darf
  registrieren; ein Projekt kann unbekannte Module weder laden noch ausführen.

## Tests und SDK-Abnahme

- `project_native_modules`: Opt-in, Legacy-IDs, ungültige Module,
  unbekannte/mehrfach angeforderte IDs, Kollisionen und atomare Aktivierung,
  Prefab-Defaults, getrennte Registries und reproduzierbare Systemreihenfolge.
- Ebenda: `NativeState` speichern, ablehnen, vertagen, laden und fehlerhafter Zustand; `gameplay_world` prüft `GameState::modules`.
- `runtime_native_module_host`: tatsächliche Level-Materialisierung durch
  einen verlinkten Editor-/Game-Host, Play/Step (MCP)/Pause/Restart, unveränderter
  Editorzustand, Ablehnung von unbekannten Modulen, unvollständigem Save/Load
  und Standard-Export; Ausnahme beendet den Run. Native Inspector-Tests prüfen
  alle Feldtypen, Variantenvererbung, ungültige Werte, Undo/Redo, Batch,
  Duplikate, Play-Isolation, Speichern und Wiederöffnen.
- `installed_native_module`: derselbe Host wird vom eigenständig konfigurierten
  CMake-Consumer gegen die installierten SDK-Header und Bibliotheken gebaut.

- `runtime_native_desktop` und `installed_native_desktop`: der verlinkte
  Launcher lädt die Modulwerkstatt via MCP, führt 60 Ticks aus und prüft
  die HUD-Werte. Der Engine-Test prüft zusätzlich die Ablehnung im
  Standard-Player. Linux-CI rendert beide Oberflächen und den nativen
  Inspector, prüft die gespeicherte Instanzänderung im Player (85 nach
  60 Ticks bei Startwert 25) und den GUI-Reset.

Nach dem Engine-Build:

```sh
ctest --test-dir build -R 'native_module|native_desktop' --output-on-failure
cmake --install build --prefix "$PWD/build/sdk"
cmake -S examples/package_consumer -B build/consumer -DCMAKE_PREFIX_PATH="$PWD/build/sdk"
cmake --build build/consumer
ctest --test-dir build/consumer --output-on-failure
```

TD-01A und der MCP-Test bleiben GL-frei. TD-01B.1/B.2a ergänzen den grafischen Nachweis.

## Ladebildschirm

Während ein Level entsteht, zeigt der Player ein Bild mit Fortschrittsbalken: beim Start, beim Levelwechsel, beim Laden eines Spielstands und bei einem neuen Spiel.
Ohne eigene Angaben stehen dort der Projektname und der Balken. Ein Spiel liefert mehr:

```cpp
module.loading = [folder](const project::LoadingLevel& level) {
    hud::HudLoading view;
    view.title = "Hafen";
    view.subtitle = "Zweiter Tag";
    view.hint = "Tipp: Nachts ist der Kran unbewacht.";
    view.image = hud::loadHudPicture((folder / "laden" / (level.id + ".jpg")).string(), "laden");
    return view;
};
```

- **Aufruf:** bevor das Level gebaut wird. Bekannt sind nur seine Kennung und ob es aus einem Spielstand kommt (`restored`).
- **Bild:** füllt das Fenster, was übersteht, wird an beiden Seiten abgeschnitten. Fehlt es, bleibt der Grund dunkel. `HudLoading::style` bestimmt die Farben, die Schrift kommt aus `hudFont`.
- **Balken:** sechs Schritte, gewichtet nach gemessener Dauer (`runtime::LoadingProgress`). Er läuft nie zurück.
- **Schneller wechseln:** Modelle des Projekts und die Bilder des HUD bleiben zwischen den Leveln auf der Grafikkarte. Nur Modelle, die ein System in einem Level selbst anlegt, entstehen neu.
- **Prüfen:** `--once` schreibt die Dauer jedes Schritts (`Loading adorf: world 910 ms …`), `--loading-shot BILD.ppm` nimmt den Ladebildschirm auf.


## Quest-Knoten (QE-02C.2)

Ein Modul kann eigene, versionierte Spezialisierungen der bestehenden
Flow-Knoten registrieren. Die IDs sind im Namespace des Moduls; das
Projekt muss das Modul wie gewohnt im Manifest auswählen.

```cpp
module.id = "native.example";
module.questNodes.push_back({"native.example.has-key", 1, "objective"});
module.questObjectiveReaders["native.example.has-key"] =
    [](const project::NativeQuestObjectiveContext& context) -> std::optional<bool> {
        // Read-only existing rule state / inventory / ECS, no new state store.
        if (context.ruleValue("game.health").value_or(0) > 0 &&
            context.itemCount("key") >= 1)
            return true;
        return std::nullopt;
    };
```

Der Questgraph nutzt `"kind":"objective"` und
`"extension":{"id":"native.example.has-key","version":1}`.
Der Reader läuft nur bei einer wartenden Instanz im gültigen Fixed-Tick,
nach der bestehenden Gameplay-Simulation. Das Ergebnis wird als
aktivierungsgebundenes Objective-Signal verarbeitet; Reader ändern
keine Spielwerte oder Komponenten und behalten keine Kontextreferenzen.
Spezialisierte Branch-/Wait-Knoten behalten ihre Built-in-Ausführung.
Die Auswahl aus `NativeModuleCatalog::questNodes` liefert den
Knotenkatalog für künftiges Authoring und strikte Prüfung.
[Format, Lebenszeit und Grenzen](quest-graph.md#native-flow-deskriptoren-und-objective-reader-qe-02c2).
