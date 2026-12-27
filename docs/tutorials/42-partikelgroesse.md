# 42 – Funken über ihre Lebenszeit schrumpfen lassen

**Ziel:** Du lässt einzelne Funken kleiner werden, ohne die Geburt neuer
Funken zu ändern. Du brauchst ein gespeichertes Effekt-Rezept mit einer
Partikelschicht (z. B. aus [Tutorial 35](35-effekt-vorlagen.md)).

## 1. Die Größenkurve auswählen

1. Öffne im Effekte-Reiter ein registriertes Rezept, dann die Partikelschicht.
2. Drücke **Größenkurve** und **Schrumpfen**. Jedes Partikel startet mit
   voller Größe und schrumpft bis zum eigenen Lebensende.
3. Starte die Vorschau, pausiere sie und springe z. B. auf 1 Sekunde.
   Die vorhandenen Funken sind unterschiedlich alt und deshalb unterschiedlich groß.
4. Drücke **Konstant**, um nur die Größenkurve zu entfernen. Vergleiche am
   selben Vorschauzeitpunkt. Mit **Effekt zurück** holst du die Kurve zurück.

## 2. Eigene Punkte

Wähle einen Punkt und gib unter **Alter** bzw. **Größe** Werte von 0 bis 1
ein. Die Endpunkte markieren Geburt und Ende der individuellen Lebensdauer.
Setze beispielsweise 0,5 als Alter und 0,25 als Größe: Der Funken hat in
der Mitte seiner Lebensdauer nur noch ein Viertel seiner sonstigen Größe.
Übernimm den Punkt. Füge bei Bedarf weitere Punkte zwischen zwei vorhandenen
ein oder entferne innere Punkte. Insgesamt sind 2 bis 16 Punkte erlaubt.

Die Punkte müssen streng aufsteigende Zeiten haben (auch in der
Float-Darstellung des Shaders). Zu dicht beieinanderliegende Zeiten werden
abgewiesen, nicht stillschweigend verschoben. Die Grafik zeigt keine
globale Vorschaupositionslinie, weil jedes Teilchen ein eigenes Alter hat.

## 3. Speichern und im Spiel verwenden

Mit **Effekt speichern** wird der Rezeptentwurf geschrieben, nicht die
Leveldatei. Beim erneuten Öffnen ist die Größenkurve weiterhin sichtbar.
Der Player nutzt dasselbe Rezept und denselben Renderadapter.

Für Experten, über Konsole/MCP:

```text
effect_patch_layer {"layer":"sparks","changes":{"sizeOverLife":[[0,1],[0.5,0.5],[0.75,0.125],[1,0]]}}
effect_save {}
```

Der Kurvenfaktor multipliziert die gegenwärtige Billboard-Größe inklusive
des bisherigen Wachstums. Null blendet ein Teilchen aus, beendet aber nicht
seine Lebensdauer. Bei Geschwindigkeitsstreifen wird nur die Breite
skaliert. `emissionCurve` wirkt dagegen auf neue Geburten entlang der
Schichtzeit ([Tutorial 41](41-emissionskurven.md)). Beide Kurven können
unabhängig in demselben Rezept stehen.

## 4. Ergebnis der echten Vorschau und im Player

Die beiden Vorschauen zeigen denselben Zeitpunkt (1 s), dieselbe
Partikelrate und dieselbe Simulation, einmal ohne und einmal mit
Größenkurve. Im zweiten Bild sind die älteren Funken kleiner.

![Konstante Partikelgröße bei 1 s](../images/tutorial/vfx-size-ui-full.png)

![Schrumpfende Partikel bei 1 s](../images/tutorial/vfx-size-ui-shrink.png)

![Gespeichertes Rezept im Player](../images/tutorial/vfx-size-ui-player.png)

Die unveränderten Original-PNGs stammen aus dem erfolgreichen
[CI-Lauf](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51978710336)
am Code-Commit `435d0ba`. Der Smoke prüft u. a. den nativen GUI-Editor,
ungültige Punktreihenfolge, Undo/Redo, Speichern und Wiederöffnen, den
identischen Vorschauzeitpunkt, unveränderte Projekt-/Leveldateien und
tatsächliche Player-Pixel. Die drei Bilder stimmen pixelgenau mit ihren
PPM-Framebuffern überein. Das ist keine neue Raspberry-Pi- oder
Performance-Messung.

**Weiter:** [43 – Partikel sanft ein- und ausblenden](43-partikeldeckkraft.md)

**Zurück:** [Alle Tutorials](../README.md)
