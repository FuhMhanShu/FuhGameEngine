# Spiellogik, Spielstände und Figuren

Stand: 20.12.2026. Diese Seite beschreibt drei Grundlagen, die aus einem begehbaren Level ein
Spiel machen:

| Teil | Etappe | Code |
| --- | --- | --- |
| Regel-Baukasten (Werte, Timer, Wenn-dann-Regeln), Spielzustand, HUD | M5-Grundlage | `project/level_logic`, `runtime/game_logic`, `runtime/play_hud` |
| Spielstände | M9-Grundlage | `runtime/save_game` |
| Navigationsgitter und Figuren (NPCs) | M6-Grundlage | `project/game_components` (`npc.agent`), `runtime/npc_agents` |

Alles ist GL-frei und deterministisch. Editor-Play-Sitzung (`runtime::PlaySession`), MCP und
Player (`tools/player`) benutzen dieselben Klassen. Bedienung für Einsteiger:
[Tutorial 24](../tutorials/24-spielregeln.md), [25](../tutorials/25-spielstaende.md),
[26](../tutorials/26-figuren.md). Spiele aus mehreren Leveln mit `game.json`, Gegenständen und
Levelwechsel: [Spiel über mehrere Level](game-world.md), [Tutorial 28](../tutorials/28-mehrere-level.md).

## Regeln im Level-Dokument

Ein Level (v2) hat optional ein Objekt `logic`. Fehlt es, verhält sich das Level wie bisher.

```json
"logic": {
  "variables": [{"id": "found", "initial": 0, "label": "Laternen", "hud": true, "min": 0, "max": 3}],
  "timers":    [{"id": "clock", "seconds": 90, "autostart": true, "hud": true, "label": "Zeit", "repeat": false}],
  "rules": [
    {"id": "take-1", "when": {"event": "zone_enter", "source": "lantern-1"},
     "then": [{"do": "add", "target": "found", "value": 1}, {"do": "hide", "target": "lantern-1"}]},
    {"id": "treasure", "when": {"event": "zone_enter", "source": "chest"},
     "if": [{"variable": "found", "compare": ">=", "value": 3}],
     "then": [{"do": "win", "text": "Schatz gefunden!"}], "once": true}
  ]
}
```

| Teil | Felder | Grenzen |
| --- | --- | --- |
| Variable | `id`, `initial`, `label`, `hud`, optional `min`/`max` | 64 je Level; Startwert wird in [min, max] geklemmt |
| Timer | `id`, `seconds`, `repeat`, `autostart`, `hud`, `label` | 32; 0,05 … 86 400 s |
| Regel | `id`, `when`, optional `if`, `then`, `once`, `cooldown` (Sekunden) | 128; 8 Bedingungen, 16 Aktionen; Texte ≤ 200 Byte |

**Ereignisse** (`when.event`, `source`):

| Ereignis | `source` |
| --- | --- |
| `start` | – (erster Tick) |
| `zone_enter`, `zone_exit` | Platzierung mit `trigger.zone` |
| `zone_stay` | Zone; jeden Tick, solange die Spielfigur drin ist |
| `zone_use` | Zone; Taste E, während die Spielfigur drin ist |
| `npc_touch` | Platzierung mit `npc.agent`; Flanke: der Tick, in dem die Berührung beginnt |
| `timer` | Timer-ID (abgelaufen) |
| `variable` | Variablen-ID (Wert hat sich geändert) |
| `item` | Gegenstand (Anzahl hat sich geändert) |
| `item_use` | benutzbarer Gegenstand (Taste 1–9) |
| `cinematic_event` | Name des Ereignisses, das eine [Zwischenszene](cinematics.md#stand) meldet |
| `cinematic_end` | Asset-ID der Zwischenszene, die vorbei ist (zu Ende, übersprungen oder abgebrochen) |

**Bedingungen** `{variable, compare, value}` oder `{item, compare, value}` mit `==`, `!=`, `<`, `<=`,
`>`, `>=`; alle müssen gelten. Spielweite Werte und Timer aus `game.json` heißen `game.<id>`.

**Aktionen** (`do`):

| Aktion | Felder | Wirkung |
| --- | --- | --- |
| `set`, `add` | `target` Variable, `value` | Wert setzen / addieren (geklemmt) |
| `message` | `text` (Pflicht) | Meldung im HUD (4 s) und im Protokoll |
| `timer_start`, `timer_stop` | `target` Timer | Timer neu starten / anhalten |
| `win`, `lose` | optional `text` | Spiel vorbei; danach läuft keine Regel mehr |
| `hide`, `show` | `target` Platzierung | Aussehen, Kollision von Epochen-Dingen, Trigger-Zonen und Figur aus/an |
| `teleport` | `target` Platzierung | Spielfigur dorthin (auf freien Boden ausgerichtet) |
| `servo` | `target` Gelenk, `value` Grad oder Meter | Servoziel eines Gelenks setzen |
| `item_give`, `item_take` | `target` Gegenstand, `value` ganze Anzahl | Gegenstand geben / nehmen |
| `level_load` | `target` Level-ID, optional `at` Platzierung | in ein anderes Level des Spiels wechseln |
| `effect` | `target` Effekt-Asset-ID, optional `at` Platzierung | Effekt starten; ohne `at` an der Ereignisquelle, sonst an der Platzierung |
| `effect_stop` | `target` Effekt-Asset-ID | alle laufenden Instanzen des Effekts stoppen |
| `sound` | `target` Sound-Asset-ID, optional `at` Platzierung | Klang einmal abspielen; ohne `at` an der Ereignisquelle, sonst 3D an der Platzierung |
| `cinematic` | `target` Szenen-Asset-ID | [Zwischenszene](cinematics.md#stand) zeigen; laufen schon welche, wartet sie |

`once` heißt: höchstens einmal je Levelbesuch. `cooldown` heißt: höchstens alle N Sekunden.

Das Parsen ist strikt (unbekannte Felder, falsche Typen und unbekannte Referenzen werden
abgelehnt). `validateLevelLogic` prüft alle Referenzen gegen die **authored** Platzierungen und
Gelenke des Levels. Wird eine Platzierung oder ein Gelenk gelöscht, entfernen
`forgetLogicPlacement`/`forgetLogicJoint` die Aktionen darauf, die Regeln, die von ihr ausgelöst
werden, und Regeln ohne Aktion. `describeLogicRule` liefert den deutschen Satz für Editor und
`logic_get`.

## Laufzeit (`runtime::GameLogic`)

Pro Fixed-Tick (nach Spielerbewegung, Körpern, Triggern und Figuren):

1. Ereignisse sammeln: `start` (einmal), dann Zonen- und Figurenereignisse dieses Ticks
   (versteckte Platzierungen werden übersprungen), dann abgelaufene Timer.
2. Die Warteschlange läuft FIFO ab. Jede passende Regel prüft ihre Bedingungen und führt ihre
   Aktionen der Reihe nach aus. Ändert eine Aktion eine Variable, wird ein `variable`-Ereignis
   hinten angestellt.
3. Budget: höchstens 256 Regelausführungen je Tick (`cascadeLimit`). Wird es überschritten,
   bricht der Tick ab, `overflowed()` meldet es; der nächste Tick läuft normal weiter.
4. Nach `win`/`lose` laufen keine Regeln mehr. Play-Sitzung und Player ignorieren dann die
   Eingabe; Körper bewegen sich weiter. R bzw. `game_restart` startet neu. Der Player nimmt R am Gewinn-/Verlustbanner selbst entgegen, auch bei einem nativen Modul; im laufenden Spiel bleibt R dessen Spielbefehl. Neustart verwendet den bestehenden frischen Run bzw. den Start des gewählten Modus, nicht den alten Registry-Zustand. `--pick key:r` folgt derselben Entscheidung.

`LogicRequests` gibt Teleport, Servoziele und „Verstecktes hat sich geändert“ an den Aufrufer
zurück. `snapshot()`/`restore()` sichern Werte, Timer, Versteckte, `once`-Zustände, Ergebnis
und Meldungen.

**HUD** (`runtime::PlayHud`, Batch2D mit Umlauten): Werte und Timer mit `hud: true` oben links
(Timer auf ganze Sekunden aufgerundet), Meldungen unten mittig (max. 4, 4 s), Ergebnisbanner
mittig (grün gewonnen, rot verloren, mit „R: nochmal“), auf die Fensterbreite verkleinert. Im
Editor wird es über die 3D-Ansicht gezeichnet, im Player über das Bild.

### Editor und MCP

| Befehl | Art | Inhalt |
| --- | --- | --- |
| `logic_get` | lesen | `logic` plus `ruleTexts` |
| `logic_set_variable`, `logic_set_timer`, `logic_set_rule` | ändern, Undo | ersetzen (gleiche `id`) oder anhängen |
| `logic_delete` | ändern, Undo | `kind` (`variable`, `timer`, `rule`) und `id`; benutzte Werte/Timer werden abgelehnt |
| `game_restart` | Spiel | stoppen und neu starten |
| `game_logic_set` | Spiel | Variable im laufenden Spiel setzen (Level unverändert) |
| `game_state` → `logic` | lesen | `outcome`, `outcomeText`, `values`, `timers`, `hud`, `notices` (letzte 10), `hidden`, `overflowed` |

Editor-Seite **Spiel → Spielregeln**: Level-Auswahl, Regelliste als Sätze, ganze Regel, Löschen,
zwölf Vorlagen (Einsammeln, Ziel, Falle, Punkte-Ziel, Countdown, Begrüßung, Gefangen sowie
spielweit Aufheben, Tür mit Gegenstand, Ausgang, Leben/Schaden, Heiltrank). Eine Vorlage ist
ein `command_batch` (fehlende Variable/Timer werden mit angelegt) und damit ein Undo-Schritt.

## Spielstände (`runtime::SaveGame`)

Ein Spielstand ist JSON (`"format": "fuhgame-save"`, `formatVersion` 1):

| Feld | Inhalt |
| --- | --- |
| `project`, `level`, `levelFingerprint` | Zugehörigkeit; Fingerprint = FNV-1a-64 über das kodierte Level (16 Hex-Zeichen) |
| `tick` | Fixed-Tick |
| `player` | Füße, vertikale Geschwindigkeit, Bodenkontakt |
| `bodies` | je Körper: Platzierung, Mittelpunkt, Orientierung, Geschwindigkeiten, `lost` |
| `zones` | je Trigger-Zone: belegt, Anzahl Auslösungen |
| `doors` | offen-Flags der Dungeon-Türen |
| `logic` | `GameLogic::snapshot()` |
| `npcs` (optional) | je Figur: Platzierung, Füße, Blickrichtung, Modus, Patrouillen-Abschnitt, zuletzt gesehen, Berührung |
| `game` (optional) | bei einem Spiel mit `game.json`: `GameState::snapshot()` (Gegenstände, Spielwerte, gemerkte Level, Zustand nativer Module) |

Laden geschieht in einen frisch gestarteten Lauf desselben Levels (`level`; Editor und Player
starten bzw. öffnen es zuerst). Erst wird alles geprüft, dann übernommen.

**Spielstände überstehen Updates.** Hat sich das Level oder `game.json` seit dem Speichern geändert, macht `runtime::fitSaveGame` den Spielstand
passend, statt ihn abzulehnen:

| Was sich geändert hat | Nach dem Laden |
| --- | --- |
| Körper, Zone oder Figur fehlt heute | wird weggelassen |
| Körper, Zone oder Figur ist neu | steht wie am Anfang des Levels |
| Reihenfolge im Level | egal, zugeordnet wird über den Namen der Platzierung |
| Spielwert, Uhr, Regel oder Gegenstand fehlt heute | wird weggelassen |
| Spielwert, Uhr oder Gegenstand ist neu | Anfangswert |
| andere Zahl von Dungeon-Türen | alle Türen wie am Anfang |
| am Ort des Spielers steht jetzt etwas | Startpunkt des Levels |

Der Player meldet dem Spieler „Spielstand aus einer älteren Version übernommen“. Ein umbenannter Eintrag gilt als alter, der fehlt, und neuer, der
dazukam: IDs also nicht ändern. Native Module prüfen ihren Teil selbst ([Schnittstellen für Spiele](spiel-schnittstellen.md)) und müssen Unbekanntes
überspringen. Ein ganzes Level darf nicht verschwinden, sein Spielstand lädt dann nicht.

Kollisionschunks am Speicherort werden
synchron nachgeladen (`StreamedScene::ensure`).

Dateien: `<Ordner>/<slot>.json`, Slot ist eine ID; Schreiben atomar über `.tmp` und Umbenennen.
Der Stand davor bleibt als `<slot>.json.bak`. Ist die Datei beschädigt, lädt `readSaveGame` diese
Kopie und setzt `fromBackup`; der Player sagt es dem Spieler. Lesen bis 4 MiB. Ordner: `$FUHGAME_SAVE_DIR/<Projekt>`, sonst `$XDG_DATA_HOME` bzw.
`~/.local/share/FuhGame/<Projekt>` (Linux), `~/Library/Application Support/FuhGame/<Projekt>`
(macOS), `%APPDATA%\FuhGame\<Projekt>` (Windows).

Bedienung: Player F5 (Slot `quick`) / F9, Pausenmenü (Esc: Speichern, Laden) und „Weiterspielen“ auf dem Startbild; MCP `game_save`, `game_load`, `game_saves`.

**Nicht gespeichert:** Gelenkbrüche, zur Laufzeit gesetzte Motoren, Klänge. Keine
Prüfsumme, kein Autosave, kein Vorschaubild (SAV-3/-6 offen). Generierte Welten
werden über den Fingerprint des Level-Dokuments gebunden, nicht über `worldHash`.

## Figuren und Navigation (M6-Grundlage)

### Komponente `npc.agent` v1

| Feld | Standard | Bereich |
| --- | --- | --- |
| `behavior` | `patrol` | `patrol`, `chase`, `guard` |
| `speed` | 2 | 0,5 … 8 m/s |
| `sight` | 8 | 1 … 60 m |
| `patrol` | `[4, 0, 0]` | je Achse −100 … 100 m, im Knoten-Koordinatensystem (dreht und skaliert mit) |
| `radius` | 0,4 | 0,2 … 2 m |
| `height` | 1,8 | 0,5 … 4 m, mindestens der Durchmesser |

Der Knotenursprung sind die Füße. `project::collectNpcs` liefert Ort, Blickrichtung (Yaw, 0 = −Z)
und den in Weltkoordinaten gedrehten Patrouillenpunkt. Je Platzierung ist höchstens eine Figur
erlaubt. MCP: `npc_create` (legt `prefabs/game/<behavior>-<n>.json` an und platziert optional).

### Navigationsgitter (`runtime::NavGrid`)

- Zellen 0,5 m, höchstens 384 × 384 (192 × 192 m), zentriert um alle Figuren (Platz und
  Patrouillenpunkt ± Sicht + 6 m). Gebaut einmal beim Spielstart über die vorhandene Kollision.
- Flutfüllung von den Startpunkten: Boden per Strahl nach unten (Terrain- und Static-Layer,
  `|normal.y| ≥ 0,7`), Stufe höchstens 0,45 m, freie Kopfhöhe, Radius-Freiraum in vier
  Richtungen, keine Wand zwischen Nachbarn (Strahlen auf 0,5 m und 1,2 m Höhe). Diagonalen nur,
  wenn beide geraden Nachbarn verbunden sind (kein Ecken-Schneiden).
- Boden unter der Oberfläche eines Flusses, Sees oder des Meeres (tiefer als 0,1 m) ist nicht begehbar, eine Brücke
  darüber schon. Das Wasser kommt aus den Oberflächen der erzeugten Welt (`geoRivers`, `geoLakes`, `waterLevelWorld`).
- A\* mit Oktil-Heuristik, Kosten = Weg + Höhenunterschied, deterministische Reihenfolge,
  höchstens 12 000 untersuchte Zellen; danach wird der Pfad entlang verbundener Zellen begradigt.

### Verhalten (`runtime::NpcAgents`)

Zustandsmaschine je Figur, ein Schritt pro Fixed-Tick:

| Modus | Bedeutung |
| --- | --- |
| `patrol` | zwischen Platz und Patrouillenpunkt; unerreichbares Ziel → Richtungswechsel |
| `chase` | Spieler gesehen: hinlaufen bis kurz vor die Berührung |
| `search` | Spieler verloren: zur zuletzt gesehenen Stelle |
| `return` | zurück zum Platz bzw. zur Patrouille |
| `idle` | Jäger wartet, Wächter dreht sich zum Spieler |

Sehen: Abstand ≤ `sight`, Höhenunterschied < 3 m, freie Sichtlinie von Augenhöhe (85 %) zur
Spielerbrust (Terrain/Static). Neuplanung alle 30 Ticks oder wenn sich das Ziel um mehr als 1 m
bewegt; ein gescheiterter Plan wartet 60 Ticks. Höhe folgt dem Boden per kurzem Strahl.
Berührung: horizontaler Abstand ≤ Radius + Spielerradius + 0,1 m bei Höhenüberlappung →
`npc_touch`. Versteckte Figuren (`hide`) stehen still und berühren nicht.

`game_state` zeigt `npcs` (Platzierung, Verhalten, Modus, Füße, `yawDegrees`, `sees`,
`touching`, `pathPoints`) und `navigation` (Zellgröße, Breite, Tiefe, begehbare Zellen).
Darstellung (Player und Editor, nur Optik): animierter Mensch aus `gameplay::HumanFigures`
(bekleideter Avatar aus dem Human-Generator von FuhGlGraphics, Seed = FNV-1a der Platzierungs-ID,
skaliert auf `height`, CPU-Skinning, Gangzyklus aus der tatsächlich zurückgelegten Strecke je
Tick; ein Sprung > 2 m, z. B. Laden, stellt ihn in Ruhehaltung) und eine Scheibe im
Verhaltensfarbton (Wache blau, Jäger rot, Wächter violett). Höchstens 16 Menschen je Lauf;
weitere Figuren (oder ein fehlgeschlagener Avatar) bleiben Kapsel mit Visier. Im Editor
zusätzlich ein Pfosten am Patrouillenpunkt.

### Mengen und Schwärme

Ohne Angabe laufen Figuren durcheinander hindurch, alle auf demselben kürzesten Weg. `SpawnRequest::space` (Meter, etwa 1 für einen Menschen)
macht aus ihnen eine Menge:

- **Abstand:** Wer sich zu nahe kommt, weicht aus, höchstens mit 80 % des eigenen Tempos und nur dorthin, wo der Weg frei bleibt.
- **Bahnen:** Im Gedränge hält jede Figur ihre eigene Bahn neben dem kürzesten Weg, bis zu 3 × `space` weit. So füllt die Menge eine breite
  Straße. Wer allein geht, bleibt auf dem kürzesten Weg.
- **Stau:** Vor einem Hindernis, das eingeschlagen werden muss, schlagen nur die vorne zu. Die anderen warten in Reihen dahinter.
- **Start:** Wer dort erscheint, wo schon jemand steht, bekommt einen Platz daneben.

Große Figuren brauchen mehr Platz, etwa 2 bis 3. Ein Wegpunkt gilt für sie im Gedränge schon aus größerer Entfernung als erreicht, weil sie sich gegenseitig
davon fernhalten. Figuren ohne `space` bleiben, wie sie waren, und stören die Menge nicht.

### Druckwelle

`push` (Meter, Standard 0) schleudert Getroffene weg: bei `Attacker` und `Blast` von der Mitte fort, am Rand halb so weit, bei `Body` nach vorn und zur
Seite, bei `Swing` in Drehrichtung nach außen. Wer überlebt, rutscht mit 11 m/s bis zur nächsten Wand und läuft dann weiter. Wer fällt, fliegt im Player
im Bogen zu einem freien Platz (`NpcAgents::landing`). Große Figuren (`space` über 1) fliegen weniger weit. Der Spieltest im Editor zeigt den Bogen nicht.

`Blast::slow` (Anteil des Tempos, 0 bis 1) und `slowSeconds` bremsen alle Getroffenen, wie bei `Attacker`. Mit `damage` 0 ist es ein Kälteeinbruch
ohne Schaden.

### Besondere Geschütze

Alle Felder gehören zu `runtime::Attacker` und stehen ohne Angabe auf „aus“.

| Feld | Wirkung |
| --- | --- |
| `crew` | Plätze mehrerer Schützen auf der Plattform. Jeder dreht sich, zielt und lädt für sich, `damage` und `interval` gelten je Schütze. Der erste nimmt das beste Ziel, der zweite das nächste; gibt es weniger Ziele, schießen mehrere auf dasselbe |
| `pierce`, `pierceReach` | Ohne `splash`: Das Geschoss fliegt hinter dem Ziel waagerecht weiter und trifft bis zu `pierce` weitere, jeden einmal |
| `pieces`, `pieceReach`, `pieceSplash`, `pieceShare`, `piece`, `pieceImpact` | Mit `splash`: Der Einschlag schleudert Brocken im Kreis, die selbst noch einmal treffen |
| `fireSeconds`, `fireModel` | Mit `splash`: Der Boden brennt weiter (`runtime::Fire`) und steckt mit `flames` an |

### Überblick über alle Gegner

`runtime::Lookout` ist eine Entität des Moduls. Nach jedem Takt schreibt die Engine hinein, wer noch bekämpft werden kann: Name, Standort, Leben.

| Feld | Wirkung |
| --- | --- |
| `radius` | nur im Umkreis um `point`, 0 = überall |
| `at` | Platzierung statt `point`; ihre Position steht danach in `point` |
| `seen` | das Ergebnis |

`Hero::seen` bleibt das Richtige für alles, was die Figur selbst sieht. Wo jemand gefallen ist, sagt `Defeated::at`.

### Aufheben

`runtime::Pickup` legt etwas auf den Boden. Es schwebt, dreht sich und blinkt in den letzten drei Sekunden. Läuft der `runtime::Hero` darüber,
verschwindet es, und das Modul bekommt `runtime::Taken` mit dem Namen aus `id`.

```cpp
runtime::Pickup key;
key.id = "key";
key.model = "golden-key";
key.point = defeated.at;
key.seconds = 20.f;      // 0 = bleibt liegen
key.effect = "sparkle";  // Modell oder Partikeleffekt beim Aufheben
registry.emplace<runtime::Pickup>(registry.create(), key);
```

Was es bedeutet, entscheidet das Spiel. Ein gefallener Held hebt nichts auf. `ModelMesh::shine` lässt das Modell auch nachts leuchten.

### Obergrenze und Messwerte

Gleichzeitig gehen höchstens 4096 Figuren (`NpcAgents::maxAgents`). Gezeichnet werden alle in derselben Haltung mit einem Aufruf
(`scene::ItemBatcher` in FuhGlGraphics). Gemessen in FuhTowerDefense, Level Adorf, mit Mauern und vier Türmen im Gefecht, auf einem Server ohne
Grafikkarte (zwei Kerne), 120 Bilder je Zeile:

| Figuren | Spielzeit je Takt, Median | langsamster Takt | Zeichenaufrufe je Durchgang | ohne Bündeln |
| --- | --- | --- | --- | --- |
| 16 | 1,0 ms | 1,4 ms | 1.160 | 1.179 |
| 200 | 1,7 ms | 3,0 ms | 1.242 | 1.359 |
| 400 | 2,6 ms | 5,1 ms | 1.262 | 1.559 |

Seit die Häuser zusammengefasst sind und Unsichtbares entfällt, sind es je nach Blick 640 bis 850 Aufrufe im Hauptbild (ohne Schwarm). Ein Bild
mit allen Schatten braucht in Adorf rund 2.400 bis 3.000 statt 8.000 bis 9.900 Aufrufe und 3,5 statt 17 bis 36 Millionen Dreiecke.

**Große Mengen (01.01.2027):** nur die Bewegung der Figuren, 200 m Weg durch eine Landschaft ohne Häuser, derselbe Server, Mittel je Takt zwischen Sekunde 30 und 90:

| Figuren | vorher | jetzt |
| --- | --- | --- |
| 400 | 1,3 ms | 0,6 ms |
| 1000 | 4,1 ms | 1,5 ms |
| 2000 | 8,1 ms | 2,3 ms |

Der ganze Spieltakt in einem Ort mit Häusern (Level Adorf des Beispielspiels) lag bei 1000 Gegnern zwischen 2,5 und 3,8 ms, bei 2000 bei rund 8 ms (wenige Läufe, schwankend).
Auf Raspberry Pi 5 und mit echter Grafikkarte ist das nicht gemessen.

- Der Boden unter den Füßen wird bei einem senkrechten Strahl ausgerechnet statt gesucht, und nur einmal je Figur und Takt.
- Wer einem gemeinsamen Wegfeld folgt, plant alle 2 bis 3 Sekunden neu statt jede halbe. Ändert sich ein Hindernis, geschieht es binnen einer halben Sekunde.
- Ein Wegfeld rechnet nur so weit, wie jemand es braucht, und macht beim nächsten Mal dort weiter. Auf 800 x 800 m mit `walkAll` dauerte der
  längste Takt damit unter 10 ms statt rund 300 ms.
- Bis zu 64 Wegfelder bleiben gleichzeitig erhalten, eines je Ziel (`NpcAgents::fieldLimit`). Auf großen Landschaften sind es
  weniger, um Speicher zu sparen (Richtwert 64 MB für die Entfernungen), ab etwa 1024 x 1024 Zellen sind es wie früher 16. Sind mehr Ziele gleichzeitig in Gebrauch, verdrängen sich die Felder
  und werden ständig neu berechnet; `NpcAgents::fieldsStarted` steigt dann weiter.
- Liegen Platzierungen weiter als 192 m auseinander, meldet der Player das. Dann gehört `walkAll` in die Landschaft.

Ein Takt darf 16,7 ms dauern. Die Bildrate auf echter Grafik zeigt [`--benchmark-stages`](benchmark.md).

### Grenzen

- Ein Gitter pro Lauf, beim Start gebaut: kein Streaming je Chunk (AI-3). Dynamische
  Hindernisse gibt es nur über Spielmodule ([`Obstacle`](../entwickler.md#laufwege-und-spielwerte-td-04-erster-teil)). Geschlossene Dungeon-Türen bleiben für Figuren Wände; Körper werden
  ignoriert. Bei Geo-/Seed-Welten zählt nur die beim Start geladene Kollision.
- Ausweichen untereinander nur in [Mengen](#mengen-und-schwärme) und nicht um den Spieler herum (AI-5), kein Gehör (AI-6), keine Klick-Bewegung
  (GEN-R5), keine Debug-Anzeige des Gitters im Editor (AI-10).
- Figuren sind kinematisch: Sie schieben den Spieler nicht und blockieren ihn nicht.
- Animation nur Gehen/Stehen: kein Drehen auf der Stelle, Rennen, Fangen oder Blicken
  (Animationsgraph, Blend-Spaces und Root-Motion kommen mit M7). Die Spielfigur selbst bleibt
  im Player eine Kapsel (`--human` gibt es in `fuhgame_walk_world`).

## Tests und Beispiele

- `gameplay_logic` (`tests/game_logic_test.cpp`): Dokument-Roundtrip und strikte Validierung,
  Laufzeit (Klemmen, Sieg, Timer, Kaskadenbudget, Determinismus, Snapshot), Editor-Befehle mit
  Undo/Redo und Speichern, eine Münzjagd im echten Play-Lauf, die Schatzsuche (früh abgewiesen,
  Speichern/Laden in der Mitte, geändertes Level abgelehnt), Körper im Spielstand, Navigationsgitter
  um eine Wand, Sichtlinie, Verfolgen bis zur Berührung, Patrouille, Wächter, NPC-Spielstand,
  `npc_touch` → verloren, Nachtwache.
- `gameplay_world` (`tests/game_world_test.cpp`): `game.json`, Level-Liste, Gegenstände, benutzen,
  `zone_stay` mit `cooldown`, Levelwechsel, `keepLevels` und das Burgabenteuer durchgespielt.
- Beispiele: `examples/treasure_hunt` (Schatzsuche), `examples/night_watch` (Nachtwache),
  `examples/castle_quest` (Burgabenteuer, zwei Level); alle laufen in der CI mit `fuhgame_player --once`.

## Spielmodi

Ein Spiel kann seine Level auf mehrere Arten anbieten, etwa als Kampagne und als Zeitrennen. Jeder Modus steht im Startmenü mit einer eigenen Seite und hat
einen **eigenen Spielstand** (`quick-<id>`). Er steht in `game.json`:

```json
"modes": [{"id": "zeitrennen", "title": "Zeitrennen", "starts": [{"level": "hafen", "title": "Hafen"}]}]
```

- **Grenzen:** höchstens 4 Modi mit je 1 bis 24 Startorten. Ab elf stehen sie zweispaltig. Ein unbekanntes Level lehnt der Player beim Start ab.
- **Im Modul:** `CurrentLevel::mode` nennt den Modus, leer ist das eigentliche Spiel.
- **Freischalten:** `NativeModule::openStarts` nennt die schon verdienten Startorte und einen Hinweis, solange es keinen gibt. Ohne diese Funktion sind alle offen.
- **Beenden:** `runtime::EndRunRequest` beginnt denselben Modus von vorn oder führt mit `toTitle` zum Startmenü. Im Pausenmenü steht dann auch „Hauptmenü“.
- **Prüfen:** `--mode ID` startet direkt, `--menu mode` zeigt die Seite des ersten Modus.
