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
bestehende LevelInstance und Registry; Native-/Host-Anbindung in B.2a.
Instanz-IDs können als exakte Dezimalstrings übergeben werden.

Ein Deskriptor enthält einen eindeutig erwarteten Typ: Boolean,
Integer (exakt bis 2^53−1), Number (endlich), String oder AssetId.
Eine AssetId ist nur bei vorhandenem Manifest-ID-Katalog und
erfolgreicher Auflösung gültig. Keine implizite Typumwandlung.
`describe()`/`descriptors()` liefern stabile Metadaten ohne
Provider-Aufruf; die Reihenfolge ist lexikografisch nach Schlüssel.
Maximal 296 Deskriptoren je Registry (248 native, 13 bisherige Built-ins, bis zu 35 narrative), doppelte Schlüssel werden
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
NativeModuleCatalog und gemeinsamer Player-/PlaySession-Einstieg für
native Quest-Objectives sind seit B.2a angebunden. Allgemeine typisierte
Condition-Knoten bleiben QE-04.

## QE-03B.2a: NativeModuleCatalog und gemeinsame Host-Brücke

Die reinen Datentypen (`FactAddress`, `FactDescriptor`, `FactResult`,
Scopes und Status) liegen jetzt in `project/world_fact.hpp`.
Die bisherigen `runtime::`-Namen bleiben als Aliase erhalten.
Dadurch hängt die Projekt-/Modulschicht weiterhin nicht von Runtime ab.

Ein statisch verlinktes Modul ergänzt `NativeModule::worldQueries`
mit Paaren aus Deskriptor und lesendem `NativeFactReader`.
Der Descriptor-Namespace muss **exakt der eigenen Modul-ID** entsprechen,
nicht nur deren Präfix. Ein Query-Schlüssel besteht aus Namespace,
Query-ID und Scope-Typ; doppelte Schlüssel, ungültige Beschreibungen,
leere Reader oder eine Überschreitung der 248 Native-Deskriptoren
(13 Plätze für Built-ins reserviert seit B.2b.2) werden atomar abgelehnt.
`NativeModuleCatalog::worldQueryDescriptors` liefert die Metadaten
der vom Manifest ausgewählten Module ohne Reader-Aufruf. Die Aktivierung
kopiert die Reader in den isolierten NativeModuleRun; Fehler belassen
vorige Registrierung/Aktivierung unverändert. Kein dynamisches Laden
von Programmen und keine aus JSON ausführbaren Callbacks.

```cpp
// In der Registrierung des eigenen, verlinkten Moduls:
module.worldQueries.push_back({
    {module.id, "ready", fuhgame::project::FactScopeKind::Game,
        fuhgame::project::QuestValueKind::Boolean},
    [](const fuhgame::project::NativeFactContext& context) {
        fuhglgraphics::io::Json value;
        value.type = fuhglgraphics::io::Json::Type::Bool;
        // Beispiel: ein beliebiger spielinterner Read-only-Check.
        value.boolean = context.registry.size() > 0;
        return fuhgame::project::FactResult::known(value);
    }
});
```

`runtime::buildWorldQueries` komponiert die vorhandenen sieben
Legacy-Queries, `ecs.exists` und die aktivierten Native-Queries
transaktional, mit Asset-ID-Katalog und passend validierter
EntityFactResolver-Materialisierung. Entity-Scopes werden vor dem
Reader-Aufruf generationensicher aufgelöst; bei Unknown/Unloaded/
Destroyed wird kein Native-Reader aufgerufen. Level-Scopes werden
gegen die bekannten Level-IDs geprüft und nur für den aktiven Level
an das Modul weitergeleitet. Andere Scopes gehören dem jeweiligen
Modul-Owner, der deren konkrete Identität selbst prüft. Der Callback
bekommt ausschließlich const Registry, die Adresse und optional den
transienten aufgelösten Entity-Handle; keine neue Datenhaltung.
Game-/Level-Queries liefern keine Entity-Handle. Der zentrale
WorldQueries-Vertrag prüft Typ, Status und Asset-Referenzen.

Player und PlaySession rufen dieselbe `nativeWorldFactReader`-Brücke
am bestehenden Quest-Tick-Einstieg auf. Sie bindet die aktuelle
LevelInstance, Registry und GameLogic; die validierten Level-IDs
stammen aus GameProject::levelPaths (bei älteren direkten SDK-Aufrufen
nur der aktive Level). Die Registry wird erst beim ersten
`NativeQuestObjectiveContext::fact(address)`-Aufruf gebaut und nur
innerhalb eines Ticks wiederverwendet. Keine Änderung der alten
`ruleValue`-/`itemCount`-Funktionen, keine Änderung der Fixed-Tick-
Reihenfolge, keine Abfrage während eines Levelwechsels. Bestehende
Objective-Reader ohne Fact-Aufrufe bleiben unverändert.
Fehler beim View-Aufbau ergeben ProviderError, kein stilles False.
Die FactAccessor-/Probe-Lebenszeit endet mit dem Tick; keine
Callback-Referenzen über den Levelwechsel hinaus speichern.

B.2a integriert den Zugriff für bereits registrierte native
Quest-Objectives; die freie Condition-Auswertung folgt QE-04.
Native-Entity-Owner folgen in B.2b. Browser-/WASM-Gesamtbuild
und Save-Datei-Integration sind nicht Teil dieses Schritts.

## QE-03B.2b.1: dynamische modul-eigene Entitäten

`FactScopeKind::DynamicEntity` trennt individuelle Inkarnationen von
authored Placements. Die Adresse verlangt `scope.id` (stabile
Inkarnations-ID), `scope.level` (Level-ID), ein leeres
`scope.placement` und `scope.owner` (exakte native Modul-ID).
Die alten Scope-Typen akzeptieren kein Owner-Feld; vorhandene Adressen
bleiben gültig. Eine Query im Modul-Namespace darf nur dynamische
Entitäten desselben Owners lesen. `ecs.exists` (DynamicEntity, Subject
`self`, Boolean) kann jeden ausgewählten Owner abfragen. Die
Registry-Grenze steigt um einen reservierten Built-in-Platz auf 257;
die bisherige Kapazität von 248 Native-Queries bleibt erhalten.

Ein ausgewähltes Modul kann `NativeModule::dynamicEntityResolver`
registrieren. Dynamische Deskriptoren erfordern diese Strategy.
Der Resolver bekommt nur die const Registry und die vollständige
stabile Adresse; er muss seine eigenen ECS-Daten lesen, nicht fremde
Objekte beanspruchen. Er wird pro Abfrage aufgerufen (kein Handle-Cache).
Mit `Value` gibt er einen transienten Handle zurück, andernfalls
einen Status ohne Handle. Unbekannte IDs/Owner: Unknown; explizit
in den Owner-Daten vermerkte Retirement-ID: Destroyed; bekannte,
nicht lesbare Daten: Unavailable. Die Engine prüft Generation und
Sentinel und isoliert Exceptions oder ungültige Ergebnispaare.
Fremde/ungültige Adressen und entladene Level rufen den fachlichen
Reader nicht auf. Die Root-Generation schützt auch dynamische Views.

Beispiel für einen Zugriff, nachdem ein Modul die ID vergeben und
seinen Resolver registriert hat:

```cpp
using namespace fuhgame::project;
const FactAddress address{"ecs", "exists",
    {FactScopeKind::DynamicEntity, "incarnation-42", "town", {}, "native.example"}, "self"};
const auto result = context.fact(address); // im NativeQuestObjectiveContext
```

Der Owner muss IDs eindeutig und **nicht wiederverwendbar** vergeben,
auch nach Levelwechsel und Save/Reload, solange eine Quest darauf
verweisen kann. Die Engine erzwingt die Generation eines zurückgegebenen
Handles, aber nicht die fachliche Ehrlichkeit der ID-Zuordnung.
Ein Zähler oder ein äquivalenter dauerhafter Mechanismus und erforderliche
Retirement-Einträge gehören in die bestehenden Owner-Daten und dessen
`NativeState` (keine ECS-Handles serialisieren). Beim Restore rekonstruiert
der Owner nur Zuordnungen zu tatsächlich wiederhergestellten Inkarnationen.
Eine neue Entität mit demselben Namen darf niemals die alte ID erhalten.
Die Engine fügt keine zweite Spawn-Tabelle oder neue Save-Datei hinzu.
QE-10 muss die Quest-Persistenz gemeinsam mit dem Owner-Vertrag abnehmen.

### Referenzspiel-Abgleich

Das [Vogtland-Action-RPG mit Tower Defense](https://github.com/FuhMhanShu/FuhTowerDefense)
wird laut README im Repository FuhTowerDefense weiterentwickelt;
`main.cpp` registriert `native.tower-defense` und
`towerdefense::nativeState()` (`state.hpp`). In `waves.hpp`
erzeugt das Modul `runtime::SpawnRequest` über `spawnOf`, die
NPCs selbst werden vom Engine-Host verwaltet. Der aktuelle
`SpawnRequest::id`-Vertrag in `runtime/spawn.hpp` garantiert
Eindeutigkeit nur unter gleichzeitig vorhandenen NPCs; er ist daher
**keine** dauerhafte Inkarnations-ID. Eine Referenzspiel-Anbindung
darf weder einen Request-Handle noch diesen Namen als dynamische
Quest-Identität ausgeben.

B.2b.1 schafft die Schnittstelle für modul-eigene ECS-Entitäten.
B.2b.2 ergänzt den tatsächlichen Host-Owner `NpcAgents` unten.
Die konkrete Abnahme im Spielrepo und Save/Restore bleiben offen.

## QE-03B.2b.2: host-eigene NPC-Inkarnationen

Player und PlaySession benutzen dieselbe `NpcAgents::add`-Methode,
auch bei `SpawnRequest`. NPCs sind Navigationsobjekte, keine ECS-
Entitäten; deshalb bleibt `DynamicEntity` unverändert und der
Host erhält den separaten Scope `SpawnedNpc`. Kein Spielcode in der
Engine, keine Änderung an den bestehenden Spawn-/Kampf-Requests.

`NpcSpawnEpochs` gehört zum Run bzw. zur PlaySession und vergibt
bei jedem Levelaufbau eine neue Epoche, auch bei erneutem Betreten
desselben Levels. Jeder erfolgreiche Spawn verbraucht eine serielle
Nummer; `NpcSpawnIdentity` bildet daraus einen kanonischen Dezimalstring
`epoch-serial` (zwei exakte 64-bit-Werte, ohne JSON-Zahlkonvertierung).
Fehlgeschlagene Spawns verbrauchen keine Seriennummer. Keine
Wiederverwendung, kein Wraparound, keine zufälligen IDs. Authored
NPCs haben keine Spawn-Identität. SDK-Hosts müssen bei wechselnden
NpcAgents dieselbe Epochquelle übergeben. Ein Standalone-Owner
hat eine lokale Epochquelle für seine eigenen Builds.

Die aktuelle Epoche und die Obergrenze vergebener Seriennummern
genügen, um im aktuellen Level entfernte Ziele von nie vergebenen
zu unterscheiden. Es gibt keine wachsende Tombstone-Liste;
die vorhandene begrenzte Agent-Tabelle liefert die Live-Daten.
Eine frühere Epoche in einem neu materialisierten Level ergibt
Unknown (kein Nachweis über die alte Inkarnation möglich); ein
bekannter inaktiver Level oder ein entladener Query-View Unloaded.
Destroyed bedeutet hier eine nachweislich in der aktuellen
Materialisierung ausgegebene, inzwischen entfernte Inkarnation;
Kampf-Niederlage wird separat gelesen und ist nicht identisch mit
Entfernung. Das gilt auch für wiederverwendete Namen und Slots.

| Query | Scope | Subject | Typ |
| --- | --- | --- | --- |
| npc.incarnation | Level | gegenwärtiger Spawn-Name | String |
| npc.exists | SpawnedNpc | self | Boolean |
| npc.defeated | SpawnedNpc | self | Boolean |
| npc.health | SpawnedNpc | self | Number |

Die erste Query dient nur der einmaligen Entdeckung. Die Quest
bewahrt anschließend die zurückgegebene ID, nicht den Spawn-Namen.

```cpp
using namespace fuhgame::project;
const auto found = context.fact({"npc", "incarnation",
    {FactScopeKind::Level, "town", {}, {}}, "guard-1"});
if (found.status == FactStatus::Value) {
    // ID im Quest-Binding halten; danach nicht erneut per Name auflösen.
    const auto hp = context.fact({"npc", "health",
        {FactScopeKind::SpawnedNpc, found.value.str, "town", {}}, "self"});
    (void)hp;
}
```

Der SpawnedNpc-Scope verlangt Inkarnations-ID und Level-ID, kein
Placement und keinen Modul-Owner. Er ist für Host-Queries reserviert.
Ohne übergebenen NPC-Owner liefert die Abfrage Unavailable. Die
vier zusätzlichen Built-ins erhöhen die Registry-Grenze auf 261,
die Native-Kapazität bleibt 248. Die bestehende read-only Host-Brücke
fragt direkt den aktuellen NPC-Owner ab; keine neue Datenbank.
IDs sind **run-lokal**, nicht über gespeicherte Spiele hinweg stabil.
QE-10 muss Epochquelle, Zuordnung und Quest-Referenzen gemeinsam
persistieren; Quest-Speicherung ist aktuell ausdrücklich gesperrt.

Referenz: `FuhTowerDefense/waves.hpp` erzeugt seine Gegner über
`SpawnRequest`; mit dieser Engine-Version erhalten sie automatisch
Host-IDs. Ein konkretes Quest-Beispiel und CI-Abnahme im Spielrepo
folgen nach Übernahme der Engine-Version. Die Spielquellen wurden
nicht geändert.

## QE-03C.1: begrenzte Beobachtung konkreter Fakten

`runtime/world_fact_observer.hpp` stellt eine eigenständige,
GL-freie Observer-Strategy auf dem bestehenden read-only
`FactReader` zur Verfügung. Sie hält nur die zuletzt beobachteten
Status und skalaren Werte konkreter Abhängigkeiten, nicht den
Spielzustand. Die Datenbesitzer bleiben unverändert.

- Ein Run-Owner setzt die **Vereinigung der benötigten exakten
  Adressen** über `setDependencies`. Keine Wildcards, globale
  Suche oder Implizit-Abonnements. Maximal 256 Eingabeadressen;
  Dubletten werden strukturell dedupliziert.
- Der Schlüssel enthält Namespace, Query, Scope-Typ, ID, Level,
  Placement, Owner und Subject. Unterschiedliche Owner oder
  Inkarnationen werden nicht zusammengefasst.
- Registrieren und Ersetzen lesen keine Provider. Ungültige Adressen
  oder Überschreitung der Grenze lassen die vorige Menge unverändert.
  Beibehaltene Abhängigkeiten behalten ihren Baseline-Wert; neue
  oder nach Entfernen wieder hinzugefügte starten ohne Baseline.
- Ein Host ruft `sample(tick, reader, changes, error)` erst nach
  den Owner-Updates einer konsistenten Tick-Grenze auf. Jeder
  eindeutige Schlüssel wird genau einmal und in lexikografischer
  Strukturreihenfolge gelesen. Der erste Sample legt nur die Baseline
  fest; danach erzeugen Wert- oder Statusänderungen je einen
  `WorldFactChange` mit Tick, Adresse, vorher/nachher.
- Zwischenzustände innerhalb des Ticks werden bewusst zusammengefasst.
  Es handelt sich nicht um ein Protokoll sämtlicher Schreiboperationen.
  Exakte skalare Vergleiche (kein Epsilon; +0 und -0 sind gleich).
  Fehlende Werte sind getrennte Status, nie False/Null/0. Auch
  Übergänge zu/von ProviderError sind diagnostisch sichtbar;
  Exceptions und ungültige Roh-Ergebnisse werden entsprechend
  normalisiert. Der Observer übernimmt nur kanonische Skalardaten.
- Ticknummern müssen strikt steigen und ungleich null sein.
  Bei Pause/Levelumbau keinen Sample aufrufen; Lücken sind zulässig.
  Eine fehlende Reader-Funktion bei vorhandenen Abhängigkeiten
  oder eine ungültige Ticknummer lehnt den Sample atomar ab.
  Ein erfolgreicher Sample ersetzt das Ausgabebatch, auch wenn
  keine Änderung vorliegt. Es gibt keine wachsende Eventqueue.
- Der Reader wird nur während des Samples geliehen, keine
  mutierenden oder reentranten Callbacks. Verbraucher können
  anschließend dasselbe unveränderliche Batch auswerten.
  `reset()` löscht alle Abhängigkeiten, Baselines und Ticknummer
  an einer expliziten Run-Grenze.

```cpp
#include <fuhgame/runtime/world_fact_observer.hpp>
using namespace fuhgame::runtime;

WorldFactObserver observations; // Eigentümer: ein Spiel-Run
std::string error;
std::vector<WorldFactChange> changes;

// Explizite Abhängigkeiten, z. B. aus späteren Conditions/Global Rules.
const FactAddress gold{"legacy", "variable", {}, "gold"};
const FactAddress gate{"native.example", "open", {}, "gate"};
if (observations.setDependencies({gold, gate}, error)) {
    // queries: bereits aufgebauter, read-only View der konsistenten Welt.
    if (observations.sample(fixedTickNumber,
        [&](const FactAddress& address) { return queries.read(address); },
        changes, error)) {
        // Erst nach erfolgreichem Sample das geordnete Batch auswerten.
        // Noch keine automatische Action- oder Event-Ausführung.
    }
}
```

Der Vertrag benötigt keine Grafikbibliothek zur Laufzeit, keine
neue Save-Datei, kein Signal-Abonnement an fremden ECS-Komponenten
und keine globale Eventqueue. Die explizite Beschränkung auf wenige
Hundert Abhängigkeiten schützt auch ältere Hardware. C.1 liefert
den getesteten Kern; C.2 bindet ihn an die gemeinsamen Player-/
PlaySession-Ticks und die Abhängigkeitsverwaltung an. C.3 behandelt
die narrativen Fakten als eigenen Owner. QE-04/06 nutzen später
die generischen Batches für Conditions/Events, QE-10 für Persistenz.

## QE-03C.2: gemeinsame Run- und Tick-Anbindung

Der bestehende `QuestHost` besitzt einen Observer pro Spiel-Run, auch
wenn der Quest-Katalog leer ist. Player und PlaySession verwenden denselben
`nativeQuestFixedTick`-Adapter nach den erfolgreichen Gameplay-Systemen.
Der Adapter erstellt den lesenden Provider-View nur bei Bedarf. Der Observer
liest jede überwachte Adresse einmal; zusätzliche direkte Objective-Abfragen
dürfen dieselbe Adresse erneut lesen (kein allgemeiner Wert-Cache).

- `NativeModule::worldFactDependencies` enthält exakte, statische Adressen,
  auch aus anderen Provider-Namespaces. Der Katalog validiert bei
  Registrierung und Aktivierung und vereinigt nur die im Manifest
  ausgewählten Module, ohne eine Callback-Ausführung. Unbekannte
  Provider bleiben als Query-Status beobachtbar.
- `QuestHost::setFactDependencies(owner, addresses, error)` ersetzt
  die Menge eines klar benannten Verbrauchers; die leere Menge entfernt ihn.
  Maximal 256 Owner, 256 Eingabeadressen je Owner und 256 unterschiedliche
  Adressen insgesamt. Retained Baselines bleiben erhalten.
  PlaySession bietet zusätzlich `setWorldFactDependencies` für SDK-Clients;
  diese können die native Menge nicht überschreiben.
- Bei einem erfolgreichen, relevanten Tick: **Owner-Updates → Sample →
  Objective-Auswertung → Veröffentlichung**. Native Objectives erhalten
  das aktuelle Batch über `NativeQuestObjectiveContext::factChanges`
  (geliehen, nur innerhalb des Aufrufs; bei der alten Probe null).
  Explizite Objective-Signale behalten ihren Vorrang. Fehler übernehmen
  weder die gestagten Baselines noch das Batch oder den Beobachtungstick.
  Ein bereits fortgeschrittener Gameplay-Tick ist nicht rollbackbar.
- `worldTick()/factChanges()` bzw. `worldFactTick()/worldFactChanges()`
  geben den letzten erfolgreichen Tick und das aktuelle Batch zurück.
  Bei Pause, Spielende und ausstehendem Levelwechsel bleibt der letzte
  Stand absichtlich unverändert; Verbraucher erkennen neue Batches an
  der Ticknummer. Beim nächsten gültigen Level-Tick kann sich der Status
  z. B. von Value zu Unloaded ändern. Ein expliziter Einzelschritt im
  Editor zählt als Tick. Neue Runs und erfolgreiche Save-Loads starten
  die Beobachtung neu; Baselines und Batches werden nicht serialisiert.
- Ohne Abhängigkeiten gibt es keine World-Query-Samples. Die Registrierung
  erfolgt ohne Änderungen an Spielprojekten automatisch für ausgewählte
  Module; keine neue Save-Sperre für Projekte ohne Quest-Katalog.

```cpp
// Beim Aufbau eines bereits registrierten NativeModule:
module.worldFactDependencies = {
    {"legacy", "variable", {}, "reputation"},
    {"native.example", "open", {}, "gate"}
};
// Im NativeQuestObjectiveReader: context.factChanges ist bei Host-Ticks
// ein Zeiger auf das aktuelle (möglicherweise leere) geordnete Batch.
```

Der Batch ist noch kein allgemeiner Event-Dispatcher. Die dynamische
Dependency-Ableitung aus Bedingungen und die Ausführung von Konsequenzen
folgen QE-04/05/06. Browser-spezifische Host-Integration bleibt Teil
der bestehenden Browser-Quest-Roadmap; der Kern ist GL-frei.

## QE-03C.3: narrativer Weltzustand

`runtime::NarrativeFacts` ist der einzige neue Datenbesitzer. Er gehört
zum bestehenden `QuestHost` (ein Spiel-Run, nicht ein Level) und speichert
ausschließlich narrative Daten, z. B. eine Entscheidung, Ruf, Vertrauen
oder die Bezeichnung eines Verhandlungsergebnisses. Inventar, Geld, ECS,
NPC-Gesundheit, Legacy-Variablen und native Modulzustände behalten ihre
bisherigen Owner. Ein narratives Faktum wird nicht automatisch in andere
Spielsysteme geschrieben; dazu dienen später Conditions/Actions/Events.

### Adressen und Typen

Reservierter Namespace `narrative`, fünf Query-Lanes (`boolean`, `integer`,
`number`, `string`, `asset`) und die vorhandenen stabilen Scopes Game,
Level, Region, Faction, Quest, Instance, Entity (authored Level/Placement/
Prefab-Entity-Tupel). Der vollständige Adressschlüssel einschließlich
Typ-Lane ist die Identität; kein Scope-Fallback und keine Typkonvertierung.
Narrative Level-/Entity-Fakten bleiben auch bei entladenem Level lesbar,
weil sie kein physisches ECS-Objekt abfragen. Die Engine setzt keine
implizite Existenz- oder Lebensdauerprüfung für die benannte narrative
Entität voraus. Quest-/Instance-IDs sind explizite Schema-Schlüssel,
nicht automatisch deklarierte Quest-Locals. Dynamische Entity- und
SpawnedNpc-Inkarnationen sind bis zum geklärten Save-/Lifetime-Vertrag
bewusst nicht eingeschlossen; es gibt noch keine automatisch abgeleiteten
Instanz-Deklarationen.

`project::NarrativeFactDefinition` enthält eine exakte Adresse und einen
optionalen Initialwert. Die Deklaration ohne Wert ist Unavailable;
eine nicht deklarierte gültige Adresse ist Unknown; eine syntaktisch
ungültige Adresse InvalidAddress. False, 0 und leerer String sind Werte.
Integer sind im exakt darstellbaren JSON-Integer-Bereich, Number endlich,
String UTF-8/4096 Bytes gemäß Quest-Validierung; Asset IDs müssen im
Manifest existieren. Dieselbe Validierung gilt für Default, Write und
Restore. Die Grenzen sind 1024 Deklarationen pro Run, 256 Writes je
Transaktion und 35 zusätzliche mögliche Provider-Deskriptoren (die
248 bisherigen nativen Provider bleiben unverändert).

### Registrierung, Mutation und Lebensdauer

- NativeModuleCatalog vereinigt die statischen
  `NativeModule::narrativeFacts` der ausgewählten Module, prüft Kollisionen,
  Grenzen und Manifest-Referenzen atomar. Nur registrierte, vertrauenswürdige
  Host-C++-Module deklarieren hier; es gibt noch kein neues Quest-Assetformat.
- Player und PlaySession konfigurieren den narrativen Owner gemeinsam mit
  dem QuestHost. SDK-Hosts können die Schema-Liste direkt an
  `QuestHost::configure` übergeben. Neue Projekt-/Run-Grenzen setzen
  Defaults wieder ein, Levelwechsel behalten Werte.
- `apply`/`applyNarrativeFacts` ist die vertrauenswürdige Owner-Schnittstelle
  zwischen Ticks (auch über PlaySession). Alle exakten Adressen müssen
  vorher deklariert sein, alle Werte werden validiert. Ein leerer
  optionaler Wert setzt explizit Unavailable. Fehler oder doppelte
  Adressen verwerfen die gesamte Transaktion.
- `addNarrativeWorldQueries` registriert lesende Deskriptoren im vorhandenen
  Query-View. Native Objective-Reader lesen damit über `context.fact`,
  nicht über einen Schreibcallback. Der C.2-Observer beobachtet explizit
  deklarierte Dependencies wie bisher; Änderungen am Owner sind an der
  nächsten gültigen Tick-Grenze sichtbar.
- Das Fact-Register enthält keine automatische Entscheidungsausführung
  und keine JSON-/MCP-Schreibbefehle. In QE-05 erhält die validierte
  Action-Registry einen Adapter auf die Owner-Transaktion.

```cpp
// Statisches Modul-Schema; Spiel-IDs bleiben im Spiel-Repo.
const project::FactAddress agreement{"narrative", "boolean", {}, "agreement"};
fuhglgraphics::io::Json initial;
initial.type = fuhglgraphics::io::Json::Type::Bool;
initial.boolean = false;
module.narrativeFacts = {{agreement, initial}};
module.worldFactDependencies = {agreement};

// Vertrauenswürdiger SDK-Host, zwischen zwei Ticks (später Action-Adapter).
auto accepted = initial;
accepted.boolean = true;
if (!host.applyNarrativeFacts({{agreement, accepted}}, error)) {
    // Diagnose; es wurde nichts geschrieben.
}
// Ein NativeQuestObjectiveReader liest context.fact(agreement).
```

### Persistenzvertrag

`snapshot()` erzeugt deterministisches JSON formatVersion 1 mit
vollständigem Adressschlüssel und je einem Wert (null ausschließlich
für Unavailable). Die Deklarationen und ihre Defaults stammen weiterhin
aus der aktuell konfigurierten Definition; das Restore verlangt exakt
dieselbe Adress-/Typmenge und prüft alle Werte, IDs, Version und
Vollständigkeit vor Veröffentlichung. Geänderte Defaults ändern beim
Restore nicht die gespeicherten Werte. Kein automatischer Schema-Upgrade,
kein Datei-I/O und keine eigene Save-Datei. Restore am QuestHost setzt
die Beobachtungs-Baselines zurück; kein künstlicher Änderungsbatch für
die Ladeoperation. Die gemeinsame SaveGame-Integration samt
Schema-Migration und Quest-Historie folgt QE-10. Bis dahin sperren die
bestehenden Host-Save-Pfade Projekte mit narrativem Schema, um keinen
Datenverlust zu verschleiern. Spiele ohne solches Schema bleiben
unverändert. Der Kern bleibt GL-/Dateisystem-unabhängiger C++17-Code;
Browser-Host-Abnahme bleibt separat.

## Weitere Lieferungen

- **QE-03B.2b.3:** Referenzspiel-Abnahme mit konkretem Quest-Beispiel nach Engine-Update.
- **QE-03C.2 (implementiert):** Host-Wiring und gemeinsame Abhängigkeitsverwaltung an Fixed-Tick-Grenzen; PR #261 gemergt, Plattform-CI erfolgreich (52813704757).
- **QE-03C.3 (implementiert):** narrativer Owner mit Daten-Snapshot-Vertrag; Plattform-CI ausstehend, Save-Datei und Migration in QE-10.
- **QE-04:** reine, typisierte Conditions und Composite AND/OR/NOT
  auf dem eindeutigen Query-Ergebnis; Actions/Event-Dispatcher QE-05/06.

## Tests

`ctest --test-dir build -C Release -R 'gameplay_world_query|gameplay_narrative_facts|gameplay_world_fact_observer|gameplay_entity_world_query|project_level|project_native_modules|runtime_npc_spawn|editor_module_scene' --output-on-failure`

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

B.2a erweitert `project_native_modules`: Manifest-Auswahl, Namespace-/Scope-/Typprüfung,
doppelte/überzählige Registrierungen, atomare Aktivierung, echter ECS-Zugriff,
Unloaded/Destroyed ohne Reader-Aufruf und ein native Objective über dieselbe
lazy Host-Brücke. B.2b.1 prüft zusätzlich dynamische Owner-Auswahl, fehlende Resolver,
malformierte Adressen, Status-/Exception-Vertrag, echte Indexwiederverwendung,
Retirement und Root-Unload/Rematerialisierung. Desktop-Host-Build und Plattform-CI stehen aus.

B.2b.2: `runtime_npc_spawn_identity` testet Epochen/Serien, kanonische IDs,
Überlauf- und Alias-Schutz. `runtime_npc_spawn` prüft echten NPC-Owner,
Quest-Bridge, Gesundheit/Niederlage/Despawn, Slot-/Namensrecycling und
Level-Neumaterialisierung. `editor_module_scene` prüft die Identität
nach echtem SpawnRequest und Despawn. Plattform-CI ausstehend.

C.1: `gameplay_world_fact_observer` prüft deduplizierte vollständige Schlüssel,
atomare Abhängigkeits-/Tick-Validierung, einzelne Samples, stabile Reihenfolge,
Wert-/Statuswechsel, Provider-Fehler, unabhängige Beobachter und echten
GameLogic-Levelwechsel. Kein automatischer Tick-Aufruf in diesem Teilschritt.

C.2: `gameplay_quest_host` prüft Quelle/Union, fehlenden Reader, übersprungene
Ticks, Neuinitialisierung und atomare Veröffentlichung bei Probe-Fehler.
`project_native_modules` prüft ausgewählte Metadaten, Grenzen, echte ECS-
Änderungen und Batch-Zugriff des Native Objectives. `editor_module_scene`
prüft native System-Updates, Beobachtung ohne Quests und Restart über die
echte PlaySession. Die ersten beiden Tests sowie der Observer-Test liefen
lokal GL-frei erfolgreich; Editor-/Player-Gesamtbuild und Plattform-CI offen.

C.3: `gameplay_narrative_facts` prüft Typ-/Scope-Isolation, Unavailable,
Manifest-Assets, atomare Writes und Schema-Validierung, Snapshot-Roundtrip,
Rollback bei defektem Snapshot, Grenzen, Observer-Batch und unabhängige
Runs. `project_native_modules` prüft Modul-Selektion, Kollisionen und
native Objective-Auswertung samt narrativer Fakten über Levelwechsel.
`editor_module_scene` prüft die Initialisierung und Run-Grenze über
die echte PlaySession. Vollständiger Player-/Editor-Build und
Plattform-CI ausstehend.
