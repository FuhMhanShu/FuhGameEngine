# Tutorial 52: Funken beim Hammerschlag

Du lässt zu einem Moment einer Bewegung einen Effekt erscheinen. Programmieren musst du nicht.

```sh
cp -r examples/forge meine_schmiede
fuhgame_player meine_schmiede
```

![Der Schmied trifft den Amboss](../images/tutorial/forge.png)

## 1. Den Marker ansehen

```sh
fuhgame_editor meine_schmiede
```

Reiter **Meshes**, `smith` wählen, **Marker**. Der Schmied hält im gewählten Moment an, der Würfel zeigt die Stelle.

![Die Markerseite](../images/tutorial/mesh-marks.png)

## 2. Einen eigenen Marker setzen

1. **Moment** verschieben, bis die Bewegung passt.
2. **+ Marker**.
3. Bei **Effekt** und **Körperteil** auswählen, was wo erscheinen soll.
4. Mit **Rechts**, **Höhe** und **Vorn** genau hinrücken.
5. **Speichern**, dann **Spielen**.

| Du willst | Dann |
| --- | --- |
| Der Effekt klebt an der Hand | „Effekt bleibt am Körperteil“ ankreuzen |
| Dazu ein Geräusch | Name des Klangs eintragen, **Setzen** |
| Einen Marker loswerden | anklicken, **- Marker** |

## 3. Mit einem eigenen Modell

Jeder benannte Knochen deiner GLB-Datei steht bei **Körperteil**. Fehlt eine Stelle, zum Beispiel die Schwertspitze, setz im
Zeichenprogramm dort ein leeres Objekt mit Namen hin und häng es an den Knochen.

Alles Weitere: [Animationsmarker](../concepts/animation-marker.md).
