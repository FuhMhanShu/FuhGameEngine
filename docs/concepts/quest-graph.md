# Questgraph-Dokument v1 (QE-02A)

**Status:** Datenmodell, Initialisierung und Projektprüfung. Noch kein
Quest-Interpreter: das Laden eines Dokuments und das Anlegen einer Instanz
lösen keine Aktion, keinen Dialog und keinen Questabschluss aus.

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

Die Descriptor-API liefert in QE-02A drei eingebaute Knotentypen:

| Kind | Eingänge | Ausgänge |
| --- | --- | --- |
| start | — | next (Control) |
| complete | in (Control) | — |
| fail | in (Control) | — |

Genau ein Start, Pflichtanschlüsse, nur eine Kante je Ausgang; jede Kante
muss gültige Knoten und typkompatible Pins verbinden. Alle Knoten sind
vom Start erreichbar. Mit der derzeitigen Descriptor-Menge ist nur
Start → Complete oder Start → Fail ausführbar modellierbar; weitere
Knoten, Verzweigungen und Schleifen werden in QE-02B/C ergänzt.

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
die sessionweite Vergabe, Revision/Fingerprint-Bindung und Snapshot-
Serialisierung folgen im Core. Werte werden kopiert, nicht mit
Definition oder anderen Instanzen geteilt. Typfehler und fehlende/
unbekannte Parameter werden abgewiesen. Keine Tick-/ECS-Mutation.

## Nachweis

`ctest --test-dir build -C Release -R 'project_quest_graph|project_manifest|gameplay_world' --output-on-failure`

`project_quest_graph` deckt Roundtrip, Versionen, doppelte IDs/Member,
fehlende Verbindungen/Ports, Typ-/Limitfehler, Referenzen, getrennte
Instanzen sowie transaktionale Fehler im Manifest-Katalog ab.
`gameplay_world` ergänzt die Whole-Project-Integration und Regression
für Projects ohne Quests. Laufzeit-, Save- und GUI-Tests folgen in
QE-02B–D/QE-10. Keine neue Abhängigkeit; JSON, sichere Datei-Auflösung
und CTest wie bisher.

[Architektur](../adr/008-quest-graph-core.md) · [Roadmap](../roadmap.md#qe)
