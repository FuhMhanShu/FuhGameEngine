# Tutorial 28: Mehrere Level, Gegenstände und Leben

Bisher war ein Spiel ein einziges Level. Jetzt baust du ein Spiel aus **mehreren Leveln**. Die
Spielfigur trägt Dinge von Level zu Level mit, zum Beispiel einen Schlüssel, Münzen oder Leben.
Fachwort für die Dinge: *Gegenstände* (englisch *items*).

![Das Burgabenteuer: Tor, Feuer, Eimer mit Heiltrank und Schlüsselkiste](../images/tutorial/burgabenteuer.png)

## Ausprobieren: das Burgabenteuer

Öffne `examples/castle_quest` im Editor und klick auf **Spielen**. Oder starte das Spiel direkt:

```text
fuhgame_player examples/castle_quest
```

| Taste | Wirkung |
| --- | --- |
| W A S D | laufen |
| E | benutzen: Kiste öffnen, Tor aufschließen, Falltür nehmen |
| 1 … 9 | einen Gegenstand benutzen, hier 1 = Heiltrank |
| F5 / F9 | speichern / laden, auch in einem anderen Level |
| Esc | Menü |

Der Weg: Öffne die Kiste mit E, dann hast du den Schlüssel. Nimm den Eimer, darin ist ein
Heiltrank. Lauf am Feuer vorbei, es kostet Leben. Öffne das Tor mit E und geh in den Keller.
Sammle dort drei Münzsäcke und öffne die Schatztruhe. Über die Falltür kommst du zurück auf den
Hof. Alles, was du schon genommen hast, bleibt dort weg.

## Was im ganzen Spiel gilt: game.json

Manche Dinge gehören zu keinem einzelnen Level, sondern zum ganzen Spiel. Sie stehen in der
Datei `game.json`:

- **Werte und Timer**, zum Beispiel Leben, Geld oder eine Tageszeit. In Regeln heißen sie
  `game.<name>`, also zum Beispiel `game.health`.
- **Gegenstände**: Name, Höchstanzahl, ob sie angezeigt werden und ob man sie mit einer Taste
  benutzen kann.
- **Spielregeln**, die in jedem Level gelten, zum Beispiel „Leben bei 0 = verloren“.

Damit kannst du jedes Spiel bauen: Rätsel mit Schlüsseln, Rennen mit Runden, Sammelspiele mit
Münzen, Kämpfe mit Leben und Tränken. Es gibt keinen festen „RPG-Teil“. Du setzt alles aus
denselben Bausteinen zusammen.

## Selbst bauen

### 1. Ein zweites Level anlegen

Tipp unten bei **Befehl**:

```text
level_create {"id":"keller"}
```

Der Editor legt `levels/keller.json` an und trägt es ins Projekt ein. Oben im Reiter
**Spiel → Spielregeln** wählst du aus, welches Level du bearbeitest. Vorher musst du speichern.

### 2. Vorlagen benutzen

Im Reiter **Spiel → Spielregeln** gibt es unter **Neue Regel aus Vorlage** fünf neue Vorlagen.
Wähle für die ersten vier zuerst eine Auslöser-Zone in der Szene aus.

| Vorlage | Was du einträgst | Was passiert |
| --- | --- | --- |
| Aufheben: Zone gibt Gegenstand | Text = Name, z. B. *Schlüssel* | Betreten: +1 Gegenstand, das Ding verschwindet |
| Tür: E öffnet mit Gegenstand | Text = Name des Gegenstands | E ohne ihn: „Abgeschlossen.“ E mit ihm: er wird verbraucht, die Tür verschwindet |
| Ausgang: E = Level | Text = ID des Levels, z. B. *keller* | E in der Zone: Wechsel in das Level |
| Leben: Zone schadet | Zahl = Schaden je Sekunde | Solange du drin stehst, sinkt das Leben. Bei 0 ist das Spiel verloren |
| Heiltrank: Taste heilt | Zahl = Heilung | Taste 1 trinkt einen Trank |

Werte, Gegenstände und Spielregeln aus diesen Vorlagen landen in `game.json` und werden
**sofort gespeichert**. Die Regel im Level kannst du mit **Rückgängig** wieder wegnehmen.

### 3. Spielen und wechseln

Klick auf **Spielen**. Kommst du an einen Ausgang, öffnet der Editor das andere Level und du
spielst dort weiter, mit allem, was du dabeihast. Hast du ungespeicherte Änderungen, hält das
Spiel an und bittet dich zu speichern.

## Soll ein Level sich etwas merken?

Mit der Einstellung **keepLevels** geht ein Level beim Wiederkommen dort weiter, wo du warst.
Aufgehobene Dinge bleiben weg, gelaufene Regeln laufen nicht noch einmal. Ohne keepLevels
beginnt jedes Level bei jedem Besuch frisch, wie bei einem Arcade-Spiel.

```text
game_options {"keepLevels":true}
```

## Für Profis: alles als Befehl

```text
game_get
game_set {"kind":"item","value":{"id":"coin","label":"Münzen","max":999}}
game_set {"kind":"variable","value":{"id":"health","initial":100,"min":0,"max":100,"hud":true,"label":"Leben"}}
game_set {"kind":"rule","value":{"id":"dead","when":{"event":"variable","source":"game.health"},
  "if":[{"variable":"game.health","compare":"<=","value":0}],"then":[{"do":"lose","text":"Keine Kraft mehr"}]}}
logic_set_rule {"rule":{"id":"door","when":{"event":"zone_use","source":"tor"},
  "if":[{"item":"key","compare":">=","value":1}],"then":[{"do":"level_load","target":"keller","at":"treppe"}]}}
level_open {"id":"keller"}
game_step {"ticks":1,"interact":true}
game_step {"ticks":1,"item":1}
```

Neue Bausteine für Regeln:

- Ereignisse: `zone_stay` (jeden Tick in der Zone), `zone_use` (E in der Zone), `item`
  (Anzahl geändert) und `item_use` (Taste 1–9).
- Bedingung: `{"item": …}`.
- Aktionen: `item_give`, `item_take` und `level_load` mit `at` (wo man ankommt).
- `cooldown`: eine Regel läuft höchstens alle N Sekunden.

Mehr Technik: [Spiel über mehrere Level](../concepts/game-world.md).

**Weiter:** [Glossar](glossar.md) ·
**Zurück:** [Tutorial 27: Dein Spiel weitergeben](27-weitergeben.md)
