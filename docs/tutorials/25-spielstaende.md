# Tutorial 25: Spielstände speichern und laden

Ein längeres Spiel will man unterbrechen. Ein **Spielstand** merkt sich, wo deine Figur steht,
wo die Bälle und Kisten liegen, welche Zonen schon ausgelöst haben, welche Türen offen sind,
wo die Figuren ([Tutorial 26](26-figuren.md)) gerade laufen und alle Werte und Timer
deiner Spielregeln ([Tutorial 24](24-spielregeln.md)).

## Im Player

| Taste | Was passiert |
| --- | --- |
| **F5** | Schnell speichern. Unten erscheint „Gespeichert (F9 lädt)“. |
| **F9** | Den Schnell-Spielstand laden: das Level startet neu und springt genau dorthin. |
| **R** | Neu anfangen (der Spielstand bleibt erhalten) |
| **Esc** | Pausenmenü: **Speichern** und **Laden** machen dasselbe wie F5 und F9 |

Auf dem Startbild lädt **Weiterspielen** den Schnell-Spielstand. Gibt es noch keinen, ist der
Knopf grau.

Probier es mit der Schatzsuche: Sammel zwei Laternen, drück **F5**, sammel die dritte und drück
**F9**. Du hast wieder zwei Laternen, und die Zeit steht da, wo sie beim Speichern stand.

## Im Editor (mit Befehlen)

Im laufenden Spiel kannst du beliebig viele Spielstände unter einem Namen speichern:

```text
game_play
game_save {"slot":"vor-dem-boss"}
game_saves
game_load {"slot":"vor-dem-boss"}
```

Der Name darf nur kleine Buchstaben, Ziffern und `- _ .` enthalten. `game_load` startet das
Spiel neu und lädt dann den Stand.

## Wo liegen die Spielstände?

Nicht im Projektordner, sondern bei deinen eigenen Dateien, ein Ordner pro Projekt:

| System | Ordner |
| --- | --- |
| Linux | `~/.local/share/FuhGame/<Projekt>/` (oder `$XDG_DATA_HOME/FuhGame/...`) |
| macOS | `~/Library/Application Support/FuhGame/<Projekt>/` |
| Windows | `%APPDATA%\FuhGame\<Projekt>\` |

Im Ordner `cache` liegt, was der erste Start berechnet hat. Du darfst ihn jederzeit löschen. Mit `FUHGAME_CACHE_DIR` teilen sich
viele Testläufe einen solchen Ordner.

Mit der Umgebungsvariable `FUHGAME_SAVE_DIR` legst du einen anderen Ordner fest (das machen
z. B. die Tests). Jeder Spielstand ist eine lesbare JSON-Datei `<Name>.json`.

## Gut zu wissen

- Du kannst das Level weiter ändern, **alte Spielstände laden trotzdem**. Was es nicht mehr gibt,
  fällt weg, Neues steht wie am Anfang. Ändere aber keine IDs, sonst gilt das Ding als neu.
- Vor jedem Speichern hebt das Spiel den Stand davor als `<Name>.json.bak` auf. Geht die Datei
  kaputt, lädt es diese Kopie.
- Nicht gespeichert werden: gebrochene Verbindungen, Motoren, die du im laufenden Spiel von
  Hand geändert hast, und Klänge.
- Bei einem Spiel aus mehreren Leveln merkt sich ein Spielstand auch, in welchem Level du bist und
  was du dabeihast (Gegenstände, Leben). Beim Laden geht es in diesem Level weiter
  ([Tutorial 28](28-mehrere-level.md)).
- Speichern verändert nie dein Level oder dein Projekt.

**Weiter:** [Tutorial 26: Wachen, Jäger und Wächter](26-figuren.md) ·
**Zurück:** [Alle Tutorials](../README.md)
