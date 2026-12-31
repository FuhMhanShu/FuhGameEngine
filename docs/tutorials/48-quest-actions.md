# Tutorial 48: Eine eigene Quest-Action registrieren (SDK)

In [Tutorial 47](47-quest-bedingungen.md) hast du festgelegt, **wann**
eine Quest einen Weg nimmt. Hier lernst du den ersten SDK-Baustein,
mit dem ein Spiel eine Konsequenz sicher ausführen kann.

**Stand QE-05A:** Dieses Tutorial richtet sich an C++-Entwickler.
Noch gibt es keinen Action-Knoten im Quest-Editor. Du probierst
die Schnittstelle direkt im SDK aus, ohne den Player oder
Projektdateien zu verändern.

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

## 4. Nächster Schritt

Narrative Fakten, bestehende Inventar-/Timer-/Level- und ECS-Owner
erhalten in den Folgephasen registrierte Adapter. Erst danach
wird die Action direkt an den Quest-Graphen und seinen Editor
angebunden. Das Spiel entscheidet, welche Konsequenzen es erlaubt.

[Technischer Vertrag](../concepts/actions.md) ·
[Schnittstellen für Spiele](../concepts/spiel-schnittstellen.md) ·
[Tutorial-Übersicht](../README.md)
