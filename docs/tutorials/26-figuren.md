# Tutorial 26: Wachen, Jäger und Wächter

Jetzt bekommt dein Level Bewohner. **Figuren** laufen selbst herum, finden ihren Weg um Kisten
und Wände und reagieren auf dich. Fachwort: *NPC* (Nicht-Spieler-Figur).

| Figur | Farbe | Was sie macht |
| --- | --- | --- |
| **Wache** | blau | Läuft zwischen ihrem Platz und einem zweiten Punkt hin und her. Sieht sie dich, läuft sie dir nach. Verliert sie dich, sucht sie dort, wo sie dich zuletzt gesehen hat, und geht dann zurück. |
| **Jäger** | rot | Wartet auf seinem Platz, bis er dich sieht, und verfolgt dich dann. |
| **Wächter** | violett | Bleibt stehen und dreht sich zu dir. |

Figuren sind **Menschen**, die beim Laufen die Beine und Arme bewegen. Jede sieht anders aus,
aber immer gleich, wenn du das Spiel wieder startest (ihr Aussehen hängt an ihrem Namen, z. B.
`watch-1`). Die **farbige Scheibe** unter den Füßen zeigt, was für eine Figur es ist.
Eine Figur schaut immer dorthin, wohin sie geht.

![Nachtwache im Player](../images/tutorial/nachtwache.png)

## Das Beispiel „Nachtwache“

```sh
./build/fuhgame_player examples/night_watch
```

Zwei Wachen laufen über den Hof. Schleich hinter den Kisten an ihnen vorbei zum Feuer. Erwischt
dich eine, hast du verloren. Kisten verdecken die Sicht: Eine Figur sieht dich nur, wenn nichts
dazwischen steht und du nah genug bist.

## Eine Figur hinstellen

1. Klick rechts auf den Reiter **Spiel**.
2. Scroll in der Liste nach unten zu **Wache**, **Jäger** oder **Wächter**.
3. Zieh die Figur in die 3D-Ansicht (oder: anklicken und **In die Mitte stellen**).

![Eine Wache im Editor](../images/tutorial/figur-editor.png)

Bei einer Wache steht ein kleiner violetter Pfosten dort, wohin sie läuft. Drehst du die
Wache (Reiter **Objekt**), dreht sich ihr Weg mit.

## Was passiert, wenn sie dich erwischt?

Das bestimmst du mit einer Spielregel ([Tutorial 24](24-spielregeln.md)):

1. Klick die Figur in der Szene an.
2. **Spiel → Spielregeln**, Vorlage **Gefangen: Figur berührt dich = verloren**, **Hinzufügen**.

Statt „verloren“ geht auch alles andere, zum Beispiel ein Leben abziehen und dich zum Start
beamen. Und eine Regel, die eine Figur **versteckt**, hält sie an – so lässt sich eine Wache
„ausschalten“.

## Genaue Werte mit Befehlen

```text
npc_create {"behavior":"patrol","speed":1.5,"sight":6,"patrol":[10,0,0],"translation":[0,0,-8]}
npc_create {"behavior":"chase","speed":3,"sight":15,"translation":[5,0,-20]}
logic_set_rule {"rule":{"id":"caught","when":{"event":"npc_touch","source":"patrol-1-1"},"then":[{"do":"lose","text":"Erwischt!"}]}}
```

| Feld | Bedeutung | Bereich |
| --- | --- | --- |
| `behavior` | `patrol` (Wache), `chase` (Jäger), `guard` (Wächter) | |
| `speed` | Laufgeschwindigkeit in m/s (du läufst etwa 5 m/s) | 0,5 – 8 |
| `sight` | Wie weit sie sieht, in Metern | 1 – 60 |
| `patrol` | Zweiter Punkt der Wache, vom Platz aus gesehen | je −100 – 100 |
| `radius`, `height` | Wie dick und groß sie ist | 0,2 – 2 / 0,5 – 4 m |

Im laufenden Spiel zeigt `game_state` unter `npcs`, was jede Figur gerade tut
(`patrol`, `chase`, `search`, `return`, `idle`) und ob sie dich sieht.

## Gut zu wissen

- Figuren laufen auf einem **Wegenetz** aus 0,5-m-Feldern, das beim Spielstart um sie herum
  gebaut wird (so weit, wie sie sehen, plus 6 m, höchstens 96 × 96 m). Stufen bis 45 cm schaffen sie.
- Figuren schieben dich nicht und halten dich nicht auf; sie berühren dich nur.
- Geschlossene Dungeon-Türen sind für Figuren Wände.

**Weiter:** [Tutorial 27: Dein Spiel weitergeben](27-weitergeben.md) ·
**Zurück:** [Alle Tutorials](../README.md)
