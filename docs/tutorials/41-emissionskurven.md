# Tutorial 41 – Funken langsam ansteigen lassen

**Ziel:** Die Funken eines Lagerfeuers beginnen erst nach einer kurzen Pause,
nehmen dann zu und bleiben schließlich auf ihrer normalen Stärke.

## 1. Rezept öffnen

Nutze das vorhandene Beispiel `examples/vfx_demo` in einer Projektkopie.
Öffne im Effekte-Reiter das Rezept **Glut und Funken** (ID `embers`).
Die Partikelschicht heißt `sparks` und dauert im Beispiel acht Sekunden.
Du kannst genauso eine beliebige eigene Partikelschicht bearbeiten.

## 2. Die Geburtenrate ändern

**Einfach:** Wähle die Partikelschicht `sparks` und klicke
**Emissionskurve**. Drücke **Ansteigen**. Die Kurve zeigt zunächst eine
Pause, steigt dann an und bleibt oben. **Konstant** entfernt die Kurve.

**Genauer einstellen:** Wähle mit **Voriger Punkt** bzw. **Nächster Punkt**
einen Punkt, ändere Zeit oder Rate, und klicke **Punkt übernehmen**.
**Punkt hinzufügen** setzt einen interpolierten Zwischenpunkt;
**Punkt entfernen** löscht einen inneren Punkt. Die Zeitwerte der beiden
Endpunkte sind fest. Die Rate ist ein Anteil von 0 bis 1; vorhandene
Partikel werden dadurch nicht plötzlich unsichtbar.

Die Vorlage entspricht dem folgenden Editor-Konsolen- oder MCP-Befehl:

```text
effect_open {"asset":"embers"}
effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[0.25,0],[0.5,1],[1,1]]}}
```

Der erste Wert jedes Punkts bedeutet die Position innerhalb des Schichtfensters
(0 = Anfang, 1 = Ende), der zweite den Anteil der normalen Geburtenrate.
Hier entstehen die ersten zwei Sekunden keine neuen Funken. Zwischen zwei
und vier Sekunden steigt die Rate linear auf 100 Prozent. Danach bleibt sie
bis zum Schichtende konstant. Bereits lebende Partikel werden bei sinkender
Rate nicht entfernt. Die Rate kann das bestehende Partikelbudget nicht erhöhen.

## 3. Abspielen, prüfen und speichern

Starte die Vorschau, pausiere und springe bei Bedarf zu 1 s und 4 s
([Tutorial 39](39-effekt-scrubbing.md)). Für eine isolierte Sicht auf die
Partikel kannst du testweise die Lichtschicht im Entwurf entfernen und dies
anschließend rückgängig machen. **Effekt zurück** und **Effekt wiederholen**
arbeiten mit derselben Rezept-Historie wie die Regler. Erst **Effekt speichern**
schreibt das Rezept; ein neu gestarteter Player liest die gespeicherte Fassung.

Für eine konstante Geburtenrate setze im Patch `"emissionCurve":[]`.
Die grafische Emissionskurvenseite und die bestehende Lichtkurvenseite
([Tutorial 40](40-lichtkurven.md)) verwenden dieselben Punktwerkzeuge und
dieselbe validierte Rezept-Historie. Die Lichtkurve bleibt beim Bearbeiten
der Partikelschicht unverändert.
2 bis 16 Punkte mit Zahlen in 0..1 sind erlaubt; die Zeitwerte müssen streng
steigen und bei 0 bzw. 1 beginnen bzw. enden.

## Bildnachweis

Originalaufnahmen aus dem erfolgreichen [PR-Workflow 51906189071](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51906189071):
Für die beiden Vorschau-Aufnahmen wurde die Lichtschicht nur im Entwurf
entfernt, um die Partikelemission getrennt zu sehen.

**Nach 1 Sekunde – noch keine neuen Funken:**

![Neutrale Vorschau-Bühne ohne Partikel](../images/tutorial/vfx-emission-quiet.png)

**Nach 4 Sekunden – volle Geburtenrate:**

![Orangefarbene Partikel auf der Vorschau-Bühne](../images/tutorial/vfx-emission-peak.png)

**Player – gespeichertes Rezept:** Die orangefarbenen Partikel links
sind in der frühen Phase noch nicht sichtbar, das Licht und der unabhängige
blaue Effekt rechts bleiben erhalten.

![Gespeicherte Emissionskurve im Player](../images/tutorial/vfx-emission-player.png)

Der Smoke-Test prüft die isolierten Partikelphasen, Undo/Redo, unveränderte
Dateien vor Save und die gespeicherte Kurve im Player.

### Grafische Bearbeitung

Für eine zusätzliche Gestaltung füge zwischen den Punkten bei 0,25 und
0,5 einen Punkt ein und setze seine Rate bei 0,375 auf 0,25. Die Vorschau
zeigt weiterhin die Pause bei 1 s und Funken bei 4 s. Der GUI-Smoke prüft
auch falsche Punktreihenfolge, Undo/Redo, Speichern, Wiederöffnen und
Vorschau-/Player-Pixel.

Originalaufnahmen aus dem erfolgreichen [PR-Workflow 51918728686](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51918728686):

**Bei 1 s:** Die Kurvenseite zeigt den eingefügten Punkt (0,375 / 0,25).
Auf der isolierten Bühne sind noch keine Funken zu sehen.

![Grafische Emissionskurve in der ruhigen Phase](../images/tutorial/vfx-emission-ui-quiet.png)

**Bei 4 s:** Dieselbe Kurve erzeugt nun orangefarbene Partikel.

![Grafische Emissionskurve mit sichtbaren Partikeln](../images/tutorial/vfx-emission-ui-peak.png)

**Player:** Das gespeicherte Rezept mit fünf Kurvenpunkten wird neu geladen.
Die Aufnahme zeigt erneut die frühe Phase mit Licht links und dem
unabhängigen blauen Effekt rechts.

![Player mit grafisch bearbeiteter Emissionskurve](../images/tutorial/vfx-emission-ui-player.png)

**Weiter:** [Partikel über ihre Lebenszeit schrumpfen lassen](42-partikelgroesse.md)

**Zurück:** [Alle Tutorials](../README.md)
