# Tutorial 2: Dein erstes Level

Jetzt baust du selbst. Starte den Editor wieder mit `examples/editor_demo`
(siehe [Tutorial 1](01-editor-kennenlernen.md)).

## 1. Einen Baustein hinstellen

Ein **Baustein** ist eine Vorlage, zum Beispiel ein Turm. Du kannst ihn so oft hinstellen,
wie du willst. Jedes Ding, das in der Welt steht, heißt **Objekt**.

1. Such links unter **Bausteine** den Eintrag `tower` (Turm).
2. Drück die linke Maustaste darauf und **halte sie gedrückt**.
3. Zieh die Maus in die **3D-Ansicht**. Ein oranger Würfel zeigt, wo der Turm landen wird.
4. Lass die Maustaste los. Fertig!

![Ein Turm wird in die Welt gezogen](../images/tutorial/baustein-ziehen.png)

Der neue Turm heißt `tower-1` und steht jetzt in der Liste **Szene**. Willst du doch nicht?
Lass die Maus außerhalb der Welt los oder drück Esc.

Einträge mit „(Welt-Daten)“ sind keine Bausteine, sondern Landkarten. Die kann man nicht ziehen.

## 2. Ein Objekt auswählen

Klick in der Liste **Szene** auf ein Objekt, zum Beispiel `platform`. Rechts öffnet sich
der Reiter **Objekt**. Du kannst im Reiter Objekt auch direkt auf einen Baustein
in der 3D-Ansicht klicken.

![Ein Objekt ist direkt in 3D ausgewählt](../images/editor-gizmo-select.png)

## 3. Verschieben, drehen, größer machen

Wähle oben in der 3D-Ansicht **Schieben**, **Drehen** oder **Größe**.
Halte einen bunten Griff gedrückt und ziehe ihn mit der Maus. Loslassen übernimmt
die Änderung; Esc bricht sie ab. Mit **Alle** machst du das Objekt gleichmäßig
größer oder kleiner. **Raster** lässt die Werte in kleinen Schritten einrasten.

![Den Turm entlang X verschieben](../images/editor-gizmo-moved.png)

Wenn du eine ganz genaue Zahl eingeben möchtest, gibt es im Reiter **Objekt**
drei Zeilen mit je drei Feldern:

| Zeile | Was sie macht |
| --- | --- |
| **Position** | Wo das Objekt steht. X = links/rechts, Y = hoch/runter, Z = vor/zurück |
| **Drehung in Grad** | Wie es gedreht ist. Bei Y = 90 dreht es sich eine Vierteldrehung. |
| **Größe** | 1 = normal, 2 = doppelt so groß, 0.5 = halb so groß |

So geht's:

1. Klick in ein Feld und tipp eine neue Zahl. Für Kommazahlen nimmst du einen **Punkt**: `1.5`.
2. Drück **Übernehmen**. Erst dann ändert sich das Objekt.

## 4. Kopieren, auf den Boden setzen, löschen

| Knopf | Was er macht |
| --- | --- |
| **Kopieren** | Macht eine Kopie vom Objekt (sie heißt dann z. B. `platform-copy`) |
| **Auf Boden** | Setzt das Objekt genau auf den Boden. Geht nur, wenn es eine Welt gibt (Dungeon oder echter Ort). |
| **Löschen** | Entfernt das Objekt (Taste Entf geht auch) |

Unten bei **Teile des Bausteins** siehst du, aus welchen Teilen der Baustein besteht.
Der Turm hat zum Beispiel `base` (Sockel) und `top` (Spitze).

## 5. Hoppla! Rückgängig

Etwas kaputt gemacht? Kein Problem: **Rückgängig** (Strg + Z) macht den letzten Schritt
ungeschehen. **Wiederholen** (Strg + Y) macht ihn wieder. Der Editor merkt sich 32 Schritte.

## 6. Speichern

Oben steht „nicht gespeichert“, sobald du etwas geändert hast. Drück **Speichern**
(Strg + S). Dann steht dort wieder „gespeichert“.

**Wichtig:** Was nicht gespeichert ist, ist weg, wenn du den Editor schließt.

**Weiter:** [Tutorial 3: Spielen](03-spielen.md)
