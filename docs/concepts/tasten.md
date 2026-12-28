# Freie Tasten

Ein Spiel nennt in `game.json` seine Tasten, die Engine macht daraus die Menüseite „Steuerung“:

```json
"controls": [
  {"key": "n", "title": "control.night"},
  {"key": "f5", "title": "control.save"}
]
```

`key` ist die Taste am Anfang, `title` ein Text oder der Schlüssel eines [Textes](texte.md). Höchstens 32 Einträge, jede Taste einmal.
Ohne `controls` gibt es die Seite nicht, und alles bleibt, wie es ist.

## So wirkt es

- **Module, Kamera und Player fragen weiter nach der ersten Taste.** Legt jemand „Nacht“ von N auf P, kommt bei P weiterhin `key.n` an. Am Spielcode ändert sich nichts.
- Eine vergebene Taste **tauscht**: Nie bleibt eine Aktion ohne Taste, nie liegen zwei auf einer.
- Die Wahl steht in `controls.cfg` neben den Spielständen.
- Tastenbilder in der gezeichneten Anzeige zeigen von selbst die gewählte Taste.
- In Texten steht `{key:n}` statt „N“: „Starte die Nacht mit {key:n}“.
- **Esc, Enter und F11** bleiben fest, damit das Menü immer bedienbar ist. Auch die Pfeiltasten führen im Menü immer.

Namen: `a` bis `z`, `0` bis `9`, `f1` bis `f12` (ohne `f11`), `space`, `tab`, `left`, `right`, `up`, `down`, `home`, `end`, `pageup`, `pagedown`, `insert`, `delete`,
`backspace`, `leftshift`, `rightshift`, `leftcontrol`, `rightcontrol`, `leftalt`.

Ansehen: `fuhgame_player PROJEKT --menu controls --once --screenshot bild.ppm`.

## Gamepad

```json
{"key": "f", "title": "ability.whirl", "pad": "x"},
{"key": "x", "title": "ability.bladestorm", "pad": "leftbumper+x"}
```

| Fest | Wirkung |
| --- | --- |
| Linker Stick | geht mit der Figur, ohne Figur verschiebt er die Kamera |
| Rechter Stick | bewegt den Zeiger; mit gehaltenem linken Trigger dreht und zoomt er die Kamera |
| A | klickt, gehalten wie die linke Maustaste |
| Start | Menü. Dort: Kreuz oder linker Stick wählt, A nimmt, B geht zurück |

Alles andere vergibt das Spiel mit `pad`: `b`, `x`, `y`, `leftbumper`, `rightbumper`, `righttrigger`, `back`, `leftstick`, `rightstick`, `up`, `down`, `left`, `right`,
oder ein Knopf zusammen mit einem gehaltenen Bumper. Ungültige Namen bleiben ohne Wirkung, doppelte lehnt das Laden ab.
Wer zum Controller greift, sieht dessen Knöpfe in Texten und Anzeige; ein Griff zu Maus oder Tastatur stellt zurück.
Die Logik steht rein in `runtime::PadPilot`, das Auslesen in FuhGLCore (`fuhgl::Gamepads`).
Im Test hält `--pick pad:LX/LY/RX/RY/KNÖPFE:TICKS` einen gedachten Controller, `KNÖPFE` sind die Bits von `fuhgl::PadState`.

## Offen

Controller-Knöpfe im Menü ändern, Rütteln, Maustasten. Buchstaben folgen der Belegung, die FuhGLCore vom System bekommt.
