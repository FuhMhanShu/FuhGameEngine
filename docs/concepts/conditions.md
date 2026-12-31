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

## QE-04B – versionierte Condition-Dokumente und Registry

`project::ConditionDocument` ist ein datenreines JSON-Dokument mit
`formatVersion: 1` und `root`. Der Codec (`decodeConditionDocument`,
`encodeConditionDocument`) erkennt ausschließlich die folgenden Formen:

| kind | weitere Pflichtfelder |
| --- | --- |
| all / any / not | children (Array von Knoten) |
| compare | type (boolean, integer, number, string, asset-id), operator (eq, ne, lt, le, gt, ge), left, right |
| status | fact (exakte Adresse), expected (value, unknown, unloaded, destroyed, unavailable) |
| predicate | id, version (positive ganze Zahl), arguments (Objekt mit benannten Operanden) |

Ein Operand hat exakt ein Feld: `literal` (skalare JSON-Zahl, Bool oder
String) oder `fact`. Die FactAddress enthält `namespace`, `query`,
`subject` und das Scope-Objekt mit `kind`, `id`, `level`, `placement`,
`owner`. Nicht benötigte Scope-Felder sind leere Strings. Alle
Scope-Kinds von QE-03 sind im Codec darstellbar. Beispiel einer
Bedingung auf ein vorhandenes Inventar:

```json
{
  "formatVersion": 1,
  "root": {
    "kind": "compare",
    "type": "integer",
    "operator": "ge",
    "left": {
      "fact": {
        "namespace": "legacy", "query": "item", "subject": "key",
        "scope": {"kind": "game", "id": "", "level": "", "placement": "", "owner": ""}
      }
    },
    "right": {"literal": 1}
  }
}
```

Der Codec prüft Byte-Grenze (256 KiB), bestehende Knoten-/Depth-/
Dependency-Grenzen, exakte Feldmengen, doppelte JSON-Schlüssel
(auch Escape-Aliase), Versionen, Adressen, Literale und Typen.
Fehler lassen das Ziel unverändert. Encoder-Ausgabe ist deterministisch
(Objekt-/Parameterreihenfolge aus geordneten Maps, Kind-Reihenfolge
bleibt exakt erhalten); keine Fingerprint-/Save- oder Dateioperation.
Die spätere Einbettung in Quest-Assets und deren Fingerprint folgt
QE-04C. Noch kein neues Manifest-Assetformat oder GUI-Speicherpfad.

### Registrierbare Prädikate

`ConditionPredicateSchemas` verwaltet rein beschreibende,
versionierte native IDs und benannte Parameter vom bestehenden
QuestValueKind; maximal 128 Deskriptoren und 16 Pflichtparameter
pro Deskriptor. Exakt eine Version je ID im Registry-Kontext,
keine unbekannten Zusatzargumente oder impliziten Defaults. Fact-Operanden
werden schon bei Validierung in die vollständige Dependency-Liste
aufgenommen, auch wenn ein Prädikat später übersprungen wird.
Ohne passendes Schema ist die Definition ungültig.

`runtime::ConditionRegistry` verbindet die Metadaten mit
vertrauenswürdigen C++-Callbacks. Ein Callback erhält ausschließlich
eine Map der aufgelösten skalaren Argumente (keinen Query-, ECS- oder
Action-Handle). Er muss rein/deterministisch sein und darf keine
externen veränderlichen Daten verwenden. Argumente werden lexikografisch
nach Parameternamen ausgewertet. Fehlender Wert ergibt Indeterminate;
Typabweichung oder Exception ergibt Error. Nur wenn alle Argumente
gültige Werte sind, wird der Callback ausgeführt; er liefert Bool.
Die Registry wird für den Plan privat kopiert. Kein globaler Registry-
Zustand, kein Nachladen von Code und keine Callback-Ausführung bei
Registrierung, Validierung oder Codec-Roundtrip. Wie bisher bleibt die
Vertrauensgrenze bei registriertem C++-Code, nicht bei einem Sandbox-System.

`NativeModule::conditionPredicates` fügt native Bindings hinzu.
Die ID muss genau aus Modul-ID plus einem lokalen Segment bestehen
(z. B. `native.example.threshold`); fremde oder verschachtelte
Modul-Namespaces können nicht übernommen werden.
`NativeModuleCatalog::conditionPredicates` validiert die ausgewählten
Module ohne Ausführung, inklusive Gesamtgrenze und doppelter Auswahl.
`runtime::buildConditionRegistry` liefert die transaktionale SDK-Brücke.
Beispiel (im Spiel-Repo, nicht als feste Engine-Regel):

```cpp
module.conditionPredicates.push_back({
    {"native.example.threshold", 1,
     {{"actual", project::QuestValueKind::Integer},
      {"minimum", project::QuestValueKind::Integer}}},
    [](const auto& args) {
        return args.at("actual").number >= args.at("minimum").number;
    }
});
// Nach Registrierung im vorhandenen NativeModuleCatalog:
runtime::ConditionRegistry registry;
if (runtime::buildConditionRegistry(modules, manifest, registry, error)) {
    project::ConditionDocument document;
    if (project::decodeConditionDocument(text, document, error, registry.schemas())) {
        runtime::ConditionPlan plan;
        if (plan.configure(document.root, error, std::nullopt, registry)) {
            const auto result = plan.evaluate(queries);
            // Nur True autorisiert.
        }
    }
}
```

Die JSON-Seite referenziert das Prädikat als
`{"kind":"predicate","id":"native.example.threshold","version":1,"arguments":{"actual":{"literal":12},"minimum":{"literal":10}}}`.
Native Module und unabhängige SDK-Hosts nutzen dieselbe Registry.
Player/PlaySession aktivieren vorhandene Module weiterhin, der Aufruf
von Condition-Plänen aus einem Quest-Guard folgt QE-04C.

## Weitere Lieferungen

- **QE-04B (implementiert):** versionierte Condition-Dokumente, Schema-/Registry-Metadaten und NativeModuleCatalog-Prädikate; Plattform-CI ausstehend.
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
PR #264 gemergt (Linux x64/ARM und Windows erfolgreich, macOS abgebrochen, Run 52825663673).


`gameplay_condition_document` prüft deterministischen JSON-Roundtrip,
exakte Scopes (inkl. dynamischer Owner), Versions-/Typ-/Feld-/Assetfehler,
doppelte Schlüssel, atomare Konfiguration, Manifest-Selektion, Namespace-
und Kapazitätsgrenzen, Abhängigkeiten über Predicate-Argumente,
Callback-Fehler, fehlende Werte und Short-Circuit. Lokal C++17 erfolgreich;
vollständige Plattform-CI ausstehend.

## QE-04C.1 – Quest-Guard

Ein Knoten mit `kind: "guard"` enthält das vollständige, eingebettete
`condition`-Dokument (formatVersion 1). Die drei erforderlichen Ausgänge
heißen `true`, `false` und `error`. Das bestehende `branch`-Format bleibt
unverändert. Beispiel für einen Inventar-/Reputationsentscheid: Ein
typisierter Vergleich mit einem exakten Weltfakt führt bei erfüllter
Bedingung nach `true`, bei nicht erfüllter nach `false`. Ein fehlender
Wert führt nicht nach `false`: Der Guard wartet bis zum nächsten
zulässigen Fixed Tick. Fehler gehen explizit nach `error` und werden als
`guard-error` diagnostiziert.

Beim Katalogaufbau werden alle Bedingungen validiert und pro Guard als
private ConditionPlan-Instanzen vorbereitet; die sortierte statische
Vereinigung der exakten Abhängigkeiten ist auf das bestehende Observer-Limit
begrenzt. Der Host registriert diese unter dem reservierten Owner
`quest-guards`. Der gemeinsame native Adapter liefert aus derselben
tick-lokalen WorldQueries-Sicht Werte und deklarierte Typen. Die Beobachtung
veröffentlicht Änderungen wie bisher; wartende Guards prüfen pro Tick
(polling), nicht ausschließlich nach Änderungsereignissen. Ein Guard
suspendiert mindestens einen Tick, auch bei Konstanten und in Zyklen.
Pause/Travel überspringen alle Prüfungen. Snapshot-Wartezeiten werden
strikt validiert; die Bedingung geht in den Graph-Fingerprint ein.
Bestehende Fingerprints ohne Guards bleiben unverändert.

C.1 unterstützt die eingebauten Compare/Status/All/Any/Not-Knoten.
Eingebettete Native-Prädikate werden bis C.2 explizit abgewiesen; der
eigenständige ConditionDocument-Codec aus B bleibt unverändert nutzbar.
Der MCP-Katalog liefert das Feld `condition-document`; der visuelle
Condition-Inspector folgt in C.3. Kein Schreibzugriff auf Weltfakten,
keine Konsequenz- oder Save-Datei-Implementierung in diesem Schritt.

## QE-04C.2 – manifestselektierte Native-Prädikate im Guard

Der vollständig eingebettete ConditionDocument-v1-Datenbaum kann nun
auch `predicate`-Blätter aus B enthalten. Beispiel:

```json
{"kind":"predicate","id":"native.demo.threshold","version":2,
 "arguments":{"actual":{"literal":7},"minimum":{"literal":5}}}
```

Der kontextfreie Quest-Codec erlaubt syntaktisch gültige, beschränkte
Prädikatreferenzen, auch wenn gerade kein nativer Host verlinkt ist.
Das ist **keine Ausführungsfreigabe**. `validateQuestExtensions` und der
Projektloader prüfen zwingend die ausgewählte `QuestNodeRegistry` samt
Prädikat-Schemas (exakte ID, Version, Namen, Typen, Asset-Referenzen).
Der eigenständige Condition-Codec bleibt strikt. Die NativeModuleCatalog-
Selektion liefert dem Editor und Loader nur Metadaten; Player und
PlaySession komponieren getrennt die ausführbare ConditionRegistry über
`buildConditionRegistry`. QuestRuntime akzeptiert nur exakt passende
Callback-Schemas; Konfigurationsfehler lassen den bisherigen Lauf unverändert.

Prädikate erhalten weiterhin ausschließlich aufgelöste typisierte Argumente,
keine World- oder Action-Handles. Abhängigkeiten aus Fact-Argumenten
werden wie Compare-Abhängigkeiten registriert. Fehlende Fakten warten,
Callback-Fehler folgen dem error-Pin. Identität und Version der Prädikate
sind Bestandteil des bestehenden Guard-Fingerprints; inkompatible
Prädikatänderungen erfordern eine neue Version. Der MCP-Guard-Katalog
liefert unter `predicates` die ausgewählten ID/Version/Parameter-Schemas.
Der visuelle Inspector folgt C.3. Native Prädikate erfordern einen mit
dem Modul verlinkten Host; Stock-Export und Browser-Abnahme bleiben
wie bislang offen.

## QE-04C.3.1 – visueller Bedingungsbaum

1. Im Reiter **Quests** eine Verbindung markieren und **+ Guard** wählen.
   Der bisherige Zielknoten bleibt am true-Ausgang angeschlossen. false
   erhält ein Fail-, error ein separates Cancel-Ende.
2. Den neuen Guard markieren und **Bedingung öffnen** wählen. Die
   Baumansicht zeigt die Verschachtelung in Preorder an. Die Auswahl ist
   ein UI-Pfad, kein persistierter Knoten-Identifier.
3. **UND bilden**, **ODER bilden** oder **NICHT** umschließen den ausgewählten
   Teilbaum. UND/ODER erhalten zusätzlich ein konstantes Vergleichsblatt;
   **+ Kind** ergänzt ein weiteres Kind. **Kind entfernen** wahrt die
   Mindestanzahl. **Als Vergleich** bzw. **Als Status** ersetzt ausdrücklich
   den ausgewählten Teilbaum durch ein gültiges Standardblatt.
4. Ein Vergleich hat Typ- und Operator-Auswahl sowie zwei Operandenfelder.
   Literale sind JSON-Skalare (true/false, Zahl, Zeichenkette in Anführungszeichen).
   Eine exakte Weltfaktadresse wird in folgender Form eingegeben:
   `fact:namespace|query|scope|id|level|placement|owner|subject`.
   Leere Felder bleiben erhalten. Beispiel:
   `fact:narrative|integer|game|||||reputation`, Typ integer,
   Operator ge, rechter Operand 5. Ein Statusblatt hat eine Faktadresse
   und ein erwartetes normales Status-Token.
5. **Bedingung übernehmen** erstellt ein validiertes node_replace-Batch.
   Jede Änderung ist über Quest-Undo/Redo rückgängig zu machen; nur
   **Guard speichern** bzw. Quest Save schreibt die Asset-Datei.
   Fehlerhafte Eingaben verändern den Draft nicht. Während Play sind
   Bearbeitungen gesperrt.

Der Inspector nutzt die bestehenden nativen UI-Widgets, nicht einen neuen
Speicher- oder Laufzeitpfad. Bereits vorhandene native Prädikate sind im
Baum sichtbar und können umschlossen werden; ihre schema-gestützte
Argumentbearbeitung sowie die komfortable Faktadress-Auswahl folgen
C.3.2. Bis dahin wird die vollständige native Adresse explizit eingegeben.
Der GUI-Smoke `quest-condition-inspector` bedient den tatsächlichen
Editor per Maus und Tastatur, speichert eine verschachtelte Bedingung
und prüft danach die Datei; seine Aufnahme wird im bestehenden CI-
Screenshot-Artefakt erzeugt. Lokale GL-freie Tests prüfen den gemeinsamen
Command-Builder. Der Linux-GUI-Smoke in PR #270 war erfolgreich; das Aufnahme-Artefakt
ist vorhanden (Run 52870776135). Eine individuelle visuelle Abnahme steht aus.

Praxisbeispiel: [Tutorial 47 – Eine Quest mit Bedingungen bauen](../tutorials/47-quest-bedingungen.md).


## QE-04C.3.2 – schema-gesteuerte Autorenformulare

Der gemeinsame Session-Befehl `quest_node_catalog` ergänzt den Guard
um `facts`: typisierte Provider-Vorlagen und exakt deklarierte narrative
Adressen aus manifestselektierten Modulen. `predicates` bleibt die
bestehende ID-/Versions-/Parameter-Registry. Die Auswahl ist reine
Metadaten-Discovery (kein Weltzugriff, kein Callback, keine Mutation).
Die eingebauten Provider-Vorlagen können unvollständige Scope-IDs und
Subjects enthalten; das Formular verlangt bei Übernahme eine gültige
Adresse. Die Liste ist keine Aussage über vorhandene Live-Entitäten.

**Fakt links/rechts** öffnet die Adressmaske. Bei Vergleich und
Prädikatargument ist die Liste nach dem erwarteten Typ gefiltert,
bei Status stehen alle Typen zur Verfügung. Namespace, Query, Scope,
Scope-ID, Level, Placement, Owner und Subject sind explizite Felder;
nicht zutreffende Scope-Felder werden geleert. Freie Eingabe bleibt
möglich. **Fakt übernehmen** überträgt nur den Operandentext.

**Prädikat wählen** listet die registrierten ID-/Versionsschemas.
Jedes Argument hat einen deklarierten Skalartyp und erlaubt ein
JSON-Literal oder eine Faktadresse. Asset-IDs müssen explizit angegeben
werden; die strikte Prüfung benutzt die Manifest-Asset-Menge.
**Argument übernehmen** hinterlegt die Eingabe im Formular; erst
**Prädikat übernehmen** validiert alle Argumente und ersetzt den
ausgewählten Bedingungsteilbaum über ein einziges QuestDraft-Batch.
Vorhandene Prädikate werden mit ihren Argumenten geladen. Abbruch
verändert den Draft nicht. Die tatsächliche Auswertung bleibt im
bestehenden Guard-Interpreter. Native Prädikate benötigen einen mit
dem Modul verlinkten Host. Der Stock-Editor-Smoke prüft die tatsächliche
Faktadress-Auswahl; native Formulare werden über GL-freie Schema- und
Draft-Tests geprüft. Vollständige Plattform- und native GUI-Abnahme
stehen aus.

[Schritt-für-Schritt-Tutorial 47](../tutorials/47-quest-bedingungen.md).
