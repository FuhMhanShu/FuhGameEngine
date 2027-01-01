# Questgraph-Dokument v1 und Runtime (QE-02A/B)

**Weiter:** Ereignisse, Folgen, Gespräche, Entscheidungen, parallele Zweige, Teilquests und Spielstände beschreibt
[Quests im laufenden Spiel](quest-ablauf.md).

**Status:** Datenmodell, Initialisierung, Projektprüfung und GL-freier
Interpreter. Das Laden eines Dokuments und das Anlegen einer Instanz lösen
keinen Tick aus. Host-Integration (Player/Editor), freie Actions/Conditions,
Dialoge und persistente SaveGame-Dateien folgen in späteren QE-Slices.

## Minimalbeispiel

Ein Spiel registriert eine Datei mit der Endung `.quest.json` (Groß-/Kleinschreibung
der Endung wird toleriert) im vorhandenen Projektmanifest:

```json
{"id":"delivery","path":"quests/delivery.quest.json"}
```

Der folgende Inhalt ist ein neutraler Graph, unabhängig von Level, Figur und
Genre. Eine vorhandene gültige Spieldefinition (`game.json`, im Manifest
eingetragen) ist vorausgesetzt; für Projekte ohne Quest-Assets ändert sich
nichts am Format oder Verhalten.

```json
{
  "formatVersion": 1,
  "id": "delivery",
  "revision": 1,
  "nodes": [
    {"id":"begin","kind":"start"},
    {"id":"finish","kind":"complete"}
  ],
  "edges": [
    {"id":"route","from":{"node":"begin","port":"next"},
                  "to":{"node":"finish","port":"in"}}
  ],
  "parameters": [
    {"id":"quantity","type":"integer","default":3}
  ],
  "locals": [
    {"id":"ready","type":"boolean","default":false}
  ]
}
```

`formatVersion` beschreibt das Schema, `revision` den Inhalt (1 bis
2147483647). Die Graph-ID entspricht der Manifest-Asset-ID. IDs verwenden
wie andere Projektdokumente maximal 128 ASCII-Zeichen (kleine Buchstaben,
Ziffern, Punkt, Unterstrich, Bindestrich; nicht "."/".."). Knoten/Kanten
besitzen jeweils eindeutige IDs; Parameter und lokale Variablen teilen
einen Namensraum. Keine Referenz über Array-Indizes oder Dateipfade.

Die Descriptor-API liefert 21 eingebaute Knotentypen und Feldmetadaten, hier die ersten neun:

| Kind | Eingänge | Ausgänge |
| --- | --- | --- |
| start | — | next (Control) |
| complete | in (Control) | — |
| fail | in (Control) | — |
| cancel | in (Control) | — |
| branch | in (Control) | true / false (Control) |
| wait-ticks | in (Control) | next (Control) |
| objective | in (Control) | success / failure (Control) |
| guard | in (Control) | true / false / error (Control) |
| action | in (Control) | applied / rejected / error (Control) |

Genau ein Start, Pflichtanschlüsse, nur eine Kante je Ausgang; jede Kante
muss gültige Knoten und typkompatible Pins verbinden. Alle Knoten sind
vom Start erreichbar; mindestens ein Ende muss existieren. Nicht
suspendierende Zyklen werden durch topologische Prüfung nach Entfernen
von Wait-/Objective-/Guard-Knoten abgelehnt. Zyklen mit Wartepunkt sind erlaubt;
kein beliebiger Skriptcode. Der Graph darf absichtlich auf ein Ziel warten
oder sich nach einem Wartepunkt wiederholen.

Optionale `parameters` werden von der Instanz mitgegeben; ohne Default
sind sie erforderlich. `locals` benötigen einen typgültigen Default.
Unterstützte Typen: boolean, integer (exakt bis ±9007199254740991),
number (endlich), string (leer oder gültiges UTF-8 bis 4096 Byte ohne
Steuerzeichen) und asset-id (registrierte Manifest-ID). Unbekannte
Felder, doppelte JSON-Schlüssel, nicht unterstützte Versionen/Knoten,
unbekannte Asset-Referenzen im Projekt sowie fehlende/inkompatible
Ports werden abgelehnt. Kein Skriptcode oder dynamisches Laden.

Limits: 256 KiB pro Dokument, 256 Knoten, 512 Kanten, jeweils
64 Parameter/Lokale, 128 Graph-Assets und 8 MiB gesamte Graph-Quelldaten
pro Projekt. Alle Fehler liefern eine Diagnose und lassen den bisherigen
Ausgabewert unverändert. `loadGameProject` lädt/validiert den Katalog
gemeinsam mit Projekt/Leveln; die Katalog-API liest über die bestehende
bounded ProjectDocument-Auflösung, keine Writes oder Cache-I/O.

## SDK

`<fuhgame/project/quest_graph.hpp>`:
`decodeQuestGraph` / `encodeQuestGraph`, `validateQuestGraph`,
`questNodeDescriptors`, `loadQuestCatalog`. Der Validator kann optional
die Menge der bekannten Manifest-Asset-IDs bekommen. `GameProject::quests`
enthält den validierten Katalog. Referenzierte andere Assets werden im
allgemeinen Projekt-Referenzcheck geprüft.

`<fuhgame/runtime/quest_instance.hpp>`:
`createQuestInstance(graph, instanceId, bindings, output, error, assetIds)`
materialisiert pro Aufruf eine unabhängige Instanz am Startknoten. Der
Aufrufer gibt eine eindeutige, nicht-null Run-ID für die Instanz vor;
der Runtime-Koordinator vergibt die IDs monoton, bindet Revision und
Fingerprint und verwaltet den Snapshot. Werte werden kopiert, nicht mit
Definition oder anderen Instanzen geteilt. Typfehler und fehlende/
unbekannte Parameter werden abgewiesen. Keine Tick-/ECS-Mutation.

## Ausführungsmodell (QE-02B)

Knotenkonfiguration im Dokument:
```json
[
  {"id":"choose","kind":"branch","variable":"ready"},
  {"id":"delay","kind":"wait-ticks","ticks":120},
  {"id":"goal","kind":"objective"}
]
```
`branch.variable` referenziert einen deklarierten Bool-Parameter oder ein
Bool-Local (keine Expression). `wait-ticks.ticks` ist eine ganze Zahl
1–1000000. Eine Wartezeit von 2, begonnen in Tick 1, ist in Tick 3 fällig.
Ein `objective` wartet auf ein adressiertes Host-Signal und folgt dann
success/failure. Kein Spielsystem oder bestimmter Questinhalt wird
vorausgesetzt. `cancel` beendet nur diese Instanz, nicht das Spiel.

`<fuhgame/runtime/quest_runtime.hpp>`:
```cpp
fuhgame::runtime::QuestRuntime run;
std::string error;
std::uint64_t id = 0;
// graph: zuvor validiertes QuestGraph-Dokument
if (!run.configure({{graph.id, graph}}, error) ||
    !run.start(graph.id, {}, id, error) ||
    !run.step({}, error)) {
    // Diagnose behandeln
}
```

Der Owner hält eine Runtime pro Run. `configure` übernimmt eine private
Kopie des Katalogs und startet bewusst einen frischen Run; fehlerhafte
Konfiguration lässt die alte Sitzung unverändert. `start` bindet Parameter
und vergibt monotone IDs (nicht wiederverwendet), startet aber keinen Tick.
`step` bewegt den sessionweiten Tick auch bei leerem Katalog um genau 1;
der Host ruft es bei Pause nicht auf. Node-Ausführung und Wiederaufnahme
kosten jeweils einen Schritt. Maximal 128 Instanzen einschließlich
abgeschlossener Historie und 256 Schritte pro Tick; ein gespeicherter
Round-Robin-Cursor verteilt die Arbeit fair über Run-IDs. Warte-/Endzustände
ohne fällige Eingabe verbrauchen kein Budget. `discard` entfernt nur
terminale Instanzen, ohne IDs wiederzuverwenden.

Eine wartende Objective-Instanz veröffentlicht node und activation in
`find(id)`. Ein Host meldet am nächsten Tick
`QuestObjectiveSignal{id, node, activation, true}` (oder false).
Jede erneute Objective-Aktivierung erhält eine höhere Nummer. Falsche,
doppelte, veraltete oder zu frühe Signale werden als ganzes Batch abgelehnt,
ohne Tick oder Zustand zu ändern. Reihenfolge des Signalvektors beeinflusst
die Ausführung nicht. `cancel(id,error)` beendet eine noch aktive Instanz
zwischen Ticks und verwirft deren Warte-/Ergebniszustand.

`trace()` liefert die letzten 4096 Einträge mit Tick, Instanz-ID, Knoten,
Ereignis und ggf. Ausgangsport. Kein unbeschränkt wachsendes Log. Keine
rohen Zeiger oder Plattform-Zeit. Die Runtime besitzt keine externen
Callbacks, keine World-State-Mutationen und keine Renderer-Abhängigkeit.

### Core-Snapshot v2

`snapshot()` liefert JSON-Daten; `restore(value,error)` validiert den
kompletten Kandidaten und veröffentlicht ihn erst bei Erfolg. Gespeichert
werden Tick, nächste ID, Scheduling-Cursor, alle aktiven/terminalen
Instanzen, Definitions-ID/Revision/Fingerprint, aktueller Knoten, Status,
Parameter/Lokale, Wartefrist, Objective-Aktivierung und ggf. angenommenes
Ergebnis. 64-Bit-IDs/Ticks sind exakte kanonische Dezimalstrings. Die
Definitionsdaten verbleiben im privaten Katalog, Diagnose-Trace wird beim
Restore geleert. Der Trace nach dem Checkpoint ist reproduzierbar.

Der semantische Fingerprint v1 verwendet FNV-1a 64 Bit über eine feste
Domänenkennung, Längen und Ganzzahlen als 8 Little-Endian-Bytes,
UTF-8-Strings, explizite skalar-Tags und IEEE-754-Binary64-Bits (negative
Null normalisiert). Knoten/Kanten/Deklarationen nach stabilen IDs
sortiert; Format, Revision, Node-Felder, Kantenendpunkte, Typen und
Defaultwerte einbezogen. Nicht kryptografisch, dient der Erkennung
geänderter Definitionen, nicht als Sicherheits-/Authentizitätsbeweis.
Abweichende Definition/Revision wird auch bei gleicher ID abgelehnt;
explizite Migration und SaveGame-Integration folgen in QE-10.
Der Core-Codec arbeitet auf JSON-Objekten (kein Datei-I/O). Die
vollständige Save-/Host-Adapter-Abnahme steht aus.

## Host-Integration (QE-02C.1)

`runtime::QuestHost` ist der gemeinsame, GL-freie Adapter für den nativen
Player, die Editor-PlaySession und eigenständige SDK-Nutzer. Er besitzt
einen Interpreter pro Spielrun, keinen pro Level. Projekte ohne
`.quest.json` bleiben im bisherigen Laufzeitpfad; der Adapter zählt dann
keine Quest-Ticks. Beim Laden wird keine Quest implizit gestartet.

- Player und PlaySession rufen `fixedTick` nach erfolgreicher
  Gameplay-Simulation auf. Menü/Pause, angeforderte Levelwechsel und
  Spielende zählen nicht als Quest-Ticks. Ein Debug-Einzelschritt zählt,
  sofern die Welt weiterspielt. Ein Tick ist ein Simulationsschritt,
  keine Echtzeitmessung.
- Die PlaySession lädt den Katalog beim ersten Levelstart; beim Wechsel
  innerhalb desselben Projekts bleiben Definitionen, Instanzen, Tick und
  Eingabewarteschlange erhalten. Explizites Stop/SetGame bzw. Player-Neustart
  verwirft den Quest-Run; neue IDs beginnen wieder bei 1.
- `startQuest(graphId, bindings, id, error)`, `signalQuestObjective` und
  `cancelQuest` sind explizite PlaySession-SDK-Operationen. `quests()`
  liefert eine konstante Ansicht. Signale prüfen Node und Aktivierung bei
  Annahme; pro Instanz ist ein Ergebnis bis zum nächsten gültigen Tick
  möglich. Abbruch entfernt das vorgemerkte Signal.
- Player-Diagnose: `fuhgame_player PROJECT --quest ID --once --ticks 60`
  startet genau eine Quest mit leeren Bindings (nur Graphen ohne zwingende
  Parameter) und meldet Tick und Instanzzahl. Ein Neustart startet sie neu.
  Noch kein Dialog und kein allgemeiner Event- oder Action-Bus (QE-05/06).
- Speichern und Laden schließen die Quests ein (QE-10, siehe
  [Spielstände](quest-ablauf.md#speichern-laden-neue-fassungen)).

Der Integrationstest verwendet eine zusätzliche, nur in der privaten
Testkopie von Castle Quest registrierte Objective-Quest und durchläuft
den Levelwechsel. Browser- und Referenzspiel-Abnahmen bleiben offen.

## Native Flow-Deskriptoren und Objective-Reader (QE-02C.2)

Ein native Spielmodul erweitert den Knotenkatalog über
`NativeModule::questNodes`, ohne eigene Interpreterlogik einzuführen.
Der `QuestNodeRegistry` ist eine lokale, transaktional zusammengesetzte
Wertstruktur der im Manifest ausgewählten Module (max. 256 Einträge).
Jede ID gehört zum Präfix der Modul-ID; doppelte, unbekannte oder
nicht kompatible Deskriptoren werden abgelehnt. Versionen sind positive
Ganzzahlen. In diesem Slice können `objective`, `branch` und
`wait-ticks` spezialisiert werden, ihre Ports und Felder bleiben gleich.

Beispiel für einen authored Objective-Knoten:

```json
{"id":"collect","kind":"objective","extension":{"id":"native.example.has-key","version":1}}
```

Der optionale extension-Block wird im JSON-Roundtrip erhalten. Das
Graphformat bleibt v1; ältere Loader lehnen das neue Feld ab.
Kontextfreies Decode/Encode prüft Struktur, Portvertrag und Referenzform;
`loadQuestCatalog`, `loadGameProject` und `QuestRuntime::configure`
prüfen zusätzlich Auswahl, ID, Version und Kind. Ein fehlender
Deskriptor ist kein Fallback auf sein Built-in. Der Fingerprint enthält
die Extension-IDs/-Versionen in einem separaten, sortierten Abschnitt;
Graphen ohne Extensions behalten ihren bisherigen Fingerprint.
Native Module werden nach wie vor statisch verlinkt; kein Code und
kein ausführbarer Pfad aus einem Asset.

Optionale `NativeModule::questObjectiveReaders` liefern für einen
registrierten Objective-Knoten `nullopt` (weiter warten), `true`
(Erfolg) oder `false` (Fehlerpfad). Der gemeinsame
`nativeQuestObjectiveProbe` liest im Player und in PlaySession nur den
bestehenden ECS-Zustand, Regelwerte und Inventar, ohne einen zweiten
World-State anzulegen. Reader erhalten außerdem Instanz-ID, Aktivierung,
Node, Parameter und Lokale als schreibgeschützte Daten.
Sie dürfen keine Referenzen behalten, Zufalls-/Echtzeitquellen nutzen,
Zustand ändern oder den Host erneut aufrufen. Explizite Signale haben
Vorrang. Ohne Reader bleibt ein Objective wie bisher extern wartend.
Maximal ein Probe-Aufruf je wartender erweiterter Objective-Instanz pro
gültigem Tick, in aufsteigender Instanz-ID (max. 128); keine Probe bei
Pause, Levelwechsel oder Spielende. Neu betretene Ziele werden frühestens
im folgenden Tick gelesen. Exceptions führen zum Host-Fehler, der
Quest-Tick und alle neuen Probe-Ergebnisse werden nicht veröffentlicht.
Der bestehende Step bleibt der einzige Interpreter.

Ein vollständiger Query-Provider, typisierte Events, Actions,
automatischer Queststart aus Regeln, Dialoge und Schreibkonsequenzen
folgen QE-03 bis QE-09. Native-Stock-Export bleibt wie bisher nicht
unterstützt; Browser-Abnahme folgt dem Web-Strang.
SDK-Beispiel: [Native Module](native-modules.md#quest-knoten-qe-02c2).

## Quest-Authoring über Session / MCP (QE-02D.1)

`editor::QuestDraft` nutzt das bestehende EffectDraft-Muster: ein
isoliertes Asset-Dokument mit 32 undo-/redo-fähigen Snapshots, unabhängig
von der Szenenhistorie und der QuestRuntime. Änderungen werden nur als
vollständig gültiger Graph veröffentlicht. Unvollständige Verbindungen
sind innerhalb eines Batches erlaubt, nicht im veröffentlichten Draft.
Fehler lassen Definition, History und Dateien unverändert.

### Arbeitsablauf

1. Ein gespeichertes, gestopptes Projekt mit `game.json` öffnen.
2. `quest_create {"id":"delivery"}`: legt ein vollständiges
   Start→Complete-Template unter `quests/delivery.quest.json` an,
   ohne eine vorhandene Datei (auch nicht anders geschrieben) zu
   überschreiben. Die Asset-Registrierung ist ein Project-History-Eintrag,
   `command_undo` entfernt nur die Registrierung, nicht die Quelldatei.
3. `project_save` speichert die Registrierung; bei unverändertem Level
   bleiben dessen exakte Bytes erhalten. Extern geänderte Manifestdaten
   werden nicht überschrieben.
4. `quest_open {"asset":"delivery"}` öffnet den gespeicherten Graphen.
   `quest_node_catalog` zeigt alle Built-in-Ports/Felder und die
   selektierten nativen Erweiterungen, `quest_list` die Asset-IDs.
5. Mit `quest_batch` oder `quest_replace` den Draft bearbeiten,
   `quest_validate` prüfen, `quest_undo`/`quest_redo` nutzen.
   Erst `quest_save` schreibt den Draft atomar. `quest_close
   {"discard":true}` verwirft ausdrücklich ungespeicherte Änderungen.

Beispiel: Warteknoten zwischen Start und Complete einfügen. Alle 3
Operationen bilden eine einzige undo-fähige Änderung.

```json
{"operations":[
  {"op":"node_add","node":{"id":"delay","kind":"wait-ticks","ticks":60}},
  {"op":"edge_replace","edge":{"id":"next","from":{"node":"start","port":"next"},"to":{"node":"delay","port":"in"}}},
  {"op":"edge_add","edge":{"id":"finish","from":{"node":"delay","port":"next"},"to":{"node":"complete","port":"in"}}}
]}
```

| Tool / Operation | Vertrag |
| --- | --- |
| `quest_inspect` | graph definition, Asset-ID, Pfad, dirty, canUndo, canRedo |
| `quest_validate` | ohne Argument: Draft; optional definition: unabhängige Vorschau; ID/Fingerprint oder Diagnose |
| `quest_replace` | vollständige Definition, gleiche Asset-ID |
| `node_add`, `node_replace` | vollständiges node-Objekt mit stabiler ID |
| `edge_add`, `edge_replace` | vollständiges edge-Objekt mit stabiler ID / Ports |
| `node_remove`, `edge_remove` | id; keine stillschweigende Löschung verbundener Kanten |
| `set_parameters`, `set_locals` | values: vollständiges Deklarationsarray |
| `set_revision` | revision: positive Ganzzahl, wie im Graphschema |

Ein Batch enthält 1–128 Operationen; Graph-/Dokument-/Kataloglimits des
Core bleiben unverändert. MCP-Nachrichten bleiben auf die vorhandene
Transportgröße von 64 KiB begrenzt. Größere Graphen können in mehreren
gültigen Batches oder aus registrierten Dateien geladen werden. Die
validierten Graphen speichern keine grafischen Layoutdaten.
Native Deskriptoren werden auf die aktuell im Manifest gewählten
Module aufgelöst. Speichern prüft außerdem die gespeicherte Manifest-
Zuordnung, native Module, Asset-Referenzen, originale Dateibytes und
Kataloggröße. Bei konkurrierenden externen Änderungen wird Save
verweigert; neu öffnen nach bewusstem Verwerfen ist nötig.

Play benötigt einen gespeicherten Quest-Draft und gespeicherte
Asset-Registrierung; während Play sind Quest-Dokumentänderungen gesperrt,
lesende Tools bleiben verfügbar. Die Runtime lädt weiterhin ausschließlich
gespeicherte Definitionen und verändert keine Quelldatei.
Stock-Export kopiert validierte Projektassets; unsaved drafts werden
wie andere ungespeicherte Änderungen abgelehnt. Kein eigener Exporter.
## Visueller Quest-Inspector (QE-02D.2)

Im Desktop-Editor **Quests** wählen. Das Projekt muss ein Game-Dokument besitzen.
Quest-ID eingeben und **Quest anlegen**: erzeugt die Start→Complete-Vorlage,
speichert ausdrücklich die neue Projektregistrierung und öffnet das Asset.
Ein vorhandenes Asset kann über die Liste gewählt und geöffnet werden.
Solange der Entwurf verändert ist, erst speichern oder ausdrücklich verwerfen.
Der globale Projekt-Undo bleibt von der Quest-History getrennt.

- Eine Verbindung auswählen, dann **+ Warten**, **+ Ziel** oder **+ Zweig**.
  Die bestehende Kante behält ihre ID, der neue Knoten wird dazwischen
  eingefügt. Ein Warteknoten erhält 60 Ticks. Objective/Branch erhalten
  einen alternativen Fail-Endpunkt; Branch erzeugt eine eindeutige boolesche
  lokale Deklaration mit Standard true. Dies sind technische Vorlagen,
  keine Dialog-/Konsequenzimplementierungen.
- Knoten wählen: Ticks oder die ID einer vorhandenen booleschen
  Deklaration bearbeiten und **Wert übernehmen**. Native Metadaten bleiben
  erhalten. Andere Knotentypen sind vorerst lesbar.
- Kante und Zielknoten auswählen, **Ziel verbinden**: bindet die Kante
  an den Eingang des Zielknotens. Die Core-Validierung lehnt
  unvollständige, zyklische oder unerreichbare Graphen gemäß Schema ab.
  **Warten entfernen** überbrückt nur einen Warteknoten mit genau einer
  eingehenden und ausgehenden Kante. Komplexe Änderungen weiterhin per Batch.
- **Quest Undo / Quest Redo**, **Prüfen** und **Quest Save** arbeiten auf
  genau demselben Draft wie MCP. **Verwerfen** schließt ausdrücklich ohne
  Speichern. Während Play bleiben die lesenden Ansichten verfügbar,
  Änderungen und Dateioperationen sind gesperrt.

Der Inspector ist eine read-only Projektion von `quest_inspect`;
`quest_inspector.hpp` erzeugt rein datenbasierte Batches ohne GL und ohne
zweite History. Jeder Schritt wird transaktional im QuestDraft geprüft.
Stabile IDs dienen als Listenauswahl; ein Wechsel der Editor-Seite
verwirft keinen Entwurf. Keine neuen MCP-Befehle oder Dateiformate.
Der allgemeine Canvas mit frei platzierbaren Nodes, Pin-Drag/Drop,
vollständigem Deklarations-/Extension-Inspector und Dialog-/Choice-/Action-
Knoten folgt in QE-11 und den jeweiligen Fachpaketen. Browser-Authoring
bleibt ein späterer Meilenstein.

`editor_quest_inspector` prüft die durch den Inspector erzeugten Batches
gegen den wirklichen Draft und das Dateisystem. Der bestehende Mesa-Smoke
bedient die sichtbaren Widgets per Pointer-/Tastaturadapter auf einer
privaten Castle-Quest-Kopie, prüft gespeicherte Graphdaten, Fehlerpfad,
Undo/Redo, Reopen, Verwerfen und unveränderte Levelbytes und erzeugt
Screenshots bei drei Fenstergrößen. Grafische CI-Abnahme noch ausstehend.

## Nachweis

`ctest --test-dir build -C Release -R 'project_quest_graph|gameplay_quest_runtime|gameplay_quest_host|project_native_modules|project_manifest|gameplay_world|editor_quest_draft|editor_quest_inspector|editor_session|project_export' --output-on-failure`

`project_quest_graph` deckt Roundtrip, Versionen, doppelte IDs/Member,
fehlende Verbindungen/Ports, Typ-/Limitfehler, Referenzen, getrennte
Instanzen sowie transaktionale Fehler im Manifest-Katalog ab.
`gameplay_world` ergänzt die Whole-Project-Integration und Regression
für Projekte ohne Quests. `gameplay_quest_runtime` prüft Verzweigung,
Wait, Zielsignal, Abbruch, veraltete Eingaben, Mehrinstanz, Schrittbudget/
Fairness, Trace-Replay und Snapshot-Roundtrip mit Definitionsprüfung und
64-Bit-Zählern. `installed_quest_runtime` ist der unabhängige SDK-Consumer.
`gameplay_quest_host` prüft Host-Parität, übersprungene Ticks, Signalvalidierung, Deskriptor-Fingerprint, Probe-Fehler/Signalvorrang und Run-Reset; `project_native_modules` prüft Auswahl, Namespace, Version, Kollision, Reader-Fehler und transaktionale Aktivierung; `gameplay_world` prüft zusätzlich die PlaySession-Integration. Player-Gesamtabnahme, Save-Datei- und GUI-Tests folgen in QE-02C/D/QE-10. Keine neue Abhängigkeit; JSON, sichere Datei-Auflösung
und CTest wie bisher.

[Architektur](../adr/008-quest-graph-core.md) · [Roadmap](../roadmap.md#qe)


## QE-04C.1 – Guard-Knoten

`guard` besitzt einen erforderlichen `in`-Eingang sowie drei erforderliche
Ausgänge `true`, `false`, `error`. Sein einziges Zusatzfeld ist ein
vollständiges `condition`-Dokument, siehe [Conditions](conditions.md).
Wie `wait-ticks` und `objective` unterbricht er synchrone Zyklen.
Start, Pause, Restore und Budget-Scheduling folgen dem vorhandenen
QuestRuntime-Vertrag. Ältere Graphen behalten ihre Fingerprints.

### Bedingungsbaum im Quest-Inspector (QE-04C.3.1)

Der Quest-Inspector kann mit **+ Guard** eine bestehende Kante atomar
teilen und alle drei Ausgänge verbinden. **Bedingung öffnen** zeigt
den ausgewählten Guard in einer eigenen Baumansicht. Die vorhandenen
QuestDraft-Batches, Validierungs-, Undo/Redo- und Save-Funktionen bleiben
die einzigen Schreibwege. Siehe [Bedingungen](conditions.md#qe-04c31--visueller-bedingungsbaum)
für Bedienung und Faktadress-Syntax.

Die praktische Schritt-für-Schritt-Bedienung erklärt [Tutorial 47](../tutorials/47-quest-bedingungen.md).


## Action-Knoten (QE-05C.1)

Ein Action-Knoten referenziert eine versionierte Capability aus dem
selektierten Modul-/Engine-Katalog, ohne ausführbaren Code in den Daten.
Beispiel: `{"id":"reward","kind":"action","action":{"id":"engine.legacy.item.give","version":1,"arguments":{"id":"coin","value":2}}}`.
Alle drei Ausgänge sind erforderlich. Der Knoten ist unmittelbar und
zählt daher nicht als Wartepunkt für die Zyklusprüfung. Feld und
Argumente gehen in einen separaten Fingerprint-Abschnitt ein;
Action-freie Altdefinitionen ändern ihren Fingerprint nicht.

Der SDK-Interpreter ruft einen gebundenen Command einmal pro Besuch auf
und folgt dem jeweiligen Ausgang. Ohne Bindings lässt sich die Definition
laden und bearbeiten, aber nicht starten. Bis zur integrierten
Action-/World-Snapshot-Abnahme wird Restore bei Action-Katalogen abgelehnt.
Weiteres: [Action-Vertrag](actions.md#qe-05c1--action-knoten-im-quest-graph).
