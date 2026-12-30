# World State und Query Provider (QE-03)

## QE-03A: typisierte, lesende Fassade

Der World State ist **keine zweite Datenbank** und kein generischer
Schreibzugriff auf ECS. Das Spiel bleibt Eigentümer seiner Daten:
`GameState` und `GameLogic` für bestehende Regeln/Inventar/Timer;
später die ECS-/Native-Owner für ihre jeweiligen Komponenten. Der neue
GL-freie Vertrag steht in `runtime/world_query.hpp`. Ein unabhängiger
Host besitzt seine eigene `WorldQueries`-Instanz; keine globale Registry.
Die Registry speichert ausschließlich Deskriptoren und lesende
Callbacks (Strategy/Registry), optional die bekannten Asset-IDs.
Die vorhandene `QuestValueKind`-Validierung wird wiederverwendet.

### Schlüssel und Typen

`FactAddress` enthält Namespace, Query-ID, Scope und Subject-ID.
Namespace/Query/Scope-Typ bilden den eindeutigen Provider-Schlüssel.
Subject bezeichnet den konkreten Fakt innerhalb dieses Vertrags.
Alle IDs folgen den bestehenden stabilen Projekt-ID-Regeln (ASCII
klein, Ziffern, Punkt, Bindestrich, Unterstrich, maximal 128 Zeichen).
`Game` hat keine Scope-ID; `Level`, `Region`, `Faction`, `Quest`,
`Instance` haben eine explizite stabile Scope-ID. `Entity` verlangt
Level-ID, Placement-ID und Prefab-Entity-ID in getrennten Feldern.
Keine ECS-Index-/Generationshandle werden gespeichert. Die konkrete Auflösung der Entity-Tupel erfolgt in QE-03B.1 über die
bestehende LevelInstance und Registry; Native-/Host-Anbindung folgt B.2.
Instanz-IDs können als exakte Dezimalstrings übergeben werden.

Ein Deskriptor enthält einen eindeutig erwarteten Typ: Boolean,
Integer (exakt bis 2^53−1), Number (endlich), String oder AssetId.
Eine AssetId ist nur bei vorhandenem Manifest-ID-Katalog und
erfolgreicher Auflösung gültig. Keine implizite Typumwandlung.
`describe()`/`descriptors()` liefern stabile Metadaten ohne
Provider-Aufruf; die Reihenfolge ist lexikografisch nach Schlüssel.
Maximal 256 Deskriptoren je Registry, doppelte Schlüssel werden
abgewiesen; gleich benannte Queries in anderen Scopes sind unabhängig.

| Ergebnis | Bedeutung |
| --- | --- |
| Value | Typ-validierter Wert, auch false bzw. 0 |
| Unknown | Unbekannter Provider oder unbekannter Fakt |
| Unloaded | Bekannter Zielbereich, nicht materialisiert |
| Destroyed | Owner kennt die Zerstörung explizit (generationengeprüfter ECS-Resolver in B.1) |
| Unavailable | Bekannt, aber aktuell nicht lesbar |
| InvalidAddress | Ungültiger Scope oder ID, kein Provider-Aufruf |
| ProviderError | Provider-Fehler, Exception, falscher Typ oder ungültiger Asset-Verweis |

Nur Value enthält Daten. Kein anderer Status darf als False/Null/0
umgedeutet werden. Falsche Provider-Rückgaben (auch nichtleere Daten
bei einem Nicht-Value-Status) werden durch ProviderError ersetzt.
Die Registry ist single-threaded; registrierte Callbacks müssen rein
lesend sein, ihre Referenzen müssen gültig bleiben. Sie werden an einer
konsistenten Tick-Grenze aufgerufen, nicht während eines Level-Umbaus.
Es gibt noch keine automatische Tick-Anbindung oder Mutation.

### Bestehende Spielregeln als Provider

`addLegacyWorldQueries()` aus `runtime/legacy_world_query.hpp`
registriert sieben Deskriptoren atomar über den vorhandenen
`const GameLogic&`. Sie lesen aktuelle Daten, ohne das Inventar
oder Variablen in einen zweiten Zustand zu kopieren.

| Namespace . Query | Scope | Subject | Typ |
| --- | --- | --- | --- |
| legacy.variable | Game, Level | Variablen-ID ohne game.-Präfix | Number |
| legacy.item | Game | Item-ID | Integer |
| legacy.timer-running | Game, Level | Timer-ID | Boolean |
| legacy.timer-remaining | Game, Level | Timer-ID | Number (Sekunden) |

Ein deklarierter, aber leerer Inventarbestand liefert Value (0);
ein nicht deklariertes Item Unknown. Der Legacy-MCP-/Regelpfad
wird nicht geändert. Ein gestoppter bekannter Timer liefert false/0.
Der Adapter erhält die bekannten Level-IDs und aktuelle Level-ID
vom Host (IDs aus `GameProject::levelPaths`, keine Manifest-Dateipfade). Abfragen anderer bekannter Level liefern Unloaded,
unbekannter Level Unknown (kein Rückgriff auf alte Snapshots).
Game-Fakten bleiben beim Wechsel über den bestehenden GameState
erhalten. Der Host muss die View vor Levelumbau/Owner-Zerstörung
verwerfen und für den neuen Level neu registrieren.

```cpp
#include <fuhgame/runtime/legacy_world_query.hpp>
// logic: vorhandene aufgebaute GameLogic; hostLevelIds: Schlüssel aus GameProject::levelPaths
fuhgame::runtime::WorldQueries queries;
std::string error;
if (fuhgame::runtime::addLegacyWorldQueries(queries, logic, activeLevel, hostLevelIds, error)) {
    const auto result = queries.read({"legacy", "item", {}, "key"});
    if (result.status == fuhgame::runtime::FactStatus::Value) {
        const double count = result.value.number;
        // Condition-Auswertung folgt QE-04; keine Mutation in einem Provider.
        (void)count;
    }
}
```

Der Vertrag benötigt kein OpenGL, kein Betriebssystem, keine neuen
Bibliotheken und kein Web-spezifisches Dateiformat. Nativer Desktop und
Headless können denselben SDK-Vertrag nutzen; tatsächliche Browser- und
Referenzspiel-Integration ist noch nicht nachgewiesen.

## QE-03B.1: stabile ECS-Identität und lesende Entity-Provider

`runtime/entity_world_query.hpp` stellt einen GL-freien Resolver für
eine bereits materialisierte Ebene bereit. Die kleine Bridge
`runtime/level_entity_query.hpp` liest **direkt** aus
`project::LevelInstance::placements[placementId].entities[entityId]`
(über find, ohne Einfügen). Der existierende PrefabInstance-Index und
die Registry bleiben die einzigen Eigentümer der Zuordnung bzw. ECS-Daten.
Keine zusätzliche Entity-Tabelle, kein Kopieren von Komponenten.

- Validierung: aktive Level-ID muss im bekannten Levelkatalog stehen,
  Root muss in der Registry leben; Entity-Tupel muss vollständig sein.
- Bekannte andere Level liefern Unloaded, unbekannte Level Unknown.
  Unloaded bezieht sich auf den Level, nicht auf die Existenz eines
  bestimmten dort noch nicht auflösbaren Prefab-Members.
- Fehlende Placement-/Entity-ID im aktiven Level: Unknown.
  Ein vorhandener Zuordnungseintrag mit ehemals gültigem, jetzt veraltetem
  Registry-Handle: Destroyed. Die Generation verhindert aliasierende
  Treffer bei Wiederverwendung des ECS-Index. Ein ungültiger Sentinel
  oder Lookup-Fehler ist ProviderError.
- Ein zerstörter Level-Root liefert Unloaded, selbst wenn dessen Index
  wiederverwendet oder die LevelInstance-Karte neu befüllt wurde.
  Ein alter View darf nie die Karte eines neuen Root lesen.
- Die stabilen Adressen referenzieren den **authored Platz**, nicht eine
  persistente individuelle Wiedergeburts-ID. Nach neuer Materialisierung
  kann derselbe authored Schlüssel bewusst auf die neue Entität zeigen.
  Dynamische, nicht platzierte Native-Entitäten/Instanzidentität sowie
  Tombstones über Save/Reload hinaus benötigen einen Owner-Vertrag in B.2/QE-10.

`EntityFactResolver::addPresence()` registriert `ecs.exists` (Entity,
Subject `self`, Boolean). Eine lebende Entität ergibt Value(true);
zerstört oder entladen ergibt den jeweiligen Status, nicht Value(false).
`add()` akzeptiert weitere typisierte Entity-Deskriptoren und einen
lesenden Callback, der nur bei lebender Entität den transienten Handle
und `const entity::Registry&` erhält. Fehler und Werttypen werden wie
in QE-03A zentral geprüft. Kein Schreibzugriff auf ECS.

```cpp
#include <fuhgame/runtime/level_entity_query.hpp>
// registry und levelInstance sind vorhandene Host-Objekte.
auto resolver = fuhgame::runtime::levelEntityResolver(
    registry, levelInstance, activeLevelId, knownLevelIds, error);
fuhgame::runtime::WorldQueries queries;
if (resolver && resolver->addPresence(queries, error)) {
    const auto result = queries.read({"ecs", "exists",
        {fuhgame::runtime::FactScopeKind::Entity, "root", activeLevelId, "gate"}, "self"});
    // Value(true), Unknown, Destroyed, Unloaded usw.; keine Mutation.
    (void)result;
}
```

Der View und registrierte Callbacks leihen Registry und LevelInstance.
Vor deren Zerstörung müssen alle Views/Registries retired werden;
bei Levelwechsel erst alte Views verwerfen, dann neue Materialisierung
auflösen und registrieren. Die Root-Generation schützt zusätzlich
gegen versehentliche Wiederverwendung des alten Views, solange seine
Owner noch existieren. Read nur auf dem Host-Thread an konsistenten
Tick-Grenzen. Der Resolver ist kein übergreifender Spawn-Manager.
NativeModuleCatalog und gemeinsamer Player-/PlaySession-Einstieg werden
in B.2 integriert; bisher kein automatischer Aufruf im Quest-Interpreter.

## Weitere Lieferungen

- **QE-03B.2:** aktivierte NativeModuleCatalog-Provider, dynamische Entity-Owner
  und gemeinsames Host-Wiring
  (Player, PlaySession). Die bestehende Objective-Bridge bleibt bis
  dahin unverändert. Kein Schreibzugriff auf fremde Owner.
- **QE-03C:** begrenzte Beobachtung konkreter Query-Abhängigkeiten
  und geordnete Änderungsnotifikation nach Fixed-Tick-Owner-Updates,
  narrative Fakten als eigener Eigentümer mit Save-Vertrag (QE-10).
- **QE-04:** reine, typisierte Conditions und Composite AND/OR/NOT
  auf dem eindeutigen Query-Ergebnis; Actions/Event-Dispatcher QE-05/06.

## Tests

`ctest --test-dir build -C Release -R 'gameplay_world_query|gameplay_entity_world_query|project_level' --output-on-failure`

CTest verwendet die echte `GameLogic`, zwei unabhängige Provider,
Asset-Kataloge, typ-/scope-/limitvalidierte Deskriptoren, den
Entity-Referenzvertrag, unbekannte/entladene/zerstörte Zustände
(im Testprovider), fehlerhafte Callback-Ergebnisse, fehlende Werte,
atomare Registrierung und echten GameLogic-Levelwechsel. B.1 ergänzt `gameplay_entity_world_query` mit echter Registry, Generationen,
Scope-Isolation, Zerstörung, Indexwiederverwendung, Unload und erneutem
Level-View. `level_test` nutzt den Resolver an einer echten Hybrid-Level-
Materialisierung und prüft das Root-Unload. Die
bestehenden Gameplay- und Quest-Tests laufen weiterhin in der
plattformübergreifenden Unit-CI. Es gibt keine neue GUI; keine
Screenshots für diesen Headless-Vertrag erforderlich.

[Quest-System](quest-system.md) · [Roadmap](../roadmap.md#qe)
