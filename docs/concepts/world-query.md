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
Keine ECS-Index-/Generationshandle werden gespeichert. Die konkrete
Auflösung der Entity-Tupel und ihrer Lebenszeit folgt QE-03B.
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
| Destroyed | Owner kennt die Zerstörung explizit (echter ECS-Resolver in B) |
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

## Weitere Lieferungen

- **QE-03B:** stabile ECS-Resolver mit Level-/Entity-Lebenszeit,
  aktivierten NativeModuleCatalog-Providern und gemeinsamem Host-Wiring
  (Player, PlaySession). Die bestehende Objective-Bridge bleibt bis
  dahin unverändert. Kein Schreibzugriff auf fremde Owner.
- **QE-03C:** begrenzte Beobachtung konkreter Query-Abhängigkeiten
  und geordnete Änderungsnotifikation nach Fixed-Tick-Owner-Updates,
  narrative Fakten als eigener Eigentümer mit Save-Vertrag (QE-10).
- **QE-04:** reine, typisierte Conditions und Composite AND/OR/NOT
  auf dem eindeutigen Query-Ergebnis; Actions/Event-Dispatcher QE-05/06.

## Tests

`ctest --test-dir build -C Release -R gameplay_world_query --output-on-failure`

CTest verwendet die echte `GameLogic`, zwei unabhängige Provider,
Asset-Kataloge, typ-/scope-/limitvalidierte Deskriptoren, den
Entity-Referenzvertrag, unbekannte/entladene/zerstörte Zustände
(im Testprovider), fehlerhafte Callback-Ergebnisse, fehlende Werte,
atomare Registrierung und echten GameLogic-Levelwechsel. Die
bestehenden Gameplay- und Quest-Tests laufen weiterhin in der
plattformübergreifenden Unit-CI. Es gibt keine neue GUI; keine
Screenshots für diesen Headless-Vertrag erforderlich.

[Quest-System](quest-system.md) · [Roadmap](../roadmap.md#qe)
