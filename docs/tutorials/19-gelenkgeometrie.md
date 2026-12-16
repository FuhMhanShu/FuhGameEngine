# 19 – Gelenkpunkte, Achsen und Bewegungsgrenzen bearbeiten

Ein Scharnier kann an einer Türkante, ein Kugelgelenk an einem Roboterarm
und ein Schieber an einer frei platzierten Maschine sitzen. Du bestimmst
den Punkt, die Orientierung und die Bewegungsgrenzen unabhängig von
Baustein, Leveltyp oder Preset.

## 1. Vorhandenes Gelenk wählen

Lege zwei Körper an und verbinde sie über **Spiel → Verbindungen**.
Mindestens einer muss beweglich sein. Wähle die Verbindung aus der Liste
und öffne **Gelenk bearbeiten**. Die neue Liste zeigt stabile Gelenk-IDs;
du kannst auch einen sichtbaren Gelenkpunkt in der 3D-Ansicht anklicken.

![Geometrieseite: Scharnier vor der Bearbeitung](../images/editor-joint-gizmo-original.png)

## 2. Den Punkt verschieben

Ziehe einen der drei farbigen XYZ-Griffe. Rot = X, Grün = Y, Blau = Z.
Der Punkt und die Verbindungslinien bewegen sich in der Vorschau,
nicht die Körper. Mit **Raster 25 cm** rastet die Bewegung in Schritten
ein; ohne Raster lässt sie sich stufenlos ziehen. Du kannst den Versatz
auch direkt in Metern eingeben. Null bedeutet die Mitte zwischen den
beiden Körperschwerpunkten in der Startpose. **Punkt in Mitte** setzt
die drei Felder auf null. Escape bricht den aktuellen Zug ab,
**Entwurf verwerfen** lädt sämtliche gespeicherten Gelenkwerte neu.

![Entwurf mit neuem Pivot, anderer Achse und neuem Winkel](../images/editor-joint-gizmo-draft.png)

## 3. Bewegungsraum festlegen

- **Scharnier:** Weltachse X, Y oder Z; optional symmetrische Begrenzung
  von ±1 bis ±179 Grad (freie Dezimalwerte); Violett zeigt den
  Winkelsektor als Orientierungshilfe in der Startpose.
- **Schieber und Feder:** Weltachse X, Y oder Z; unabhängige untere und
  obere Grenzen in Metern relativ zur Startpose. Der Bereich muss
  Null enthalten, mindestens 0,01 m breit sein und innerhalb ±1000 m liegen.
  Die blaue Linie zeigt den Weg, Endmarken markieren seine Grenzen.
  ![Schiebeweg mit freien asymmetrischen Dezimalgrenzen](../images/editor-joint-gizmo-travel.png)

- **Fest und Kugelgelenk:** Nur der Verbindungspunkt ist einstellbar.
  Kugelgelenke behalten drei freie Drehachsen.

Entferne **Bewegung begrenzen**, um Winkel bzw. Weg freizugeben.
Die vorhandene Physik unterstützt kartesische Weltachsen, keine
beliebigen schrägen Achsvektoren oder asymmetrischen Scharnierwinkel.
Die Vorschau ist eine Geometriehilfe, keine Kollisions- oder Solver-Vorhersage.

## 4. Übernehmen, rückgängig machen, spielen

Drücke **Geometrie übernehmen** für genau einen Undo-Schritt. Erst danach
wird die Änderung Teil des Levels. Ein Wechsel der Auswahl oder Seite
verwirft den nicht übernommenen Entwurf. Bestehende Motoren, Servos,
Federwerte und Bruchgrenzen bleiben erhalten. Würde eine neue Grenze
ein Servoziel, eine Trigger-Zielposition oder die Feder-Ruhelage
ausschließen, wird sie abgelehnt; ändere dann zuerst den betreffenden Wert.

![Übernommene Geometrie im schmalen Fenster](../images/editor-joint-gizmo-small.png)

Speichere das Level und starte das Spiel. Der Solver erstellt das Gelenk
mit der neuen Geometrie. Während des Spiels ist die grafische Geometrie
nicht editierbar. Der Leveleditor unterstützt alle fünf vorhandenen
Gelenkarten; für ihre Simulation ist Bullet erforderlich.

## Für Profis und KI

```text
joint_list
joint_set_geometry {"id":"adjustable","pivotOffset":[0.125,0.75,-0.25],"axis":"x","limitDegrees":72.5}
joint_set_geometry {"id":"lift","axis":"y","travelMeters":[-0.8,2.4]}
joint_set_geometry {"id":"socket","pivotOffset":null}
joint_set_geometry {"id":"adjustable","limitDegrees":null}
command_undo
project_save
```

Der Befehl bearbeitet nur angegebene Felder; Identität, beide Körper,
Gelenkart und übrige Parameter bleiben erhalten. Null für Pivot
bedeutet Mittelpunkt; null für Grenzen bedeutet frei. Der Pivot-Versatz
ist auf ±1.000.000 m je Komponente beschränkt. Der Befehl ist auch über
MCP und als Teil von `command_batch` verfügbar. Siehe
[Level-Datenformat](../concepts/levels.md#gelenkgeometrie-seit-p44)
und [Physik-Konzept](../concepts/physics-engine.md#p44--gelenkgeometrie).

Weiter: [Physik sichtbar machen und Teststrahlen verwenden](20-physik-debug.md).
