# Tutorial 57: Alle Quests im Überblick, Vorlagen und Regeln

Welche Quest löst welche aus? Und wie fängst du schnell eine neue an?

```sh
cp -r examples/ferry_market meine_faehre
fuhgame_editor meine_faehre
```

Rechts **Quests**, dann **Regeln und Übersicht**.

![Alle Quests des Spiels](../images/tutorial/quest-overview.png)

## Das Bild lesen

- Ein Pfeil heißt: Die linke Quest löst die rechte aus oder verändert etwas, das sie liest.
- Oranger Rand heißt: Nichts startet diese Quest. Das ist in Ordnung, wenn dein Spielmodul sie startet.
- Klick auf eine Quest zeigt rechts nur ihre Zusammenhänge. **Quest zeigen** öffnet sie als Graph.

Die Listen sind schmal. Was du anklickst, steht ganz unter dem Bild.

## Eine neue Quest aus einer Vorlage

1. Namen eintippen, zum Beispiel `gefallen`.
2. Vorlage wählen, **Aus Vorlage anlegen**.

| Vorlage | Was sie tut |
| --- | --- |
| Gespräch mit Entscheidung | Jemand fragt, du sagst ja oder nein |
| Etwas bringen | Ein Gegenstand wird verlangt und abgegeben |
| Einen Ort aufsuchen | Eine Zone betreten, bevor die Zeit um ist |
| Folge nach einer Weile | Auf deine Antwort folgt später noch etwas |
| Fortsetzung | Startet, sobald eine andere Quest geschafft ist |
| Kopie von … | Eine deiner Quests, ohne ihre automatischen Starts |

Die Quest öffnet sich gleich als Graph. Ändere die Sätze, fertig.

## Eine Regel: Wenn … dann …

Wähle ein Ereignis und was dann passieren soll, dazu „Nur einmal“, und klick **Regel anlegen**.
Danach trägst du im Graphen ein, für welche Zone oder welchen Gegenstand sie gilt („Nur wenn“).
Vorhandene Regeln stehen oben unter „Startet von selbst“. **Regel bearbeiten** springt an die richtige Stelle.

Neu anlegen geht nur, wenn alles gespeichert ist.

Technik: [Quest-Editor](../concepts/quest-editor.md#übersicht-vorlagen-regeln).
