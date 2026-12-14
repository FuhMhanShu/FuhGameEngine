# Fenstergröße, Maus und 3D-Ansicht im FuhGameEditor

## Fehleranalyse

Der Editor verwendet eine Referenzfläche von 1120 × 720 logischen Einheiten.
Die frühere Korrektur berechnete die Maus-Skalierung vor `pollEvents()` und
setzte die UI-Größe beim anschließenden Rendern. Während `pollEvents()` kann
jedoch bereits ein Resize eintreten. `WindowInput` speichert zudem den zuletzt
umgerechneten Cursor, nicht dessen ursprüngliche Fensterposition. Ein Klick
oder Mausrad-Ereignis ohne neue Mausbewegung konnte damit noch an der alten
Position ankommen. Die Startseite hatte keine entsprechende Synchronisierung.
Die 3D-Textur behielt ihre feste Größe und die alte Kamera-Projektion.

## Umsetzung

Die gemeinsame Eingabe- und Größenanpassung befindet sich in
[`tools/editor/window_layout.hpp`](../../tools/editor/window_layout.hpp).
Sie unterscheidet ausdrücklich drei Koordinatensysteme:

- **Fensterkoordinaten:** native Mausposition, ggf. in HiDPI-Bildschirmpunkten.
- **Framebufferkoordinaten:** tatsächlich zu rendernde Pixel.
- **Logische UI-Koordinaten:** Positionen aller Widgets und der 3D-Ansicht.

Für ein sichtbares Fenster gilt pro Achse:

`UI-Koordinate = Fensterkoordinate × Framebuffergröße / Fenstergröße / UI-Skalierung`

Die UI-Skalierung ist das Minimum der beiden Verhältnisse zur Referenzgröße.
Dadurch bleiben alle Bedienelemente erreichbar, auch wenn das Fenster kleiner
wird. Überschüssige Breite und Höhe werden den Arbeitsflächen zugeteilt:
Die 3D-Ansicht wächst, linke Listen nutzen zusätzliche Höhe, der Inspector
und seine Reiter bleiben rechts, die Meldungen und Befehle unten. Die
Startseite ist innerhalb des verfügbaren Platzes zentriert. Seitliche
Arbeitsbereiche erhalten einen begrenzten Anteil zusätzlicher Breite; die
3D-Ansicht erhält den Rest. Die Hilfe belegt weiterhin den mittleren Bereich.

### Responsive Retro-Oberfläche

[`retro_style.hpp`](../../tools/editor/retro_style.hpp) kapselt ein eigenes
Editor-Theme: Die ursprüngliche Bitmap-Schrift bleibt, während feinere
Konturen, dezente Ecken, dunklere Eingabefelder und Türkis für aktive Reiter
und Hauptaktionen die Bedienelemente klarer unterscheiden. Destruktive
Aktionen sind separat farblich gekennzeichnet.

Die Layout-Strategie `ReferenceLayout` speichert die ursprünglichen
Widget-Rechtecke, Schriftgrößen und Zeilenhöhen und berechnet sie bei jeder
Größenänderung erneut. So entsteht kein kumulativer Skalierungsfehler.
Schriften werden gleichmäßig skaliert und in kleinen Fenstern etwas stärker
gewichtet. In hohen Fenstern wächst primär die verfügbare Listenfläche;
Zeilen und Formulare werden nicht unbegrenzt vergrößert. Die Reiter passen
sich der Inspector-Breite an. Dropdowns können sich nach oben öffnen und
werden an der Fenstergrenze ausgerichtet. Zeichenfläche und Trefferprüfung
verwenden dieselben Widget-Rechtecke. Die Spiel-/Runtime-UI bleibt unverändert.

`Input` ist ein Adapter um die bestehende FuhGlGraphics-Klasse `WindowInput`.
Er synchronisiert die UI vor der Weitergabe nativer Mausereignisse und bei
Resize-Callbacks sowie nach `pollEvents()`. Die letzte native Cursorposition
wird bei einer Größenänderung erneut umgerechnet; dadurch stimmen auch Hover,
Klick und Scrollen ohne weitere Bewegung. Eine Größe von null wird nicht
verarbeitet, eine aktive Maus-Capture wird beim Minimieren beendet.

Der 3D-Framebuffer wird nur bei einer Änderung seiner Pixelgröße neu angelegt.
Die Kamera-Projektion verwendet dessen Seitenverhältnis. In schmalen Ansichten
wird der vertikale Blickwinkel so angepasst, dass der horizontale Ausschnitt
nicht allein durch die Fensterform kleiner wird. Das Picking verwendet dieselbe
Projektion sowie die logische Ausdehnung des sichtbaren Viewports. Dies gilt
auch während eines Resize-Ereignisses zwischen zwei Renderdurchläufen. Bei
geöffneter Hilfe ist Picking in der verdeckten 3D-Ansicht deaktiviert.

GUI-Befehle, Undo/Redo und MCP bleiben unverändert; die synthetischen
CLI-Mausaktionen werden jetzt ebenfalls über den Eingabeadapter geleitet.

## Screenshots aus dem tatsächlichen OpenGL-Framebuffer

Stand der responsiven Retro-Oberfläche vor der [Erweiterung der Editor-Kamera](editor-camera.md).

Standardfenster, 1120 × 720: kompaktere Controls, klare Hierarchie und
beibehaltene Pixelschrift.

![Editor im Retro-Stil](../images/editor-retro-standard.png)

Breites Fenster, 1600 × 720: zusätzliche Breite für die Seitenbereiche und
die 3D-Ansicht, breitere Formulare und größere Schrift.

![Dungeon-Inspector im breiten Fenster](../images/editor-retro-world.png)

Objekt-Inspector bei derselben Fenstergröße:

![Breites Editorfenster](../images/editor-resize-wide.png)

Kleines Fenster, 800 × 480: alle Bedienbereiche bleiben sichtbar.

![Kleines Editorfenster](../images/editor-resize-small.png)

Hohes Fenster, 900 × 1000: längere Listen und 3D-Ansicht.

![Hohes Editorfenster](../images/editor-resize-tall.png)

Startseite im hohen Fenster, 900 × 1000: zentrierte, bedienbare Projektwahl.

![Startseite im hohen Fenster](../images/editor-start-tall.png)

## Regressionstest und manuelle Abnahme

```sh
ctest --test-dir build -L unit --output-on-failure
# CMake-Build mit -DFUHGL_LINUX_BACKEND=EGL vorausgesetzt:
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  python3 tools/editor/smoke.py ./build/fuhgame_editor examples/editor_demo build/editor-screenshots
./build/fuhgame_editor examples/editor_demo --size 1600 720 --screenshot wide.ppm
```

`editor_window_test` prüft ohne GL-Kontext unterschiedliche Größen und
HiDPI-Verhältnisse, Hover/Klick/Scrollen unmittelbar nach einer Änderung,
Minimieren/Wiederherstellen und die Adressierung der Panelgrenzen. Der
Editor-Smoke-Test rendert mehrere Formate und überprüft Drag-and-drop in der
erweiterten und verkleinerten Ansicht, Hilfe, Projekterstellung und die
Weltkoordinate unter der Viewportmitte über verschiedene Seitenverhältnisse.
`editor_style_test` prüft zusätzlich Schriftanpassung, begrenzte Zeilenhöhen,
wiederholte Resize-Zyklen ohne Drift, Scrollposition, Klicks auf die neu
angeordneten Widgets und Dropdown-Auswahl am Fensterrand.

Die Screenshots sind Offscreen-Aufnahmen mit Mesa; sie ersetzen keine
Abnahme der nativen Fensterereignisse unter Windows, macOS, X11 oder Wayland
und auf Raspberry Pi. Manuell: das Fenster während der Mausbedienung mehrfach
ändern, über Schaltflächen und Listen fahren, klicken/scrollen, Bausteine
ablegen, Hilfe öffnen/schließen und minimieren/wiederherstellen. Bei HiDPI auch
zwischen Bildschirmen mit unterschiedlicher Skalierung wechseln.
