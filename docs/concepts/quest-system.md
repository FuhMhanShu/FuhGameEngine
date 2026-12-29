# Generisches Quest-, Dialog- und Konsequenzsystem (QE)

**Status:** QE-01 – Bestandsanalyse und Architekturvorschlag, 29.12.2026.
Keine Runtime, neuen Befehle oder Dateiformate implementiert. Die nachfolgenden
Namen und Verträge sind Zielentwürfe; verbindliche API-Entscheidungen werden
vor der Implementierung als ADR festgehalten.

**Revisionsbasis:** FuhGameEngine [`c13451b`](https://github.com/FuhMhanShu/FuhGameEngine/commit/c13451b876e07b32ff26ffd162b7ee5a16eefa6c)
(Main nach PR #239); Referenzspiel [`6750996`](https://github.com/FuhMhanShu/FuhTowerDefense/commit/6750996d6e3873cfa556d9bfc9869b704d8ab1fd).
Statische Analyse von Repository-Baum, Headern, ausgewählten Implementierungen,
Konzepten, Test-Registrierung und CI-Konfiguration. Der bestehende
[Main-CI-Lauf](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52614325787)
ist erfolgreich; hier wurden keine Builds oder neuen Gameplay-Tests ausgeführt.

## 1. Soll–Ist und Konsequenz für die Architektur

| Bereich | Ist (belegt im Revisionstand) | Soll / Lücke | Wiederverwendung / QE |
| --- | --- | --- | --- |
| Projekt und Content | `project::Manifest`, `ComponentSchemas`, `GameDefinition`, `LevelLogic`; versionierte JSON-Dokumente, stabile IDs und Projektprüfung (`loadGameProject`) | Optionale Quest-/Dialog-/Regel-Assets mit stabilen IDs, Revisionen, Abhängigkeiten und validierbarem projektrelativem Pfad | Bestehende JSON-/Manifest- und Asset-Validierung erweitern; keine zweite Datenbank (02, 14) |
| Logik | [`level_logic.hpp`](../../include/fuhgame/project/level_logic.hpp) und [`game_logic.hpp`](../../include/fuhgame/runtime/game_logic.hpp): deklarative Wenn-dann-Regeln, Zahlen, Timer, Vergleich/AND, feste Actions; deterministische FIFO-Verarbeitung, 256 Regel-Ausführungen je Tick | Verzweigungen, suspendierbare Instanzen, typisierte Ports/Parameter, AND/OR/NOT, Untergraphen, Fehlerpfade | M5 GP-11–13 gemeinsam realisieren; bestehendes `GameLogic` als kompatibler Regelpfad; gemeinsame Primitiven/Dispatcher statt zweitem Event-/Aktionskern (02–06, 09) |
| Ereignisse | `LogicEvent` start/zone/npc/timer/variable/item; private `GameLogic::Event`; `LogicInput`/ `LogicRequests`; Trigger-Zonen und ECS-Komponenten wie `Arrived`, `Defeated`, `Taken`, `Command` | Kein nachgewiesener allgemeiner, typisierter, quest-übergreifender Event-Bus mit Modulregistrierung, langlebigem Scheduler und Korrelation | Adapter an bestehenden Fixed-Tick-/Request-Grenzen, gemeinsamer Dispatcher mit definierter Reihenfolge und Budgets (06) |
| ECS | [Registry](../../include/fuhgame/entity/registry.hpp) mit Index+Generation, typisierten Komponenten/Queries; [SystemSchedule](../../include/fuhgame/entity/system_schedule.hpp), Fixed-Step-Clock, RandomStream; [ADR 001](../adr/001-entity-registry.md) | Stabile entity-/levelübergreifende Referenzen, Quest-Instanzen über Registry-Neuaufbau hinweg, aufgelöste Referenzen für Provider | Registry bleibt Laufzeitwahrheit; stabile IDs statt persistierter Handles, Resolver liefert fehlend/entladen/ungültig; Schedule/RNG wiederverwenden (02, 03, 08, 10) |
| World State | `GameState`: spielweite numerische Variablen, Items, Timer, Regelhistorie, Level-Snapshots, Modul-JSON; lokale Zustände in `GameLogic` und Native-ECS | Typisierte Fakten und Queries mit Scopes (Spiel/Level/Region/Entität/Fraktion/Quest/Instanz), Metadaten, Änderungsereignisse | Facade/Provider über vorhandene Eigentümer; Inventar, NPC, Wirtschaft etc. nicht kopieren; nur narrative Fakten selbst speichern (03) |
| Conditions/Actions | Feste `LogicCondition` (variable/item, numerischer Vergleich), `LogicAction` (set/add, item, Timer, Level, Effekt/Sound usw.); Host besitzt Requests | Typisierte, verschachtelte reine Conditions, registrierbare Actions mit Ergebnis, Parametern, sicherem Fehler-/Retry-Vertrag | Composite/Specification, Command/Registry; vorhandene Operationen per Adapter, kein generischer Schreibzugriff auf fremde ECS-Komponenten (04, 05) |
| Native Module | [`NativeModuleCatalog`](../../include/fuhgame/project/native_modules.hpp): explizit verlinkte Trusted-C++-Module, Schemata/Factories, deterministische Fixed-Systeme, HUD/readout, NativeState. Keine dynamische Fremdcode-Ladung. | Registrierbare Nodes, Conditions, Actions, Queries, Events, Entscheidungsstrategien mit Editor-Metadaten | Katalog erweitern, Aktivierung atomar, Scope pro Sitzung; keine globalen Registries, keine neuen DLL-/Script-Pflichten (02–08, 15) |
| Dialog/Journale | `LogicNotice`, `runtime::text()`/`texts/`, `GameHud` mit Sprechblasen, Guide und Board sowie `hud.<id>`-Commands; kein generischer Dialoggraph gefunden | Dialogsitzung, Sprecher, Optionen, Locale-Keys, Untertitel, Auswahl und Journal; optional Audio/Animation über bestehende Systeme | Datenmodell getrennt von Darstellung; Presenter/Commands und vorhandene Texte/HUD (07, 11) |
| Persistenz | [`SaveGame`](../../include/fuhgame/runtime/save_game.hpp) v1, `GameState::snapshot/restore/fit`, atomare Slots/Backup, `NativeState` (Player und Levelwechsel). Editor-`PlaySession::save/load` lehnt native Module noch ab. | Versionierte Quest-Instanzen mit Token, Dialog-/Entscheidungszustand, Historie, RNG, wartenden Konsequenzen und Ausführungsbelegen; Migration mit Diagnose, Parität | SaveGame/GameState erweitern; speziell NativeState-Parität schließen, keine zweite Save-Datei (10) |
| Editor | [`editor::Session`](../../include/fuhgame/editor/session.hpp), FuhGlGraphics CommandStack, ein GUI/MCP-Dispatcher, Undo/Redo/Batch, isolierte Play-Session, Spielregel-Vorlagen, schema-basierter Native-Inspector; Effekt-Entwurf/Vorschau als Vorbild. `game_set` schreibt sofort ohne Undo. | Wiederverwendbare Graph-Oberfläche mit Ports, Properties, Abhängigkeiten, Draft/Save/Undo, Simulation und Diagnose; kein fertiger visueller M5-Graph belegt | Gemeinsames GP-11/ED-11-Canvas; Quest-Fachansicht ED-15, bestehende validierende Commands/Draft-Workflow; kein Ausbau des nicht-undo-fähigen `game_set` für Quests (11–14) |
| Hosts/Export | Headless SDK `FuhGameEngine::fuhgameengine`, verlinkbare `fuhgame_hosts`, `PlaySession` und Desktop-Player teilen Teilruntime, aber getrennte Schleifen; Standard-Export für Native-Module offen | Identischer Quest-Step, Tick-/Event-/Save-Vertrag in allen Hosts; vollständig exportierte Quest-Assets | Ein gemeinsamer Host-neutraler Integrationspunkt, SDK-Consumer und Exportprüfungen (02, 10, 15) |
| Browser | Roadmap W0–W5; CMake schaltet Desktop-Hosts unter EMSCRIPTEN standardmäßig ab; kein WASM-Quest-/Engine-Smoke in aktueller CI nachgewiesen | GL-freier C++17-Kern, portable Speicherung, nicht blockierende Dialoge/Waits, Browser-Player/W3-Editor | Keine native Datei-/Thread-/GL-Pflicht für Narrative; gleiches JSON/Runtime, WASM-Abnahme an W2/W3/W4 binden (02, 10–16) |
| CI und Tests | [build.yml](../../.github/workflows/build.yml) matrix Linux x64/ARM64, Windows, macOS (macos-15); CTest unit, Linux GUI-/MCP-Smokes, SDK-Consumer; vorhandene `gameplay_logic`, `gameplay_world` (castle_quest), `project_native_modules`, `runtime_native_module_host`, `editor_session`, `gameplay_random_stream` | Graph-/Branch-/Kaskaden-/Save-/Replay-/Plugin- und genreunabhängige Szenarien; echte UI und Browser-/Pi-5-Abnahme | Bestehendes CTest-/Layering-/SDK-/Screenshot-System ausbauen; keine Behauptung über neue Tests vor Durchführung (alle QE) |

Weiterführend: [Spiellogik](game-logic.md), [Native Module](native-modules.md),
[Editor](editor.md), [Spiel-Schnittstellen](spiel-schnittstellen.md) und
[Anforderungen](../requirements.md). Das Beispiel `examples/castle_quest`
belegt bisher Regel-, Inventar- und Levelabläufe, keinen Questgraphen.

## 2. Zielarchitektur und Abgrenzung

```text
Projekt: Manifest + narrative Definitionen + Texte/Assets
                        |
        gemeinsamer Loader / Typprüfung / registrierte Deskriptoren
                        |
 Editor Session / MCP --+-- Headless / PlaySession / Desktop / später WASM
                             |
                 gemeinsamer Fixed-Tick-Einstieg
                             |
             M5-Logikprimitiven + narrative Graph-Orchestrierung
                 |          |             |
           Query/Fact   Event/Timer    Action/Ergebnis
             Facade    + Scheduler        Adapter
                 |          |             |
              GameState / native Module / ECS / Host-Requests
                             |
                  versionierter SaveGame-Snapshot
```

- **Runtime:** ein GL-freier Graph-Ausführungskern für M5 und narrative
  Workflows. Quest-spezifische Orchestrierung verwaltet Instanzen und Ziele;
  keine zweite allgemeine Graph-VM. Legacy-JSON und bestehendes Regelverhalten
  bleiben unverändert nutzbar. Kleine kompatible Extraktion vor Ersetzung,
  Adapter und Golden-Tests der heutigen Semantik.
- **Definition ≠ Instanz:** Definitionen sind unveränderliche, validierte
  versionierte Assets. Instanzen haben eigene IDs, Kontextbindungen, Status,
  aktive Tokens, lokale Fakten und Historie. Optional Campaign/StoryArc als
  Gruppierung, Quest, Objective und Task; keine Pflicht zur Hierarchie.
  Editorpositionen sind kosmetische Metadaten, nicht Ausführungsreihenfolge.
- **Graph:** Start, Objective, Dialog, Choice, Condition/Switch, Action/Effect,
  Emit/WaitEvent, WaitTime, Random, Fork/Join, Subgraph/SubQuest, Complete,
  Fail/Cancel und registrierte Erweiterungen. MVP zuerst lineares Warten/
  Verzweigen, dann Parallelität. Zyklen mit Wartepunkt erlaubt; unmittelbare
  Zyklen budgetiert/diagnostiziert. Deterministische Transition-Priorität,
  explizite Default-/Fehlerausgänge, stabile IDs; kein impliziter Gewinn
  des ganzen Spiels beim Questabschluss.
- **Fakten:** bool, begrenzte Integer, finite Zahlen, String/Enum, Referenzen;
  ggf. weitere registrierte Typen nach Validierung. Namensraum + Scope +
  stabiler Schlüssel; `Unknown`/fehlend ist nicht automatisch false oder 0.
  Query-Provider sind lesend und nebenwirkungsfrei. Schreibzugriff nur über
  deklarierte Actions und den Eigentümer mit Validierung. Scopes und
  Lebenszeit, Beobachtbarkeit und Auflösungsfehler gehören zur Metadaten-API.
- **Entscheidung:** Player, regelbasiert, gewichteter RandomStream, Utility,
  externe Strategie als opt-in. Angebot enthält Instanz-/Knoten-/Options-ID
  und Revision; beim Auswählen Bedingungen erneut prüfen. Abbruch, keine
  gültige Option, Timeout und veraltete Eingaben sind explizite Ergebnisse.
  KI liefert nur zulässige Options-ID; keine direkten Weltmutationen,
  Netzwerkpflicht oder API-Keys. Asynchrones Ergebnis wird als aufgezeichnete
  Fixed-Tick-Eingabe behandelt; Replay verwendet Ergebnis statt KI-Neuaufruf.
- **Konsequenz:** unmittelbare Actions und verzögert geplante, persistente
  Jobs; global/levelbezogene Event-/Zeitregeln mit Guard, Once/Cooldown,
  Priorität und Lebensdauer. Questabschluss beendet nicht automatisch ihre
  globalen Folgen. Ein Action-Ergebnis (success/rejected/pending/failed)
  steuert Übergänge. Wo möglich validieren/reservieren/commit; externe,
  nicht atomare Effekte verlangen Idempotenz oder explizite Kompensation,
  keinen vorgetäuschten Rollback. Dauerhafte Effekte über
  executionId/operationId deduplizieren, Save-Grenze zwischen konsistenten
  Ticks. Keine willkürliche Rücknahme einer getroffenen Spielerentscheidung.
- **Event-/Tick-Vertrag:** typisierte Payloads, Quelle, Ziel/Scope,
  Tick/Sequenz, Korrelations-ID; Reihenfolge unabhängig von Hash-/Pointer-
  Iteration. Definierte Phasen (Inputs/World-Events sammeln → Guards/Graph
  budgetiert ausführen → Owner-Requests/Ergebnisse → nächste Events).
  Exakte Position relativ zu `GameLogic::step`, NativeModuleRun und Travel
  per ADR und Paritätstests festlegen. Kein rekursiver Dispatch, kein
  Entitätszugriff mit stale Handle. Persistente Waits beziehen sich auf
  Spielzeit/Ticks statt Wall Clock; Pause und Levelwechsel definiert.
  Ein gemeinsames Budget für Ereigniskaskaden, Knoten und Resumes;
  Überlauf diagnostic + definierte Fortsetzung oder Fehlerstatus.
- **Extension:** Adapter, Registry/Factory und Strategy, zu `NativeModuleCatalog`
  passend; eindeutige namespaced IDs, typisierte Parameter, Standardwerte,
  Grenzen, benötigte Capabilities und Fehler. Host registriert vertrauenswürdige
  Callbacks; Projekt wählt nur erlaubte IDs. Keine beliebigen Scripts, Pfade,
  dynamischen Bibliotheken oder direkte I/O-Ausführung aus Daten.
- **Authoring:** Command Pattern nur für Projektänderungen über Session und
  CommandStack; Runtime-Actions über getrennte Ausführungsschnittstelle.
  GUI und MCP nutzen dieselbe Validierung und Draft-/Undo-Transaktion.
  Einsteiger-Vorlagen und Experten-Graph sind Ansichten desselben Modells;
  keine obligatorische 3D-Szene. Isolierter Play-/Simulationszustand, mockbare
  Provider/Actions, kein Kontakt mit echtem Save oder externen Diensten.

### Beispiel ohne fest eingebauten Spieltyp

Ein abstraktes Ereignis `supply.changed` meldet, dass sich ein Vorrat geändert
hat. Ein Dialog bietet mehrere Optionen und registrierte Actions verändern
Bestände und Vertrauen über die jeweiligen Spiel-Provider. Ein globaler
Guard kann abhängig vom Vorrat und verstrichener Spielzeit eine weitere
Quest starten; beendet sich die erste Quest, bleiben Zustand und geplanter
Job erhalten. Ein anderer Spieltyp verwendet dieselben Knoten mit
`wave.finished`, einer Strategieentscheidung und einer Änderung der
Wellenkonfiguration. Event-Namen und Werte dieser Beispiele sind keine
Engine-Vorgaben.

## 3. Persistenz, Prüfung und Diagnose

- Save-Daten: Definition-ID/Revision, Instanz-ID, Status und aktive Tokens,
  persistierte Kontextbindungen, Zielstände, Fakten, Optionen/Entscheidungen,
  RNG-Zustand, Scheduler/Waits, deduplizierte Ausführungen und historische
  Ergebnisse. Definitionen liegen im Projekt, nicht vollständig im Save.
- Migrationen explizit (Schema-Version, alte/umbenannte Knoten/Optionen,
  Referenz-/Provideränderungen). Bei nicht migrierbaren aktiven Instanzen
  aussagekräftige Diagnose, Original-Save/Backup erhalten; keine stillschweigende
  Belohnungswiederholung oder scheinbarer Erfolg. Alte Projekte ohne Quest-
  Assets behalten ihre Logik und Save-Kompatibilität. `fresh`, neuer Run,
  Moduswechsel, Levelwechsel und entladene Level haben getrennte Lebenszeiten.
- Validate on edit/load/export: doppelte IDs, falsche Typen, fehlende Ports/
  Ziele/Assets/Provider, unerreichbare Knoten, unbeabsichtigte Enden,
  ungebundene Optionen, geschlossene Sofortzyklen, Join-/Subquest-Deadlocks,
  Limits. Warnungen (denkbare unerreichbare Bedingung) von Fehlern trennen;
  dynamische Bedingungen nicht vollständig statisch entscheidbar.
- Trace: Tick, Instanz-/Knoten-/Transition-ID, Event, Guard-Ergebnisse,
  Actor/Option, Action-Ergebnis, Änderung vorher/nachher, Korrelation und
  Scheduler. Debugger mit Pause/Step/Breakpoints/Watch, gefiltertem
  Konsequenz-/Abhängigkeitsgraph, deterministischem Replay und
  begrenztem Branch-Explorer (keine Garantie vollständiger Pfadabdeckung).
- Tests zu jedem Inkrement: GL-freie CTest-Units (Schema, Graph, Conditions,
  Reihenfolge, Budgets, fehlerhafte Erweiterungen), Integration
  (GameLogic-Legacy, Events und persistierte Konsequenzen über Levelwechsel,
  NativeModule, Player/Editor/Headless-Parität), Save-Migrationen und erneuter
  Save nach Retry, GUI-/MCP-Undo/Batch/Isolierung und SDK-Paketconsumer.
  Regressionen in vorhandenen Tests ergänzen. Headless-Verhalten mit
  kanonischem Trace/Hash vergleichen; numerische Toleranzen für Realwelt-
  Physik getrennt. CI linux x64/arm64, Windows, macOS; echte Editor-
  Screenshots und Tutorial bei UI, Pi-5-Messungen (Tickzeit/Queue/RAM,
  viele wartende Instanzen), Browser-Test ab W2, W3-Editor/W4-Export.
- Multiplayer bleibt optional (NET-1); Entscheidungen/Actions sind
  autorisierbare Requests, der autoritative Host validiert Optionen,
  Revision und Akteur. Keine Netzwerkimplementierung als Voraussetzung.
- Schutzrechts-/Lizenzprüfung gemäß AGENTS.md vor der Implementierung:
  Standardmuster sind hier Planung, keine Übernahme fremden Codes oder
  neuer Abhängigkeiten. Technische Abgrenzung und Prüfbedarf in ADR(s)
  dokumentieren; spezielle neue Verfahren/Abhängigkeiten vor Integration
  prüfen. Keine FTO-/Kommerzfreigabe durch diese Analyse.

## 4. Referenzabnahme: tatsächlich vorhandenes Spiel

Das Vogtland-Spiel **Call of the Vogt** und **FuhTowerDefense** sind aktuell
kein Paar unabhängiger Repositories: [README](https://github.com/FuhMhanShu/FuhTowerDefense/blob/6750996d6e3873cfa556d9bfc9869b704d8ab1fd/README.md)
beschreibt ein Action-RPG mit TD-Kampagne und Endlosmodus in demselben Repo.
Darum zwei unterschiedliche Szenarien im vorhandenen Spiel **und** eine
unabhängige, neutrale SDK-Referenz zur echten Genre-Unabhängigkeit.

| Probe | Bestehender Anknüpfungspunkt (Spiel-Repo) | Ziel-Abnahme in QE-16 |
| --- | --- | --- |
| Vogtland-Kampagne | `story.hpp`, `storyline.hpp` (Story-System mit Szenen/Glockenteilen), `journey.hpp`, `state.hpp`, `tests/story_test.cpp` (beide Enden, Speicherung); Inhalte in `assets/geschichte.json` | Eine Nebenaufgabe mit verzweigtem Dialog, zwei Entscheidungen, unmittelbarer und verzögerter Folge; nächste Szene/Ort reagiert; Save/Load über Levelgrenze; bestehende Story/Enden regressionsgetestet |
| Tower-Defense/Endlosmodus | `waves.hpp`, `endless.hpp`, `state.hpp`, `tests/sturm_test.cpp`; `storySystem` überspringt Endlosmodus | Ereignis Welle abgeschlossen, Spieler-/Regelwahl mit Einfluss auf nächste Welle/Versorgung; kein NPC/Dialog erforderlich; getrennte Modi/Slots ohne Kampagnen-Spoiler; Regression bestehender Wellen-/State-Tests |
| Neutrales unabhängiges SDK-Projekt | `examples/package_consumer` und `examples/castle_quest` als technische Ausgangsbasis | Eigenes generisches Projekt (z. B. Werkstatt oder Transport) registriert eigene Schema-/Event-/Action-/Provider-Typen ohne Engine-Codeänderung; identische Graph-Runtime in Headless/Editor/Player, exportiert ohne Editor |

Migration inkrementell: vorhandene Spielregeln bleiben Eigentümer von
Wirtschaft, Wellen, Inventar und Geschichte; kleine Adapter und eine neue
Quest zuerst, dann ausgewählte vorhandene Story-Teilabläufe mit expliziter
Save-Migration. Kein Komplettumbau und keine Spielassets in der Engine.
Keine Änderung am Spiel-Repo in QE-01.

## 5. Umsetzungsreihenfolge

Die verbindliche Paketliste QE-01–QE-16 steht in der
[Roadmap](../roadmap.md#qe).
QE-01 liefert dieses Dokument (PR #243). Die konkreten Architekturentscheidungen
(Tick-Reihenfolge, NativeState-Parität, Format/Schema, identische Runtime-
Operationen, Migration und Export) sowie die QE-02A–D-Slices sind im
[ADR 008](../adr/008-quest-graph-core.md) am 30.12.2026 zur Abnahme vorgelegt.
Produktive Änderungen beginnen erst nach Annahme des ADR. Kein separater M5-Interpreter, keine zweite Save-/World-Datenbank,
kein Genre-Zwang. Die bestehende Web- und Native-Roadmap bleibt bestehen.
