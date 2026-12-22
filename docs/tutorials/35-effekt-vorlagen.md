# 35. Eigene Effekte aus Vorlagen

Öffne im Editor ein gespeichertes Projekt, zum Beispiel `examples/vfx_demo`.
Effekte sind Projektelemente; sie gehören nicht zu einem bestimmten Level
und haben keine Auswirkungen auf Treffer, Schaden oder andere Spielregeln.

1. Öffne rechts **Effekte**, dann **Neue Vorlage**.
2. Wähle **Feuer** (fortlaufend) oder **Funken** (2,5 Sekunden).
3. Gib deinem Effekt einen Namen. Die Kennung wird vorgeschlagen; du kannst
   sie ändern (bis zu 64 Kleinbuchstaben, Zahlen, Bindestrich, Unterstrich
   oder Punkt).
4. Klicke **Anlegen und speichern**. Der Editor öffnet dein neues Rezept,
   das du wie in [Tutorial 34](34-effekt-inspektor.md) bearbeiten kannst.
   Feuer besitzt eine Flammen- und eine Lichtschicht, Funken eine
   Partikel- und eine Lichtschicht. Die Vorlagen teilen keine veränderlichen
   Rezeptdaten miteinander.

Für das Beispiel werden die IDs `feuer-1` und `funken-1` vorgeschlagen.
Wenn du dieselbe Vorlage ein weiteres Mal wählst, entsteht eine neue ID.
Eine registrierte oder auf der Festplatte vorhandene Datei wird nicht
überschrieben. Ordnerverknüpfungen werden für die Erstellung abgelehnt;
das Dateisystem muss Hardlinks zum atomaren Publizieren neuer Dateien
unterstützen. Stoppe vor dem Anlegen die Spielansicht und speichere
vorherige Projekt- und Effektänderungen.

## Rückgängig und speichern

Die Projekt-Historie kann die Registrierung rückgängig machen und wiederholen.
Der Rezeptinhalt bleibt als Datei im Projekt liegen, damit Undo niemals
deine Arbeit löscht. Speichere das Projekt nach Undo/Redo erneut, damit die
Manifest-Zuordnung dauerhaft wird. Bei ungespeicherten Rezeptänderungen
musst du diese zuerst speichern oder bewusst verwerfen, bevor du die
Registrierung rückgängig machst. Das Menü **Effekt zurück** ist weiterhin
die separate Historie für Änderungen innerhalb des Rezepts.
Wenn das Speichern der Registrierung fehlschlägt, bleibt diese im
Projektentwurf erhalten; bei einer externen Manifeständerung wird das
Überschreiben verweigert.

## Für Profis und KI

Die GUI ruft dieselben validierten Session-Befehle wie die Konsole und MCP auf:

```text
effect_create {"id":"mein-feuer","name":"Mein Feuer","template":"fire"}
project_save
effect_open {"asset":"mein-feuer"}
```

Der zweite Vorlagenname lautet `sparks`. Der erste Befehl erzeugt die neue
Datei und registriert sie im undo-fähigen Projektentwurf; der zweite schreibt
die Registrierung ins Manifest. Bestehende Level-Dateien werden bei reiner
Registrierung nicht neu geschrieben. Die API hat absichtlich keine freien
Dateipfade. Der Speicherort für ein neu angelegtes Rezept ist
`effects/<id>.vfx.json`, die ID kann in beliebigen Leveln verwendet werden.

## Im Player ausprobieren

```sh
fuhgame_player examples/vfx_demo --effect feuer-1 -1.6 0.55 -5 --effect funken-1 1.6 0.55 -5
```

Die automatisierte GUI-Abnahme erzeugt die beiden Vorlagen auf einer
Projektkopie, prüft Manifest und unveränderte Level-/Rezeptdateien und
vergleicht echte Player-Framebuffer mit dem unveränderten Projekt. Die Originalbilder stammen aus der erfolgreichen automatisierten Abnahme.
Die freie Schichtstruktur findest du in [Tutorial 36](36-effekt-schichten.md). Die ungespeicherte Live-Vorschau folgt.

## So sieht es aus

**Vorlage auswählen und benennen:**

![Feuervorlage im Editor anlegen](../images/tutorial/vfx-template-editor.png)

**Gespeicherte Funkenvorlage im Effekt-Inspektor:**

![Erstellte Feuer- und Funkenrezepte im Projekt](../images/tutorial/vfx-template-created.png)

**Feuer und Funken im Player:**

![Beide Vorlagen auf den Podesten im Player](../images/tutorial/vfx-template-player.png)
