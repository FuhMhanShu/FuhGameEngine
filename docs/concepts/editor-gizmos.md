# Direkte Objektbearbeitung im 3D-Editor

Stand: 14.12.2026 · M3, Vertiefung Schritt 3.
Die Retro-Oberfläche und die [Editor-Kamera](editor-camera.md) bleiben erhalten.
Die Bearbeitung funktioniert im Reiter **Objekt**, solange das Spiel nicht läuft.

## Bedienung

| Werkzeug | Funktion |
| --- | --- |
| Wählen | Linksklick auf ein sichtbares Objekt oder seinen Eintrag in der Szenenliste. |
| Schieben | Einen X-, Y- oder Z-Griff ziehen, um das Objekt entlang einer Weltachse zu verschieben. |
| Drehen | Eine der drei farbigen Achsenmarkierungen oder den zugehörigen Ring ziehen. |
| Größe | Einen Achsgriff ziehen, um die lokale Größe zu ändern, oder **Alle** für gleichmäßige Größenänderung. |
| Raster | Fangschritte ein- und ausschalten: 0,25 m, 15 Grad und 10 % der ursprünglichen Größe. Standard: ein. |

Rot steht für X, Grün für Y, Blau für Z; die Buchstaben helfen zusätzlich bei
der Unterscheidung. Das Raster rundet die Änderung relativ zur Ausgangslage,
nicht die absoluten Koordinaten. Während des Ziehens zeigt der Inspector
die Vorschau. Loslassen übernimmt die Änderung; Esc verwirft sie.
Ein abgeschlossener Drag mit tatsächlicher Änderung ist genau ein Undo-Schritt.
Eine Drehung der Kamera (rechte Maustaste oder Umschalt + linke Maustaste)
bleibt auch im Bearbeitungsmodus möglich.

### Echte Editor-Aufnahmen

**Auswählen** – der angeklickte Baustein wird links und in der 3D-Ansicht markiert.

![Objekt direkt ausgewählt](../images/editor-gizmo-select.png)

**Schieben** – der Turm wurde entlang X um 1,25 m versetzt. Der Inspector zeigt
die neue X-Koordinate -0,75.

![Verschieben entlang X](../images/editor-gizmo-moved.png)

**Drehen** – der Turm wurde von 20 auf 80 Grad um Y gedreht.

![Drehringe mit Achsenbeschriftung](../images/editor-gizmo-rotated.png)

**Größe** – mit Alle wurden alle drei Skalierungsfaktoren auf 1,5 gesetzt.

![Gleichmäßige Skalierung](../images/editor-gizmo-scaled.png)

**Kleines Fenster** (800 × 480) – die gleiche Verschiebung und dieselben
Bedienelemente in angepasster Größe.

![Transformationswerkzeuge im kleinen Fenster](../images/editor-gizmo-moved-800.png)

**Spiel-Bausteine** – Kisten, Bälle und Auslöser lassen sich auswählen,
verschieben und skalieren. Der Drehgriff wird dafür bewusst nicht angeboten;
eine über die Platzierung gedrehte Zone wirkt im Spiel als gedrehte Box
(siehe [Gedrehte Auslösezonen](physics-engine.md#gedrehte-auslösezonen)).

![Skalierung eines Spiel-Bausteins](../images/editor-gizmo-game-scale.png)

## Architektur

- `tools/editor/transform_gizmo.hpp` enthält Projektion, Picking, Griffgeometrie
  und die GL-unabhängige Drag-Transaktion. Die Grafikbibliothek liefert die
  Ray-/Dreieck-/AABB-Tests; es gibt kein zweites Szenendokument.
- Picking erzeugt aus derselben Kamera, Viewport-Größe und logischen
  Mausposition wie beim Zeichnen einen 3D-Strahl. Normale Prefabs werden
  anhand ihrer tatsächlich gezeichneten, transformierten Proxy-Boxen geprüft,
  Epochen-Objekte anhand ihrer Mesh-Dreiecke und Spiel-Objekte anhand ihrer
  Kugel bzw. achsenparallelen Box. Der nächstliegende Treffer gewinnt.
  Statischer Boden sowie Dungeon-Wände begrenzen verdeckte Treffer.
- Griffgeometrie und Trefferprüfung verwenden dieselbe 2D-Projektion.
  Die Griffgröße orientiert sich am logischen Viewport und bleibt
  beim Zoomen bedienbar. Verschiebung erfolgt in Weltachsen, Skalierung in
  lokalen Achsen; Drehung folgt der bestehenden Euler-Reihenfolge Z·Y·X.
  Fast frontal ausgerichtete Achsen bzw. nahezu kantenparallel projizierte
  Drehringe können ausgeblendet werden. Dann die Kamera etwas drehen.
- `ViewportImage` in `tools/editor/editor_camera.hpp` leitet zuerst
  Griffgesten, dann Kameragesten bzw. Auswahlklicks weiter. Resize,
  Moduswechsel oder Escape brechen einen aktiven Drag ab.
- Die Drag-Transaktion speichert die ursprüngliche Platzierungs-ID,
  Transformation und Projektion. Die veränderliche Vorschau wird nur in der
  Darstellung und im Inspector benutzt. Beim Loslassen validiert der
  Editor die Platzierung erneut und führt genau einmal
  `level_set_transform` über die bestehende Session aus. Es gibt keinen
  separaten Undo-Stack und keine direkten Schreibzugriffe auf die Level-Datei.
  Inspector und MCP behalten denselben Command-Datenweg.

## Tests und Nachweise

```bash
ctest --test-dir build -L unit --output-on-failure
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  python3 tools/editor/smoke.py ./build/fuhgame_editor examples/editor_demo build/gizmo-screenshots
```

- `editor_gizmo_test`: Projektion, Strahltreffer, nächste Treffer, Achsen und
  Drehringe, Fangschritte, Vorschau, Skalierung und Abbruch.
- `editor_camera_test`: echte UI-Event-Weiterleitung und Maus-Capture;
  Griffpriorität, Kamera, Resize und Escape.
- EGL-Smoke: `--view-click` und `--object-click` testen direkte Auswahl;
  `--gizmo-drag` und `--gizmo-cancel` senden reale UI-Mausereignisse.
  Die Tests kontrollieren Transformationswerte und Anzahl der Commands,
  keine Modelländerung vor dem Loslassen, Undo/Redo und unveränderte
  Viewport-Pixel nach Abbruch. Auswahl nach Orbit und bei vier Fensterformaten,
  dieselbe Verschiebung bei drei Größen, Rotation, Skalierung eines Prefabs
  und eines Physik-Bausteins sowie vorherige Editor-Workflows werden geprüft.
- Lokal erfolgreich: **21/21 Unit-Tests**, vollständiger EGL/Mesa-Smoke
  (einschließlich Pixelvergleich und unveränderter Projektquelldateien).

## Bewusste Grenzen und nächste Arbeiten

- Native Desktop-Resize-, HiDPI- und Hardware-Abnahme bleiben offen;
  die Software-Smoke-Tests ersetzen diese nicht.
- Keine Drehung der achsenparallelen Physik-/Trigger-Kollisionen in M4.
- Noch keine Mehrfachauswahl, frei wählbare Pivotpunkte oder vollständige
  Verdeckungsprüfung generierter Dekoration. Trigger-Volumen können auch
  an transparenten Stellen gewählt werden. Die Szenenliste bleibt der
  alternative Auswahlweg. Große Geo-Welten und sehr komplexe Meshes
  benötigen eine gesonderte Performance-Abnahme.
- Nächste Roadmap-Etappe: [Ausbau der 3D-Physik](physics-engine.md),
  danach visueller Asset-Browser mit Vorschaubildern, Kategorien, Suche
  und bestehenden Drag-and-Drop-Commands.
