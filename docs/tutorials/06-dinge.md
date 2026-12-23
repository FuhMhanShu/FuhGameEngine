# Tutorial 6: Dinge aus der Epoche

Der Editor kann 90 verschiedene **Dinge** selbst bauen: Möbel, Türen, Werkzeug, Behälter und
Lampen. Jedes Ding gibt es passend zu einer **Epoche**:

| Epoche | Zum Beispiel |
| --- | --- |
| **Mittelalter** | Truhe, Fass, Amboss, Wandfackel, Fallgitter |
| **Antike** | Amphore, Thron, Öllampe, Tempeltür, Dreizack |
| **Moderne** | Schreibtisch, Bürostuhl, Mülltonne, Stehlampe, Feuerlöscher |

![Der Reiter Dinge](../images/tutorial/dinge.png)

## Ein Ding hinstellen

1. Klick rechts auf den Reiter **Dinge**.
2. Wähl oben die **Epoche** aus.
3. Willst du nur eine Sorte sehen? Wähl bei **Gruppe** zum Beispiel „Licht“.
4. Zieh ein Ding aus der Liste in die **3D-Ansicht**, so wie einen Baustein
   ([Tutorial 2](02-erstes-level.md)). Beim Ziehen siehst du das Ding schon an der Maus.
5. Lass die Maustaste los. Fertig!

Oder: Klick ein Ding in der Liste an und drück **In die Mitte stellen**. Im Dungeon landet es
dann im Eingangsraum.

## Jedes Ding ein bisschen anders

| Einstellung | Was sie macht |
| --- | --- |
| **Zufallszahl** | Jede Zahl ergibt eine etwas andere Form. **Würfeln** nimmt die nächste Zahl. |
| **Abwechslung** | Wie stark sich Größe und Form von der Zahl verändern lassen |
| **Abnutzung** | Wie alt das Ding aussieht: 0 % ist ganz neu, 100 % ist alt und abgenutzt |

Stell das zuerst ein und zieh das Ding danach in die Welt.

## Und dann?

- Das Ding steht jetzt in der Liste **Szene** und ist ausgewählt. Im Reiter **Objekt** kannst du
  es verschieben, drehen, kopieren oder löschen ([Tutorial 2](02-erstes-level.md)).
- Links unter **Bausteine** erscheint es auch. Von dort kannst du es noch öfter hinstellen.
- Beim **Spielen** stößt die Figur an die Dinge. Lampen, Kerzen und Fackeln leuchten.
- Du kannst Dinge auch im Dungeon erscheinen lassen: Wähl das Ding bei „Was erscheint in den
  Räumen?“ aus ([Tutorial 5](05-raeume-gestalten.md)).
- **Rückgängig** nimmt das Ding wieder weg.

## Weniger Polygone, schnelleres Spiel

Ein Ding besteht aus vielen kleinen Dreiecken, den Polygonen. Weniger davon sind leichter für den
Computer.

1. Klick das Ding an und öffne den Reiter **Objekt**.
2. Zieh den Regler **Polygone** nach links. In der 3D-Ansicht siehst du sofort, wie es aussieht.
3. Lass los, wenn es dir noch gefällt. **Rückgängig** holt alle Dreiecke zurück.

![Truhe mit 25 % der Polygone](../images/tutorial/polygone.png)

Tipp: Bei Dingen weit hinten kannst du viel wegnehmen, bei Dingen ganz vorne lieber weniger.

Gut zu wissen: Jedes neue Ding wird sofort als kleine Datei im Projektordner gespeichert
(`prefabs/props/`). Dein Level musst du trotzdem mit **Speichern** sichern.

**Weiter:** [Tutorial 7: Bälle, Kisten und Auslöser](07-baelle-und-ausloeser.md)
