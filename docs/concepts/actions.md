# Generische Actions und Konsequenzen (QE-05)

Eine Bedingung beantwortet eine Frage, eine Action verändert Zustand
oder beauftragt dessen zuständigen Besitzer. Beide sind getrennte
Schnittstellen. Das Spiel liefert die Semantik seiner Fähigkeiten,
die Engine validiert, adressiert und dokumentiert ihre Ausführung.
Eine Action ist weder ein Partikelrezept noch eine neue ECS-Komponente.

## Bestand und Ausbau

- `runtime::GameLogic` verarbeitet bestehende Regeln mit `set`, `add`,
  Gegenständen, Timern, Levelwechsel-, Effekt- und Sound-Requests.
  Diese Eigentümer, die vorhandenen Requests und ihre Tick-Reihenfolge
  bleiben maßgeblich; kein alternatives Inventar und keine zweite Event-Queue.
- `runtime::NarrativeFacts::apply` validiert und publiziert narrative
  Änderungen atomar; der lesende WorldQuery-Pfad bleibt unverändert.
- `QuestRuntime` führt bislang Kontrollfluss und Guards aus.
  `QuestHost` lebt über Levelwechsel. Der neue Command-Dispatcher ist
  in A und B.1 bewusst noch nicht mit diesen Hosts oder dem Editor verdrahtet.

| Teillieferung | Umfang |
| --- | --- |
| QE-05A | Data-only Schema, registrierte Handler, strikt validierter aufgelöster Aufruf und begrenzte Run-Belege; unabhängiger SDK-Test |
| QE-05B.1 | Manifestselektierte NativeModule-Metadaten/Bindungen und vorhandener NarrativeFacts-Owner (typisiertes Set/Unset) |
| QE-05B.2 | Legacy- und Request-Adapter |
| QE-05C | Versionierte Action-Knoten, Host-Fixed-Tick-Ausführung, definierte Erfolgs-/Fehlerausgänge, Belegidentität aus Questinstanz und Aktivierung; Editor/MCP mit Schema-Formular |
| QE-05D | Explizite Retry-/Compensation-Verträge, Snapshot-/Restore-Daten und Referenzabnahme; vollständiger Save-Datei-Roundtrip in QE-10, Event-Folgen in QE-06 |

## A – Command und Registry

`project/action_schema.hpp` ist die reine Datenebene. Ein
`ActionDescriptor` besitzt ID, positive Version und alle Pflichtparameter
mit `QuestValueKind` (Boolean, Integer, Number, String, AssetId).
`engine.<action>` ist für eingebaute Adapter reserviert,
`native.<module>.<action>` für vertrauenswürdige Spiele. Pro ID ist
genau eine Version aktiv. Die A-Registry prüft die syntaktische ID; B.1 ergänzt die exakte
Modulbesitz- und Manifest-Auswahlprüfung in NativeModuleCatalog. Sie erlaubt bis zu 128 Fähigkeiten
mit je 16 Parametern. Typen sind dieselben wie bei Quests/Conditions,
inklusive exakter Integer-Grenze (53 Bit) und validierter Manifest-Asset-ID.

`ActionInvocation` enthält aufgelöste Skalare, keine Fact-Ausdrücke,
Pfade oder ECS-Handles. Namen, Version, Typen und Asset-IDs stimmen
exakt mit dem Schema überein; unbekannte/falsche/fehlende Argumente
werden abgelehnt. Aggregate String-Eingaben sind auf 8192 Bytes begrenzt.
Die Metadaten können ohne Handler und ohne Spielzustand geprüft werden.

`runtime/action.hpp` bindet über `ActionRegistry::add` genau einen
vertrauenswürdigen Handler an das Schema. Das ist das bestehende
Registry-Pattern (vgl. ConditionRegistry) mit Command- statt Lesesemantik.
Die Registrierung und die Abfrage von `schemas()` starten keine Action.
Der Host erzeugt einen `ActionDispatcher` je Run aus der selektierten
Registry und der vollständigen Menge der Manifest-Asset-IDs.
A verwendet ausschließlich synchrone Aufrufe auf dem Host-Thread.
Verschachtelter Dispatch ist verboten; Events/Kaskaden folgen in QE-06.

## Ergebnis- und Belegvertrag

`dispatch(key, invocation, receipt, error)` unterscheidet Validierungsfehler
von Ausführungsergebnissen. Der boolesche Rückgabewert meldet, ob ein
Beleg existiert, nicht ob die Spielaktion erfolgreich war.

| Ergebnis | Bedeutung |
| --- | --- |
| false | Nicht ausgeführt: z. B. ungültige Argumente, fehlende Capability, Schlüsselkonflikt oder volles Belegbudget. Der übergebene Beleg bleibt unverändert. |
| true / Applied | Der zuständige Owner hat seine Mutation bzw. Request-Transaktion angenommen. |
| true / Rejected | Der Owner garantiert, dass keinerlei Mutation, Event oder Request publiziert wurde. |
| true / Indeterminate | Der Ausgang ist unklar (z. B. Exception nach möglicher Mutation). Keine automatische Wiederholung. |

Die Engine kann einen schlecht implementierten Handler nicht
zurückrollen. Ein Owner muss erst alle Vorbedingungen prüfen und
seine Transaktion korrekt implementieren; z. B. Inventarkosten erst
abbuchen, wenn auch die Gegenleistung zulässig ist. Die Registry
verspricht **keine** globale ACID-Transaktion über mehrere Besitzer.

Vor dem Handler-Aufruf wird die Ausführungsidentität samt konservativem
Beleg reserviert. Der Schlüssel ist ein stabiler klein geschriebener
ASCII-Identifier (1–128 Bytes, Buchstaben, Ziffern, Punkt, Unterstrich,
Bindestrich; nicht `.`/`..`). Gleicher Schlüssel und gleicher
typisierter Aufruf liefern denselben Beleg, ohne den Handler erneut
aufzurufen. Ein Schlüssel mit abweichenden Argumenten oder Action-ID
wird zurückgewiesen. Auch Rejected und Indeterminate bleiben
gespeichert. Neue Schlüssel bezeichnen neue bewusst autorisierte
Operationen und dürfen nicht verwendet werden, um eine unklare
Ausführung blind zu wiederholen.

Das A-Ledger ist run-lokal, begrenzt auf 512 Belege (Diagnose max. 512
Bytes; ungültige/überlange Diagnose wird verworfen). Es verdrängt keine
Belege; Overflow stoppt neue Ausführungen vor dem Handler. Bereits
belegte Schlüssel bleiben abrufbar. Ein neuer Dispatcher ist ein neuer
Run; es gibt noch keinen persistenten Beleg-Roundtrip. Damit wird
keine Exactly-once-Garantie über Prozessabstürze oder externe Dienste
behauptet. Die spätere Persistenz-/Retry-Phase muss insbesondere
Belege, Owner-Snapshots und verifizierte Wiederaufnahme gemeinsam
betrachten.

## Nachweise und Grenzen

`gameplay_action` (CTest) prüft die Schema-Registry, strikt typisierte
Argumente inklusive Asset-IDs und Speichergrenzen, Callback-freie Registrierung, anschließende gezielte
Callback-Ausführung, Kosten-/Belohnungsatomik eines Test-Owners,
einen zweiten Adapter über die echte NarrativeFacts-Transaktion,
Idempotenz, Konflikte, verworfene Kosten, Ausnahme, ungültigen
Rückgabestatus, Reentranz, Budget und Run-Isolation. Die beiden
Test-Owner sind bewusst nicht im produktiven Engine-Host registriert.

A fügt keine Runtime-Graph-Knoten, neuen JSON-Asset-Typen, MCP-Commands,
Editor-Formulare oder Browser-/Referenzspielbindungen hinzu. Sie folgen
in B–D; die bestehende Spiellogik bleibt unverändert.

Der Kern nutzt nur vorhandene JSON-/Skalartypen, C++17-Container und
Standard-Command-/Registry-Muster. Eigenständig implementierte
Routine-SDK-Erweiterung, keine neuen externen Abhängigkeiten oder
Assets; kein neues schutzrechtsprüfpflichtiges technisches Verfahren.
Dies ist keine kommerzielle Rechtsfreigabe.

Praxis: [Tutorial 48 – Eine eigene Action registrieren](../tutorials/48-quest-actions.md).


## QE-05B.1 – ausgewählte Fähigkeiten und echte Owner

### Native Module

`NativeModule::actions` meldet eine versionierte `ActionDescriptor`
und einen vertrauenswürdigen `NativeAction`-Callback an. Wie die
native Prädikatregistrierung akzeptiert der Katalog ausschließlich IDs
`<module-id>.<action>` mit einem einzigen abschließenden Action-Segment.
Ein Modul kann weder den eingebauten Namespace noch verschachtelte
fremde Modul-IDs beanspruchen. Der ausgewählte Katalog ist auf insgesamt
128 Capabilities begrenzt; zehn Plätze sind für narrative Actions reserviert.

`NativeModuleCatalog::actionSchemas(manifest, output, error)` liefert
Daten allein (auch ohne aktive Ebene); `actions(...)` selektiert nur
native Bindungen. Unbekannte oder doppelt ausgewählte Module, ungültige
Registrierungen und ausgeschöpfte Kapazität werden vor Veröffentlichung
abgelehnt. Die bestehende Modulaktivierung prüft den Action-Katalog
zusätzlich auf diese Konflikte. Keiner dieser Schritte ruft einen
Action-Callback auf.

`runtime::buildActionRegistry` komponiert die gleichen ausgewählten
nativen Bindungen und die eingebauten NarrativeFacts-Handler. Der
SDK-Host übergibt den bereits für denselben Run konfigurierten
NarrativeFacts-Owner sowie bei nativen Actions einen synchronen
`ActiveActionRegistry`-Resolver. Dieser liefert erst beim Dispatch
die aktuelle, materialisierte ECS-Registry oder nullptr. Sie wird
niemals im Ledger oder Callback gespeichert. Während Travel/Unload
wird eine native Action ohne Registry mit Rejected quittiert. Derselbe
Schlüssel bleibt abgelehnt; ein bewusst neuer Auftrag kann später
ausgeführt werden. Replays rufen nicht einmal den Resolver auf.

Ein NativeAction-Callback bekommt `entity::Registry&` und die
validierten Skalare. Wie bei NativeSystem darf er ausschließlich
eigene Module-Komponenten bzw. eigene ECS-Entitäten mutieren. Das ist
ein Vertrauensvertrag für verlinkten C++-Code, keine Sandbox.
Preconditions werden vor der Mutation geprüft; kein Zugriff auf
fremde Owner, keine gespeicherten Registry-/Entity-Referenzen über
Levelwechsel, kein Reentry, kein globaler/shared mutabler Zustand.
Pro Run neue Owner, Resolver-Bindung und Dispatcher. Owner und die
vom Resolver referenzierten Hostdaten müssen den Dispatcher überleben.

### Eingebaute narrative Actions

Die Datenquelle für Katalog und Bindung ist dieselbe
`project::narrativeActionDescriptors()`. Es gibt je eine Set- und
Unset-Capability in Version 1 für fünf Typ-Lanes:

| Lane | Werttyp bei Set | Beispiel-ID |
| --- | --- | --- |
| boolean | Boolean | engine.narrative.set.boolean |
| integer | Integer | engine.narrative.set.integer |
| number | Number | engine.narrative.set.number |
| string | String | engine.narrative.set.string |
| asset | AssetId | engine.narrative.set.asset |

Unset verwendet `engine.narrative.unset.<lane>` ohne value-Argument.
Die fünf erforderlichen Adress-Strings lauten `scope`, `id`,
`level`, `placement`, `subject`. Leere, nicht benötigte Scope-Felder
werden ausdrücklich als leerer String übergeben. Erlaubt sind game,
level, region, faction, quest, instance und entity. Dynamische
Entity-/SpawnedNpc-Inkarnationen sind keine narrativen Persistenzscopes.
Der Namespace narrative und die Typ-Lane stehen in der Capability
fest. Keine freie Wahl fremder Query-Provider.

Die Action überträgt genau einen Write (bzw. nullopt bei Unset) an die
bestehende atomare `NarrativeFacts::apply`-Schnittstelle. Nur deklarierte
exakte Adressen dürfen geändert werden. Falsche Scope-Felder und
unbekannte Adressen lehnen ohne Mutation ab. Asset-IDs durchlaufen
sowohl Schema- als auch Owner-Prüfung. Unset ergibt Unavailable,
nicht false oder zero. Lesen bleibt bei den vorhandenen WorldQueries;
Conditions und die nächste reguläre WorldFactObserver-Abtastung sehen
die Änderung ohne zweiten Datenbestand oder Event-Bus.

`gameplay_action_native` prüft ausgewählte/abgewählte Module, exakte
Ownership und Schema-Kapazität, transaktionale Aktivierung, Replay,
dynamische Auflösung zweier echter ECS-Registries einschließlich
Travel, alle fünf narrativen Typen, Scope- und Run-Isolation,
Assetfehler, Unset sowie den Wechsel einer echten Condition von
False über True zu Indeterminate und entsprechende Observer-Batches.
Keine automatische Player-/PlaySession-/QuestGraph-Ausführung in B.1:
der gemeinsame Binder ist als SDK-API nutzbar; C führt die
Fixed-Tick-Integration mit den Action-Knoten ein. Legacy-Adapter
folgen in B.2. Keine neuen Abhängigkeiten oder technischen Verfahren.

Praxis: [Tutorial 48, Abschnitt 4](../tutorials/48-quest-actions.md#4-einen-narrativen-fakt-über-eine-action-ändern).
