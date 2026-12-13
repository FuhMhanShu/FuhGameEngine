# Tutorial 9: Ein eigenes Projekt

Bisher hast du mit den Beispielen gespielt. Jetzt machst du dein eigenes Spiel.

## Was ist in einem Projekt?

Ein Projekt ist ein Ordner. Darin liegen ein paar Textdateien:

```text
meine-hoehle/
  project.json      ← der Ausweis deines Spiels
  levels/
    start.json      ← dein Level (das baut der Editor für dich)
  prefabs/
    marker.json     ← ein Baustein
```

## 1. Ein neues Projekt anlegen

Starte den Editor ohne Projekt:

```sh
./build/fuhgame_editor
```

Auf der Startseite links:

1. Tipp den **Namen** deines Spiels ein, zum Beispiel „Meine Höhle“.
2. Wähl, womit du anfangen willst:
   - **Leer:** eine flache Fläche. Du stellst alles selbst hin.
   - **Dungeon:** Räume, Gänge, Türen und Möbel sind schon da.
3. Darunter steht, in welchem Ordner dein Spiel gespeichert wird. Aus „Meine Höhle“ wird der
   Ordner `meine-hoehle` (ohne Leerzeichen und Umlaute).
4. Drück **Anlegen und öffnen**. Fertig! Der Editor öffnet dein neues Spiel.

![Ein neues, leeres Projekt](../images/tutorial/neues-projekt.png)

Den gelben Würfel `spawn` siehst du im leeren Projekt: Dort startet die Spielfigur. Verschieb
ihn, wenn die Figur woanders anfangen soll.

## 2. Weiterbauen und spielen

Jetzt baust du wie in [Tutorial 2](02-erstes-level.md) oder [Tutorial 4](04-dungeon-bauen.md).
**Speichern** schreibt alles in deinen Ordner. Beim nächsten Start findest du dein Spiel
rechts auf der Startseite. Spielen ohne Editor:

```sh
./build/fuhgame_player meine-hoehle
```

Für Profis: `./build/fuhgame_editor --new meine-hoehle --name "Meine Höhle" --template dungeon` legt
das Projekt ohne Startseite an. `--projects ORDNER` sagt der Startseite, wo deine Spiele liegen.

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

**Weiter:** [Tutorial 10: Befehle für Profis](10-befehle.md)
