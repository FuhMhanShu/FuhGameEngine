# Tutorial 5: Räume gestalten

Dein Dungeon steht ([Tutorial 4](04-dungeon-bauen.md)). Jetzt machst du ihn zu deinem eigenen:
Du gibst Räumen Namen, änderst ihre Art und legst fest, was darin erscheint.

## Einen Raum auswählen

Es gibt zwei Wege:

- Klick in der **3D-Ansicht** auf den Boden eines Raums, oder
- klick rechts im Reiter **Räume** auf einen Eintrag in der Liste.

Der ausgewählte Raum leuchtet in der 3D-Ansicht gelb.

![Der Reiter Räume](../images/tutorial/raeume.png)

In der Liste steht zum Beispiel `3 Halle 2x2`:

- `3` ist die Nummer des Raums,
- `Halle` ist die Art des Raums,
- `2x2` heißt: Der Raum ist 2 Felder breit und 2 Felder tief.

`[Start]` ist der Eingang, `[Ziel]` der Ausgang.

## Einen Raum ändern

Unter der Liste gibt es drei Dinge:

| Feld | Was es macht |
| --- | --- |
| **Name** | Gib dem Raum einen Namen, z. B. `boss` (kleine Buchstaben, Zahlen, Minus). In der Liste steht er dann als `<boss>`. Leer lassen entfernt den Namen. |
| **Art** (Auswahl) | Mach aus dem Raum eine Halle, Kammer, Lager, Schatzkammer oder Werkstatt. Die Möbel passen sich an. „wie erzeugt“ heißt: so lassen, wie der Editor ihn gebaut hat. |
| **Leer** | Räumt alle Möbel aus dem Raum. Türen bleiben. In der Liste steht dann `(leer)`. |

Danach drückst du **Raum ändern**.

Eingang und Ausgang behalten ihre Art immer. Hast du die Art geändert, zeigt die Liste, was der
Raum vorher war, z. B. `(war Kammer)`.

**Achtung:** Baust du später mit anderen Einstellungen einen neuen Dungeon, gehen deine
Raum-Änderungen verloren. Der Editor sagt dir dann, wie viele es waren. Mit **Rückgängig**
holst du sie zurück.

## Was erscheint in den Räumen?

Hier legst du fest, welche **Bausteine** in welchen Räumen auftauchen, zum Beispiel ein Gegner
im Boss-Raum oder eine Truhe in jeder Schatzkammer. So eine Anweisung heißt **Spawn-Regel** (oder kurz Regel; nicht zu verwechseln mit den Spielregeln aus [Tutorial 24](24-spielregeln.md)).

So legst du eine Regel an:

1. Klick in der Liste auf **(neue Regel)**.
2. Wähl links aus, **wo**: „alle Räume“, einen Raum-Namen (z. B. `boss`) oder eine Raum-Art.
3. Wähl rechts aus, **was**: den Baustein.
4. Tipp bei **Stück** ein, wie viele pro Raum (1 bis 4).
5. Drück **Hinzufügen**.

Die Regel steht dann in der Liste, z. B. `1x marker in allen Räumen`. In der 3D-Ansicht zeigt
ein lila Pfosten jede Stelle, an der etwas erscheint. Darunter steht, wie viele Dinge es
insgesamt sind.

Eine Regel ändern oder löschen: Klick sie in der Liste an, stell alles neu ein und drück
**Ändern**. Oder drück **Löschen**.

Beim **Spielen** stehen die Bausteine dann wirklich in den Räumen.

**Weiter:** [Tutorial 6: Dinge aus der Epoche](06-dinge.md)
