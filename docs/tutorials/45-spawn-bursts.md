# Tutorial 45: Funken auf einen Schlag

Eine Emissionskurve regelt, wie schnell neue Partikel entstehen. Ein **Burst**
fordert dagegen einmalig eine bestimmte Anzahl an, zum Beispiel für das
Einschalten einer Maschine, einen Funkenstoß oder einen magischen Impuls.

## Grafisch ausprobieren

1. Öffne dein Funkenrezept unter **Effekte** und wähle die Partikelschicht.
2. Stelle **Partikel/s** auf `0` und klicke **Werte übernehmen**, wenn
   du nur einzelne Stöße sehen möchtest.
3. Öffne **Spawn-Bursts**. Gib bei **Sekunden** `0.5` und bei **Anzahl**
   `160` ein. Klicke **Stoß hinzufügen**. Gib dann `2` Sekunden ein
   und füge einen zweiten Stoß hinzu.
4. Wähle einen Eintrag in der scrollbaren Liste oder mit Voriger/Nächster
   Stoß. **Stoß übernehmen** ändert den gewählten Eintrag, **Stoß entfernen**
   löscht ihn. Doppelte Zeiten, nicht aufsteigende Bearbeitungen und
   Bruchzahlen bei der Anzahl werden abgewiesen.
5. Starte die Vorschau, pausiere und springe auf `0.25` bzw. `0.75` s.
   Mit Effekt zurück/wiederholen und Effekt speichern nutzt du dieselbe
   Historie wie in den anderen Effektseiten.

Neue Einträge werden nach Zeit einsortiert. Die Eingaben allein verändern
nichts; wähle Hinzufügen oder Übernehmen. Jede Änderung ist ein
Historieneintrag, keine neue Runtime. Die Vorschauzeit ist die absolute
Rezeptzeit, die Stoßzeit dagegen relativ zum Schichtstart.

Die Originalaufnahmen stammen aus dem erfolgreichen
[PR-CI-Lauf 52206621903](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52206621903)
(Artifact `editor-screenshots`). Die PNGs sind pixelgleich mit den
jeweiligen echten PPM-Framebuffern. Die grafisch bearbeitete Liste enthält
beide Stöße; bei 0,25 Sekunden ist noch kein Partikel entstanden, bei
0,75 Sekunden ist der erste Stoß sichtbar (15.050 abweichende Farbkanalbytes
im Viewport). Der Viewport nach dem Stoß und das gespeicherte Player-Bild
sind pixelgleich mit dem Konsolen-/MCP-Pfad desselben CI-Laufs.

![Grafische Stoßliste vor der ersten Geburtenanforderung](../images/tutorial/vfx-burst-ui-quiet.png)

![Grafische Stoßliste mit sichtbarem Funkenstoß](../images/tutorial/vfx-burst-ui-peak.png)

![Player mit dem grafisch bearbeiteten und gespeicherten Rezept](../images/tutorial/vfx-burst-ui-player.png)

## Ausprobieren über Konsole/MCP

Öffne im Effekte-Reiter ein registriertes Funkenrezept, zum Beispiel die
`embers`-Vorlage der VFX-Werkstatt, mit einer mindestens drei Sekunden
langen Partikelschicht namens `sparks`. Für eigene Rezepte verwendest du
deren stabile Schicht-ID. Im Konsolen-/MCP-Pfad gibst du

```text
effect_open {"asset":"embers"}
effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[1,0]],"bursts":[[0.5,160],[2,160]]}}
effect_preview_start
effect_preview_pause {"paused":true}
effect_preview_step {"ticks":15}
```

ein. Die kontinuierliche Rate ist null. Nach 0,25 Sekunden ist noch kein
Burst entstanden. Springe in der Zeitachse auf 0,75 Sekunden: der erste
Stoß ist sichtbar. Springe zurück und erneut vor: dieselbe Vorschauzeit
reproduziert die Partikel. In einem Rezept mit Licht bleibt das Licht
unabhängig aktiv; zum isolierten Test kannst du es im ungespeicherten
Entwurf entfernen und anschließend rückgängig machen.

Mit `effect_undo` / `effect_redo` korrigierst du die Änderung; erst
`effect_save` speichert das Rezept. Öffne das gespeicherte Asset im Player
bzw. löse es über eine Spielregel aus. Vorhandene Partikel leben wie bisher.

## Präzise einstellen

- Jedes Paar ist `[Sekunden seit Schichtstart, Anzahl]` (Anzahl 1–4096,
  maximal 16 Einträge in strikt aufsteigender Reihenfolge).
- Zeit null bedeutet beim ersten positiven aktiven Tick. Das Schichtende
  ist exklusiv. Ungültige Werte oder Fenster werden nicht automatisch korrigiert.
- `"bursts":[]` entfernt alle Stoßgeburten. Rate und Emissionskurve
  sind unabhängig; du kannst kontinuierliche Funken und Bursts kombinieren.
- Jeder Loop wiederholt die Bursts. Bei großen Zeitsprüngen werden nur
  die letzten 0,1 Sekunden des finalen aktiven Fensters berücksichtigt.
  Ohne Render-Slot oder bei vollem Partikelbudget gibt es keine Warteschlange.
- Grafische Burst-Liste, Konsole/MCP, Vorschau, Historie und Player
  nutzen dieselbe Validierung und
  bestehende Graphics-Simulation. Die Spielmechanik bleibt unabhängig.

## Nachweis

Der Unit-Test prüft Grenzwerte, JSON-/Dateiroundtrip und Historie, die
gemeinsame Laufzeit prüft Nullzeit, Intervalle, Loop und Replay. Der
Renderer-Smoke prüft echte Farb-/Tiefenpixel bei Rate null; der Editor-Smoke
vergleicht ruhige Phase, Burst, Rücksprung und gespeicherten Player.
Die folgenden Originalaufnahmen stammen aus dem erfolgreichen
[PR-CI-Lauf 52192068015](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52192068015)
(Artifact `editor-screenshots`). Die PNGs sind pixelgleich mit den
jeweiligen echten PPM-Framebuffern. Zwischen ruhiger Phase und Burst
ändern sich 15.050 Farbkanalbytes im 3D-Viewport. Der Rücksprung auf
dieselbe Vorschauzeit liefert ein byteidentisches PNG.

**0,25 Sekunden: noch keine Stoßgeburten.**

![Ruhende Vorschau ohne Partikel](../images/tutorial/vfx-burst-quiet.png)

**0,75 Sekunden: der erste Burst ist sichtbar.**

![Funkenstoß in der neutralen Vorschau](../images/tutorial/vfx-burst-peak.png)

**Player: gespeichertes Rezept, unabhängiger zweiter Effekt.**

![Gespeicherter Burst im Player](../images/tutorial/vfx-burst-player.png)

**Zurück:** [Alle Tutorials](../README.md) · [Partikelfarbe (Tutorial 44)](44-partikelfarbe.md)
