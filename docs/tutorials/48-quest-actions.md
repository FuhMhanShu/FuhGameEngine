# Tutorial 48: Eine eigene Quest-Action registrieren (SDK)

In [Tutorial 47](47-quest-bedingungen.md) hast du festgelegt, **wann**
eine Quest einen Weg nimmt. Hier lernst du den ersten SDK-Baustein,
mit dem ein Spiel eine Konsequenz sicher ausführen kann.

**Stand QE-05C.1:** Dieses Tutorial richtet sich an C++-Entwickler.
Abschnitt 8 verwendet den neuen Action-Knoten im SDK-QuestRuntime.
Die grafische Action-Konfiguration und automatische Player-Ausführung
folgen in C.2/C.3.

## 1. Den Nachweis ausführen

Baue die Engine mit aktivierten Tests (siehe
[Entwickler-Seite](../entwickler.md)). Im Build-Ordner:

```sh
ctest --output-on-failure -R "^gameplay_action$"
```

Der Test enthält einen kleinen Kosten-/Belohnungs-Owner und einen
zweiten Adapter für die echten narrativen Fakten.

## 2. Eine Capability definieren

Lege in deinem SDK-Test ein neues C++-Beispiel an. Verwende den
installierten Engine-Target `FuhGameEngine::fuhgameengine` zum Linken.
Die Registry enthält nur die Fähigkeiten, die dein Host bereitstellt.
Das folgende vollständige Beispiel arbeitet mit einem neutralen,
lokalen Testzustand; in einem echten Spiel ersetzt ihn der zuständige
bestehende Owner.

```cpp
#include <fuhgame/runtime/action.hpp>
#include <cassert>
#include <iostream>

int main() {
    using namespace fuhgame;
    using runtime::ActionOutcome;
    using K = project::QuestValueKind;

    int balance = 10;
    std::string error;
    runtime::ActionRegistry registry;
    if (!registry.add({"native.demo.pay", 1, {{"cost", K::Integer}}},
        [&](const project::ActionArguments& arguments) -> runtime::ActionResult {
            const double cost = arguments.at("cost").number;
            if (cost < 1 || cost > balance)
                return {ActionOutcome::Rejected, "Not enough balance"};
            balance -= static_cast<int>(cost);
            return {ActionOutcome::Applied, {}};
        }, error)) {
        std::cerr << error << '\n';
        return 1;
    }

    // One dispatcher for this run; no registered assets needed here.
    runtime::ActionDispatcher dispatcher(std::move(registry), {});
    fuhglgraphics::io::Json cost;
    cost.type = fuhglgraphics::io::Json::Type::Number;
    cost.number = 3;
    const project::ActionInvocation pay{"native.demo.pay", 1, {{"cost", cost}}};

    runtime::ActionReceipt receipt;
    if (!dispatcher.dispatch("quest.1.pay.1", pay, receipt, error)) return 1;
    if (receipt.result.outcome != ActionOutcome::Applied || balance != 7) return 1;

    // Replay the SAME logical decision. It must not debit twice.
    if (!dispatcher.dispatch("quest.1.pay.1", pay, receipt, error)) return 1;
    if (receipt.result.outcome != ActionOutcome::Applied || balance != 7) return 1;

    std::cout << "Balance: " << balance << '\n';
}
```

## 3. Fehlerfälle ausprobieren

- Setze im ersten Aufruf den Betrag auf 12: Der Owner lehnt ab,
  ohne den Kontostand zu ändern.
- Setze ihn auf 1.5: Der Integer-Vertrag lehnt vor dem Callback ab.
- Ändere die Version auf 2: Die Capability ist nicht kompatibel.
- Verwende nach einer erfolgreichen Ausführung denselben Schlüssel
  mit einem anderen Betrag: Der Dispatcher meldet einen Konflikt.
- Lass einen Test-Handler nach einer Mutation eine Exception werfen:
  Der Beleg bleibt `Indeterminate`. Wiederhole keinen unklaren
  Auftrag mit einem neuen Schlüssel.

Ein neuer Schlüssel ist eine neue autorisierte Operation und kein
automatischer Retry. Bei `Rejected` kann der Spielablauf eine neue
Entscheidung anbieten. Bei `Indeterminate` muss zuerst der Owner
den Ausgang klären. Der Beleg ist derzeit run-lokal und keine
gespeicherte Spielstandsdatei.

## 4. Einen narrativen Fakt über eine Action ändern

Ab QE-05B.1 liefert `NativeModuleCatalog::actionSchemas` die
eingebauten narrativen Actions und ausgewählten nativen Capabilities.
Der folgende eigenständige SDK-Test zeigt eine gemerkte Entscheidung.
Dazu brauchst du keinen Grafikkontext und kein Projekt mit einem
vorhandenen Quest-Graphen.

```cpp
#include <fuhgame/runtime/action_native_adapter.hpp>
#include <iostream>

int main() {
    using namespace fuhgame;
    using namespace project;
    using fuhglgraphics::io::Json;
    std::string error;
    auto text = [](const std::string& value) {
        Json result; result.type = Json::Type::String; result.str = value;
        return result;
    };
    Json yes; yes.type = Json::Type::Bool; yes.boolean = true;
    Json no = yes; no.boolean = false;
    const FactAddress decision{"narrative", "boolean", {}, "access"};

    NativeModule module;
    module.id = "native.demo";
    module.narrativeFacts = {{decision, no}};
    NativeModuleCatalog modules;
    if (!modules.add(std::move(module), error)) return 1;
    Manifest manifest;
    manifest.modules = {"native.demo"};

    std::vector<NarrativeFactDefinition> definitions;
    runtime::NarrativeFacts owner;
    runtime::ActionRegistry registry;
    if (!modules.narrativeFacts(manifest, definitions, error) ||
        !owner.configure(definitions, {}, error) ||
        !runtime::buildActionRegistry(modules, manifest, owner, {}, registry, error))
        return 1;
    runtime::ActionDispatcher dispatcher(std::move(registry), {});
    const ActionInvocation set{
        "engine.narrative.set.boolean", 1,
        {{"scope", text("game")}, {"id", text("")},
         {"level", text("")}, {"placement", text("")},
         {"subject", text("access")}, {"value", yes}}
    };
    runtime::ActionReceipt receipt;
    if (!dispatcher.dispatch("quest.1.access", set, receipt, error) ||
        receipt.result.outcome != ActionOutcome::Applied)
        return 1;

    runtime::WorldQueries queries;
    if (!runtime::addNarrativeWorldQueries(queries, owner, error)) return 1;
    const auto value = queries.read(decision);
    if (value.status != FactStatus::Value || !value.value.boolean) return 1;
    std::cout << "Access granted\n";
}
```

Der Fakt ist jetzt für jede spätere Condition im selben Run lesbar.
Mit `engine.narrative.unset.boolean` (gleiche Adresse, ohne value)
würdest du ihn explizit unbesetzt machen. Ändere Subject auf eine
nicht deklarierte ID: Die Mutation wird verweigert.

## 5. Eigene ECS-Actions per Modul bereitstellen

Registriere `module.actions` vor `modules.add`, mit ID
`native.demo.<action>`, Version, Pflichtargumenten und einem
Callback `ActionResult(entity::Registry&, const ActionArguments&)`.
Nutze ausschließlich eigene Komponenten/Entitäten. Der SDK-Host
übergibt an `buildActionRegistry` statt des leeren Resolvers eine
Funktion, die bei jedem Aufruf die aktuelle Level-Registry liefert
(oder nullptr während Travel). Speichere keine Registry-Referenz
und keine ECS-Handles im Ledger oder in langlebigen Captures.

Der Integrationstest zeigt einen echten ECS-Owner und einen narrativen
Owner, die unabhängig voneinander arbeiten:

```sh
ctest --output-on-failure -R "^gameplay_action(_native)?$"
```

## 6. Bestehendes Inventar über eine Action ändern

Die folgende SDK-Übung benutzt die echte `GameLogic`, nicht einen
zweiten Test-Kontostand. Erzeuge in deinem Spiel einen Item-Eintrag,
z. B. `coin`, und nutze die ID deiner vorhandenen Deklaration.
Als eigenständiger Test:

```cpp
#include <fuhgame/runtime/action_native_adapter.hpp>
#include <iostream>

int main() {
    using namespace fuhgame;
    using namespace project;
    using fuhglgraphics::io::Json;
    std::string error;
    GameDefinition game;
    game.items = {{"coin", "", 4, 8, false, false}};
    runtime::GameState state;
    runtime::GameLogic logic;
    logic.build({}, &game, &state);
    runtime::NarrativeFacts facts;
    runtime::ActionRegistry registry;
    NativeModuleCatalog modules;
    Manifest manifest;
    const auto active = [&] {
        return runtime::ActiveLegacyLogicContext{&logic, "demo"};
    };
    if (!runtime::buildActionRegistry(modules, manifest, facts, {},
                                      registry, error, active))
        return 1;
    runtime::ActionDispatcher dispatcher(std::move(registry), {});
    Json id; id.type = Json::Type::String; id.str = "coin";
    Json count; count.type = Json::Type::Number; count.number = 2;
    const ActionInvocation take{"engine.legacy.item.take", 1,
        {{"id", id}, {"value", count}}};
    runtime::ActionReceipt receipt;
    if (!dispatcher.dispatch("quest.1.cost", take, receipt, error) ||
        receipt.result.outcome != ActionOutcome::Applied ||
        logic.itemCount("coin") != 2)
        return 1;
    if (!dispatcher.dispatch("quest.1.cost", take, receipt, error) ||
        logic.itemCount("coin") != 2)
        return 1;

    // Der nächste reguläre Schritt verarbeitet das Item-Änderungsereignis.
    runtime::LogicRequests requests;
    logic.step(1, 0, {}, requests);
    std::cout << "Coins: " << logic.itemCount("coin") << '\n';
}
```

Ändere die Kosten auf 5: Die Action liefert Rejected und es bleiben
vier Münzen. Mit einer neuen Item-give-Capability wird die Obergrenze
ebenfalls strikt geprüft. Das ist anders als bei den bestehenden
Legacy-Regeln, die Werte ggf. begrenzen.

Für Spielvariablen oder Timer verwende scope game, level als leeren
String und id ohne game.-Präfix. Für Levelvariablen oder -timer
verwende scope level und die exakte aktive Level-ID. Eine auf ein
verlassenes Level adressierte neue Action wird abgelehnt.
Die Capabilities und ihre Parameter stehen im
[Action-Vertrag](../concepts/actions.md#qe-05b2a--aktionen-auf-bestehendem-gamelogicgamestate).

Host-Requests werden im nächsten Abschnitt gezeigt; direkte
Quest-Graph-/Editor-Ausführung folgt in C. Die Save-Datei-Integration bleibt QE-10.

[Technischer Vertrag](../concepts/actions.md) ·
[Schnittstellen für Spiele](../concepts/spiel-schnittstellen.md) ·
[Tutorial-Übersicht](../README.md)


## 7. Host-Requests aus einer Action

In einem eigenen SDK-Host kannst du einen Levelwechsel ohne direktes Laden
oder Manipulieren des Players anfordern. Setze den Kontext nur zwischen
dem regulären Logic-Step und der bestehenden Request-Verarbeitung.
Das folgende isolierte Beispiel bildet diese Grenze ohne grafischen Host ab:

```cpp
#include <fuhgame/runtime/action_native_adapter.hpp>
#include <iostream>

int main() {
    using namespace fuhgame;
    using namespace fuhgame::project;
    using fuhglgraphics::io::Json;
    GameProject game;
    // Im echten Host liefert loadGameProject beide Kataloge.
    game.levelPaths = {{"town", "town.json"}, {"forest", "forest.json"}};
    game.levelEntryPlacements = {{"forest", {"entry"}}};
    runtime::GameLogic logic;
    logic.build({}, &game.game);
    runtime::LogicRequests requests;
    logic.step(1, 0, {}, requests);
    runtime::HostActionContext context{&requests, &logic, &game,
                                       "town", nullptr, nullptr};
    runtime::NarrativeFacts facts;
    runtime::ActionRegistry registry;
    NativeModuleCatalog modules;
    Manifest manifest;
    std::string error;
    if (!runtime::buildActionRegistry(modules, manifest, facts, {},
                                      registry, error, {}, [&] { return context; }))
        return 1;
    runtime::ActionDispatcher dispatcher(std::move(registry), {});
    const auto text = [](const std::string& value) {
        Json result; result.type = Json::Type::String; result.str = value;
        return result;
    };
    const ActionInvocation travel{"engine.host.level.load", 1,
        {{"level", text("town")}, {"destination", text("forest")},
         {"at", text("entry")}}};
    runtime::ActionReceipt receipt;
    if (!dispatcher.dispatch("quest.1.travel", travel, receipt, error) ||
        receipt.result.outcome != ActionOutcome::Applied || !requests.levelLoad)
        return 1;
    std::cout << requests.levelLoad->level << '\n'; // forest
    context = {}; // Kein Dispatch während Verarbeitung/Travel.
    // Der reale Host verarbeitet jetzt requests auf seinem bestehenden Weg.
}
```

Ändere das Ziel auf einen unbekannten Level oder at auf eine unbekannte
Platzierung: Rejected, kein Levelwechsel im Batch. Ein identischer
Dispatch-Schlüssel wiederholt nur den Beleg. Für Effekt/Sound verwende
Asset-IDs aus dem Manifest, für Teleport einen aktuell materialisierten
Anker, für Servo die aktuell nutzbaren Gelenkgrenzen. Die
[Capability-Tabelle](../concepts/actions.md#qe-05b2b--host-requests)
zeigt alle Pflichtargumente. Applied ist keine Bestätigung der Wiedergabe
oder des abgeschlossenen Levelwechsels. Die automatische Quest-Ausführung
in Player und PlaySession folgt in C.


## 8. Eine Action im Quest-Graph ausführen

Dieses vollständige Beispiel verbindet die vorhandene Inventar-Action
mit einem Quest-Graph. Der Graph entscheidet anhand des Resultats, ob die
Quest abgeschlossen, fehlgeschlagen oder abgebrochen wird.

```cpp
#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/action_native_adapter.hpp>
#include <iostream>

int main() {
    using namespace fuhgame;
    using namespace fuhgame::project;
    using namespace fuhgame::runtime;
    std::string error;
    QuestGraph graph;
    if (!decodeQuestGraph(R"({
        "formatVersion":1,"id":"reward","revision":1,
        "nodes":[
          {"id":"start","kind":"start"},
          {"id":"gift","kind":"action","action":{
            "id":"engine.legacy.item.give","version":1,
            "arguments":{"id":"coin","value":2}
          }},
          {"id":"done","kind":"complete"},
          {"id":"denied","kind":"fail"},
          {"id":"unknown","kind":"cancel"}
        ],
        "edges":[
          {"id":"next","from":{"node":"start","port":"next"},"to":{"node":"gift","port":"in"}},
          {"id":"yes","from":{"node":"gift","port":"applied"},"to":{"node":"done","port":"in"}},
          {"id":"no","from":{"node":"gift","port":"rejected"},"to":{"node":"denied","port":"in"}},
          {"id":"err","from":{"node":"gift","port":"error"},"to":{"node":"unknown","port":"in"}}
        ]
    })", graph, error)) return 1;
    GameDefinition game;
    game.items = {{"coin", "", 0, 3, false, false}};
    GameLogic logic;
    logic.build({}, &game);
    NarrativeFacts facts;
    ActionRegistry actions;
    if (!buildActionRegistry(NativeModuleCatalog{}, Manifest{}, facts, {},
                             actions, error,
                             [&] { return ActiveLegacyLogicContext{&logic, "town"}; }))
        return 1;
    QuestRuntime runtime;
    if (!runtime.configure({{graph.id, graph}}, error, std::set<std::string>{},
                           QuestNodeRegistry{}, {}, &actions))
        return 1;
    std::uint64_t id = 0;
    if (!runtime.start(graph.id, {}, id, error) ||
        !runtime.step({}, error)) return 1;
    std::cout << logic.itemCount("coin") << '\n'; // 2
    if (runtime.find(id)->status != QuestStatus::Completed) return 1;
}
```

Ändere die Anzahl auf 4: Die Quest endet über rejected in fail,
das Inventar bleibt bei 0. Entferne einen der drei Ausgänge: Der
Graph-Validator weist die Definition ab. Eine falsche Capability-Version
wird bei configure/Projektladen abgewiesen. Über die bestehende
MCP-Funktion quest_node_catalog findest du die Action-Schemas;
quest_batch akzeptiert einen vollständigen Action-Knoten mit seinen
drei Kanten. C.1 unterstützt Literale und den SDK-Interpreter, nicht
automatischen Player-Play oder Snapshot-Restore. C.2/C.3 folgen.

```sh
ctest --output-on-failure -R "^gameplay_quest_action$"
```
