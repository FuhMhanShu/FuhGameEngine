# Tutorial 8: Ein eigenes Projekt

Bisher hast du mit den Beispielen gespielt. Jetzt machst du dein eigenes Spiel.

## Was ist in einem Projekt?

Ein Projekt ist ein Ordner. Darin liegen ein paar Textdateien:

```text
MeinSpiel/
  project.json      ← der Ausweis deines Spiels
  levels/
    start.json      ← dein Level (das baut der Editor für dich)
  prefabs/
    marker.json     ← ein Baustein
```

## 1. Ein Beispiel kopieren

Am einfachsten kopierst du ein Beispiel und gibst ihm einen neuen Namen:

```sh
cp -r examples/editor_demo MeinSpiel
```

## 2. Den Ausweis anpassen

Öffne `MeinSpiel/project.json` mit einem Texteditor. Ändere zwei Zeilen:

```json
"projectId": "mein-spiel",
"name": "Mein Spiel",
```

- `projectId`: nur kleine Buchstaben, Zahlen und Minus, keine Leerzeichen.
- `name`: so heißt dein Spiel. Das steht oben im Editor.

## 3. Loslegen

```sh
./build/fuhgame_editor MeinSpiel
```

Jetzt baust du wie in [Tutorial 2](02-erstes-level.md) oder [Tutorial 4](04-dungeon-bauen.md).
**Speichern** schreibt alles in deinen Ordner. Spielen ohne Editor:

```sh
./build/fuhgame_player MeinSpiel
```

## Für Neugierige: einen eigenen Baustein anlegen

Ein Baustein ist eine Datei in `prefabs/`. Er besteht aus Teilen (`entities`). Jedes Teil hat
einen Namen (`id`), ein Eltern-Teil (`parent`) und eine Position. So sieht der Turm aus:

```json
{
  "formatVersion": 1,
  "id": "tower",
  "entities": [
    {"id": "base", "parent": null, "components": [{"type":"scene.transform","version":1,"fields":{}}]},
    {"id": "top", "parent": "base", "components": [{"type":"scene.transform","version":1,
      "fields":{"translation":[0,1.3,0],"scale":[0.6,0.6,0.6]}}]}
  ]
}
```

`top` sitzt 1,3 m über `base` und ist kleiner. Damit der Editor einen neuen Baustein kennt,
trägst du ihn in `project.json` unter `assets` ein:

```json
"assets": [
  {"id": "marker", "path": "prefabs/marker.json"},
  {"id": "tower", "path": "prefabs/tower.json"}
]
```

Danach den Editor neu starten. Der Baustein steht links unter **Bausteine**. Steht dort
„(Datei fehlt!)“, stimmt der Pfad nicht.

Mehr Details: [Projektdatei](../concepts/project-manifest.md), [Bausteine](../concepts/prefabs.md),
[Level](../concepts/levels.md).

**Weiter:** [Tutorial 9: Befehle für Profis](09-befehle.md)
