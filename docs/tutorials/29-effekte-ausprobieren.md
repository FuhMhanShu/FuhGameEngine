# Tutorial 29: Partikeleffekte und Licht ausprobieren

Funken können eine Szene zum Leuchten bringen. Das Beispiel
`examples/vfx_demo` enthält zwei einfache Effekt-Rezepte: warme Glut und
einen blauen magischen Funkenstrom. Beide beleuchten die Umgebung wirklich.

![Zwei Partikeleffekte mit warmem und kühlem Punktlicht im echten Player-Framebuffer](../images/tutorial/vfx-player.png)

## Im Editor

1. Öffne `examples/vfx_demo` und klicke **Spielen**.
2. Tippe den folgenden Befehl in die Konsole unten und klicke **Ausführen**:

   `game_effect_start {"asset":"embers","position":[-1.6,0.55,-5]}`

3. Starte den zweiten Effekt auf dieselbe Weise:

   `game_effect_start {"asset":"magic","position":[1.6,0.55,-5]}`

4. Klicke **Pause**, um das Bild einzufrieren, **Weiter** zum Fortsetzen oder
   **Stopp**, um die Effekte und das Spiel zu beenden.

![Zwei gleichzeitig gerenderte Partikelschichten und Licht auf dem Editor-Raster](../images/tutorial/vfx-editor.png)

Die Beispielpositionen gehören nur zur Werkstatt. Du kannst jedes registrierte
Rezept an beliebigen XYZ-Koordinaten starten. Mit `game_state` siehst du die
Anzahl aktiver Effekte. Die Startantwort enthält `effectHandle`; damit lassen
sich einzelne Effekte verschieben oder stoppen. Beispiel für einen zurückgegebenen
Slot 0 mit Generation "1":

```text
game_effect_move {"slot":0,"generation":"1","position":[-1.6,1,-4]}
game_effect_stop {"slot":0,"generation":"1"}
```

Verwende immer die tatsächlich zurückgelieferte Generation. Dieselben Befehle
stehen einer KI über MCP zur Verfügung. Beim Beenden eines Testspiels wird
nichts im Level oder Spielstand gespeichert.

## Im eigenständigen Player

Vom Repository aus (ggf. Pfad zum gebauten Player anpassen):

```sh
fuhgame_player examples/vfx_demo --effect embers -1.6 0.55 -5 --effect magic 1.6 0.55 -5
```

Die optionale Startvorschau gilt für den ersten Lauf. Mehrere
`--effect ASSET X Y Z`-Argumente sind möglich. Ein Neustart oder Levelwechsel
entfernt die temporären Instanzen.

## Eigene Farben und Zeiten

In `examples/vfx_demo/effects` liegen die beiden JSON-Rezepte. Du kannst die
Farbwerte (Rot, Grün, Blau, Alpha), Größe, Intensität und Zeitfenster frei
ändern. Ein eigenes Rezept wird wie andere Assets im Projektmanifest unter
einer eigenen ID registriert. Die Wirkung bleibt unabhängig davon, ob dein
Spiel ein Abenteuer, ein Plattformspiel oder ein Aufbauspiel ist.

Das ist die erste echte Laufzeitdarstellung, noch kein grafischer
Effekt-Baukasten. [Tutorial 30](30-feuer-rauch-regen.md) zeigt zusätzliche Flammen-, Rauch- und
Regenparameter. Texturen, Trails, Sound und automatische Spielereignisse
folgen in weiteren Schritten.
