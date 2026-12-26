# 40. Licht sanft pulsieren lassen

Eine Lichtschicht kann langsam aufleuchten und wieder ausklingen, etwa für
ein Lagerfeuer, eine Warnlampe oder eine magische Aufladung. Öffne ein
registriertes Effektrezept im Effekte-Reiter und wähle seine Lichtschicht.
Die Kurve wird in diesem Inkrement über die Konsole oder MCP bearbeitet.

## Eine Lichtkurve setzen

In der VFX-Werkstatt heißt das Rezept `embers`, die Lichtschicht `glow`.
Die folgenden Befehle ändern den offenen Entwurf ohne Dateischreibvorgang:

```text
effect_open {"asset":"embers"}
effect_patch_layer {"layer":"glow","changes":{"intensityCurve":[[0,0],[0.25,0],[0.5,1],[1,0]]}}
effect_preview_start
effect_preview_pause {"paused":true}
effect_preview_seek {"seconds":4}
```

Der erste Wert jedes Paars ist die Position im Zeitfenster (0 = Anfang,
1 = Ende), der zweite die relative Lichtstärke (0 = aus, 1 = volle Stärke).
Die Werte dazwischen werden linear berechnet. In diesem Beispiel bleibt
das Licht zunächst dunkel, leuchtet zur Mitte auf und blendet wieder aus.
Bei anderen Rezepten passe die Zeit an das jeweilige Schichtfenster an.

Springe wie in [Tutorial 39](39-effekt-scrubbing.md) zu verschiedenen Zeiten.
`effect_undo` und `effect_redo` funktionieren wie bei anderen Änderungen.
Mit `effect_patch_layer {"layer":"glow","changes":{"intensityCurve":[]}}`
entfernst du die Kurve. Erst `effect_save` speichert den Entwurf; Player
und Editor verwenden danach dieselbe Lichtberechnung.

## Grenzen

2 bis 16 Stützpunkte, streng aufsteigende Positionen mit Endpunkten 0 und 1.
Beide Koordinaten liegen zwischen 0 und 1. Eine Kurve verstärkt das Licht
nicht über die eingestellte Stärke hinaus und ändert kein Gameplay.
Die grafische Kurvenbearbeitung und Kurven für Partikel folgen separat.

## Echte Aufnahme der Lichtphasen

Die Bilder stammen aus dem erfolgreichen [PR-Workflow 51872508161](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51872508161).
Für die ersten beiden Aufnahmen wurde die Partikelschicht nur im Entwurf
entfernt, damit man das Punktlicht allein auf der Vorschau-Bühne sieht.

**Nach 1 Sekunde – das Licht ist aus:**

![Dunkle Lichtphase auf der neutralen Vorschau-Bühne](../images/tutorial/vfx-curve-dark.png)

**Nach 4 Sekunden – das Licht erreicht seine volle Stärke:**

![Orangefarbene Beleuchtung der neutralen Vorschau-Bühne](../images/tutorial/vfx-curve-peak.png)

**Player – das gespeicherte Rezept mit beiden Effekten:**

![Gespeicherte Lichtkurve mit beiden Effekten im Player](../images/tutorial/vfx-curve-player.png)

Der Smoke-Test prüft die tatsächlichen Viewportpixel der zwei Phasen,
das unveränderte Rezept vor dem Speichern und den Pixelvergleich im
Player nach dem Speichern. Level und Manifest bleiben unverändert.
