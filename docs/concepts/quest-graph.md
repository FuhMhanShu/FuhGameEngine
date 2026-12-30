# Questgraph-Dokument v1 und Runtime (QE-02A/B)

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

Die Descriptor-API liefert sieben eingebaute Knotentypen und Feldmetadaten:

| Kind | Eingänge | Ausgänge |
| --- | --- | --- |
| start | — | next (Control) |
| complete | in (Control) | — |
| fail | in (Control) | — |
| cancel | in (Control) | — |
| branch | in (Control) | true / false (Control) |
| wait-ticks | in (Control) | next (Control) |
| objective | in (Control) | success / failure (Control) |

Genau ein Start, Pflichtanschlüsse, nur eine Kante je Ausgang; jede Kante
muss gültige Knoten und typkompatible Pins verbinden. Alle Knoten sind
vom Start erreichbar; mindestens ein Ende muss existieren. Nicht
suspendierende Zyklen werden durch topologische Prüfung nach Entfernen
von Wait-/Objective-Knoten abgelehnt. Zyklen mit Wartepunkt sind erlaubt;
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

### Core-Snapshot v1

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
  Noch kein Dialog, kein automatisch aus ECS/Legacy-Regeln erzeugtes Signal.
- Bis QE-10 werden Speichern und Laden in Quest-Projekten ausdrücklich
  abgelehnt, auch bei leerer Instanzliste. Ein Core-Snapshot ist noch
  kein vollständiger Spielstand. Bestehende Legacy-Saves ohne Quests
  bleiben unverändert.

Der Integrationstest verwendet eine zusätzliche, nur in der privaten
Testkopie von Castle Quest registrierte Objective-Quest und durchläuft
den Levelwechsel. Native Descriptor-/Registry-Anbindung und Legacy-
Event-Adapter folgen in QE-02C.2; Browser- und Referenzspiel-Abnahmen
bleiben offen.

## Nachweis

`ctest --test-dir build -C Release -R 'project_quest_graph|gameplay_quest_runtime|gameplay_quest_host|project_manifest|gameplay_world' --output-on-failure`

`project_quest_graph` deckt Roundtrip, Versionen, doppelte IDs/Member,
fehlende Verbindungen/Ports, Typ-/Limitfehler, Referenzen, getrennte
Instanzen sowie transaktionale Fehler im Manifest-Katalog ab.
`gameplay_world` ergänzt die Whole-Project-Integration und Regression
für Projekte ohne Quests. `gameplay_quest_runtime` prüft Verzweigung,
Wait, Zielsignal, Abbruch, veraltete Eingaben, Mehrinstanz, Schrittbudget/
Fairness, Trace-Replay und Snapshot-Roundtrip mit Definitionsprüfung und
64-Bit-Zählern. `installed_quest_runtime` ist der unabhängige SDK-Consumer.
`gameplay_quest_host` prüft Host-Parität, übersprungene Ticks, Signalvalidierung und Run-Reset; `gameplay_world` prüft zusätzlich die PlaySession-Integration. Player-Gesamtabnahme, Save-Datei- und GUI-Tests folgen in QE-02C/D/QE-10. Keine neue Abhängigkeit; JSON, sichere Datei-Auflösung
und CTest wie bisher.

[Architektur](../adr/008-quest-graph-core.md) · [Roadmap](../roadmap.md#qe)
