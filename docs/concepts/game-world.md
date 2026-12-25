# Ein Spiel über mehrere Level: game.json, Gegenstände, Levelwechsel

Stand: 20.12.2026. Diese Seite beschreibt, wie aus mehreren Leveln **ein** Spiel wird (Grundlage
für M8 und M10). Alles besteht aus allgemeinen Bausteinen: Werte, Timer, Gegenstände, Regeln und
Level. Nichts davon gehört zu einem bestimmten Genre. Leben, Munition, Geld, Erfahrung, Schlüssel,
Questgegenstände, Runden oder Tageszeit baust du alle mit denselben Bausteinen.

| Teil | Code |
| --- | --- |
| Spiel-Dokument `game.json` | `project/game_definition` (`GameDefinition`, `GameItem`, `loadGameProject`) |
| Level-Liste im Manifest | `project/manifest` (`levels`, `game`, `playableLevels`) |
| Spielzustand über Level hinweg | `runtime/game_logic` (`GameState`, `GameLogic::step`) |
| Ausführung | `runtime/play_session` (Editor, MCP), `tools/player` |

Bedienung für Einsteiger: [Tutorial 28](../tutorials/28-mehrere-level.md). Beispiel:
`examples/castle_quest` („Burgabenteuer“, Burghof und Keller).

## Manifest

Ab Manifest v2 gibt es zwei optionale Felder:

```json
{"formatVersion": 2, "startLevel": "levels/courtyard.json",
 "levels": ["levels/cellar.json"], "game": "game.json", ...}
```

- `levels`: weitere spielbare Level neben `startLevel`. Höchstens 256, keine Doppelten.
  `playableLevels()` liefert zuerst `startLevel`, dann `levels`.
- `game`: Pfad des Spiel-Dokuments.
- Ohne beide Felder verhält sich ein Projekt wie bisher: ein Level, keine Gegenstände.

## Spiel-Dokument `game.json`

```json
{"formatVersion": 1, "keepLevels": true,
 "variables": [{"id": "health", "initial": 100, "min": 0, "max": 100, "hud": true, "label": "Leben"}],
 "timers": [],
 "items": [{"id": "key", "label": "Schlüssel", "max": 1},
           {"id": "potion", "label": "Heiltrank", "max": 3, "usable": true}],
 "rules": [{"id": "dead", "when": {"event": "variable", "source": "game.health"},
            "if": [{"variable": "game.health", "compare": "<=", "value": 0}],
            "then": [{"do": "lose", "text": "Keine Kraft mehr"}]}]}
```

| Teil | Bedeutung |
| --- | --- |
| `variables`, `timers` | spielweite Werte und Timer; Felder wie im Level |
| `items` | Gegenstände: `id`, `label`, `initial` (Startanzahl), `max` (1 … 1 000 000, Standard 99), `hud` (anzeigen, sobald man einen hat, Standard true), `usable` (bekommt eine Taste 1–9) |
| `rules` | spielweite Regeln, Format wie im Level; sie laufen in jedem Level |
| `credits` | Quellen und Lizenzen für den Startbildschirm, höchstens 8 Zeilen mit je 120 Byte. Sie stehen dort über denen der Engine. Viele Zeilen machen die Menüknöpfe schmaler, nichts überdeckt sich |
| `keepLevels` | `true`: ein verlassenes Level geht beim nächsten Besuch weiter, wo es war (Werte, Timer, gelaufene Regeln, Verstecktes). `false` (Standard): jeder Besuch beginnt das Level frisch |

**Namen.** Spielweite Werte und Timer heißen in **jeder** Regel `game.<id>`, also auch in
`game.json` selbst. Gegenstände und Level haben immer spielweite IDs ohne Vorsilbe. Ein Level
kann `game.health` benutzen. Prüft man es allein, wird nur die Form des Namens geprüft.
`loadGameProject` prüft alles quer über die Dokumente: eindeutige Level-IDs, jeder `game.*`-Name,
jeder Gegenstand, jedes Ziel von `level_load` und dessen Platzierung `at` im Ziel-Level.

## Neue Ereignisse, Bedingungen und Aktionen

| Ereignis | `source` | Wann |
| --- | --- | --- |
| `zone_stay` | Zone | jeden Tick, solange die Spielfigur drin ist |
| `zone_use` | Zone | Taste E (MCP: `interact`), während die Spielfigur in der Zone ist |
| `item` | Gegenstand | die Anzahl hat sich geändert |
| `item_use` | Gegenstand mit `usable` | Taste 1–9; Taste k steht für den k-ten benutzbaren Gegenstand in `items` |

„In der Zone“ heißt: die Zone ist belegt. Das ist derselbe Test wie bei `zone_enter`. Eine Zone mit
`who: any` zählt nur, wenn zusätzlich der Quader der Spielfigur in ihr steckt
(`PlayObjects::playerZones`).

Eine **Bedingung** kann statt einer Variable einen Gegenstand prüfen:
`{"item": "key", "compare": ">=", "value": 1}`.

| Aktion | Felder | Wirkung |
| --- | --- | --- |
| `item_give`, `item_take` | `target` Gegenstand, `value` ganze Anzahl 1 … 1 000 000 | Anzahl ändern (begrenzt auf 0 … `max`) |
| `level_load` | `target` Level-ID, optional `at` Platzierung im Ziel-Level | nach diesem Tick ins andere Level wechseln; ohne `at` an dessen `spawn` |

Eine Regel kann zusätzlich `cooldown` (Sekunden) haben: Sie läuft dann höchstens alle N Sekunden,
zum Beispiel „Feuer kostet 20 Leben je Sekunde“ mit `zone_stay`. `once` gilt je Levelbesuch. Mit
`keepLevels` bleibt es über Besuche hinweg erhalten.

## Laufzeit

- `GameState` hält, was über Level hinweg bleibt: spielweite Werte und Timer, Gegenstände,
  Läufe und letzte Laufzeit der Spielregeln, Spielzeit, Ergebnis und mit `keepLevels` den
  Regelzustand jedes verlassenen Levels (`levels`). Der Gastgeber (Editor-Sitzung oder Player)
  hält **einen** `GameState` für das ganze Spiel. `GameLogic::build(level, &game, &state)` bekommt
  ihn für jedes Level.
- Reihenfolge in einem Tick: erst Levelregeln, dann Spielregeln, für jedes Ereignis.
- Das Ereignis `start` der Spielregeln läuft einmal je Spiel. Das `start` der Levelregeln läuft bei
  jedem frischen Levelbeginn. Mit `keepLevels` läuft es beim Wiederkommen nicht erneut.
- `win` und `lose` beenden das **ganze** Spiel. Neu anfangen (R, Menü) setzt den Spielzustand
  zurück und beginnt im Startlevel.
- `level_load` setzt `LogicRequests::levelLoad`. `PlaySession` steht danach still
  (`levelLoad()`), bis der Gastgeber das Ziel-Level startet. Vorher setzt er
  `setStartPlacement(at)`.
- Körper, Türen und Figuren beginnen in einem Level immer frisch. Nur der Regelzustand bleibt
  erhalten.

### Editor

- Spielt man im Editor und eine Regel wechselt das Level, öffnet der Editor das Ziel-Level von
  der Platte und spielt dort weiter, mit demselben Spielzustand. Hat das offene Level
  ungespeicherte Änderungen, wird abgelehnt und das Spiel gestoppt: erst speichern.
- `project_save` speichert in den Pfad des **offenen** Levels.
- Reiter **Spiel → Spielregeln**: Auswahl des Levels oben, fünf spielweite Vorlagen:
  Aufheben, Tür mit Gegenstand, Ausgang, Leben/Schaden, Heiltrank.

| Befehl | Art | Inhalt |
| --- | --- | --- |
| `game_get` | lesen | `game.json`, `ruleTexts`, `file`, alle Level (`path`, `id`, `start`, `open`) |
| `game_set` | ändern, sofort gespeichert | `kind` (`variable`, `timer`, `item`, `rule`) und `value`; ersetzt gleiche `id` |
| `game_delete` | ändern, sofort gespeichert | `kind`, `id` |
| `game_options` | ändern, sofort gespeichert | `keepLevels` |
| `level_create` | Datei + Manifest sofort | neues leeres Level `levels/<id>.json` |
| `level_open` | öffnen | Level per ID oder Pfad bearbeiten (Undo beginnt leer) |
| `game_item_set` | Spiel | Anzahl eines Gegenstands im laufenden Spiel setzen |
| `game_step` `item` | Spiel | Taste 1–9 im ersten Tick |
| `game_state` → `level`, `game` | lesen | offenes Level, `values`, `timers`, `items`, `useKeys`, `elapsed`, `outcome` |

Änderungen an `game.json` haben kein Undo. Sie werden geprüft und sofort gespeichert, wie
Bausteindateien. Beim ersten `game_set` entsteht `game.json` und wird im gespeicherten Manifest
eingetragen.

### Player

Der Player prüft beim Start das ganze Spiel (`loadGameProject`). Er wechselt Level im
Hauptloop, ohne das Fenster zu schließen. Tasten: E benutzen, 1–9 Gegenstände. Mit
`--level ID` startet er ein anderes Level des Spiels, zum Testen.

### Spielstände

Ein Spielstand enthält das Level (`level`, Fingerprint) und zusätzlich `game`, die
`GameState::snapshot()` mit Gegenständen, Spielwerten und gemerkten Leveln. Beim Laden startet
der Gastgeber zuerst das Level des Spielstands, im Editor öffnet er es auch. Ältere Spielstände
ohne `game` laden weiter in Projekte ohne `game.json`.

## Beispiel

`examples/castle_quest` hat diese Regeln:

- **Burghof**: Schlüsselkiste (E), Heiltrank aufheben, Feuer (−20 Leben je Sekunde), Tor
  (E: ohne Schlüssel „Abgeschlossen“, mit Schlüssel in den Keller).
- **Keller**: drei Münzsäcke, ein Feuer, die Falltür zurück auf den Hof, die Schatztruhe
  (E mit 3 Säcken = gewonnen).
- `keepLevels`: Kommt man zurück, sind die aufgehobenen Dinge weiter weg.

Test `gameplay_world` (`tests/game_world_test.cpp`) spielt das Beispiel durch eine
`PlaySession` durch: laufen, E, Taste 1, Wechsel hin und zurück, Spielstand, Sieg.
`editor_session` prüft die Befehle und den Levelwechsel im Editor. CI startet beide Level im
Player.

## Grenzen

- Regeln auf generierte Platzierungen, ein Inventar-Bildschirm, Gegenstände mit eigenen Werten
  (Haltbarkeit, Ausrüstungsplätze) und Gegenstände als Körper in der Welt fehlen noch (M8).
- Körper und Türen merkt sich ein Level nicht (nur den Regelzustand).
- Im Editor kann man ein Level nur öffnen, wenn das offene gespeichert ist.
