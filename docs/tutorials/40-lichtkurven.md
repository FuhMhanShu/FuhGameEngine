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

Die CI-Abnahme vergleicht echte Vorschau-Viewportpixel der dunklen und
hellen Phase sowie die gespeicherte Player-Darstellung. Originale
Screenshots werden nach dem erfolgreichen Code-Lauf ergänzt.
