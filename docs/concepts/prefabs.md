# Komponentenschemata und Prefabs v1 (M3.2)

Editor und Player teilen die Headless-API aus
`<fuhgame/project/component_schema.hpp>` und `<fuhgame/project/prefab.hpp>`.
Ein Prefab beschreibt eine wiederverwendbare Entity-Hierarchie. Es enthält
keine ausführbaren Anweisungen und ist unabhängig von Seed-Welten.

## Komponentenschema

Native Module registrieren eine stabile Komponenten-ID, eine positive
Schemaversion und die Felddefinitionen in `ComponentSchemas`. Jede ID ist
nur einmal registrierbar. Der spätere Inspector kann diese Metadaten abfragen.

| Typ | Validierung |
| --- | --- |
| Boolean | JSON-Wahrheitswert |
| Integer | Exakte Ganzzahl im sicheren 53-Bit-Bereich |
| Number | Endliche JSON-Zahl |
| String | UTF-8, leer oder gültiger Text bis 4096 Byte |
| Vec3 | Genau drei endliche Zahlen |
| AssetId | Stabile ID aus dem Projektmanifest, kein Dateipfad |

Numerische Felder und jede Vec3-Koordinate unterstützen optionale inklusive
Grenzen. Ohne Standardwert ist ein Feld verpflichtend; unbekannte Felder,
falsche Typen und inkompatible Schemaversionen werden abgewiesen. Asset-IDs
werden beim Auflösen gegen das Manifest geprüft; die Dateien selbst werden
hierbei nicht geöffnet. Die Metadaten können auch ohne native Factory
registriert werden; eine solche Komponente ist nicht instanziierbar.

## Prefab-Dokument

```json
{
  "formatVersion": 1,
  "id": "door",
  "entities": [
    {"id": "frame", "parent": null, "components": [
      {"type": "door.state", "version": 1, "fields": {"mesh": "door-mesh"}}
    ]},
    {"id": "handle", "parent": "frame", "components": [
      {"type": "handle.action", "version": 1, "fields": {}}
    ]}
  ]
}
```

Jede Entity hat eine eindeutige lokale ID. Genau eine Wurzel besitzt keinen
Elternknoten. Eltern müssen im selben Dokument existieren; Zyklen,
doppelte Entity-IDs und doppelte Komponententypen sind ungültig.
Die Reihenfolge der Entities muss nicht topologisch sein.

`encodePrefab` und `decodePrefab` prüfen das Format und erhalten die
tatsächlich angegebenen Werte. Erst `resolvePrefab` ergänzt Standards.
Unbekannte Felder, doppelte JSON-Schlüssel und unbekannte Formatversionen
werden abgelehnt. Formatversion und Komponentenversion sind getrennt.

## Varianten

```json
{
  "formatVersion": 1,
  "id": "secure-door",
  "basePrefabId": "door",
  "overrides": [
    {"entityId": "frame", "componentType": "door.state", "fieldId": "locked", "value": true},
    {"entityId": "frame", "componentType": "door.state", "fieldId": "speed", "value": 3.5}
  ]
}
```

Eine Variante referenziert genau ein Basis-Prefab. Overrides dürfen nur
bestehende Schemafelder gezielt verändern. Hierarchie, Komponententypen
und Versionen bleiben unveränderlich. Doppelte Override-Ziele und ungültige
Werte werden abgewiesen. Die Basisdaten bleiben unverändert.

## Native ECS-Instanzen

`instantiatePrefab` validiert zunächst die gesamte Instanz, erzeugt neue
Registry-Entities und übergibt normalisierte Daten an explizit registrierte
native Factory-Funktionen. Diese dürfen nur die vorgesehene Komponente an der
übergebenen Entity anlegen. Bei Fehler oder Ausnahme werden neu erzeugte
Entities zurückgerollt, vorhandene Entities und die Ausgabekarte bleiben
unverändert, sofern die Adapter ihren Vertrag einhalten.

Die zurückgegebene `PrefabInstance` ordnet lokale IDs generationengesicherten
ECS-Handles zu. Es entsteht kein zweiter Szenengraph. Die Hierarchie bleibt
Dokumentinformation bis zum Level-Materializer mit vorhandenen
`SceneBindings`. Jede Instanz erhält eigene Entities und Komponenten.

V1 ist bewusst datenorientiert und headless: keine dynamische Codeausführung,
keine verschachtelten Prefabs/Variantenketten, keine Migrationen und noch keine
AssetDatabase-/Szenenbindung. Die API arbeitet auf JSON-Strings. Datei-I/O,
sichere Projektpfade sowie Level- und Editor-Integration folgen als eigene
Schritte; das [Projektmanifest](project-manifest.md) beschreibt bereits
die Projektwurzel und deren Referenzen.

## Entwicklungsnachweis M3.2

![Ausgeführte Prefab-Demo mit Basis, Variante und ECS](../images/m3-prefab.png)

[Originalausgabe](../images/m3-prefab.txt). Die tatsächliche Demo registriert
Tür- und Griffkomponenten, prüft den JSON-Roundtrip, erzeugt zwei unabhängige
Instanzen (vier ECS-Entities) und lehnt einen unzulässigen Override ab.
Der Unit-Test `project_prefab` prüft zusätzlich Hierarchie, Datentypen,
Referenzen, Varianten und Rollback. Der installierte Paket-Consumer nutzt
die öffentliche Prefab-API.

## Reproduktion der Entwicklungsnachweise

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target fuhgame_project_manifest_demo fuhgame_prefab_demo
python tools/capture_headless_docs.py build/fuhgame_project_manifest_demo build/fuhgame_prefab_demo
```

Auf Windows mit Multi-Config-Generator liegen die ausführbaren Dateien in
`build/Release/` (mit Endung `.exe`). Das Aufnahmeskript benötigt Pillow
und DejaVu Sans Mono (oder `--font` mit einem alternativen Fontpfad).
Es führt beide Programme tatsächlich aus und speichert deren unveränderte
Textausgabe und eine lesbare PNG-Darstellung in `docs/images/`.
Ein fehlgeschlagener Programmstart wird nicht als erfolgreicher Nachweis
gespeichert. Dies sind Headless-Ausgabebilder, keine Screenshots einer
grafischen Editor-Oberfläche.
