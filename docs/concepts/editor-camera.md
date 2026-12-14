# Frei steuerbare Editor-Kamera

**Stand:** erster Schritt der erweiterten Editor-Bedienung (M3).
Die Kamera gehört nur zur Bauansicht; die gestartete Spielfigur und deren
Startkamera sind weiterhin Teil der unveränderten Play-Sitzung.

## Bedienung

| Aktion | Bedienung |
| --- | --- |
| Ansicht drehen | Linke oder rechte Maustaste in der 3D-Ansicht halten und ziehen |
| Ansicht verschieben | Mittlere Maustaste oder Umschalt + linke/rechte Maustaste halten und ziehen |
| Heran-/herauszoomen | Mausrad oder die Knöpfe `+` und `−` in der Titelleiste |
| Objekt zeigen | Objekt in „Szene“ anklicken, danach „Objekt zeigen“ |
| Ganze Welt wiederfinden | „Übersicht“ |
| Raum wählen | Ohne Ziehen kurz auf den Raum klicken |

Auch mit einem Touchpad funktioniert die Navigation: eine linke Ziehbewegung
dreht, mit Umschalt verschiebt sie; die Zoom-Knöpfe benötigen kein Mausrad.
Im Spielmodus verschwinden die Bearbeitungs-Kameraknöpfe, und der Editor
merkt sich seine vorherige Bauansicht.

## Screenshots (echte GL-Framebuffer)

Die Screenshots sind bei der Abnahme mit der Workshop-Demo und dem
Dungeon-Generator entstanden; sie sind keine Entwürfe der Oberfläche.

Gedrehte Ansicht; die neue Kameraleiste sitzt außerhalb des eigentlichen 3D-Viewports.

![Gedrehte Editor-Kamera](../images/editor-camera-orbit.png)

Verschieben der Ansicht, ohne Objekte zu verändern.

![Verschobene Editor-Kamera](../images/editor-camera-pan.png)

„Objekt zeigen“ holt das ausgewählte Objekt in den Mittelpunkt.

![Objekt im Mittelpunkt](../images/editor-camera-focus.png)

Kamera im erzeugten Dungeon, nach Drehung und Zoom.

![Navigation im Dungeon](../images/editor-camera-dungeon.png)

Kleines Fenster bei 800 × 480 Pixeln, gedreht und herangezoomt.

![Kamera im kleinen Fenster](../images/editor-camera-compact.png)

## Architektur

- [`editor_camera.hpp`](../../tools/editor/editor_camera.hpp) enthält einen
  GL-freien `OrbitCamera`-Controller und den UI-Adapter `ViewportImage`.
  Der Controller speichert Fokuspunkt, Distanz, Azimut und Neigung.
  Er erzeugt eine `FirstPersonCamera` aus FuhGLCore, statt eine weitere
  Projektionsimplementierung oder ein neues Grafiksystem einzuführen.
- Die Referenzansicht ist von der Welt abhängig: flache Szene, Dungeon oder
  Geo-Welt. Bei unveränderter Referenz bleibt die eigene Kameraposition
  erhalten, auch bei Undo, normaler Objektbearbeitung und Play/Stop.
  Ändern sich die Bezugsgrenzen der Welt, wird die Übersicht neu berechnet.
- Dreh- und Pan-Empfindlichkeit verwenden logische UI-Einheiten und die
  Viewporthöhe. Die Pan-Translation wird aus Distanz, Sichtfeld und
  Kamera-Basisvektoren berechnet; Zoom arbeitet multiplikativ.
  Neigung und Distanz haben Grenzen; die Near-/Far-Plane berücksichtigt
  große Welten und starkes Zoomen. Das bereits vorhandene Fit-FOV für
  verschiedene Seitenverhältnisse wird bei Rendern und Picking verwendet.
- `ViewportImage` behandelt erst nach sechs logischen Einheiten eine
  Mausbewegung als Ziehbewegung. Ein einfacher Linksklick bleibt eine Auswahl;
  der bestehende Capture-Mechanismus von FuhGlGraphics hält die Geste aktiv,
  auch wenn der Cursor den Viewport verlässt.
- [`window_layout.hpp`](../../tools/editor/window_layout.hpp) beendet eine
  relative Kamerageste vor dem künstlichen Maus-Update beim Resize, damit eine
  stationäre Maus die Kamera nicht verschiebt. Der Adapter verwaltet die Taste
  der aktiven Capture und löst beim Minimieren auch mittlere/rechte Captures.
  Eine zweite gedrückte Maustaste übernimmt eine aktive Capture nicht.
- Navigation verändert ausschließlich View-State; keine Projektdatei, keinen
  Level-Transform, keinen Undo-Eintrag und keinen Gameplay-Command.
  Kamera-Daten werden aktuell nicht zwischen Editor-Starts gespeichert.
- „Objekt zeigen“ verwendet momentan den Placement-Ursprung, die Position
  und eine Abschätzung aus der Skalierung; eine genaue Mesh-Bounding-Box
  folgt mit der assetbasierten Vorschau. Die Kamera arbeitet perspektivisch,
  nicht orthografisch.

## Abnahme

```sh
ctest --test-dir build -L unit --output-on-failure
# Linux EGL/Mesa:
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  python3 tools/editor/smoke.py ./build/fuhgame_editor examples/editor_demo build/editor-screenshots
# Reproduzierbare Geste zur Dokumentation:
./build/fuhgame_editor examples/editor_demo --screenshot camera.ppm \
  --view-orbit 115 35 --view-zoom 3
```

Der Unit-Test `editor_camera` prüft die Ausgangspose, Drehung, Pan auf der
Bildschirmebene, Zoomen und Grenzen, Fokussieren, Projektion, HiDPI,
Klick-vs-Drag, Resize/Minimieren während des Drags, Capture bei mehreren
Maustasten und den deaktivierten Spielmodus.
Der Smoke-Test prüft mit echten GL-Pixeln Drehung, Pan, Zoom, Fokus,
Wiederherstellen der Übersicht, Rückkehr aus Play, Navigation im Dungeon und
Baustein-Picking nach Kamerabewegungen bei mehreren Fenstergrößen.
Die Projektdateien bleiben unverändert.

Lokal geprüft: 20/20 Unit-Tests, EGL/Mesa-Smoke. Native Desktop-Ereignisse,
Touchpad-Gesten und sehr große importierte Geo-Welten werden in einer
separaten manuellen Abnahme überprüft.

## Nächster Schritt

Direktes Auswählen eines Objekts im Viewport und sichtbare
Transformationsgriffe mit Vorschau, Raster und einer Undo-Operation pro
abgeschlossenem Drag. Die Kamera stellt dafür bereits die gemeinsame
Projektion und die Click-/Drag-Unterscheidung bereit.
