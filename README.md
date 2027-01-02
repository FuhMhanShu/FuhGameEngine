# FuhGameEngine

Mit FuhGameEngine baust du deine eigenen 3D-Spiele. Im **Editor** stellst du Dinge in eine
Welt, lässt Dungeons (Höhlen mit vielen Räumen) automatisch bauen oder holst echte Orte
aus der Landkarte. Mit einem Klick auf **Spielen** läufst du sofort selbst durch dein Level. Mit **Spielregeln**
zählst du Punkte, stoppst die Zeit und entscheidest, wann man gewinnt oder verliert; **Figuren**
bewachen dein Level, und **Spielstände** merken sich, wie weit du bist.

![Der Editor](docs/images/tutorial/editor-ueberblick.png)

## Los geht's

1. **Programm bauen** (einmalig, siehe unten).
2. **Editor starten:**

   ```sh
   ./build/fuhgame_editor
   ```

   Auf der Startseite legst du ein neues Spiel an oder öffnest ein Beispiel.
3. **Tutorial 1 lesen:** [Den Editor kennenlernen](docs/tutorials/01-editor-kennenlernen.md).

Im Editor hilft dir jederzeit der Knopf **Hilfe** oben rechts.

## Tutorials

| Nr. | Was du lernst |
| --- | --- |
| [1](docs/tutorials/01-editor-kennenlernen.md) | Den Editor kennenlernen: Was ist wo? |
| [2](docs/tutorials/02-erstes-level.md) | Dein erstes Level: Dinge hinstellen, verschieben, drehen, löschen |
| [3](docs/tutorials/03-spielen.md) | Spielen: dein Level ausprobieren |
| [4](docs/tutorials/04-dungeon-bauen.md) | Einen Dungeon bauen lassen |
| [5](docs/tutorials/05-raeume-gestalten.md) | Räume gestalten und Dinge in Räume setzen |
| [6](docs/tutorials/06-dinge.md) | Dinge aus der Epoche: Möbel, Türen, Werkzeug, Kisten, Lampen |
| [7](docs/tutorials/07-baelle-und-ausloeser.md) | Bälle und Kisten, die fallen, und Auslöser, die etwas melden |
| [8](docs/tutorials/08-echte-orte.md) | Echte Orte aus der Landkarte holen |
| [9](docs/tutorials/09-eigenes-projekt.md) | Ein eigenes Projekt anlegen |
| [10](docs/tutorials/10-befehle.md) | Befehle für Profis (und für KI-Helfer) |
| [11](docs/tutorials/11-mechaniken-und-ziele.md)–[23](docs/tutorials/23-scharniere-und-dominos.md) | Physik: Gelenke, Motoren, Plattformen, Federn, Materialien, Prüfen und drei Beispiel-Parcours |
| [24](docs/tutorials/24-spielregeln.md) | Spielregeln: Punkte, Zeit, gewinnen und verlieren |
| [25](docs/tutorials/25-spielstaende.md) | Spielstände speichern und laden |
| [26](docs/tutorials/26-figuren.md) | Wachen, Jäger und Wächter, die dich suchen |
| [27](docs/tutorials/27-weitergeben.md) | Dein Spiel als Ordner weitergeben, der ohne Editor läuft |
| [28](docs/tutorials/28-mehrere-level.md) | Mehrere Level, Gegenstände und Leben |
| [29](docs/tutorials/29-effekte-ausprobieren.md) | Partikeleffekte und Licht ausprobieren |
| [30](docs/tutorials/30-feuer-rauch-regen.md) | Feuer, Rauch und Regen |
| [31](docs/tutorials/31-effekt-assets.md) | Effekt-Assets und der Importcache |
| [32](docs/tutorials/32-effekt-pool.md) | Effekte mehrfach starten |
| [33](docs/tutorials/33-effekt-bearbeiten.md) | Effekte bearbeiten und speichern |
| [34](docs/tutorials/34-effekt-inspektor.md) | Effekte ohne Befehle bearbeiten |
| [35](docs/tutorials/35-effekt-vorlagen.md) | Eigene Effekte aus Vorlagen |
| [36](docs/tutorials/36-effekt-schichten.md) | Eigene Effektschichten bauen |
| [37](docs/tutorials/37-effekt-vorschau.md) | Effekte live ausprobieren |
| [38](docs/tutorials/38-effekt-zeitachse.md) | Effekte in Phasen aufteilen |
| [39](docs/tutorials/39-effekt-scrubbing.md) | Zu einer Effektphase springen |
| [40](docs/tutorials/40-lichtkurven.md) | Licht sanft pulsieren lassen |
| [41](docs/tutorials/41-emissionskurven.md) | Funken langsam ansteigen lassen |
| [42](docs/tutorials/42-partikelgroesse.md) | Funken über ihre Lebenszeit schrumpfen lassen |
| [43](docs/tutorials/43-partikeldeckkraft.md) | Partikel sanft ein- und ausblenden |
| [44](docs/tutorials/44-partikelfarbe.md) | Partikelfarbe über die Lebenszeit |
| [45](docs/tutorials/45-spawn-bursts.md) | Funken auf einen Schlag |
| [46](docs/tutorials/46-ribbon-pfade.md) | Pfadpunkte für Ribbon-Effekte |
| [47](docs/tutorials/47-quest-bedingungen.md) | Eine Quest mit verzweigten Bedingungen bauen |
| [48](docs/tutorials/48-quest-actions.md) | Eigene Quest-Action registrieren (C++-SDK) |
| [49](docs/tutorials/49-quest-gespraeche.md) | Quests mit Gesprächen, Entscheidungen und Folgen |
| [50](docs/tutorials/50-quest-graph.md) | Eine Quest als Graph bauen und testen |
| [51](docs/tutorials/51-quest-modul.md) | Eigene Ereignisse, Aktionen und Entscheidungen für Quests (C++) |
| [52](docs/tutorials/52-animation-marker.md) | Funken beim Hammerschlag: Marker an Animationen |
| [53](docs/tutorials/53-effekt-budget.md) | Viele Effekte, trotzdem flüssig |
| [54](docs/tutorials/54-bewegte-spuren.md) | Eine Spur hinter Hammer, Pfeil und Schwert |
| [55](docs/tutorials/55-zwischenszenen.md) | Eine Zwischenszene |
| [56](docs/tutorials/56-effekt-dateien.md) | Eigene Bilder, Modelle und Klänge im Effekt |
| [57](docs/tutorials/57-quest-uebersicht.md) | Alle Quests im Überblick, Vorlagen und Regeln |
| [58](docs/tutorials/58-szenen-editor.md) | Eine Zwischenszene im Editor bauen |
| [Glossar](docs/tutorials/glossar.md) | Was bedeutet welches Wort? |

Alle Seiten im Überblick: [Dokumentation](docs/README.md).

## Programm bauen

Das musst du nur einmal machen. Du brauchst CMake (ab 3.20), einen C++-Compiler und Git.
Öffne ein Terminal im Ordner `FuhGameEngine` und tippe:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
```

Das dauert beim ersten Mal ein paar Minuten, weil die Grafik-Bibliotheken mit heruntergeladen
werden. Danach liegen die Programme im Ordner `build`:

| Programm | Wofür |
| --- | --- |
| `fuhgame_editor` | Der Editor zum Bauen |
| `fuhgame_player` | Spielt ein fertiges Projekt ohne Editor, z. B. `./build/fuhgame_player examples/treasure_hunt` |

Für den Editor braucht dein Computer OpenGL 3.3, für den Player reicht OpenGL 3.1
(z. B. Raspberry Pi 5).

## Für Entwickler

Wie die Engine innen funktioniert, wie man sie prüft und in eigenen C++-Code einbaut:
[Entwickler-Seite](docs/entwickler.md).

**Lizenz.** [PolyForm Noncommercial 1.0.0](LICENSE): kostenlos für Privatleute, Schulen und andere nichtkommerzielle
Nutzung. Wer damit Geld verdienen will, braucht eine kostenpflichtige Lizenz: [Wer darf was?](LICENSING.md)
Für FuhGlGraphics und FuhGLCore gilt dasselbe. [Abhängigkeiten und Attribution](THIRD_PARTY.md)

Powered by FuhGameEngine by FuhMhanShu · [FuhGameEngine](https://github.com/FuhMhanShu/FuhGameEngine)

Powered by FuhGlGraphics by FuhMhanShu · [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics)
