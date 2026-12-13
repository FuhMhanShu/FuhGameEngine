# Tutorial 8: Echte Orte

Du kannst ein Stück echte Welt in dein Spiel holen: Berge, Straßen und Häuser, so wie sie
wirklich sind. Die Daten kommen aus dem Internet von **OpenStreetMap** (eine freie Weltkarte,
die viele Menschen gemeinsam zeichnen) und von Höhenkarten.

![Ein Stück von Plauen im Editor](../images/tutorial/echter-ort.png)

## Ein fertiges Beispiel anschauen

```sh
./build/fuhgame_editor examples/geo_demo
```

Das ist ein kleines Stück der Stadt Plauen. Drück **Spielen** und lauf durch die Straßen!

## Einen eigenen Ort holen

Dafür brauchst du Internet und Python 3. Das geht mit einem **Befehl** im Feld unten rechts
(neben **Ausführen**).

### 1. Den Ort finden

Ein Ort wird mit vier Zahlen beschrieben: ein Rechteck auf der Landkarte.

1. Geh auf [openstreetmap.org](https://www.openstreetmap.org) und such deinen Ort.
2. Klick oben auf **Export**. Links stehen jetzt vier Zahlen: links, unten, rechts, oben.
3. Nimm ein **kleines** Stück, etwa so groß wie ein Stadtviertel. Sonst dauert es lange.

### 2. Den Befehl eintippen

Tipp unten in das Befehlsfeld (ein Beispiel für Plauen):

```text
geo_import {"id":"plauen","bbox":[12.125,50.489,12.145,50.501],"zoom":15}
```

- `id` ist ein Name für deinen Ort: nur kleine Buchstaben, Zahlen und Minus.
- `bbox` sind die vier Zahlen in dieser Reihenfolge: **links, unten, rechts, oben**.
  Für Kommazahlen nimmst du einen Punkt.
- `zoom` ist die Genauigkeit (8 bis 15). 15 ist am genauesten.

Drück **Ausführen** und warte. Unter **Meldungen** steht, wenn es fertig ist.

### 3. Speichern nicht vergessen

Drück **Speichern**. Die heruntergeladenen Dateien liegen im Projekt im Ordner `assets/geo`.

## Wichtig

- Wenn du Bilder oder Spiele mit echten Orten zeigst, schreib dazu:
  „Kartendaten © OpenStreetMap contributors, ODbL. Höhendaten: Terrain Tiles (AWS Open Data,
  Mapzen/Tilezen)“.
- **Rückgängig** nimmt den Ort wieder aus dem Level. Die Dateien bleiben aber im Ordner.

**Weiter:** [Tutorial 9: Ein eigenes Projekt](09-eigenes-projekt.md)
