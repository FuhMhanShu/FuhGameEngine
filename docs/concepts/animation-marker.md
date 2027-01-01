# Animationsmarker: Effekte und Klänge zum richtigen Moment

Ein Marker sagt: „Bei 58 % dieser Bewegung sprühen am Hammerkopf Funken.“
Zum Mitmachen: [Tutorial 52](../tutorials/52-animation-marker.md), fertiges Beispiel: `examples/forge`.

Marker sind **nur Bild und Ton**. Ob ein Schlag trifft, entscheiden weiterhin die Spielregeln. Ohne Effekte läuft das Spiel genau gleich.

## Aufbau

Marker gehören zu einem Modell und stehen in `project.json`:

```json
"meshes": [{"id": "smith", "file": "assets/models/smith.gltf",
  "marks": [{"at": 0.58, "effect": "sparks", "socket": "hammer-head"}]}]
```

| Feld | Bedeutung |
| --- | --- |
| `at` | Anteil der Bewegung, 0 bis unter 1 |
| `effect` | Effekt-Asset (`.vfx.json`) |
| `sound` | Name eines Klangs aus `audio.json`. Effekt oder Klang muss da sein |
| `socket` | Körperteil, leer = Füße |
| `offset` | Verschiebung in Metern, dreht sich mit der Figur |
| `follow` | der Effekt bleibt am Körperteil, solange er läuft |

Höchstens 16 je Modell. Ein Spielmodul kann sie auch in C++ mitgeben (`ModelMesh::marks`); Einträge im Projekt ersetzen sie.
Per Befehl: `mesh_set {"id": …, "marks": […]}`, `null` nimmt wieder die des Moduls.

## Körperteile

- **Importierte Modelle:** Jeder benannte Knoten eines bewegten glTF-Modells ist ein Körperteil, auch ein leerer. Setz in Blender ein „Empty“ an die Klinge, dann gibt es einen Platz dafür.
- **Modelle eines Spielmoduls:** `ModelMesh::sockets`, dieselben wie beim [Tragen](tragen.md).

`mesh_list` nennt alle Namen unter `sockets`.

## Regeln beim Abspielen

- Jeder Marker löst einmal je Durchlauf aus, auch wenn Bilder übersprungen werden. Ein angehaltenes Bild löst nichts doppelt aus.
- Taucht jemand mitten in einer Bewegung auf, holt er nichts nach.
- Ist kein Platz mehr für Partikel, fällt der Effekt weg. Der Klang bleibt.
- Verschwindet die Figur oder wechselt sie die Bewegung, klingen Effekte mit `follow` an Ort und Stelle aus, höchstens eine halbe Sekunde.

Gilt für NPCs, den Helden, hingestellte Meshes und `runtime::Prop`s eines Moduls.

## Dauereffekt an einer Figur

```cpp
registry.emplace<runtime::LastingEffect>(registry.create(), runtime::LastingEffect{"guard-1", "torch", {}, false, "hand.r"});
```

Mit `socket` ist `at` der Name eines NPCs oder `"hero"`. Nur im Player, nicht im Spieltest des Editors.

## Effekte an Objekten

Startet eine Regel oder Quest einen Effekt an einem Objekt, folgt er ihm, zum Beispiel einem rollenden Fass.

## Grenzen

- Die Vorschau im Reiter Meshes zeigt nur die Stelle. Den Effekt selbst siehst du beim Spielen.
- Liegende Besiegte (`deathModel`) lösen im Player keine Marker aus.

## Herkunft und Schutzrechte

Nicht prüfpflichtig: Ereignisse auf der Zeitachse einer Animation sind seit Jahrzehnten ein Standardverfahren. Die Lösung ist eine
Bildnummern-Prüfung, eigenständig geschrieben, ohne neue Abhängigkeit und ohne neues Animations- oder Renderverfahren.
Die Modelle in `examples/forge` erzeugt `tools/make_forge_models.py` aus Quadern, ohne fremde Dateien.
