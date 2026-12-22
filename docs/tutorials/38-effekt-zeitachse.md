# 38. Effekte in Phasen aufteilen

Ein Effekt kann erst funken, dann leuchten und zum Schluss ganz verschwinden.

1. Öffne im Reiter **Effekte** ein Rezept und klicke **Zeitachse**.
2. Trage die gesamte **Dauer (s)** ein, zum Beispiel 10. Das Kästchen
   **Wiederholen** lässt den Effekt von vorne beginnen. Klicke **Dauer übernehmen**.
3. Wähle eine Schicht in der Liste. Für Funken trage als Start 0.25 und
   als Ende 2 ein, für Licht zum Beispiel Start 2.5 und Ende 4.
   Klicke nach jeder Eingabe **Zeitfenster übernehmen**.
   Der Balken zeigt, wann die ausgewählte Schicht aktiv ist; weitere
   Schichten erreichst du über die scrollbare Liste. Der dünne helle Strich
   zeigt während der Vorschau die aktuelle Position.
4. **Vorschau starten** zeigt deinen Entwurf auf der 3D-Bühne. Mit
   **Vorschau Pause/Weiter** kannst du den Ablauf anschauen. Änderungen
   starten die Vorschau wieder bei null; die Pause bleibt erhalten.
5. Mit **Effekt zurück/wiederholen** kannst du deine Änderungen testen,
   mit **Effekt speichern** übernimmst du sie für den nächsten Player-Start.

Die Dauer muss zwischen 0.001 und 600 Sekunden liegen. Start und Ende einer
Schicht liegen innerhalb der Dauer, Ende muss größer als Start sein. Wenn du
die Dauer verkürzen möchtest, kürze erst die betroffenen Endzeiten; der
Editor schneidet keine Schichten automatisch ab. Eine Schicht ist ab Start
bis ausschließlich Ende aktiv. Die Reihenfolge der Balken ist nicht die
Render-Reihenfolge. Die Balken sind eine Übersicht, kein Drag-Regler. Zum gezielten Springen siehe [Tutorial 39](39-effekt-scrubbing.md).

## Für Profis und KI

Die gleichen Befehle funktionieren in der Konsole und über MCP:

```text
effect_open {"asset":"embers"}
effect_set_timeline {"duration":10,"loop":false}
effect_patch_layer {"layer":"sparks","changes":{"start":0.25,"end":2}}
effect_patch_layer {"layer":"glow","changes":{"start":2.5,"end":4}}
effect_preview_start
effect_preview_pause {"paused":true}
effect_preview_step {"ticks":45}
effect_save
```

Diese Kennungen stammen aus der Beispielwerkstatt; nutze in anderen
Projekten deren eigene stabile Kennungen. Zeitfenster verwenden die gleiche
feste Runtime wie Player und Vorschau; Werte werden bei deren Simulationstakt
sichtbar. Zeitangabe zum Springen: [Tutorial 39](39-effekt-scrubbing.md). Freie Kurven und Ausklingphasen folgen.

Die automatisierte Abnahme prüft echte GUI-Eingaben, Ablehnung ungültiger
Verkürzung, Historie, zwei getrennte Vorschauphasen und den gespeicherten
Player-Effekt. Die Originalbilder stammen aus dem erfolgreichen [PR-Workflow 50981721255](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/50981721255) (Editor-/Player-Smoke auf Ubuntu).

**Funkenphase (0.25–2 s):**

![Zeitachse mit Funkenphase](../images/tutorial/vfx-timeline-editor.png)

**Separate Lichtphase (2.5–4 s):**

![Zeitachse mit Lichtphase](../images/tutorial/vfx-timeline-light.png)

**Gespeicherter Effekt im Player:**

![Zwei Effekte im Player](../images/tutorial/vfx-timeline-player.png)
