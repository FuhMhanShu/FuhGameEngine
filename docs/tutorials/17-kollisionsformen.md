# 17 – Kollisionsformen bearbeiten

Eine Kollisionsform bestimmt, wo ein Ding andere Dinge berührt. Du kannst
einen vorhandenen Spiel-Baustein beliebig umformen, ohne dessen andere Kopien
zu ändern. Das funktioniert in jedem frei gestalteten Level – etwa für Teller,
Fässer, Kugeln, Hindernisse oder Spielgeräte.

## 1. Einen Körper auswählen

Ziehe einen beweglichen Spiel-Baustein ins Level oder wähle einen bestehenden
in der Szene. Öffne **Physik**. Hat das Objekt mehrere Körper, wähle den
passenden Körper aus der Liste. Klicke **Kollisionsform bearbeiten**.

![Ausgangsform als Drahtvorschau](../images/editor-collider-original.png)

## 2. Die Form verändern

Wähle Kiste, Kugel, Kapsel oder Zylinder. Die drei Maße beziehen sich auf
X (Breite), Y (Höhe) und Z (Tiefe). Bei runden Formen ist X der Durchmesser.
Z folgt automatisch X; bei Kugeln auch Y. Bei Kapseln ist Y die **gesamte**
Höhe inklusive der Rundungen. Sie muss mindestens dem Durchmesser entsprechen.

Probiere beispielsweise eine Kapsel mit X = 0,75 und Y = 2.
Mit dem XYZ-Versatz kannst du die Form um einen halben Meter zur Seite
oder nach oben/unten verschieben. Der Objekt-Anker selbst bleibt unverändert.
Der gelbe Umriss zeigt deinen gültigen Entwurf; der feste Platzhalter des
gewählten Körpers wird dazu ausgeblendet. Wenn die Zahl noch ungültig ist,
siehst du den ursprünglichen Körper. Noch wurde nichts übernommen.

![Kapsel mit Versatz: Vorschau vor dem Übernehmen](../images/editor-collider-preview.png)

## 3. Übernehmen, rückgängig machen, spielen

Drücke **Form übernehmen**. Jetzt gilt die Form für genau diesen Körper.
Mit **Rückgängig** und **Wiederholen** kannst du experimentieren. **Form
zurücksetzen** stellt die Form aus dem Baustein oder seiner Variante wieder
her, ohne die Masse oder Reibung zu ändern. Speichere ausdrücklich.
Die Formbearbeitung passt sich an verschiedene Fenstergrößen an.

![Kollisionsform in einem schmalen Editorfenster](../images/editor-collider-small.png)

Drücke **Spielen** und überprüfe die neue Kollision. Während des Spiels sind
die Eingabefelder gesperrt. Stoppe das Spiel, um weiter zu bearbeiten.

![Kapsel und Zylinder beim tatsächlichen Spielen](../images/editor-collider-play.png)

## Für Profis und KI

```text
body_inspect {"id":"shared-body-1"}
body_set_collider {"id":"shared-body-1","entity":"base","collider":{"shape":"capsule","size":[0.75,2,0.75],"offset":[0.5,-0.25,0]}}
body_set_collider {"id":"shared-body-1","entity":"base","collider":null}
```

Die Aufzählung der Formen ist eine Aufzählung der tatsächlich unterstützten
Primitiven, kein Level- oder Genre-Preset. Maße 0,1–100 m je Achse, Versatz
-100 bis 100 m je Achse; die effektiven Maße nach Skalierung müssen ebenfalls
in 0,1–100 m liegen. Die Spawn-Achsen bleiben weltparallel wie bisher;
der Körper kann sich später im nativen Solver drehen. Feste Körper sind
vorerst Kisten, deren Maße/Versatz frei editierbar sind. Ohne Bullet
kollidieren Kapsel und Zylinder als vereinfachte AABB-Hülle; für präzise runde
Kollisionen verwende den Standard-Bullet-Build. Separate visuelle Meshes,
Compound-Collider und unabhängige Collider-Rotation sind nicht Teil dieser
Stufe.

Die Befehle verwenden dieselben Daten wie der Inspector, unterstützen Undo,
Batch und MCP und ändern keine Prefab-Datei oder laufende Physiksitzung.
Siehe [Level-Datenformat](../concepts/levels.md) und
[Physik-Architektur](../concepts/physics-engine.md#p42--kollisionsformen-und-3d-vorschau).

**Weiter:** [Tutorial 18 – Kontaktmaterialien](18-kontaktmaterialien.md).
