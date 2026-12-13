# Tutorial 4: Einen Dungeon bauen

Ein **Dungeon** ist ein Labyrinth aus Räumen und Gängen, wie in einem Abenteuerspiel. Du musst
ihn nicht Stein für Stein bauen: Der Editor baut ihn für dich. Du sagst nur, wie er sein soll.

Starte den Editor mit dem Dungeon-Beispiel:

```sh
./build/fuhgame_editor examples/dungeon_demo
```

## So geht's

1. Klick rechts auf den Reiter **Welt**.
2. Stell oben ein, wie der Dungeon werden soll (siehe Tabelle).
3. Drück **Erzeugen**. Gibt es schon einen Dungeon, heißt der Knopf **Übernehmen**.
4. Gefällt er dir nicht? Drück **Würfeln**. Dann kommt ein ganz neuer Dungeon.

![Der Reiter Welt mit einem fertigen Dungeon](../images/tutorial/dungeon-bauen.png)

## Was bedeuten die Einstellungen?

| Einstellung | Was sie macht |
| --- | --- |
| **Epoche** | Aus welcher Zeit alles aussieht: **Mittelalter** (Burg, Fackeln), **Antike** (Tempel, Säulen) oder **Moderne** (Keller, Lampen) |
| **Zufallszahl** | Jede Zahl ergibt einen anderen Dungeon. Die gleiche Zahl ergibt immer genau den gleichen Dungeon. **Würfeln** zählt sie eins hoch. |
| **Felder B / T** | Wie breit (B) und wie tief (T) das Spielfeld ist. Der Dungeon ist wie auf ein Schachbrett gelegt. 2 bis 24 Felder. |
| **Räume** | Wie viele Räume es gibt (2 bis 64). Es passen höchstens B × T Räume hinein. |
| **Rundwege** | Extra-Wege, damit man im Kreis laufen kann. 0 = keine. |
| **Feldgröße (m)** | Wie groß ein Feld in Metern ist (6 bis 20). Größer = größere Räume. |
| **Große Räume** | Wie oft ein Raum doppelt oder vierfach so groß wird |
| **Türen** | Wie viele Durchgänge eine Tür bekommen. Schatzkammern und der Ausgang haben immer eine Tür. |
| **Möbel** | Tische, Kisten, Fässer und Lampen in die Räume stellen |
| **Verzierungen** | Schöne Fliesen, Mauersteine und Leisten |

Darunter steht, wie viele Räume und Möbel dein Dungeon hat.

## Noch mehr Knöpfe

- **Entfernen** löscht den ganzen Dungeon. Deine eigenen Objekte bleiben stehen.
- Jeder Klick auf **Erzeugen**, **Übernehmen** oder **Würfeln** lässt sich mit **Rückgängig** zurücknehmen.
- Ist gerade ein echter Ort geladen ([Tutorial 8](08-echte-orte.md)), heißt der Knopf
  **Geo-Welt ersetzen**. So überschreibst du den Ort nicht aus Versehen.

## Ausprobieren

Drück **Spielen** ([Tutorial 3](03-spielen.md)). Du startest im Eingangsraum. Mit **E** öffnest
du Türen. Findest du den Ausgang?

**Tipp:** Schreib dir die Zufallszahl von einem Dungeon auf, der dir gefällt. Mit der gleichen
Zahl und den gleichen Einstellungen bekommst du ihn immer wieder.

**Weiter:** [Tutorial 5: Räume gestalten](05-raeume-gestalten.md)
