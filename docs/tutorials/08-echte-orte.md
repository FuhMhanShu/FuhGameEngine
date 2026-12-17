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

Dafür brauchst du Internet und Python 3. Am bequemsten geht es über den Reiter **Orte** (oben
neben „Physik“):

1. Tipp oben einen **Ortsnamen** ein, z. B. `Plauen`, und drück **Suchen**. Die Karte
   zentriert sich auf den Ort und der gefundene Umriss ist schon ausgewählt.
2. Wähl bei **Karte** den Detailgrad (10 = Landschaft, 15 = Stadt) und drück **Laden**,
   um die Karte neu zu laden.
3. **Zieh auf der Karte mit der Maus ein Rechteck** um den Bereich, den du holen willst.
   Ohne Rechteck wird die ganze Karte genommen.
4. Gib unter **Name** einen Namen ein (nur kleine Buchstaben, Zahlen und Minus) und wähl die
   **Genauigkeit** (13–15, 15 ist am genauesten).
5. Drück **Importieren** und warte. Unter **Meldungen** steht, wenn es fertig ist.

### Per Befehl (für Profis)

Unten im Befehlsfeld (neben **Ausführen**) geht es auch direkt. Gib **genau eine** Ortsangabe an:

```text
geo_import {"id":"plauen","place":"Plauen, Germany","zoom":15}
```

- `place` ist ein Ortsname, der über die OpenStreetMap-Suche (Nominatim) aufgelöst wird.
- Alternativ ein Mittelpunkt und Radius in Metern:

```text
geo_import {"id":"plauen","center":[12.135,50.495],"radiusMeters":400,"zoom":15}
```

- Oder wie bisher vier Zahlen als Rechteck (Reihenfolge **links, unten, rechts, oben**; zum
  Ablesen auf [openstreetmap.org](https://www.openstreetmap.org) unter **Export** schauen):

```text
geo_import {"id":"plauen","bbox":[12.125,50.489,12.145,50.501],"zoom":15}
```

- `zoom` ist die Genauigkeit (8 bis 15). 15 ist am genauesten. Der Bereich darf höchstens
  0,25° pro Seite groß sein, sonst dauert es lange.

Drück **Ausführen** und warte. Unter **Meldungen** steht, wenn es fertig ist.

### Speichern nicht vergessen

Drück **Speichern**. Die heruntergeladenen Dateien liegen im Projekt im Ordner `assets/geo`.

## Wichtig

- Wenn du Bilder oder Spiele mit echten Orten zeigst, schreib dazu:
  „Kartendaten © OpenStreetMap contributors, ODbL. Höhendaten: Terrain Tiles (AWS Open Data,
  Mapzen/Tilezen)“. Das gilt auch für die Vorschaubarte im Reiter **Orte** (OSM-Rasterkacheln).
- **Rückgängig** nimmt den Ort wieder aus dem Level. Die Dateien bleiben aber im Ordner.

**Weiter:** [Tutorial 9: Ein eigenes Projekt](09-eigenes-projekt.md)
