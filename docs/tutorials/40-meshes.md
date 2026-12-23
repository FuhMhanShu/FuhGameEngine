# Modelle ansehen, ändern und importieren

Ein **Mesh** ist ein 3D-Modell aus vielen kleinen Dreiecken. Im Reiter **Meshes** siehst du alle
Modelle deines Spiels.

![Reiter Meshes](../images/tutorial/meshes.png)

## Ein Modell verändern

1. Öffne rechts den Reiter **Meshes** und klick ein Modell in der Liste an.
2. Zieh an den Reglern. In der Mitte siehst du sofort, was passiert.
3. Lass los. Ein `*` in der Liste heißt: verändert. **Rückgängig** und **Zurücksetzen** helfen immer.

| Regler | Was er macht |
| --- | --- |
| **Polygone** | Weniger Dreiecke, schnelleres Spiel |
| **Größe** | Das Modell wird überall im Spiel größer oder kleiner |
| **Drehung** | Falls es in die falsche Richtung schaut |
| **Rot, Grün, Blau** | Mehr oder weniger von dieser Farbe |

## Ein eigenes Modell holen

1. Speichere dein Modell als **GLB-Datei**, zum Beispiel in Blender mit *Exportieren → glTF 2.0*.
2. Zieh die Datei in das Editorfenster. Oder trag den Pfad ein und klick **Importieren**.
3. Klick **Hinstellen**. Im Reiter **Objekt** kannst du es verschieben.

Soll dein Modell eines aus dem Spiel ablösen? Wähl das alte in der Liste aus, trag den Pfad ein und
klick **Ersetzen**.

## Modelle, die sich bewegen

Hat dein Modell in Blender eine Animation, kommt sie mit. Der Knopf **Animation** schaltet zur nächsten,
wenn die Datei mehrere enthält.

Ein Gegner besteht aus drei Modellen: Laufen, Angreifen und Umfallen, zum Beispiel `zombie`,
`zombie-attack` und `zombie-death`. Ersetze alle drei mit derselben Datei. Der Editor sucht die passende
Animation am Namen aus. Rutschen die Füße beim Laufen, zieh am Regler **Schritt**.

Vergiss am Ende **Speichern** nicht. Mehr Technik: [Meshes](../concepts/meshes.md)
