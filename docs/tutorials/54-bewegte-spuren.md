# Tutorial 54: Eine Spur hinter Hammer, Pfeil und Schwert

Du machst ein leuchtendes Band, das einer Bewegung folgt. Programmieren musst du nicht.

![Der Hammer zieht eine Spur](../images/tutorial/trail-hammer.png)

## 1. Ansehen

```sh
fuhgame_player examples/forge
```

## 2. Selbst machen

1. `cp -r examples/vfx_demo meine_effekte`, dann `fuhgame_editor meine_effekte`.
2. Reiter **Effekte**, einen Effekt öffnen, **+ Strahl**.
3. Die neue Schicht wählen, **Pfadpunkte**, dann **Pfad leeren** und **Spur anlegen**.
4. **Vorschau starten**. Der Effekt fliegt im Kreis, damit du die Spur siehst.
5. **Effekt speichern**.

![Die Seite mit der Spur](../images/tutorial/trail-editor.png)

| Du willst | Dann |
| --- | --- |
| Eine längere Spur | größere **Dauer**, zum Beispiel 0,8 s |
| Eine breite, kräftige Spur | größere **Breite** |
| Licht und Magie | **Leuchtend** |
| Staub und Rauch | **Durchscheinend** |

## 3. An etwas hängen

- **An ein Werkzeug:** ein [Marker](52-animation-marker.md) mit „Effekt bleibt am Körperteil“.
- **An ein Geschoss:** Der Effekt heißt genauso wie das Modell des Geschosses.

Alles Weitere: [Bewegte Spuren](../concepts/effect-definition.md#bewegte-spuren-vfx-c8).
