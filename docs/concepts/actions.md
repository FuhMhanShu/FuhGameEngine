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
  in A bis B.2a bewusst noch nicht mit diesen Hosts oder dem Editor verdrahtet.

| Teillieferung | Umfang |
| --- | --- |
| QE-05A | Data-only Schema, registrierte Handler, strikt validierter aufgelöster Aufruf und begrenzte Run-Belege; unabhängiger SDK-Test |
| QE-05B.1 | Manifestselektierte NativeModule-Metadaten/Bindungen und vorhandener NarrativeFacts-Owner (typisiertes Set/Unset) |
| QE-05B.2a | Bestehende GameLogic-Variablen, Inventar und Timer; strikte Commands, bestehende Regelwarteschlange |
| QE-05B.2b | Level-, Effekt-, Sound- und weitere Host-Requests |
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
128 Capabilities begrenzt; 22 Plätze sind für narrative, Legacy-State-
und Host-Request-Actions reserviert.

`NativeModuleCatalog::actionSchemas(manifest, output, error)` liefert
Daten allein (auch ohne aktive Ebene); `actions(...)` selektiert nur
native Bindungen. Unbekannte oder doppelt ausgewählte Module, ungültige
Registrierungen und ausgeschöpfte Kapazität werden vor Veröffentlichung
abgelehnt. Die bestehende Modulaktivierung prüft den Action-Katalog
zusätzlich auf diese Konflikte. Keiner dieser Schritte ruft einen
Action-Callback auf.

`runtime::buildActionRegistry` komponiert die gleichen ausgewählten
nativen Bindungen und die eingebauten NarrativeFacts-Handler (ab B.2a
auch die Legacy-State-Handler). Der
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
Fixed-Tick-Integration mit den Action-Knoten ein. Legacy-State-Adapter folgen in B.2a, Host-Requests in B.2b. Keine neuen Abhängigkeiten oder technischen Verfahren.

Praxis: [Tutorial 48, Abschnitt 4](../tutorials/48-quest-actions.md#4-einen-narrativen-fakt-über-eine-action-ändern).


## QE-05B.2a – Aktionen auf bestehendem GameLogic/GameState

Die sechs eingebauten State-Capabilities (Version 1) werden aus
`project::legacyStateActionDescriptors()` in denselben Katalog aufgenommen.
Die nativen Plätze reduzieren sich entsprechend, so dass nach B.2b
22 eingebauten Capabilities maximal 106 native gegenüberstehen.

| Capability | Pflichtargumente |
| --- | --- |
| engine.legacy.variable.set | scope, level, id (String), value (Number) |
| engine.legacy.variable.add | scope, level, id (String), value (Number) |
| engine.legacy.item.give | id (String), value (Integer, positiv) |
| engine.legacy.item.take | id (String), value (Integer, positiv) |
| engine.legacy.timer.start | scope, level, id (String) |
| engine.legacy.timer.stop | scope, level, id (String) |

Bei scope game bleibt level leer; bei scope level ist die exakte aktive
Level-ID zwingend. ID ist immer die **unpräfixierte** Deklarations-ID
(der Adapter ergänzt intern game.). Inventar ist spielweit; kein
stillschweigender Wechsel von einem Level- zu einem Game-Scope.
`ActiveLegacyLogic` liefert die aktuelle GameLogic und Level-ID
erst auf Dispatch, nicht beim Registrieren oder beim Wiederholen eines
belegten Schlüssels. Ohne materialisierte Logik, bei falschem Scope
oder nach Spielende wird abgelehnt, nicht ein alter Level verändert.
Der optionale letzte Parameter an `buildActionRegistry` ist der Resolver;
ohne ihn sind die Schemas sichtbar, aber ein Dispatch ist Rejected.

### Strikte Owner-Mutation und Regel-Folge

Die neue Owner-Methode `GameLogic::applyStateAction` akzeptiert
ausschließlich die sechs bekannten LogicAction-Kinds. Die Mutation
erfolgt sofort und synchron zwischen Ticks an den vorhandenen
Game-/Level-Variablen, Inventarzählern und Timer-Slots. Keine zweite
Zustandskopie. Anders als die unverändert clampenden Legacy-Regeln
sind externe Quest-Commands strikt: unzulässiger Zahlenbereich,
fehlender Gegenstand, zu geringe Menge, Überfüllung und falsche
Integer-Werte liefern Rejected ohne Teilmutation. Timer Start/Stop
nutzen die deklarierte Dauer bzw. stoppen genauso wie die bestehende
Regellogik; Timer-Ablauf bleibt bei GameLogic::step.
Eine erfolgreiche Einzelaktion ist keine atomare Transaktion aus
mehreren Aktionen/Ownern; Kosten plus separate Belohnung folgen
später dem Compensation-Vertrag.

Variable-/Item-Änderungen werden vor der skalaren Mutation als
begrenzte, transiente Änderungsmarker reserviert (max. 512 gemeinsam
aus aktiver Level- und Game-Queue). Die globale Sequenz aus GameState
ordnet beide Scopes. Beim nächsten regulären `GameLogic::step`
gelangen sie nach den Start-Ereignissen und vor den bisherigen
addLater-/Zone-/Timer-Ereignissen in **dieselbe** vorhandene Regelqueue
und deren cascadeLimit. Keine unmittelbare Reentranz, kein zweiter
Event-Bus, kein künstliches Event für unveränderte Variablen oder
abgelehnte Actions. Mehrere Änderungen vor dem Tick werden als
geordnete Marker zugestellt; Regeln lesen wie gewohnt den dann
aktuellen Zustand, keine historischen Zwischenwerte.
Eine Budgetüberschreitung der bestehenden Regeln wird wie bisher
diagnostiziert, nicht als Rücknahme der zuvor bestätigten Action
ausgegeben.

Game-weite Marker bleiben bei gewöhnlichem Travel in GameState
erhalten. Level-lokale Marker gehören ausschließlich zur konkreten
GameLogic-Instanz und werden bei deren Verwerfen nicht auf das neue
Level umadressiert. Fresh/Restore beginnen eine neue Ereignistimeline.
Die transiente Queue ist noch nicht Teil des Save-Formats; die
integrierte Action-/Event-Persistenz und Behandlung beim Speichern oder
Levelverlassen werden in QE-06/QE-10 geschlossen. Zwischenzeitlich
ist B.2a eine explizite SDK-Anbindung, keine automatische Quest- oder
Host-Dispatch-Schleife. Host-Requests folgen in B.2b und deren feste
Tick-Reihenfolge mit Quest-Graph/Editor in C.

`gameplay_action_legacy` prüft echte GameLogic/GameState-Mutationen,
Abweisung bei Unterdeckung/Überfüllung, unbekannten IDs und Grenzen,
Spiel-/Level-Scope, Replays, Timerablauf, geteilte Regelreihenfolge,
Kaskadenbudget, Levelwechsel samt game-weiten Markern und Condition-/
Observer-Lesezugriff. Bestehende clampende Legacy-Regeln bleiben
kompatibel. Keine neuen Abhängigkeiten, kein neues technisches
Verfahren; Routine-Command-Adapter mit bestehender Owner-Schnittstelle.

[Tutorial 48, Abschnitt 6](../tutorials/48-quest-actions.md#6-bestehendes-inventar-über-eine-action-ändern).


## QE-05B.2b – Host-Requests

Sieben versionierte Command-Adapter schreiben ausschließlich in die bestehende
`LogicRequests`-Struktur. Alle benötigen den String `level` (aktive Quell-Level-ID)
und folgende exakte zusätzliche Argumente:

| Capability (Version 1) | Argumente | Wirkung |
|---|---|---|
| engine.host.level.load | destination, at (String) | Levelwechsel; at leer = Standardstart |
| engine.host.teleport | anchor (String) | Player auf materialisierten Anker setzen |
| engine.host.effect.start | asset (AssetId), anchor (String) | Effekt starten |
| engine.host.effect.stop | asset (AssetId) | Alle Instanzen dieses Effekt-Assets stoppen |
| engine.host.sound.play | asset (AssetId), anchor (String) | Sound einmal abspielen |
| engine.host.servo.set | joint (String), value (Number) | Servo-Ziel im gültigen Bereich anfordern |
| engine.host.cinematic.play | asset (Asset-ID) | [Zwischenszene](cinematics.md#stand) zeigen |

Asset-Typen werden aus den Manifest-Pfaden mittels vorhandener
`isEffectPath`/`isSoundPath` geprüft, nicht aus frei wählbaren Kategorien.
Leere Effekt-/Sound-Anker nutzen den vorhandenen Host-Fallback (Player);
nichtleere Anker müssen aktuell materialisiert sein. Das beim Projektladen
aufgebaute `GameProject::levelEntryPlacements` validiert authored
Ziel-Level-Platzierungen, auch wenn dieses Level gerade entladen ist.

`ActiveHostRequests` liefert kurzzeitig Batch, laufende GameLogic, validiertes
GameProject, aktive Level-ID, aktuelle Anker und nutzbare Servo-Grenzen.
Der Host stellt diesen Kontext erst nach `GameLogic::step` und vor der
bestehenden Request-Verarbeitung bereit. Bei Pause, Travel, Unload oder
Spielende ist kein neuer Dispatch zulässig. Keine zweite Queue, kein Zugriff
auf Audio, Renderer, Physik oder Dateisystem aus den Handlers.

Applied bestätigt nur die Aufnahme in den Batch, nicht den erfolgreichen
Abschluss des Levelwechsels oder die tatsächliche Wiedergabe. Replays
desselben Dispatch-Schlüssels liefern den bereits gespeicherten Beleg und
fügen keinen Request hinzu. Neue Requests bei bereits ausstehendem Travel
werden abgelehnt; Travel wird ebenfalls abgelehnt, wenn bereits lokale
Requests oder hiddenChanged vorliegen. Teleport und ein Servo pro Joint
dürfen nicht überschrieben werden. Maximal 256 Requests gemeinsam mit
bereits vorhandenen Legacy-Requests; Effekt-/Sound-Reihenfolge innerhalb
der jeweiligen Liste bleibt erhalten. Keine globale Reihenfolge über die
verschiedenen Request-Typen hinweg. Ablehnungen verändern den Batch nicht.

SDK-only: C verbindet die Resolver mit Player/PlaySession und führt
Action-Knoten im Fixed-Tick aus. Sichtbarkeit bleibt beim bestehenden
State-Owner; keine neue Hide-/Show-Capability in B.2b. Save-/Retry- und
Referenzspiel-/Browser-Abnahme folgen gemäß Roadmap.

CTest `gameplay_action_host` prüft Schema-Parität, unverbindliche Discovery,
Asset-, Scope-, Anker-, Servo- und Zielvalidierung, Replay, Travel-Konflikte,
Batch-Budget, fehlende Resolver und Spielende.

[Tutorial 48, Abschnitt 7](../tutorials/48-quest-actions.md#7-host-requests-aus-einer-action).


## QE-05C.1 – Action-Knoten im Quest-Graph

Ein `action`-Knoten enthält genau einen `ActionInvocation` (ID, positive
Capability-Version, benannte skalare Literalargumente). Der portbasierte
Graph v1 behält seine Formatversion. Alle drei Ausgänge sind erforderlich:

| Ausgang | Bedeutung |
|---|---|
| applied | Owner bestätigt Applied, bei Host-Requests nur die Annahme |
| rejected | Owner bestätigt side-effect-free Rejected |
| error | Kein Beleg (z. B. Ledger-Budget) oder Indeterminate; keine automatische Wiederholung |

Der kontextfreie Codec prüft Identität, skalare Form, Längen und
Argumentbudget, keine unbekannten Felder. Projektladen und QuestDraft
prüfen zusätzlich die exakte ausgewählte Version/Schema, Integer- und
AssetId-Typen und registrierte Manifest-Assets. Der
`QuestNodeRegistry` enthält dieselben 22 Engine- und manifestselektierten
Native-Action-Schemas wie der SDK-Katalog. `quest_node_catalog` veröffentlicht
für action die Feldart action-invocation und das Array actions (ID, Version,
Parametertypen). Über den bestehenden atomaren quest_batch kann ein
vollständiger Knoten samt Kanten bearbeitet und per Undo/Redo zurückgenommen
werden. Action-Argumente verändern den Fingerprint; ältere Graphen ohne
Actions behalten ihn. Action ist kein suspending node, daher werden
ausschließlich unmittelbare Action-Zyklen abgewiesen.

Der SDK-Caller konfiguriert `QuestRuntime::configure(..., &actions)`
mit der vertrauenswürdigen `ActionRegistry` und dem Asset-ID-Set.
Die Runtime kopiert die Registry, nicht die referenzierten Owner:
deren Lebensdauer muss die Runtime überdecken. Alle im Graph benutzten
Bindings müssen exakt dem ausgewählten Schema entsprechen (auch
Parametertypen). Ohne Bindings ist Laden möglich, Start eines
Action-Graphs wird ausdrücklich abgelehnt. Alte Graphen funktionieren
unverändert.

Im budgetierten Round-Robin-Step wird ein Action-Knoten einmal besucht.
Der interne, run-lokale Dispatcher verwendet den Schlüssel
quest.<instance>.<tick>.<step-ordinal> (ASCII, auch bei erneutem Besuch
eindeutig). Die Runtime ist wegen ihres eigenen Ledgers nicht kopierbar,
aber bewegbar. Ein neuer Run erzeugt einen neuen Dispatcher; keinerlei
automatische Wiederholung, auch nicht bei Exceptions im Owner.
Verschiedene
Action- und Guard-/Objective-Ereignisse unterliegen unverändert dem
Quest-Step-Budget; ein Action-Knoten ist kein zusätzlicher Wartepunkt.
Reentrante Runtime-Mutationen während eines Steps werden abgewiesen
(resetRun bleibt dann wirkungslos).

Seit C.2 führen Player und PlaySession Action-Quests aus: `QuestActionHost` leiht
den gebundenen Handlern für genau einen Quest-Tick die Besitzer des aktuellen Levels.
Argumente kommen auch aus Parametern, Variablen und Fakten ([bindings](quest-ablauf.md#werte-einsetzen)).
Seit QE-10 lassen sich auch Läufe mit Actions speichern und laden. Die Quest-Runtime nutzt dafür einen
Dispatcher mit rollendem Ledger: Ihre Schlüssel wiederholen sich nie, deshalb dürfen die ältesten der 512 Belege
weichen, statt nach 512 Actions jede weitere zu verhindern.

CTest gameplay_quest_action prüft Roundtrip, Fingerprint, Schema-/Asset-
Validierung, native Auswahl, echte Inventarkonsequenzen über zwei
Instanzen, fehlende/mismatched Bindings, Reset, Ausnahme, Loop und
Ledger-Erschöpfung. QuestDraft-Test prüft die MCP-Metadaten, atomare
Action-Knoten-Batches sowie Undo/Redo.

[Tutorial 48, Abschnitt 8](../tutorials/48-quest-actions.md#8-eine-action-im-quest-graph-ausführen).
