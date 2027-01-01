# FuhGameEngine für Entwickler

Diese Seite ist für Leute, die die Engine selbst bauen, erweitern oder in eigenen C++-Code
einbinden. Wer nur Spiele im Editor bauen möchte, startet mit den [Tutorials](README.md).

**Ziel:** eigene Spiele verschiedener Genres entwickeln – Action-RPG, Shooter,
Adventure, Aufbau-Strategie und weitere – mit handgebauten, prozeduralen oder
hybriden Levels. Der Engine-Kern bleibt genre-neutral; optionale Module und
FuhGameEditor bilden eine durchgängige Entwicklungsumgebung. Ressourcenschonung
und ARM (Raspberry Pi 5) bleiben Kernziele; der Pi 4 ist optional.

**Aktueller Stand:** M2-Grundlagen (ECS, erste Kollision, begehbare Seed-Welt)
sind auf dem Raspberry Pi 5 mit Desktop-GL 3.1 auf V3D funktional geprüft.
Die Bibliothek ist als CMake-Paket installierbar. Vollständige Performance-Abnahmen
bleiben offen; der Pi 4 hat sehr niedrige Priorität. Projektmanifest, Prefab-Schemata,
Level-Dokumente, Editor mit Dungeon-Generator und Player sind vorhanden;
visuelles Scripting, Fach-Editoren und Gameplay-Module sind geplant.

## Planung und Konzepte

- [Roadmap M0–M10](roadmap.md) – Prioritäten, Lieferkriterien und M3-Arbeitsfolge
- [Anforderungen v0.4](requirements.md) – Architektur, IDs, Tests, Hardware-Tiers
- [FuhGameEditor](concepts/editor.md) – Befehle, Datenfluss, Play-Sitzung, Geo-Import
- [Referenzprojekte](reference-projects.md) – Seed-Welt, Dungeon-Action-RPG und Genre-Proben
- [Test- und Abnahmenachweise](traceability.md) – belegter Stand und offene Anforderungen
- [ADR 004](adr/004-editor-first.md) – Entscheidung für frühe Werkzeuge und Genre-Neutralität
- [CSG-Meshes](concepts/csg-meshes.md) – komplexe NPCs und andere Formen aus einfachen Körpern
- [Meshes eines Spiels](concepts/meshes.md) – Modelle aus Spielmodulen ansehen und ändern, GLB-Dateien importieren
- [LOD](concepts/lod.md) – Detailstufen für Meshes und Landschaften
- [Anleitung für KI-Helfer](../AGENTS.md) – gilt für alle KI-Modelle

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
Für fehlende Pakete lädt es die in der [CMake-Konfiguration](../CMakeLists.txt) festgelegten Git-Commits.
Bei getrennt installierten Abhängigkeiten müssen deren Installationspräfixe auch für das Beispiel auffindbar sein.

## Eigenständige native Spielprojekte (TD-01A)

Ein separates CMake-Projekt kann eigene ECS-Komponenten und feste Gameplay-Systeme
über einen explizit registrierten `NativeModuleCatalog` bereitstellen. Die
Konstruktoren von `editor::Session` und `runtime::PlaySession` akzeptieren denselben
Katalog; `project.json` wählt registrierte `native.*`-Module aus. Unbekannte
native Module werden nicht geladen. Der installierte Package-Consumer
testet diesen echten Host unabhängig vom Engine-Quellbaum. Der allgemeine
grafische Player, eigene Modul-MCP-Tools, Save/Export folgen in TD-01B.

[Anleitung und ausführbares Beispiel](concepts/native-modules.md).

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

[Pi-4-Prüfstand](spikes/pi4.md) · [Pi-5-Hardwarebericht](spikes/pi5.md) · [Entscheidungsvorlage](adr/template.md)

## Gameplay-Entities

`fuhgame::entity::Registry` verwaltet generationengesicherte Handles, typisierte
Komponenten und dichte Mehrkomponenten-Abfragen. `SystemSchedule` ordnet feste,
variable und Render-Sync-Systeme. `SceneBindings` verknüpft sichtbare Entities
mit vorhandenen Szenenknoten, ohne einen zweiten Szenengraphen aufzubauen.
Die Synchronisation erfolgt zwischen Gameplay-Abfragen am Frame-Rand.
Siehe [ADR 001](adr/001-entity-registry.md) für Lebensdauer und Grenzen.

## Begehbare Seed-Welt

`fuhgame_walk_world --seed 42` verwendet das ECS und den neuen Character Controller:
W/A/S/D laufen relativ zur Kamera; Leertaste springt, Maus dreht die Third-Person-Kamera,
Mausrad ändert deren Abstand und Escape beendet das Beispiel. Zwei sichtbare Boxen
zeigen Stufen- und Wandkollision. Der rote Platzhalter ist noch keine animierte Figur.
`--once` prüft die feste Spielsimulation und das Rendering des gebundenen Spielers.
Details und derzeitige Grenzen: [Kollisionsgrundlage](adr/002-kinematic-character.md).


Mit `fuhgame_walk_world --seed 42 --streamed` werden Gebäude, Brücken,
Straßen, Felsen und Stadtflächen aus denselben Chunk-Daten wie die sichtbare
Geometrie kollidierbar. Ein Hintergrundjob bereitet den nächsten Chunk vor;
der Renderthread lädt ihn vollständig und aktiviert anschließend seine
Kollision. `--streamed --once` prüft die Variante auch unter Desktop-GL 3.1.
[ADR 003](adr/003-streamed-collision.md) beschreibt die Grenzen.

## Player mit Geo-Welt

`fuhgame_player PROJECT_DIR` startet das Startlevel eines Projekts ohne Editor-Module. Er liest
dieselben Dokumente wie der Editor und baut die [Geo-Welt](concepts/levels.md#geo-welt-v2)
des Levels (Gelände, Wasser, Straßen, Gebäude aus OpenStreetMap) mit `project::generateLevelWorld`.
Die Figur startet auf der nächsten Straße beim Platzierungspunkt mit der ID `spawn` (sonst bei
der Weltmitte). Steuerung wie in der begehbaren Seed-Welt. Kollision und Darstellung kommen aus
denselben gestreamten Chunks (`physics::StreamedScene`, etwa 128 m pro Chunk). Fernes Gelände wird
gröber gezeichnet, `--object-lod 2|3` vereinfacht auch Gebäude und Pflanzen ([LOD](concepts/lod.md)). Unter OpenGL 3.3, etwa auf dem
Raspberry Pi 5, ist `3` der Standard; `--object-lod 1` schaltet es ab.
Mit Strategiekamera (`runtime::StrategyView`) lädt zusätzlich das Gelände um den Punkt, auf den sie
schaut. Die Umgebung der Figur bleibt geladen, der Speicherbedarf steigt dadurch bis aufs Doppelte.

```sh
./build/fuhgame_player examples/geo_demo            # 195-m-Ausschnitt aus Plauen
./build/fuhgame_player examples/geo_demo --once     # Smoke-Test (CI, GL 3.1)
./build/fuhgame_player MeinProjekt --screenshot bild.ppm
```

Ein Level mit [Dungeon-Welt](concepts/levels.md#dungeon-welt-v2) startet im Eingangsraum
eines generierten Dungeons (`fuhgame_player examples/dungeon_demo`); Böden und Wände kollidieren
als Dreiecke, Möbel und geschlossene Türen als Boxen. Taste E öffnet oder schließt die nächste Tür. Fackeln und Lampen
des Dungeons beleuchten die Szene; die Kamera blickt beim Start in die Spawn-Richtung. [Spawn-Regeln](concepts/levels.md#spawn-regeln)
setzen Prefabs auf die Spawn-Sockel passender Räume.

Projekte mit eigener Geo-Welt entstehen im Editor mit `geo_import` und `project_save`. Ein Level
ohne Welt läuft auf einer flachen Grundfläche, die alle Platzierungen plus 32 Einheiten Rand
abdeckt (`runtime::buildPlayWorld`, z. B. `fuhgame_player examples/editor_demo`). Prefab-Platzierungen
werden materialisiert; sichtbar sind Epochen-Dinge (`prop.period`), Körper (`physics.body`) und
Figuren (`npc.agent`), andere Prefabs haben noch keine Meshes. Im Editor startet „Spielen“
denselben Ablauf isoliert vom Dokument ([Play-Sitzung](concepts/editor.md#play-sitzung)).

### Spiele: Regeln, Spielstände, Figuren

Levels mit `logic` haben Werte, Timer und Wenn-dann-Regeln; der Player zeichnet das HUD
(Werte oben links, Meldungen unten, Sieg-/Niederlage-Banner) und hält nach Spielende die
Eingabe an. Tasten: **R** neu (nicht mit einem Spielmodul, dem gehören alle Buchstaben), **F5** Schnellspeichern (Slot `quick`), **F9** laden, **F11** Vollbild, **E** Tür und benutzen, **1–9** Gegenstände,
**C** Kamera, **Esc** Pausenmenü. Beim Start zeigt der Player ein Startbild mit Spielname und
Engine-Nennung (`runtime::PlayMenu`, gezeichnet von `PlayHud::drawMenu`); hinter einem Menü steht
die Simulation still. `--menu title|pause|settings|graphics|comfort` zusammen mit `--once`/`--screenshot` öffnet das Menü
nach dem Smoke-Lauf (CI, Bilder für die Doku). Figuren (`npc.agent`) laufen auf einem Navigationsgitter. Mit `--once` gibt der
Player Regelzahl, Ergebnis und Figuren aus (CI). Ein Spiel aus mehreren Leveln (`levels`,
`game.json`) prüft der Player beim Start ganz und wechselt Level im selben Fenster; `--level ID`
startet ein anderes Level des Spiels ([Spiel über mehrere Level](concepts/game-world.md)).

```sh
./build/fuhgame_player examples/treasure_hunt   # Schatzsuche: Laternen sammeln, 90 s
./build/fuhgame_player examples/night_watch     # Nachtwache: an zwei Wachen vorbei
./build/fuhgame_player examples/castle_quest    # Burgabenteuer: zwei Level, Schlüssel, Leben, Heiltrank
```

Format, Laufzeitreihenfolge, Speicherformat und Grenzen: [Spiellogik, Spielstände und
Figuren](concepts/game-logic.md). Spielstände liegen im Benutzerordner (`FUHGAME_SAVE_DIR`
überschreibt ihn).

### Spiel exportieren

`project_export {"folder": "/abs/pfad"}` (GUI: **Weitergeben**) schreibt einen Spielordner mit
`fuhgame_player`, `game/`, `start.sh`, `start.bat`, `LIESMICH.txt` und `licenses/`. Der Editor
nimmt Player und Lizenzen aus seinem eigenen Build-Ordner: Ein Post-Build-Schritt kopiert
`LICENSE`, `LICENSING.md`, `THIRD_PARTY.md`, `licenses/` und die Lizenzen aus `third_party/` nach
`<build>/licenses`. Ohne Argument startet `fuhgame_player` den Ordner `game/` neben sich.
Kern: `project::exportProject` in `include/fuhgame/project/project_export.hpp`; Test
`project_export`. Bedienung: [Tutorial 27](tutorials/27-weitergeben.md).

```sh
./build/fuhgame_player              # im exportierten Ordner: startet game/
```

![Player in einem per geo_import geladenen Ausschnitt von Plauen](images/m3-player-geo.png)

<sub>`fuhgame_player --screenshot` nach `geo_import` für `[12.125, 50.489, 12.145, 50.501]`, Zoom 15,
Grid 513 (1334 m Seitenlänge, Welt in 3,4 s gebaut), Mesa/EGL in einer Cloud-Sandbox. Die OSM-Daten
stammen aus der gespeicherten Overpass-Antwort in FuhGlGraphics (siehe [Editor](concepts/editor.md#geo-import-overpass-api)).</sub>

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

Das [Projektmanifest v1](concepts/project-manifest.md) speichert Projekt-ID,
Engine-Version, Startlevel, Modul- und Asset-Referenzen über dieselbe Headless-API
für Editor und Player. Der Loader validiert portable Pfade und versionierte Daten.
Die erste Editor-Shell nutzt dieses Manifest; weitere Projektfunktionen folgen.

## Komponenten und Prefabs (M3)

[Komponenten- und Prefab-Dokumente v1](concepts/prefabs.md) unterstützen
versionierte Feldschemata, Standards, Varianten, logische Asset-Referenzen und
native ECS-Instanzen. Die Headless-Demos liefern reproduzierbare Entwicklungsnachweise.
Die Szenenmaterialisierung nutzt die vorhandenen `SceneBindings` und importierten
AssetDatabase-Daten; GPU-Fachadapter und Inspector-Oberfläche
bleiben weitere M3-Schritte.

## Level-Dokumente (M3)

[Level v1](concepts/levels.md) speichert handgesetzte, generierte und
hybride Platzierungen mit stabilen IDs, Generatorversion, Seed und Overrides.
Der Startlevel wird über das Projektmanifest geladen und transaktional aus
Prefab-Dokumenten in die vorhandene Szene materialisiert. Fachgeneratoren
und weitere Editor-Funktionen folgen.

## FuhGameEditor

```sh
./build/fuhgame_editor                       # Startseite: neues Projekt oder öffnen
./build/fuhgame_editor examples/editor_demo
./build/fuhgame_editor --mcp examples/editor_demo
```

Deutsche Oberfläche mit Szene, Bausteinen, 3D-Ansicht, Reitern für Objekt, Welt (Dungeon-Generator), Räume, Dinge (Epochen-Objekte), Spiel (Körper, Zonen, Figuren, Verbindungen, Ziele, Spielregeln), Physik, Orte (Geo-Import), Effekte, Meshes und Klänge sowie Meldungen und Befehlszeile. UI, Konsole und MCP nutzen dieselben validierten Commands. GL 3.3 für die GUI, kein GL-Kontext für MCP. Bedienung: [Tutorials](README.md); Befehle, Datenfluss und Grenzen: [Editor-Konzept](concepts/editor.md).


## NPCs zur Laufzeit (TD-02, erster Teil)

Ein natives Modul legt eine eigene Entity mit `runtime::SpawnRequest` oder `DespawnRequest`
an (`<fuhgame/runtime/spawn.hpp>`), Player und [Editor-Spieltest](concepts/meshes.md#modulmodelle-in-bauansicht-und-spieltest) führen das nach dem Tick aus. Offen:
andere Objekte als NPCs, Rückmeldung an das Modul.

## Laufwege und Spielwerte (TD-04, erster Teil)

`SpawnRequest::route` nennt Ziele in Reihenfolge; am Ende meldet der Player `Arrived`.
`VariableRequest` ändert eine Regelvariable (z. B. `game.lives`). `--ticks N` simuliert
N Ticks ohne Fenster.

**Hindernisse:** `runtime::Obstacle{at, halfX, halfZ}` sperrt den Weg an einer Platzierung, solange die Entity lebt, gedreht
wie die Platzierung. NPCs planen sofort neu. Alle NPCs mit demselben Ziel teilen sich ein Wegfeld (`NavGrid::buildField`),
das nur nach einer Änderung neu entsteht; einzelne Wegsuchen je NPC fallen auf Routen weg. Ohne freien Weg bleiben sie
stehen. Mit `Obstacle::health` lässt es sich einschlagen: NPCs mit `SpawnRequest::strength` gehen zum schwächsten Hindernis,
wenn der freie Weg mehr als etwa `detour` Meter länger ist, verteilen sich davor und spielen `arriveModel`. Bei 0 kommt `Broken`,
das Modul entfernt dann das Hindernis. Der Schaden steht laufend in `health`. Die Spielfigur hält ein `Obstacle` nicht auf. `runtime::RoutePreview{from, route}` zeigt den Weg als Pfeile am Boden, auch mehrere zugleich (je Weg eine Entität).
`Obstacle::gap` lässt in der Mitte eine Durchfahrt dieser halben Breite frei (offenes Tor); die Seiten bleiben zu. Player und
Editor-Spieltest nutzen dafür dieselbe Klasse `runtime::Obstacles`.

**Wasser:** Flüsse und Seen der Geo-Daten sind nicht begehbar, sobald sie tiefer als 0,1 m sind (`NavGrid::wade`); Brücken
darüber schon. `--ticks` meldet am Ende `NPC steps into water or walls: 0`. Eine andere Zahl ist ein Fehler.

## Angriffe (TD-05, erster Teil)

Ein Modul legt `runtime::Attacker` an (Ort, Reichweite, Schaden, Abstand). NPCs mit
`SpawnRequest::health > 0` werden getroffen und als `Defeated` gemeldet
(`<fuhgame/runtime/combat.hpp>`). Offen: Teams, Heilung, weitere Statuswirkungen.

- **Geschosse:** Mit `speed` fliegt ein Geschoss (Modell `projectile`, Flughöhe `arc`) und trifft erst bei der Ankunft. Beim
  Einschlag spielt einmal das Modell `impact`; ohne Modell blitzt es wie bisher.
- **Fläche:** `splash` trifft alle im Umkreis und zielt dorthin, wo das Ziel dann sein wird. Ohne `splash` folgt das Geschoss
  seinem Ziel. `minRange` schließt Nahes aus, `strongest` nimmt den Gegner mit dem meisten Leben statt des vordersten.
- **Verlangsamen:** `slow` (Anteil) und `slowSeconds`. Die stärkste Wirkung zählt. Der Player färbt Gebremste blau.
- **Fernkampf von NPCs:** Mit `SpawnRequest::ranged` bleibt ein NPC stehen, sobald ein `Obstacle` mit `target` und Leben in
  Reichweite ist, und bewirft es, bis es fällt (`Broken`). Dabei spielt `arriveModel`, eine Runde je Wurf, Beginn beim Loslassen.
- **Belagerung:** `RangedAttack::walls` zielt auch auf jedes andere `Obstacle` mit Leben. Mit `cargoEvery` trägt jeder n-te Wurf das Modell
  `cargo` um `cargoPast` Meter über das Ziel hinweg. Er schadet niemandem und meldet beim Aufkommen `Landed` (Werfer, Ort). Das Modul kann
  dort mit `SpawnRequest::point` einen NPC erscheinen lassen. Ist dahinter kein freier Boden mit Weg zum Ziel, fliegt ein gewöhnlicher Stein.
  Nach `rounds` Würfen (0 = nie) ist die Munition verschossen, und er läuft weiter zum Ziel.
- **Bosse:** `reportHurt` meldet nach jedem Treffer das restliche Leben (`Hurt`). `ChangeRequest` ändert Tempo und Stärke,
  `SpawnRequest::near` stellt Verstärkung neben einen NPC und gibt ihr dessen restlichen Weg.
- **Platzen:** Mit `SpawnRequest::burst` (Umkreis, Schaden, Modell) platzt ein NPC, wenn er besiegt wird. Das trifft andere NPCs und
  jedes `Obstacle` mit Leben in Reichweite und kann weitere Platzer auslösen. Kommt er ans Ziel, platzt er nicht.
- **Aura:** Mit `SpawnRequest::aura` (Umkreis, `speed`, `strength`, `armour`) reißt ein NPC die anderen um sich herum mit, zum Beispiel ein Trommler:
  Sie gehen schneller, schlagen härter zu oder nehmen weniger Schaden. Er selbst hat nichts davon. Von mehreren zählt je Wert der beste.
- **Feuer:** `runtime::Fire` ist eine brennende Stelle, rund (`radius`) oder als Rinne (`halfX`, `halfZ`, gedreht wie die Platzierung). Wer hineintritt,
  brennt nach den Werten in `flames` weiter: `seconds` lang, `damage` je Sekunde. Mit `spread` springen die Flammen nach knapp einer halben Sekunde
  auf Nachbarn über, höchstens `chain` Mal hintereinander. `Fire::model` ist der Effekt auf der Stelle, `Flames::model` der auf den Brennenden. Licht
  setzt das Modul mit `Lamp`. Auch `Blast` und `Attacker` haben `flames`, für brennende Explosionen und Brandpfeile. Ein `Sensor` mit `fire` meldet nur, was brennt. Nach `seconds` räumt der Host sie weg, bei Regen darf das Modul es früher tun.
- **Abgang:** Mit `SpawnRequest::leave` liegt ein Besiegter erst `rest` Sekunden und verschwindet dann in `seconds`: `Sink` wühlt sich in den Boden,
  `Shrink` dreht sich klein, `Balloon` bläht sich auf und schwebt davon, `Rocket` duckt sich und schießt in den Himmel, `Pancake` wird platt und
  überschlägt sich. `impact` spielt dort Effekt oder Modell und den Klang `hit.<impact>`. Ohne Angabe verschwindet er wie bisher nach drei Sekunden.
- **Dauereffekt:** `runtime::LastingEffect` hält einen Partikeleffekt an einer Platzierung, solange die Entität lebt: Portal, Schornstein, Brunnen.
  `offset` darf sich ändern; ein bewegter Effekt zieht eine Spur. `once` spielt ihn nur einmal. Bei ausgeschalteten Partikeln erscheint nichts.
- **Mehrere Modelle an einem Ort:** `Prop::at` darf einen Zusatz tragen (`tor`, `tor#licht`). `ModelMesh::shine` lässt einen solchen Teil leuchten.
- **Held:** `runtime::Hero` ist eine Figur, die der Spieler aus der Strategiekamera lenkt. Das Modul legt sie an und gibt Befehle mit `sendTo`
  (Boden oder Platzierung) und `sendAgainst` (NPC); der Host läuft, schlägt zu, nimmt Schaden und meldet `done`, `failed` und `health`. `guard`
  lässt ihn seinen Platz bewachen, `Obstacle::friendGap` lässt nur ihn durch ein geschlossenes Tor, `armour` nimmt einen Anteil des Schadens weg. Alle Werte darf das Modul jederzeit ändern. Mit einem Helden meldet `Picked` auch
  den Boden (`ground`, `at`) und den angeklickten NPC (`npc`), und Tab lässt die Kamera ihm folgen. Einen je Level. `notice` meldet in `nearby` die
  `PickTarget`s in seiner Nähe.
  **Schläge gegen ihn sind sichtbar:** Wer ihm näher als `touch` kommt, bleibt stehen, dreht sich zu ihm und holt aus (`arriveModel`, knapp eine
  Sekunde). Der Schaden fällt, wenn der Schlag trifft; wer dann weiter als `touch + dodge` weg ist, wurde verfehlt. Im Mittel bleibt es bei
  `strength` je Sekunde. Wer unterwegs ist, geht zwischen zwei Schlägen weiter, Wächter (`hunt`) schnaufen nur kurz durch. `hurtImpact` spielt Effekt,
  Modell und Klang `hit.<hurtImpact>`, `flinch` lässt ihn zurückzucken und rot aufleuchten, `blows` zählt die Treffer.
  Wer ihn jagt (Wächter), schnauft zwischen zwei Schlägen kurz durch (`blowBreath`) und richtet so rund zwei Drittel von `strength` je Sekunde an.
  Mit `Hero::sight` füllt der Host `Hero::seen`: bis zu 64 kampffähige NPCs im Umkreis mit Name, Ort und Leben, der nächste zuerst.
- **Bild auf schwächeren Geräten:** Die Stufe „high“ läuft ab OpenGL 3.3, auch mit nur 16 Texturen je Shader (macOS). Dauern 40 Bilder im Mittel
  länger als 24 ms (unter etwa 42 Bilder je Sekunde), spart der Player von selbst, bei mehr als 48 ms zwei Stufen auf einmal: kleinere Schatten, weniger
  Lampen, weniger Bildpunkte, zuletzt (Stufe 4) ohne Lampen- und Umgebungsschatten, Sonnenstrahlen und Dunst. Hilft auch die letzte Stufe nicht, bremst der
  Prozessor; dann kehrt er zum vollen Bild zurück und versucht es wieder, sobald Bilder 20 % länger brauchen oder ein neuer Ort beginnt. `--savings 0…4` setzt die
  Anfangsstufe. Lampen rechnet „high“ nur für die Bildpunkte in ihrer Reichweite (`lighting.clusteredLights`). „standard“ zeigt nachts höchstens die zehn nächsten Lampen, unter OpenGL 3.3 die drei nächsten, und zeichnet von vorn nach hinten, weil es jeden Bildpunkt sofort beleuchtet.
- **Hochauflösende Bildschirme (Retina, 4K):** Die 3D-Szene hat höchstens 2,3 Millionen Bildpunkte (etwas mehr als Full HD) und wird auf das
  Fenster vergrößert, das HUD bleibt scharf. Das gilt für „high“ und „standard“. `--megapixels ZAHL` ändert die Grenze, `0` schaltet sie ab. Sie gilt auch im Benchmark.
- **Weniger Zeichenaufrufe:** Benachbarte Häuser mit gleicher Oberfläche werden je Kachel von 40 m zu einem Mesh (`joinHouses`). Schatten
  zeichnet jede Stufe nur für das, was sie zeigen kann ([GPU-Culling in FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics/blob/main/docs/rendering/gpu-culling.md)).
- **Modelle zwischenspeichern:** `project::cachedModels(datei, schlüssel, bauen)` aus `<fuhgame/project/model_cache.hpp>` legt berechnete Modelle
  ab. Der Schlüssel muss alles enthalten, wovon sie abhängen, etwa `fileStamp` des Programms und der Spielwerte.
- **Levelwechsel und Spielstand (GE-01):** Ein Modul mit `NativeModule::state` nimmt seinen Zustand als JSON mit: `save` beim Verlassen und
  bei F5, `load` vor dem ersten Tick des nächsten Levels. `TravelRequest` wechselt das Level, `CurrentLevel` nennt das aktuelle.
  `openDoors` öffnet die Türen eines Dungeons. Einzelheiten: [Native Module](concepts/native-modules.md#zustand-über-level-und-spielstände).
- **Wächter:** Ein NPC mit `SpawnRequest::hunt` und ohne `route` steht an seinem Platz. Kommt der Held so nah (Meter), läuft er ihm nach und
  schlägt zu, höchstens doppelt so weit von seinem Platz; danach kehrt er um. Mehrere verteilen sich rund um den Helden.
- **Fallen und Körper:** `runtime::Body` lässt eine Kugel oder Kiste zur Laufzeit über Gelände und an Häuser rollen und schadet
  jedem NPC, den sie überrollt, einmal. Sie endet an einem `Obstacle`, im Wasser oder wenn sie liegen bleibt (`done`).
  `runtime::Swing` dreht einen Balken um einen Pfosten, wie ein Scharnier mit Motor: Er trifft jeden in Reichweite einmal je
  Umdrehung, jeder Treffer bremst ihn. Er wird gerechnet statt simuliert, braucht kein Bullet und geht durch Wände.
  `runtime::Blast` schadet einmal im Umkreis einer Platzierung oder eines Punkts (`point`, etwa rund um eine Figur). `runtime::Sensor` meldet, wenn ein Körper, ein Balken oder eine Explosion ihn erreicht, so
  entstehen Kettenreaktionen (`<fuhgame/runtime/module_bodies.hpp>`).
- **Ausbau:** Werte, `model` und `turret` dürfen sich im Spiel ändern; Player und Editor zeigen das neue Modell.

## Bezahlen (TD-06, erster Teil)

`runtime::SpendRequest` zieht nur ab, wenn genug da ist, und antwortet mit `Spent`.
`--pick A,B` klickt Ziele nacheinander (`wait:N` wartet N Ticks, `live:N` spielt N Sekunden in Echtzeit, `look:ID:METER` oder `look:X/Z:METER` rückt die Kamera an einen Ort,
`key:n` drückt eine Taste, `hud:ID` einen Knopf des gezeichneten HUDs (`hud:ID.alt` die rechte Maustaste auf einem Stück des Inventars), `tip:ID` legt die Maus auf ein Stück und zeigt seine Karte, `go:X/Z` und `go:foe` schicken den Helden, `walk:ID` führt die Spielfigur zu einer Platzierung, `site:X/Z` und `hover:X/Z` [bauen frei](#frei-bauen), `until:TEXT:TICKS` wartet auf eine HUD-Zeile, `view:NEIGUNG/DREHUNG/BILDWINKEL` richtet die Kamera, `save` und `load` speichern und laden; nach einem Levelwechsel geht der Rest dort weiter). Für Bilder in der Doku: `--no-hud` lässt die
Anzeige weg, `--size 1600x900` macht es größer,
ein kleiner Bildwinkel aus 60 m (`view:20/30/3`) zeigt eine einzelne Figur wie mit einem Teleobjektiv. Buchstabentasten erreichen das Modul als `runtime::Command`. Offen: Schaltflächen im Player, Bauvorschau, Touch.

## Tageslicht

Ein Modul hält `runtime::Daylight{level}` (1 = Tag, 0 = Nacht); der Player dimmt und färbt
Sonne und Himmel.

## Eigene Modelle aus dem Spielmodul

Ein Modul liefert seine Modelle über `NativeModule::models` ([Meshes](concepts/meshes.md)), dann zeigt und
ändert sie auch der Editor. Alternativ legt ein System `runtime::Model{name, mesh}` an, etwa mit [CSG](concepts/csg-meshes.md) gebaut,
und nennt den Namen in `SpawnRequest::model` oder `Attacker::model`. Der Player erzeugt dazu
drei [Detailstufen](concepts/lod.md) je Bild. Mehrere `frames` sind eine Animationsschleife:
mit `stride > 0` läuft sie einmal je `stride` Meter Weg. Skelett und Skinning liefert
`fuhgl::render::sculpt` (FuhGLCore). `Attacker::turret` nennt ein zweites Modell auf dem Turm
(`turretHeight` Meter hoch): Es dreht sich zum Ziel und spielt seine Bilder je Treffer
einmal (0,6 s). Offen: andere Zeit-Animationen.

`SpawnRequest::deathModel` nennt ein Modell, dessen Bilder an der Stelle einmal laufen, wenn
die Figur ohne Leben entfernt wird (liegt 3 s). `arriveModel` läuft ebenso einmal, wenn sie nach
Erreichen des Ziels entfernt wird; `arriveDistance` setzt den Abstand, ab dem das Ziel gilt.

`--style comic` legt im Bild „high“ Cel-Farbstufen und Konturen darüber (Comic-Pass von
FuhGlGraphics); „standard“ bleibt unverändert. `--comic 40` nimmt nur 40 Prozent davon.

`runtime::Daylight{level, rain, hour, clouds, storm, fog}` ([Bodennebel](concepts/levels.md#bodennebel)): `rain` (0 bis 1) dunkelt ab und zeichnet
Regenstreifen. Im Bild „high“ steuert der Player damit das `WeatherSystem` von FuhGlGraphics
(`tools/player/play_weather.hpp`): Sonne und Mond nach `hour`, Sterne, Wolken und ihre Schatten, nasse
Straßen, God Rays bei tiefer Sonne, Lens Flare; `storm` bringt Blitze mit passendem Donner. „standard“ zeigt
Himmel, Dunst, Schatten, Helligkeit, Regen und das Aufleuchten. Was der Spieler abschalten kann: [Grafik](concepts/grafik.md).

`runtime::Lamp{at}` ist ein Licht an einer Platzierung, zum Beispiel eine Laterne: Farbe, Stärke, Höhe,
Reichweite, Flackern. Mit `nightOnly` geht es in der Dämmerung an. Der Player zeigt die 40 nächsten.
Einfacher für Laternen und Fackeln: `ModelMesh::lamp` hängt das Licht an das Modell. Es leuchtet nachts überall, wo das
Modell steht, auch als Kulisse der Landschaft. Im Bild „high“ werfen die sechs Lampen, die der Kamera am nächsten sind,
Schatten von allem, was in ihrem Licht steht; „standard“ (Raspberry Pi) zeigt nur das Licht.

Mit einem [Klang-Dokument](concepts/audio.md) hat jedes Ereignis seinen eigenen Klang; ohne eines gibt jeder Turmschuss und jeder Besiegte einen erzeugten Ton (`PlayAudio::cue`).

`runtime::Prop{at, model, frame}` zeichnet ein Modell an einer Platzierung; das Modul wählt das
Bild (z. B. Kiste öffnen, Fahne wehen). Das Modell steht gedreht wie die Platzierung und lässt sich
im Lauf wechseln, etwa vom Zaun zur Mauer; ein leerer Name zeigt nichts.

`runtime::SpendRequest::more` nimmt weitere Kosten auf (z. B. Stein und Eisen). Fehlt eines davon, wird nichts abgezogen.

## Strategiekamera und Auswahl (TD-03, erster Teil)

Ein natives Modul legt `runtime::StrategyView` und je Ziel ein `PickTarget` an
(`<fuhgame/runtime/strategy_view.hpp>`). Der Player zeigt dann die freie Kamera
(WASD, Q/E, Mausrad; Tab: Figur) und meldet Linksklicks als `Picked`.
Die Drehung der Platzierung unter `focus` zählt zu `turn` dazu: So hat jedes Level seine eigene Startansicht.
`tilt`, `turn` und `fov` setzen den Blick: 55° sieht nur Boden, bei etwa 18° ist auch der Himmel im Bild.
Rechte Maustaste oder Bild auf/ab neigt, **C** wechselt zur steilen Übersicht und zurück. Nah am Boden
stellt sich die Kamera von selbst steiler, damit sie über den Dächern bleibt. In dieser Ansicht steht
das HUD als Leiste unten. `--pick view:NEIGUNG/DREHUNG/WINKEL` stellt den Blick für Tests ein.
`PickTarget::marked = false` zeigt die Bodenscheibe nur bei Auswahl, `active = false` lässt Klicks daran vorbeigehen (etwa Bauplätze, während der Held gesteuert wird). `--pick ID` prüft den Klickweg ohne Fenster.
Im Editor-Spieltest gilt dieselbe Kamera. Offen: Mehrfachauswahl, Touch.

#### Frei bauen

Ein Modul, das etwas an eine beliebige Stelle setzen lässt, braucht zwei Bausteine aus `fuhgame/runtime/siting.hpp`:

- **`Siting`** (eine Entität, solange gesucht wird): Der Player zeigt `model` durchscheinend gefärbt an der Maus, grün oder rot, und mit `range` einen
  Ring am Boden. Geprüft werden die gedrehte Grundfläche (`halfX`, `halfZ`, `turn`) auf begehbaren Boden, die Kollision des ganzen Körpers bis `height` (Wände,
  Dachüberstände, Felsen) samt freiem Himmel darüber, der Höhenunterschied (`steep`), der Abstand zu jedem `Prop`,
  zu allen `PickTarget`s (`apart`) und zu genannten Platzierungen (`away`). `over`, `fits` und `at` setzt der Host.
- **`Picked`** meldet den Klick mit `ground`, `at` und `fits`. Ein Klick auf ein `PickTarget` meldet wie immer dieses. Solange ein `Siting` da ist, geht
  kein Klick an den Helden. Preis, Höchstzahl und Regeln entscheidet das Modul.
- **`Site`** macht aus dem Ort eine Platzierung. `Prop`, `Obstacle`, `Attacker`, `Fire`, `PickTarget`, `Lamp` und alle anderen finden sie ab demselben
  Schritt unter ihrer `id`. Entität löschen nimmt sie weg. Platzierungen des Levels gehen vor. Speichern muss das Modul die Orte selbst.

**Linien ziehen** (Mauern, Zäune, Gräben, Gleise): `Siting::piece` ist die Länge eines Stücks entlang seiner X-Achse. Nach dem ersten Klick setzt das Modul
`started` und `from`. Dann reiht der Host Stücke bis zur Maus auf, jedes für sich grün oder rot; der nächste Klick meldet alle in `Picked::pieces`.
Taste halten und ziehen geht auch. Die Stücke überlappen etwas, damit das letzte genau am Ende aufhört. `slack` Meter an beiden Enden dürfen anstoßen
(Ecken, Hauswände), `snap` rastet an den Enden langer `Obstacle`s ein, `most` begrenzt die Länge. Geprüft wird gegen `away`; Klickflächen
zählen bei Linien nicht. Die Stücke lehnen sich am Hang an (`ModelStand::Lean`). `Obstacle::shielded` macht ein Hindernis unempfindlich gegen
Geschosse und Explosionen: Nur wer keinen anderen Weg hat, räumt es weg.

`at.y` ist die höchste Stelle der Grundfläche: Nichts versinkt, am Hang braucht das Modell ein Fundament nach unten. Gebaut werden kann nur, wo das
Wegegitter reicht (höchstens 192 × 192 m). Der Spieltest im Editor kennt `Site`, aber keine Vorschau.
Tests: `--pick site:X/Z` klickt dort auf den Boden, `hover:X/Z` hält nur die Vorschau dorthin.

#### Kamera, die folgt

`StrategyView::follow = true` hält die Kamera immer auf den `runtime::Hero` gerichtet, wie in einem Action-Rollenspiel
(`runtime::FollowCamera`, `<fuhgame/runtime/follow_camera.hpp>`). Das Modul darf das Feld jederzeit umschalten: Bei `false` gleitet die Kamera zur
freien Ansicht von vorher zurück.

- **Abstand, Neigung, Bildwinkel:** `followDistance`, `followTilt`, `followFov` (26 m, 50°, 45°). Mausrad, rechte Maustaste, Q und E ändern sie für die Dauer.
- **Hindernisse:** Verdeckt etwas die Figur, geht die Kamera weiter hinaus und steiler, dann zur Seite, etwa hinter einem Haus. Hilft nichts, kommt sie
  nah heran. Zurück geht es erst, wenn die bessere Sicht 0,6 s hält. Baumkronen und hohe `Obstacle` zählen mit, für sie schwenkt sie aber nicht.
- **Linke Maustaste halten:** Die Figur läuft dem Mauszeiger nach.
- **Klick auf ein Haus:** Sie geht bis davor (`NavGrid::findPath` mit `closest`).
- `--pick hero` nennt Ort der Figur, Abstand, Neigung und Stufe der Kamera. `look:` und `view:` halten die Kamera für Bilder fest.

## Grafikqualität im Player

`--quality high` nutzt den Deferred-Renderer (Kaskaden- und Kontaktschatten, HBAO, Bloom, TAA,
Atmosphäre), ab OpenGL 3.3; darunter bleibt es bei `standard` (Vorgabe). `--benchmark N`
misst N Bilder und gibt Median und langsamstes Bild in ms aus. `--benchmark-stages all` misst mehrere Grafikstufen mit laufendem Spiel und
schreibt einen Bericht, auch für den Raspberry Pi 5: [Benchmark](concepts/benchmark.md). Offen: Partikel werden in
`high` nicht von der Welt verdeckt.
