# 40. Licht sanft pulsieren lassen

Eine Lichtschicht kann langsam aufleuchten und wieder ausklingen, etwa für
ein Lagerfeuer, eine Warnlampe oder eine magische Aufladung. Öffne ein
registriertes Effektrezept im Effekte-Reiter und wähle seine Lichtschicht.
Klicke **Lichtkurve**. Die Kurvenseite zeigt die relative Lichtstärke
(senkrecht) über das Zeitfenster der gewählten Lichtschicht (waagerecht).

## Ohne Befehle: Lichtpuls und eigene Punkte

1. Klicke **Lichtpuls**. Die Kurve beginnt dunkel, erreicht zur Mitte die
   volle Stärke und wird am Ende wieder dunkel. **Konstant** entfernt die
   Kurve und stellt die gleichbleibende Stärke wieder her.
2. Wähle mit **Voriger Punkt** oder **Nächster Punkt** einen Stützpunkt.
   Der helle Punkt in der Grafik zeigt die Auswahl. Ändere die Werte
   **Zeit** und **Stärke** (0 bis 1) und klicke **Punkt übernehmen**.
   Der Anfang bleibt bei Zeit 0 und das Ende bei Zeit 1; ihre Stärke
   kannst du ändern.
3. **Punkt hinzufügen** setzt einen neuen Punkt in die Mitte des nächsten
   Intervalls (am Ende in das vorherige). Die Kurve ändert dabei zunächst
   nicht ihre Form. **Punkt entfernen** verbindet die Nachbarpunkte;
   die beiden Endpunkte bleiben erhalten. Bei 16 Punkten ist Schluss.
   Zeitpunkte dürfen sich nicht überschneiden oder vertauschen.
4. **Vorschau starten** öffnet die Bühne. **Vorschau Pause/Weiter**,
   **Springen (s)** und **Vorschau Stopp** funktionieren wie in
   [Tutorial 39](39-effekt-scrubbing.md). Gib zum Springen Sekunden der
   gesamten Effektzeit ein, nicht die normierte Punktzeit. Die senkrechte
   Markierung im Diagramm zeigt die Vorschauposition innerhalb der Schicht.
5. Mit **Effekt zurück** und **Effekt wiederholen** änderst du jeweils
   einen Schritt. Erst **Effekt speichern** schreibt das Rezept.
   **Zurück zu Effekten** lässt den Entwurf geöffnet.

Das Diagramm ist eine Anzeige; die Punkte werden mit den Eingabefeldern
und Schaltflächen bearbeitet (kein Ziehen mit der Maus). Nicht übernommene
Feldeingaben werden beim Punktwechsel verworfen. Ungültige Änderungen
verändern weder die Kurve noch die Rezept-Historie.

Die folgenden Originalaufnahmen stammen aus dem erfolgreichen
[PR-Workflow 51894002725](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51894002725).
Die grafisch bearbeitete Kurve besitzt vier Stützpunkte, einschließlich
des ausgewählten Punkts bei Zeit 0,75 und Stärke 0,25. Für die ersten
beiden Aufnahmen wurde die Partikelschicht im Entwurf ausgeblendet
(durch Entfernen); im gespeicherten Rezept bleibt sie erhalten.

**Vorschau bei 0 Sekunden – dunkel:**

![Grafische Lichtkurve mit dunkler Vorschau](../images/tutorial/vfx-curve-ui-dark.png)

**Vorschau bei 4 Sekunden – volle Lichtstärke:**

![Grafische Lichtkurve mit Zeitmarkierung und beleuchteter Bühne](../images/tutorial/vfx-curve-ui-peak.png)

**Player nach dem Speichern des grafisch bearbeiteten Rezepts:**

![Das gespeicherte Rezept mit beiden Effekten im Player](../images/tutorial/vfx-curve-ui-player.png)

Der GUI-Smoke prüft echte Punktbearbeitung, Ablehnung einer ungültigen
Punktreihenfolge, Undo/Redo, Springen in der Vorschau, die unveränderten
Dateien vor dem Speichern sowie die gesicherte Kurve und die Player-Pixel.

## Dieselbe Lichtkurve über Konsole oder MCP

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
[Tutorial 41](41-emissionskurven.md) zeigt die erste Partikelkurve: die Geburtenrate.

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
