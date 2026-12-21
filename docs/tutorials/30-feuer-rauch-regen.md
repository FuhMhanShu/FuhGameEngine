# Tutorial 30: Feuer, Rauch und Regen

In der VFX-Werkstatt gibt es zusätzlich zu Funken zwei fertige Rezepte: ein
Lagerfeuer mit Rauch und einen Regenschauer. Du kannst sie an beliebigen
Positionen starten – ein Zauber ist nicht die einzige Anwendung von Effekten.

![Lagerfeuer mit Rauch und Regenschauer im echten Player](../images/tutorial/vfx-emitter-player.png)

## Im Editor ausprobieren

1. Öffne `examples/vfx_demo` und klicke **Spielen**.
2. Gib in der Konsole `game_effect_start {"asset":"campfire","position":[-1.6,0.55,-5]}` ein und klicke **Ausführen**.
3. Starte `game_effect_start {"asset":"rain","position":[1.6,2.45,-5]}`.
4. Beobachte den Unterschied: Feuer und Rauch steigen auf, Regen fällt nach unten.
   **Pause** hält die Bewegung an, **Stopp** entfernt beide Effekte.

![Die gleichen Rezepte im echten Editor, pausiert](../images/tutorial/vfx-emitter-editor.png)

## Eigene Einstellungen ausprobieren

Beende zunächst das Testspiel. Öffne `effects/rain.vfx.json` im Projektordner
mit einem Texteditor. Unter `emitter` gibt `rate` die Zahl der neuen Teilchen
pro Sekunde an. Ändere 180 beispielsweise auf 90, speichere und öffne das
Testspiel erneut. Der Regen wird dünner. `spawnBox` gibt die halben
Ausdehnungen des Bereichs an. Mit `direction: [0,-1,0]` fallen die Tropfen
nach unten. In JSON schreibst du Dezimalzahlen mit Punkt.

Für Rauch ist `blend: "alpha"` die Mischung, bei der du noch hinter die Wolke
sehen kannst. `grow` bestimmt, wie stark die kleinen Wölkchen wachsen, `wind`
beeinflusst ihre Bewegung. Für Flammen gibt es `flame: true`; für leuchtende
Streifen `streak` (nicht gleichzeitig mit Flammen in derselben Schicht).
[Alle Parameter und ihre zulässigen Bereiche](../concepts/effect-definition.md#partikelspezifische-parameter-vfx-a4)
stehen beim Rezeptformat. Fehlerhafte Werte werden beim Laden abgelehnt.

## Eigenständiger Player

```sh
fuhgame_player examples/vfx_demo --effect campfire -1.6 0.55 -5 --effect rain 1.6 2.45 -5
```

Dies sind dieselben Rezepte und dieselbe Render-Laufzeit wie im Editor.
Die Bilder zeigen den aktuellen Forward-Renderer. Rauch besteht aus
halbtransparenten Billboards, nicht aus einer Volumensimulation. Der
anwenderfreundliche grafische Regler-Baukasten folgt als eigene Etappe.
