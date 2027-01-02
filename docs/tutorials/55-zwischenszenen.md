# Tutorial 55: Eine Zwischenszene

Du zeigst eine kleine Szene mit Kamerafahrt, Titel und Untertiteln. Programmieren musst du nicht.

![Der Titel über dem Tor](../images/tutorial/cinematic-title.png)

## 1. Ansehen

```sh
fuhgame_player examples/cutscene_demo
```

Die Eröffnung startet von selbst. An der Truhe zeigt **E** eine zweite Szene.

Danach erzählt der Schmied. Am Ende entscheidest du: bleiben oder weiterziehen. Wer weiterzieht, landet am nächsten Morgen in einem anderen Level.

**Überspringen:** Leertaste, Enter oder Klick. Der erste Druck zeigt den Hinweis, der zweite überspringt. **Esc** öffnet das Menü, **F5** speichert mitten in der Szene.

![Der Schmied fragt](../images/tutorial/cinematic-choice.png)

## 2. Ändern

1. `cp -r examples/cutscene_demo meine_szene`
2. Öffne `meine_szene/scenes/opening.cinematic.json` in einem Texteditor.
3. Ändere etwas und starte `fuhgame_player meine_szene`.

Alle Zeiten sind Millisekunden: `1500` heißt anderthalb Sekunden.

| Du willst | Dann |
| --- | --- |
| Die Kamera woanders | in `shots` bei `eye` (Standort) oder `look` (Blickziel) den `offset` ändern: rechts, hoch, vor |
| Näher heran ohne Laufen | kleineres `fov`, zum Beispiel `30` |
| Weich statt hart umschneiden | `blend` auf `800` |
| Die Heldin ansehen | `"look": {"hero": true, "offset": [0, 1.2, 0]}` |
| Andere Worte | `captions`, die Texte stehen in `texts/de.json` |
| Den Schmied anders laufen lassen | in `actors` bei `keys` den `offset` oder die Zeit `at` ändern |
| Funken an anderer Stelle | in `effects` den `point` ändern |
| Im Bogen um das Feuer fahren | in der Einstellung `"path": "curve"`, bei jedem Schlüssel `"ease": "linear"` |
| Den Hintergrund unscharf | `"blur": 0.8` an einem Schlüssel, nur in der Grafik „hoch“ |
| Es wird Abend | `sky`: zwei Schlüssel, `light` von `0.9` nach `0.2` |
| Ein Logo zeigen | das Bild als Asset eintragen, dann in `pictures` mit `from` und `to` |
| Den Spieler fragen | `choices` mit zwei Antworten, jede mit einem `event` |
| Danach ein anderes Level | `"level": "evening", "at": "gate"` |
| Schwarz ein- und ausblenden | `fades`: `from` 1 und `to` 0 blendet ein |

![Ein Untertitel mit Sprecher](../images/tutorial/cinematic-caption.png)

![Der Schmied geht zum Feuer](../images/tutorial/cinematic-actor.png)

## 3. Starten lassen

Eine [Regel](../concepts/game-logic.md) im Level genügt:

```json
{"id": "opening", "when": {"event": "start"}, "then": [{"do": "cinematic", "target": "opening"}]}
```

Ist die Szene vorbei, geht es mit einer zweiten Regel weiter:

```json
{"id": "after", "when": {"event": "cinematic_end", "source": "opening"}, "then": [{"do": "message", "text": "Los geht's"}]}
```

## 4. Im Editor prüfen

In der Konsole des Editors:

```text
cinematic_list {}
cinematic_at {"asset":"opening","milliseconds":6000}
```

`cinematic_at` sagt, was in diesem Moment zu sehen ist und ob eine Platzierung fehlt. Eine Zeitleiste zum Ziehen gibt es noch nicht.
Beim Test im Editor ist die Szene nicht zu sehen, nur im Player.

Weiter: [alle Felder und die Schnittstelle für Spiele](../concepts/cinematics.md#stand).
