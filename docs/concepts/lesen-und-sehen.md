# Lesen und Sehen

Jedes Spiel bekommt im Menü die Seite „Lesen und Sehen“, ohne etwas dafür zu tun:

| Schalter | Wirkung | Anfang |
| --- | --- | --- |
| Größe der Anzeige | Schrift, Knöpfe und Tafeln zusammen auf 100, 115 oder 130 % | 100 % |
| Blau und Orange | Gut und Schlecht in Blau und Orange statt Grün und Rot, auch beim Bauplatz unter der Maus; die Wegpfeile der Gegner werden gelb | aus |
| Helle Blitze | aus: Gewitter leuchtet nicht mehr auf, der Donner bleibt; [Licht von Effekten](effekt-budget.md#helle-blitze-aus) flackert nicht | an |
| Kamerareaktionen | aus: kein kurzer Bildversatz bei sichtbaren Treffern, wenn das Spiel ihn anfordert | an |
| Trefferpause | aus: keine kurze Pose-Unterbrechung bei angeforderten Treffern | an |

Die Wahl steht in `comfort.cfg` neben den Spielständen. Unter dem gewählten Eintrag steht ein Satz, was er bewirkt. Das gilt auch für die Seite „Grafik“.

## Einstellungen auf einer Seite

Hat ein Spiel mehr als drei Einträge für Einstellungen (Ton, Musik, Grafik, Steuerung, Sprache, Lesen und Sehen), stehen sie zusammen unter
„Einstellungen“. Bei weniger bleiben sie einzeln im Menü. „Zurück“, Esc und B am Gamepad gehen immer genau eine Seite zurück.

## Was ein Spiel beachten muss

- **Farben aus dem Stil nehmen:** `HudStyle::good` und `HudStyle::danger` tauscht die Engine. Eigene Farben für Gut und Schlecht in der Welt holt ein Modul
  mit `hud::fitLight(passt)` aus `#include <fuhgame/hud/comfort.hpp>`.
- **Nie nur Farbe:** Jede wichtige Angabe braucht zusätzlich ein Zeichen, einen Text oder eine Form.
- **Eigene helle Blitze** eines Spiels fragen `hud::comfort().flashes`.
- `HudStyle::size` des Spiels gilt weiter, die Wahl des Spielers kommt dazu.

Tafeln (`GameHud::board`) wachsen höchstens auf 115 %: Sie füllen das Fenster schon, und größere Marken würden sich verdecken. Zu lange Namen neben einer
Marke werden bis zur nächsten Marke verkleinert.

## Ansehen

`fuhgame_player PROJEKT --menu comfort --once --screenshot bild.ppm` zeigt die Seite, `--menu settings` die Einstellungen.
`--comfort textsize=130,clearcolours=on,flashes=off,camerareactions=off,hitstop=off` gilt für diesen einen Start.

## Grenzen

Die vier Einstellungen machen ein Spiel nicht für alle zugänglich: Es gibt keine Sprachausgabe der Menüs, und ob Farben und Größen ausreichen, haben noch keine
Betroffenen geprüft. Die Menüs selbst sind schon groß und wachsen nicht mit, auch nicht die kleinen Zeilen am unteren Rand des Startbilds.
