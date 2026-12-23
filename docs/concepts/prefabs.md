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
ECS-Handles zu. Es entsteht kein zweiter Szenengraph. Bei der reinen ECS-Instanziierung bleibt die Hierarchie Dokumentinformation.
`instantiateScenePrefab` erzeugt dagegen die vorhandenen Grafik-Szenenknoten
und verknüpft sie über `SceneBindings`. Jede Instanz erhält ihre eigenen
Entities und Komponenten.

V1 ist bewusst datenorientiert und headless: keine dynamische Codeausführung,
keine verschachtelten Prefabs/Variantenketten, keine Migrationen und noch keine vollständige GPU-/Materialintegration.
Die API arbeitet auf JSON-Strings. Datei-I/O,
sichere Projektpfade und die Level-Integration sind in [Level v1](levels.md)
beschrieben; die Editor-Integration folgt. Für den Projektkontext gilt: das [Projektmanifest](project-manifest.md) beschreibt bereits
die Projektwurzel und deren Referenzen.

## Szenen- und Asset-Anbindung

`<fuhgame/project/scene_prefab.hpp>` erweitert die Materialisierung, ohne
die vorhandene ECS-only-API zu verändern:

1. `resolvePrefab` validiert Basis, Variante und die normalisierten Felder.
2. Jedes benutzte AssetId-Feld wird über den Manifestpfad in der bereits
   geöffneten, gescannten und importierten FuhGlGraphics-AssetDatabase
   aufgelöst. Die stabile 128-Bit-Datenbank-ID, der Importstatus, die
   Projektpfade einschließlich bekannter Abhängigkeiten sowie das
   tatsächliche Vorhandensein der abgeleiteten Bytes werden geprüft.
   Nicht verwendete Asset-Referenzen blockieren die Instanz nicht.
3. Der vorhandene `scene::Node`-Teilbaum wird zunächst isoliert aufgebaut.
   Registrierte `SceneComponentFactories` erhalten die normalisierten
   Komponentenwerte und die importierten Bytes. Reine Gameplay-Komponenten
   benötigen keinen Szenenadapter.
4. Die native ECS-Instanz wird mit der bestehenden Prefab-API erzeugt.
   Der Teilbaum wird einmal unter dem gewünschten Elternknoten eingehängt,
   anschließend erhält jede Entity genau einen `SceneBinding`.
5. Bei Fehlern werden neu erzeugte Entities, Bindungen und der neue Teilbaum
   entfernt; vorhandene Objekte und die Ausgabekarte bleiben unverändert.

`registerSceneTransform` registriert die Komponente `scene.transform` v1:

| Feld | Standard | Inklusiver Bereich je Koordinate |
| --- | --- | --- |
| translation | [0, 0, 0] | -1000000 … 1000000 |
| rotation-degrees | [0, 0, 0] | -360 … 360 |
| scale | [1, 1, 1] | 0.0001 … 10000 |

Die Euler-Winkel sind lokale X-, Y-, Z-Rotationen in Grad, angewendet
in dieser Reihenfolge (`qZ * qY * qX`). Der Szenenknoten hält die
einzige Laufzeit-TRS-Repräsentation. Der ECS-Adapter dieser rein visuellen
Komponente speichert bewusst keine zweite Transform-Komponente.

`SceneBindings::synchronize()` bleibt für den gemeinsamen Lebenszyklus
zuständig: das Löschen der Wurzel-Entity entfernt ihren Szenenteilbaum
und die gebundenen Nachfahren. Adapter sind absichtlich vertrauenswürdige
native C++-Funktionen. Sie dürfen nur ihren zugewiesenen neuen Knoten bzw.
ihre zugewiesene neue Entity konfigurieren. Die Operation läuft auf dem
Szenen-Thread zwischen ECS-Abfragen.

**Grenzen:** Der Aufrufer garantiert, dass die AssetDatabase für genau
das übergebene Projekt geöffnet und frisch gescannt/importiert wurde.
Das SDK bietet keine Root-Abfrage. Die Materialisierung startet selbst
keine Imports und vertraut dem vorbereiteten Cache; sie ist keine Sandbox
gegen feindliche oder konkurrierende Dateisystemänderungen. Der
Asset-Lookup lebt nur für diese Operation, nicht als zweite AssetDatabase.
GPU-Uploads und tatsächliche Mesh-/Material-Darstellung werden über
Fachadapter integriert; die CPU-Demo lädt real importierte Shaderbytes,
kompiliert oder rendert sie jedoch nicht.

### Epochen-Objekte (`prop.period`)

`registerPeriodProp` aus `<fuhgame/project/period_prop.hpp>` registriert die Gameplay-Komponente
`prop.period` v1: `era` (`medieval`, `antique`, `modern`), `kind` (Generator-Schlüssel, z. B. `chest`),
`seed` (0–2³²−1, Standard 1), `variation` und `wear` (0–1). Die ECS-Instanz ist `project::PeriodProp`;
ungültige Epochen oder Arten scheitern bei der Instanziierung. Das Prefab speichert keine Geometrie:
`bakeLevelPeriodProps` erzeugt sie aus den FuhGlGraphics-Generatoren. Editor (`prop_create`), Play-Sitzung
und Player registrieren die Komponente. Siehe [Editor](editor.md#epochen-objekte).

### Meshes (`mesh.model`)

`mesh.model` v1 hat ein Feld `mesh`: die ID eines [Meshes des Projekts](meshes.md). `registerGameComponents`
registriert sie, `bakeLevelMeshes` erzeugt das Mesh mit allen Änderungen. Kollision ist der umschließende Kasten.

### Spiel-Bausteine (`physics.body`, `trigger.zone`)

`registerGameComponents` aus `<fuhgame/project/game_components.hpp>` registriert zwei
Gameplay-Komponenten ohne Szenenadapter. `physics.body` v1: `shape` (`box`, `ball`, `capsule`, `cylinder`), `size`
(volle Ausdehnung in Metern, 0,1–100; Ball: Durchmesser = `size[0]`; Kapsel/Zylinder: X=Z Durchmesser, Y Gesamthöhe; Kapsel Y>=X), `mass` (0,05–1000 kg), `bounce`
und `friction` (0–1), optional `ccd` (Boolean, Standard `true`; aktiviert den nativen
translatorischen Kollisionsschutz) und optional `stationary` (Boolean, Standard `false`).
Mit `stationary:true` ist ausschließlich `shape:"box"` erlaubt: eine feste, achsenparallele
Kollisionsbox, die nicht fällt oder geschoben wird, auch ohne Bullet. Masse, Sprungkraft,
Reibung und CCD beeinflussen die statische Box nicht; die normale statische Weltmaterialbehandlung gilt.
Alte Prefabs ohne diese Felder bleiben gültig; ältere Reader kennen die neue Option nicht. `trigger.zone` v1: `size`, `once` (Standard `true`), `message` (höchstens
200 Byte) und `who` (`player`, `things`, `any`). Der Knotenursprung ist jeweils die Mitte der
Unterseite; die Knotenskalierung skaliert die Form. `collectGameObjects` liefert beide mit
Weltposition. Seit P4.2 können Form, Größe und Versatz je Instanz unabhängig vom Prefab geändert werden ([Level-Referenz](levels.md#kollisionsgeometrie-je-instanz-optionales-feld-seit-p42)); ältere Reader unterstützen die neuen Formen nicht. Siehe [Editor](editor.md#spiel-bausteine).

### Entwicklungsnachweis Szenenanbindung

![Ausgeführte Szene-Prefab-Demo mit AssetDatabase und SceneBindings](../images/m3-scene-prefab.png)

[Originalausgabe](../images/m3-scene-prefab.txt). Der Shader-Importer
löst tatsächlich einen Include auf. Ein fehlender Import blockiert zunächst
die Instanz, danach entstehen zwei hierarchisch gebundene Entities mit
Varianten-Translation. Das Löschen der Wurzel entfernt beide. Der Unit-Test
`project_scene_prefab` prüft zusätzlich unabhängige Instanzen, Werte,
Rotationskonvention, fehlerhafte Imports, fehlende Cache-/Quelldateien,
Fehler in Szenen-/ECS-Adaptern und den späten Bindungs-Rollback.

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
cmake --build build --config Release --target fuhgame_project_manifest_demo fuhgame_prefab_demo fuhgame_scene_prefab_demo
python tools/capture_headless_docs.py build/fuhgame_project_manifest_demo build/fuhgame_prefab_demo build/fuhgame_scene_prefab_demo
```

Auf Windows mit Multi-Config-Generator liegen die ausführbaren Dateien in
`build/Release/` (mit Endung `.exe`). Das Aufnahmeskript benötigt Pillow
und DejaVu Sans Mono (oder `--font` mit einem alternativen Fontpfad).
Es führt die angegebenen Programme tatsächlich aus und speichert deren unveränderte
Textausgabe und eine lesbare PNG-Darstellung in `docs/images/`.
Ein fehlgeschlagener Programmstart wird nicht als erfolgreicher Nachweis
gespeichert. Dies sind Headless-Ausgabebilder, keine Screenshots einer
grafischen Editor-Oberfläche.
