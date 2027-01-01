# Tutorial 50: Eine Quest als Graph bauen und testen

Du änderst eine Quest mit der Maus und spielst sie im Editor durch, ohne das Spiel zu starten.
Nimm eine Kopie des Beispiels, dann bleibt das Original heil:

```sh
cp -r examples/ferry_market meine_faehre
fuhgame_editor meine_faehre
```

## 1. Graph öffnen

Rechts **Quests** wählen, `ferry` anklicken, **Quest öffnen**, dann **Graph öffnen**.
Der Graph liegt über der 3D-Ansicht, links erscheint der Testlauf. **Zeigen** holt die ganze Quest ins Bild.

![Die ganze Quest in der Übersicht](../images/tutorial/quest-graph-overview.png)

| Maus | Wirkung |
| --- | --- |
| Rad, Ziehen auf freier Fläche | Zoom, Ansicht schieben |
| Klick auf Knoten oder Linie | wählen |
| Knoten ziehen | an eine andere Stelle legen |
| Farbigen Punkt auf einen Knoten ziehen | Verbindung umhängen |
| Rechtsklick auf Knoten | Haltepunkt für den Testlauf |

## 2. Einen Satz einfügen

1. Klick die Linie hinter `greet` an.
2. Rechts „Jemand spricht“ wählen, **Einfügen**.
3. Im Formular „Text oder Textschlüssel“ anklicken, unten `Nimm den Steg.` eintippen, **Setzen**.
4. **Quest Save**.

![Der neue Knoten mit seinem Formular](../images/tutorial/quest-graph-insert.png)

Der Graph ist dabei nie kaputt: Ein neuer Knoten führt zuerst immer zum alten Ziel.
Passt etwas nicht, lehnt der Editor die Änderung ab und sagt unter „Meldungen“, warum. **Quest Undo** nimmt einen Schritt zurück.

Unter „Auswahl“ stehen die Textschlüssel aus `texts/`. Fehlt einer in einer Sprache, bekommt der Knoten einen orangen Rand.

## 3. Testen

Links **Quest testen**. Der grüne Rahmen zeigt, wo die Quest gerade steht.

![Testlauf: eine Antwort ist gesperrt](../images/tutorial/quest-graph-test.png)

- **Ausführen und weiter** nimmt die markierte Antwort.
- **+1 Tick** und **+1 s** lassen Zeit vergehen, **-1 s** geht zurück.
- „Verlauf“ zeigt die gelesenen Werte und was die Quest im Spiel getan hätte.

Der Testlauf ändert weder Dateien noch Spielstände.

## 4. Alle Wege prüfen

**Alle Wege prüfen** probiert jede Antwort und jedes Ergebnis aus.

![Ergebnis der Wegsuche](../images/tutorial/quest-graph-ways.png)

„Nie erreicht“ nennt Knoten, zu denen kein Weg führt. „Wiederholt sich“ ist kein Fehler: Hier fragt der Fährmann einfach noch einmal.

Technik und Befehle für KI-Helfer: [Quest-Editor](../concepts/quest-editor.md).
