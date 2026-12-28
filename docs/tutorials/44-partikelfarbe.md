# Tutorial 44: Partikelfarbe über die Lebenszeit

Funken können beispielsweise mit ihrer ursprünglichen Farbe starten und
beim Abkühlen einzelne Farbkanäle verlieren. Die Farbkurve arbeitet über
das individuelle Alter jedes Partikels: 0 ist die Geburt, 1 das
Lebensende. Sie verändert weder die Deckkraft noch Größe oder Bewegung.

## Mit der Maus

1. Öffne ein registriertes Funkenrezept im Reiter **Effekte** und wähle
   seine Partikelschicht. **Farbkurve** öffnet die gemeinsame Kurvenseite.
2. **Rot ausblenden** setzt drei Punkte: Rot nimmt bis zur Lebensmitte
   ab; Grün und Blau bleiben unverändert. **Konstant** entfernt diese
   RGB-Kurve und erhält alle anderen Kurven und Parameter.
3. Wähle **Rot (R)**, **Grün (G)** oder **Blau (B)**. Die Textbeschriftung
   am Eingabefeld und Punkt zeigt den aktuell bearbeiteten Kanal.
   Die Linie zeigt dessen Verlauf. Jeder Faktor liegt zwischen 0
   (kein Anteil dieses Kanals) und 1 (unverändert).
4. Wähle einen Punkt, ändere den Faktor oder die gemeinsame Alterszeit
   und drücke **Punkt übernehmen**. **Punkt hinzufügen** interpoliert
   alle drei Kanäle zwischen zwei Punkten; innere Punkte lassen sich
   entfernen. Erster und letzter Zeitpunkt bleiben fest.
5. Starte die Vorschau, pausiere und springe zu einer Zeit in Sekunden.
   Die einzelnen Partikel können dabei unterschiedlich alt sein.
   **Effekt zurück/wiederholen** arbeitet in derselben Rezept-Historie.
   Erst **Effekt speichern** schreibt die Rezeptdatei. Beim erneuten
   Öffnen sind die Punkte erhalten; eine neue Play-Sitzung benutzt das
   gespeicherte Rezept.

## Experten: gemeinsamer validierter Befehl

In der Konsole oder per MCP bei geöffnetem Rezept (hier Schicht `sparks`):

```text
effect_patch_layer {"layer":"sparks","changes":{"colorOverLife":[[0,1,1,1],[0.5,0,1,1],[0.75,0.125,1,1],[1,0,1,1]]}}
```

Jeder Schlüssel ist `[Alter, Rot, Grün, Blau]`. Zwei bis 16 Schlüssel,
alle Werte endlich und zwischen 0 und 1, feste Endpunkte 0 und 1,
streng aufsteigende und auch als Float unterscheidbare Zeitpunkte
mit normaler Intervallbreite. `[]` oder ein fehlendes Feld ist neutral;
das Feld ist nur auf Partikelschichten gültig. Andere Kanalwerte bleiben
beim Bearbeiten eines Kanals exakt erhalten. Die Zeit gilt hingegen
für alle drei Kanäle. Nicht übernommene Eingaben werden beim Wechsel
von Punkt oder Kanal verworfen.

RGB ist ein Multiplikator auf das bisherige Shading, keine neue
absolut gesetzte Farbe: Ein Faktor kann einen nicht vorhandenen
Farbanteil nicht erzeugen. Schwarz addiert nichts bei additiver
Mischung, ist aber bei Alpha-Mischung nicht notwendigerweise unsichtbar.
Für echtes Ausblenden dient die [Deckkraftkurve](43-partikeldeckkraft.md).

## Nachweis

Die gemeinsame Runtime von Editor und Player nutzt die vorhandene
Graphics-Farbkurve aus [FuhGlGraphics #228](https://github.com/FuhMhanShu/FuhGlGraphics/pull/228)
(CPU/GPU, Forward/Deferred). Der [Code-CI-Lauf](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52072285441)
war auf allen vier Plattformen erfolgreich. Beim Vergleich derselben
Partikelphase bei 1 s im tatsächlichen Editor-Viewport sank Rot in
38.323 Pixeln; kein Rotwert stieg, Grün und Blau blieben unverändert.
Der Smoke prüfte auch Undo/Redo, Speichern, erneutes Öffnen, den Player
und unveränderte Level-, Manifest- und Originalrezeptdateien.
Die gespeicherte Kurve entspricht exakt dem obigen Befehl.

Originalaufnahmen aus dem erfolgreichen CI-Artefakt, pixelgleich mit
den jeweiligen PPM-Framebuffern:

![Editor: unveränderte Farbkurve bei 1 s](../images/tutorial/vfx-color-ui-full.png)

![Editor: Rot reduziert bei 1 s](../images/tutorial/vfx-color-ui-tinted.png)

![Player: gespeicherte Farbkurve, unabhängiger blauer Effekt rechts](../images/tutorial/vfx-color-ui-player.png)

Keine neue Raspberry-Pi- oder Performance-Messung.

**Weiter:** [Funken auf einen Schlag (Tutorial 45)](45-spawn-bursts.md)

**Zurück:** [Alle Tutorials](../README.md)
