# 13 – Freie Kugelgelenke verwenden

Mit einem Kugelgelenk kannst du Körper an einem gemeinsamen Punkt
verbinden, ohne vorzugeben, um welche Achse sie sich drehen. Das eignet
sich unter anderem für frei schwingende Aufhängungen, bewegliche
Ketten, mechanische Glieder und physikalische Rätsel. Die Form der
Bausteine und Levelstruktur entscheiden nicht über die Gelenkart.

## Eine frei schwingende Aufhängung bauen

1. Stelle eine feste Halterung und eine dynamische Kiste in ausreichender
   Höhe mit Platz zum Schwingen auf.
2. Öffne **Spiel → Verbindungen**, wähle beide Körper und
   **Kugelgelenk frei**.
3. Wähle **Selbst bestimmen** und gib den gewünschten Abstand vom
   Mittelpunkt zwischen den Körpern in X/Y/Z (Meter) ein. Die
   rosa Markierung zeigt die Verbindung und ihren Punkt.
4. Drücke **Verbinden** und starte **Spielen**. Durch die Schwerkraft
   schwingt der Körper um den Verbindungspunkt. Er kann in alle drei
   relativen Drehrichtungen rotieren; eine vorgegebene Achse gibt es nicht.
5. Drücke **Stopp**, um zur authored Szene zurückzukehren.

![Frei wählbarer Verbindungspunkt](../images/editor-ball-joint-edit.png)

![Physikalisch schwingende Aufhängung](../images/editor-ball-joint-play.png)

Die Bilder stammen aus dem echten Editor-EGL-Framebuffer. Form, Lage und
Offset sind frei veränderbar. Du kannst einen Körper mit mehreren
Gelenken verbinden und verschiedene Gelenkarten kombinieren. Achte auf
ausreichend Bewegungsfreiheit und plausible Massenverhältnisse;
widersprüchliche Constraints können die Stabilität des Solvers belasten.
Direkt verbundene Körper kollidieren nicht miteinander, alle anderen
Kollisionen bleiben aktiv.

## Reproduzierbares Beispiel per Konsole oder MCP

In einer Kopie von `examples/editor_demo` mit freien IDs:

```text
body_create {"id":"socket","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.6,3,1]}
body_create {"id":"arm","shape":"box","size":[0.65,0.65,0.65],"bounce":0,"translation":[0.4,3,2.2]}
joint_create {"id":"socket-link","a":"socket-1","b":"arm-1","kind":"ball","pivotOffset":[-1,0.5,-0.6]}
project_save
game_play
game_step {"ticks":45}
game_state
game_stop
```

Im Spielzustand zeigt das Gelenk `active:true`. Die Weltpunkte
`pivotA` und `pivotB` bleiben nahe beieinander; ihr Abstand
`pivotErrorMeters` ist ein real gemessener Solverfehler in Metern.
Einzelwinkel und Schieberwege sind hier nicht definiert. Die Körperpose
und das Gelenk bleiben zur Laufzeit getrennt von der gespeicherten
Leveldatei.

**Grenzen:** Dieses Kugelgelenk ist frei und passiv. Es besitzt derzeit
keine Kegel-/Twistbegrenzung und keine Motoren oder Servos. Du kannst
andere Gelenkarten unabhängig davon verwenden. Native Simulation
erfordert Bullet; ohne Bullet lässt sich das Level bearbeiten, jedoch
nicht mit Gelenken spielen.

[Technische Beschreibung](../concepts/physics-engine.md#p38--freie-kugelgelenke) ·
[Zur Tutorial-Übersicht](../README.md)
