# Tutorial 49: Quests mit Gesprächen, Entscheidungen und Folgen

Du spielst zuerst eine fertige Quest und änderst sie dann. Programmieren musst du nicht.

## 1. Spielen

```sh
fuhgame_player examples/ferry_market
```

Der Fährmann spricht dich an, sobald das Level beginnt.

![Der Fährmann nennt seinen Preis](../images/tutorial/quest-line.png)

- **Enter**, **1** oder ein Klick: weiter.
- Die Antwort „Die Münzen geben“ ist gesperrt, weil du noch keine Münzen hast.

![Drei Antworten, eine davon gesperrt](../images/tutorial/quest-choice.png)

Wähle „In der Truhe nachsehen“ und lauf mit **W A S D** zur Truhe rechts. Danach kannst du bezahlen.
Drei Sekunden später bringt ein Bote einen Brief. Das ist eine zweite Quest, die von der ersten geweckt wird.

Mit **J** öffnest du das Tagebuch, **Esc** oder **J** schließt es.

![Tagebuch mit einem erledigten und einem offenen Ziel](../images/tutorial/quest-journal.png)

Drück **F5** mitten im Gespräch und später **F9**: Es geht an derselben Stelle weiter, und die Münzen gibt es nicht doppelt.

## 2. Einen Text ändern

Die Texte stehen in `examples/ferry_market/texts/de/story.json` und `texts/en/story.json`. Ändere `ferry.thanks` und starte neu.
Mit `--language en` läuft das Spiel auf Englisch.

## 3. Den Preis ändern

Öffne `quests/ferry.quest.json`. Ganz unten steht:

```json
"parameters": [{"id": "price", "type": "integer", "default": 2}]
```

Setz `default` auf 3. Der Satz des Fährmanns, das Ziel im Tagebuch, der Fund in der Truhe und die Bezahlung ändern sich mit,
denn alle holen sich den Wert mit `{"parameter": "price"}`. Nur die Sperre der Antwort vergleicht noch mit 2: Such `"literal": 2`
unter `ask` und setz auch dort 3.

## 4. Eine Folge hinzufügen

Der Knoten `later` schickt den Brief:

```json
{"id": "later", "kind": "schedule", "config": {"name": "letter", "seconds": 3,
  "emit": {"event": {"id": "project.letter", "version": 1}, "payload": {"sender": {"literal": "speaker.ferryman"}}}}}
```

Setz `seconds` auf 10. Der Auftrag gehört dem Spiel, nicht der Quest: Er kommt auch an, wenn die Quest längst vorbei ist oder du
inzwischen in einem anderen Level bist.

## 5. Prüfen

Ein Fehler, zum Beispiel ein vergessener Ausgang, wird beim Start mit dem Namen des Knotens gemeldet. Im Editor prüft
`quest_validate` denselben Graphen, `quest_node_catalog` zeigt alle Knotenarten mit ihren Anschlüssen.

Alles über Knoten, Ereignisse und Grenzen: [Quests im laufenden Spiel](../concepts/quest-ablauf.md).
