# Generisches Bedingungssystem (QE-04)

## QE-04A – typisierter Composite-Kern

`project/condition.hpp` enthält den GL-freien Datenbaum,
`runtime/condition.hpp` den lesenden Evaluator. Definition und Laufzeit
sind getrennt. Das **Composite Pattern** erlaubt gleichartige, verschachtelte
Knoten: All (AND), Any (OR), Not; Blätter sind Compare oder Status.
Keine festen Spielregeln, keine Skripte und kein neuer Weltzustands-Speicher.
Der bestehende `WorldQueries`-Vertrag aus [QE-03](world-query.md)
bleibt der zentrale lesende Zugriff auf die jeweiligen Datenbesitzer.

| Knoten | Vertrag |
| --- | --- |
| All | Mindestens ein Kind; alle Bedingungen müssen wahr sein |
| Any | Mindestens ein Kind; mindestens eine Bedingung muss wahr sein |
| Not | Genau ein Kind; invertiert nur True/False |
| Compare | Zwei typisierte Operanden: Literal oder exakte FactAddress |
| Status | Expliziter Vergleich mit einem normalen FactStatus |

Compare unterstützt Equal/NotEqual für Boolean, Integer, Number,
String und AssetId sowie Less/LessEqual/Greater/GreaterEqual nur für
Integer/Number. Keine impliziten Konvertierungen (auch Integer/Number
oder AssetId/String nicht), kein Epsilon und keine unendlichen Zahlen.
String-Gleichheit ist exakt und unabhängig von Locale. Konstanten nutzen
die vorhandene Quest-Scalar-Validierung; Asset-Literale werden bei
übergebener Manifest-Asset-Menge auch auf tatsächliche Existenz geprüft.
Eine exakte Adresse darf nicht mit zwei unterschiedlichen Vergleichstypen
in derselben Definition verwendet werden.

### Validierung und Abhängigkeiten

`validateCondition` prüft den vollständigen Baum, bevor irgendeine
Provider-Abfrage möglich ist: Knotenform, Arity, Typ, Operator, Literal,
exakte Adressen, maximal 256 Knoten, 32 Ebenen (Wurzel zählt mit),
256 eindeutige Abhängigkeiten. Die lexikografisch strukturell sortierte
Dependency-Liste enthält auch zur Laufzeit übersprungene Zweige.
Sie passt direkt in den vorhandenen `WorldFactObserver` bzw.
`QuestHost::setFactDependencies`. Keine automatische Registrierung;
der spätere Guard-/Event-Owner verwaltet seine Watches.

`ConditionPlan::configure` übernimmt eine private validierte Kopie.
Fehler lassen den bisherigen Plan unverändert. `evaluate(WorldQueries)`
prüft zusätzlich den registrierten Provider-Typ. Der Overload mit
`FactReader` erlaubt SDK-/Native-Objective-Adapter; optional kann ein
`ConditionTypeLookup` dieselbe Deskriptor-Prüfung anbieten. Ohne Lookup
wird nur der tatsächliche skalare Wert gegen den erwarteten Typ geprüft;
die Engine kann dann z. B. eine ganzzahlige Number nicht von Integer
unterscheiden. Provider müssen während einer Auswertung konsistent,
lesend und nebenwirkungsfrei sein.

### Auswertungssemantik

Vier Ergebnisse, niemals stillschweigende Konvertierung:

- **True / False:** fachlich entschieden.
- **Indeterminate:** Vergleich benötigt einen fehlenden Wert
  (Unknown, Unloaded, Destroyed, Unavailable). Enthält die erste
  ursächliche Adresse und ihren Status.
- **Error:** ungültiger Provider-Wert, Typabweichung, fehlender Reader,
  ProviderError/InvalidAddress oder Callback-Fehler. Diagnose statt Bool.

All/Any arbeiten links nach rechts. All stoppt bei False, Any bei True.
Nach einer noch nicht entscheidbaren Bedingung werden weitere Kinder
ausgewertet: Unknown AND False ergibt False, Unknown OR True ergibt True.
Wenn keine entscheidende Teilbedingung auftritt, bleibt Indeterminate
erhalten. Ein tatsächlich ausgewerteter Error beendet sofort den Baum;
übersprungene Kinder werden nicht gelesen. Not erhält Indeterminate
und Error unverändert. Compare liest zuerst links und nur bei vorhandenem
gültigem Wert auch rechts. Jede besuchte exakte FactAddress wird innerhalb
einer Auswertung höchstens einmal gelesen, ein neuer Aufruf nutzt einen
neuen kleinen Cache. Kein Cache über Tick-Grenzen, keine Schreiboperation.

Status-Blätter sind eine bewusste Abfrage nach Value, Unknown, Unloaded,
Destroyed oder Unavailable. ProviderError/InvalidAddress bleiben immer
Error, auch bei einer Status-Abfrage. Null/False/0 werden nie als fehlend
interpretiert. Ein zukünftiger Guard darf nur bei True passieren;
Indeterminate muss warten bzw. einen expliziten Diagnosepfad nehmen.

### SDK-Beispiel

```cpp
using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;

FactAddress inventory{"legacy", "item", {}, "key"};
fuhglgraphics::io::Json one;
one.type = fuhglgraphics::io::Json::Type::Number;
one.number = 1;

Condition requiresKey;
requiresKey.kind = ConditionKind::Compare;
requiresKey.comparison = ConditionComparison{
    QuestValueKind::Integer, ComparisonOperator::GreaterEqual, inventory, one};

ConditionPlan plan;
std::string error;
if (plan.configure(requiresKey, error)) {
    // queries: bestehender lesender WorldQueries-View dieses Fixed-Ticks
    const auto result = plan.evaluate(queries);
    if (result.truth == ConditionTruth::True) {
        // Nur diese fachlich erfüllte Bedingung erlaubt den späteren Guard.
    }
}
```

Der Kern verwendet ausschließlich C++17 und den vorhandenen JSON-Datentyp.
Er ist weder vom nativen Player noch vom Editor oder einem Grafik-Kontext
abhängig. Er kann auf narrative, native, ECS- und Legacy-Query-Verträge
gleichermaßen angewandt werden; keine speziellen Referenzspiel-IDs im Code.

## Weitere Lieferungen

- **QE-04B:** versionierte Condition-Dokumente, Schema-/Registry-Metadaten
  und Erweiterungspunkt für vertrauenswürdige Prädikate.
- **QE-04C:** Integration als kompatibler Quest-Guard bzw. Branch,
  Dependency-Anbindung an den Host mit explizitem Fehler-/Wartepfad,
  erster Condition-Inspector/Draft-Workflow. Bisherige lokale
  Boolean-Branches und Legacy-AND-Regeln bleiben unverändert.
- **QE-05/06:** Actions und globale Regeln als Verbraucher; tatsächliche
  Konsequenzen sind nicht Bestandteil der reinen Auswertung.
- Browser-Host und Referenzspiel-Abnahme folgen gemäß QE-15/16.

## Tests

`ctest --test-dir build -C Release -R gameplay_condition --output-on-failure`

`gameplay_condition` prüft Composite, Typen und alle Vergleichsoperatoren,
Status/Diagnosen, Short-Circuit und Einmal-Reads, vollständige exakte
Dependencies, Grenzen, atomare Konfiguration, Manifest-Asset-Literale
und echte Legacy-GameLogic-/GameState-Queries mit Inventar, isoliertem
Levelwechsel und unverändertem Owner-Snapshot. Lokaler C++17-Test;
vollständige plattformübergreifende CI ausstehend.
