# Tutorial 3: Spielen

Hast du etwas gebaut? Dann probier es aus!

## Im Editor spielen

1. Drück oben **Spielen**.
2. Eine rote Spielfigur erscheint. Die 3D-Ansicht schaut ihr über die Schulter.
3. Steuere sie:

| Taste | Was passiert |
| --- | --- |
| W A S D oder Pfeiltasten | Laufen |
| Leertaste | Springen |
| E | Tür öffnen oder schließen (im Dungeon) |
| C | Kamera wechseln: von hinten, von oben, aus den Augen |
| R | Nach Sieg oder Niederlage neu anfangen ([Tutorial 24](24-spielregeln.md)) |

Mit welcher Kamera dein Level startet, stellst du im Reiter „Spiel“ unten bei **Kamera** ein.

![Die Spielfigur läuft durch das Level](../images/tutorial/spielen.png)

- **Pause** hält das Spiel an. **Weiter** lässt es weiterlaufen.
- **Stopp** beendet das Spiel. Du bist wieder im Bau-Modus.

Gut zu wissen:

- Während du spielst, kannst du nichts umbauen. Erst **Stopp** drücken.
- Das Spiel ändert dein Level nicht. Nach **Stopp** ist alles wie vorher.
- Ohne Welt läufst du auf einer flachen grauen Fläche.
- Im Dungeon startest du im Eingangsraum. Steht eine Tür in der Nähe, zeigt der Editor oben
  „E: Tür auf“ oder „E: Tür zu“.

![Im Dungeon spielen](../images/tutorial/dungeon-spielen.png)

## Ohne Editor spielen

Ein fertiges Projekt kannst du auch mit dem **Player** spielen. Der Player ist das Programm,
das später auch andere Leute bekommen. Speichere vorher im Editor!

```sh
./build/fuhgame_player examples/editor_demo
```

Im Player drehst du die Kamera mit der Maus, das Mausrad zoomt. **R** fängt neu an,
**F5** speichert, **F9** lädt den Spielstand ([Tutorial 25](25-spielstaende.md)). Esc beendet ihn.

Fertige kleine Spiele zum Ausprobieren: `examples/treasure_hunt` (Schatzsuche) und
`examples/night_watch` (Nachtwache).

**Weiter:** [Tutorial 4: Einen Dungeon bauen](04-dungeon-bauen.md)
