# Tutorial 10: Befehle für Profis

Alles, was du mit Knöpfen machst, geht auch mit **Befehlen**. Das ist praktisch, wenn du
etwas ganz genau einstellen willst. Auch KI-Helfer steuern den Editor so.

## Einen Befehl eintippen

Unten rechts im Bereich **Meldungen** ist das Befehlsfeld. Ein Befehl sieht so aus:

```text
name {"feld": wert, ...}
```

Der Teil in `{ }` heißt **JSON**. Wörter stehen in Anführungszeichen, Zahlen nicht, Listen in
`[ ]`. Drück **Ausführen**. Die Antwort steht links daneben: `OK >` oder `FEHLER >`.

Beispiele:

```text
level_list
level_place {"prefabAsset":"tower","translation":[2,0,3]}
level_set_transform {"id":"tower-1","translation":[0,0,0],"rotation-degrees":[0,45,0],"scale":[2,2,2]}
world_set_dungeon {"era":"antique","roomCount":14,"gridWidth":7}
dungeon_room_override {"room":3,"tag":"boss","clearProps":true}
command_undo
project_save
```

## Die wichtigsten Befehle

| Befehl | Was er macht |
| --- | --- |
| `project_info` | Zeigt alles über dein Projekt (auch alle Räume eines Dungeons) |
| `level_list` | Alle Objekte im Level |
| `level_select` | Ein Objekt auswählen (`id`) |
| `level_place` | Baustein hinstellen (`prefabAsset`, optional `id` und Position) |
| `level_set_transform` | Position, Drehung, Größe setzen |
| `level_duplicate`, `level_delete` | Kopieren, löschen |
| `level_snap_to_ground` | Auf den Boden setzen |
| `world_set_dungeon` | Dungeon bauen oder ändern (fehlende Felder bleiben, wie sie sind) |
| `world_clear` | Welt entfernen |
| `level_set_camera` | Start-Kamera des Levels: `behind`, `above` oder `eyes` |
| `dungeon_room_override` | Raum ändern (`room`, `tag`, `type`, `clearProps`) |
| `dungeon_spawn_rules` | Alle Regeln „Was erscheint in den Räumen?“ setzen |
| `prop_catalog` | Alle Dinge einer Epoche (`era`: `medieval`, `antique`, `modern`) |
| `prop_create` | Ein Ding anlegen und mit `translation` gleich hinstellen ([Tutorial 6](06-dinge.md)) |
| `audio_get`, `audio_generate`, `audio_play`, `audio_set` | Klänge und Musik zeigen, erzeugen, anhören, ändern ([Anleitung](../concepts/audio-erzeugen.md)) |
| `mesh_list`, `mesh_set`, `mesh_reset` | Modelle des Spiels zeigen, ändern, zurücksetzen ([Tutorial 40](40-meshes.md)) |
| `mesh_import`, `mesh_place`, `mesh_remove` | GLB-Datei aus dem Projektordner importieren, hinstellen, entfernen |
| `prop_set_detail` | Polygone eines hingestellten Dings reduzieren (`id`, `percent` 5–100, 100 = alle) |
| `asset_list` | Bausteine finden wie im Asset-Browser: optional `category`, `tag`, `query` (Text). Zeigt auch fehlende Dateien (`present: false`, `problem`) |
| `asset_info` | Ein Baustein im Detail: Kategorie, Tags, Größe, wo er benutzt wird (`usedBy`) |
| `asset_set_info` | Kategorie (`category`, leer = automatisch) und `tags` eines Bausteins setzen, rückgängig machbar |
| `body_create` | Körper anlegen (`shape`: `ball`, `box`, `capsule` oder `cylinder`, optional `size`, `mass`, `bounce`, `friction`, `ccd`, `stationary`, `translation`) ([Tutorial 7](07-baelle-und-ausloeser.md)) |
| `trigger_create` | Auslöser-Zone anlegen (optional `size`, `message`, `once`, `who`, `translation`) |
| `npc_create` | Figur anlegen: `behavior` (`patrol`, `chase`, `guard`), optional `speed`, `sight`, `patrol`, `radius`, `height`, `translation` ([Tutorial 26](26-figuren.md)) |
| `logic_get` | Alle Spielregeln, Werte und Timer des Levels, dazu jede Regel als Satz ([Tutorial 24](24-spielregeln.md)) |
| `logic_set_variable`, `logic_set_timer`, `logic_set_rule` | Einen Wert, Timer oder eine Regel anlegen oder ersetzen (gleiche `id`), rückgängig machbar |
| `logic_delete` | Wert, Timer oder Regel löschen (`kind`: `variable`, `timer`, `rule`; `id`) |
| `game_get` | Was im ganzen Spiel gilt (`game.json`): Werte, Gegenstände, Spielregeln und alle Level ([Tutorial 28](28-mehrere-level.md)) |
| `game_set`, `game_delete` | Spielweiten Wert, Timer, Gegenstand oder Regel anlegen/ersetzen bzw. löschen (`kind`: `variable`, `timer`, `item`, `rule`); sofort gespeichert |
| `game_options` | `keepLevels`: ob Level beim Wiederkommen weitergehen |
| `level_create`, `level_open` | Neues Level anlegen (`id`), ein anderes Level zum Bearbeiten öffnen (`id`) |
| `geo_import` | Echten Ort holen: `bbox` (vier Zahlen), `place` (Ortsname) oder `center` + `radiusMeters` ([Tutorial 8](08-echte-orte.md)) |
| `command_undo`, `command_redo` | Rückgängig, wiederholen |
| `command_batch` | Mehrere Befehle als einen Schritt ausführen |
| `game_play`, `game_stop`, `game_pause` | Spielen, stoppen, anhalten |
| `game_step`, `game_state` | Ein paar Schritte spielen (optional `interact` = E, `item` = Taste 1–9), nachschauen was los ist (Figur, Bälle, Meldungen, Figuren, Spielregeln, Gegenstände, Level) |
| `game_restart` | Das laufende Spiel neu starten |
| `game_logic_set` | Einen Wert im laufenden Spiel ändern (`variable`, `value`), z. B. zum Testen; das Level bleibt gleich |
| `game_item_set` | Anzahl eines Gegenstands im laufenden Spiel setzen (`item`, `count`) |
| `game_save`, `game_load`, `game_saves` | Spielstand speichern, laden, auflisten (`slot`) ([Tutorial 25](25-spielstaende.md)) |
| `project_save` | Speichern (das offene Level) |
| `project_export` | Spiel als Ordner ausgeben, der ohne Editor läuft: `folder` (vollständiger Pfad, neu oder leer, außerhalb des Projekts); nur gespeichert ([Tutorial 27](27-weitergeben.md)) |

Alle Befehle mit allen Feldern: [Editor-Konzept](../concepts/editor.md#m34-erste-editor-shell-und-ki-bedienung).

## Den Editor von einer KI steuern lassen

Der Editor kann ohne Fenster laufen und Befehle über **MCP** annehmen. MCP ist eine Sprache,
mit der KI-Programme Werkzeuge bedienen:

```sh
./build/fuhgame_editor --mcp examples/editor_demo
```

Eine KI bekommt dann dieselben Befehle wie oben. Beim Verbinden erfährt sie außerdem, dass es für
komplexe Formen die [CSG-Funktion](../concepts/csg-meshes.md) gibt (nur in C++, noch nicht als Befehl). Öffne dasselbe Projekt nicht gleichzeitig im
Editor-Fenster, sonst überschreibt einer die Arbeit des anderen.

## Bilder vom Editor machen

Für Anleitungen wie diese hier kann der Editor ein Bild speichern, ohne dass du klicken musst:

```sh
./build/fuhgame_editor examples/editor_demo --screenshot bild.ppm --console 'level_select {"id":"platform"}'
```

### Bewegliche Auflagen (P3.7)

`game_step` und `game_state` melden nach einem nativen Tick
`supportPlacement`: die Placement-ID der gerade tragenden dynamischen
Auflage oder null. Der Wert entsteht aus realen Kapsel-Kontakten und
kann nicht im Level gespeichert oder erzwungen werden. Es gibt keinen
separaten Mitfahr-Befehl. Siehe [Tutorial 12](12-bewegliche-plattformen.md).

### Kugelgelenke (P3.8)

`joint_create` akzeptiert `kind:"ball"`. Der freie Verbindungspunkt kann
mit `pivotOffset` in Metern verschoben werden. Die Achse bleibt
kanonisch z, ohne Drehbeschränkung. Keine Motoren, Servos oder
Gelenkgrenzen. `game_state` meldet die Weltpunkte `pivotA` und `pivotB`
und ihren Abstand `pivotErrorMeters`. Siehe [Tutorial 13](13-kugelgelenke.md).

### Federn und Dämpfer (P3.9)

`joint_create` mit `kind:"spring"`, `axis`, optionalem Pivot
und `travelMeters` sowie vollständigem `spring`-Objekt:
`stiffnessNewtonsPerMeter`, `dampingNewtonSecondsPerMeter`,
`equilibriumMeters`. `joint_set_spring` bearbeitet diese drei
authored Werte einer Verbindung; Undo/Redo und explizites Speichern.
`game_state` meldet gemessenen Weg und Geschwindigkeit, nicht
bloß eine Animation. [Tutorial 14](14-federn-und-daempfer.md).

### Brechbare Verbindungen (P3.10)

`joint_create` optional mit `breakLimits` oder nachträglich
`joint_set_break {"id":"weak","breakLimits":{"forceNewtons":5}}`.
Alternativ/zusätzlich `torqueNewtonMeters` (N·m um Körper-COM);
null für unzerbrechlich. `game_state` und `game_step` zeigen
`broken`, `load` und die einmaligen Ereignisse
`jointBreakEvents` der Spielsitzung. [Tutorial 15](15-brechbare-verbindungen.md).

### Physik-Inspector (P4.1)

`body_inspect {"id":"crate-1"}` listet die wirksamen Werte und Entity-IDs
für alle Körper der Platzierung. `body_set_properties` übernimmt vier
validierte Instanzwerte, z. B.
`body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":4.125,"bounce":0.125,"friction":0.875,"ccd":false}}`.
`properties: null` setzt einen vorhandenen Override zurück. Der Befehl ist
in `command_batch`, Undo/Redo und MCP verfügbar, verändert weder die
Prefab-Datei noch laufende Physikkörper. [Tutorial 16](16-physik-inspector.md).

### Kollisionsformen (P4.2)

`body_set_collider {"id":"crate-1","entity":"base","collider":{"shape":"capsule","size":[0.75,2,0.75],"offset":[0.5,-0.25,0]}}`
ändert genau einen Körper. `collider:null` entfernt nur den Geometrie-Override;
Materialwerte bleiben bestehen. `body_inspect` liefert die komplette
`collider`-Struktur und `colliderOverridden`. `game_state` zeigt tatsächliche
Runtime-Form und skalierte Größe beweglicher Körper. Der Befehl ist
batch-/Undo-fähig, per MCP verfügbar und ändert kein laufendes Spiel.
`body_create` unterstützt auch `capsule` und `cylinder`.
[Formen, Maße, Grenzen und Beispiele](17-kollisionsformen.md).

**Für eigene physikalische Spielmechaniken:** [Tutorial 11: Ziele und Auslöser](11-mechaniken-und-ziele.md).

**Zurück zur Übersicht:** [Alle Tutorials](../README.md)

### Kontaktmaterialien (P4.3)

`material_list` liest Vorlagen. `material_set_preset {"id":"grip","material":{"friction":0.625,"bounce":0.8}}`
speichert eine eigene Level-Vorlage. `body_set_material {"id":"crate-1","entity":"base","material":"grip"}`
kopiert Werte; statt einer ID ist ein Objekt mit beiden Koeffizienten erlaubt.
`null` entfernt die Kontaktüberschreibung bzw. löscht eine eigene Vorlage.
Alle drei Befehle sind über MCP verfügbar und die Änderungen undo-/batch-fähig.
[Tutorial 18](18-kontaktmaterialien.md).


### Gelenkgeometrie (P4.4)

```text
joint_set_geometry {"id":"hinge","pivotOffset":[0,0.5,0],"axis":"x","limitDegrees":60}
joint_set_geometry {"id":"slider","travelMeters":[-1,2]}
joint_set_geometry {"id":"hinge","pivotOffset":null,"limitDegrees":null}
```

Nur angegebene Geometriefelder ändern sich; Typ, Körper, Antriebe,
Federwerte und Bruchgrenzen bleiben erhalten. Null setzt Pivot auf Mitte
oder Grenzen auf frei. Nicht passende Felder oder Grenzen, die bestehende
Ziel- oder Federwerte ausschließen, werden atomar abgelehnt.
[Tutorial 19](19-gelenkgeometrie.md).

### Physikdiagnose (P4.5)

```text
physics_debug
game_play
game_pause {"paused":true}
game_step {"ticks":100}
physics_debug
physics_raycast {"start":[1.5,4,-1.5],"end":[1.5,-1,-1.5],"mask":4}
physics_raycast {"start":[0,8,0],"end":[0,-5,0],"mask":3}
game_stop
```

Beide Diagnosebefehle sind auch als MCP-Tools verfügbar. `physics_debug`
liefert Backend, Tick, Start-/Laufzeitformen, Quaternionen (XYZW),
Gewichtskraft, Kontaktpunkt auf B, Normale B→A, Normalimpuls (N·s),
äquivalente mittlere Normalkraft (N), vollständige Anzahlen und
Trunkierungsindikatoren. `contactsAvailable` kennzeichnet echte Messdaten.
`physics_raycast` liefert den ersten Treffer bzw. `hit: null`, mit
Weltkoordinaten, Normale, Layer, Segmentanteil und ggf. Placement/Entity.
Die optionale Bitmaske ist 1 Terrain, 2 fest, 4 dynamisch, 8 Spieler,
Standard 15. Nur im Play-Modus (auch pausiert), kein Dokument-Edit.
Siehe [Tutorial 20](20-physik-debug.md).

### Physik prüfen und anstoßen (P4.6)

```text
physics_check
game_play
game_body_push {"placement":"ball-1","velocity":[6,0,0]}
game_step {"ticks":30}
game_stop
```

`physics_check` sucht ohne Spielstart nach Körpern, die ineinander
beginnen, Gelenken mit über 100-fachem Massenunterschied und kleinen
Körpern ohne Kollisionsschutz, und schlägt jeweils eine Lösung vor.
`physics_fix {"code":"mass_ratio","placement":"..."}` behebt einen Hinweis mit einem
Schritt (auch `start_overlap` und `tunneling_risk`) und ist rückgängig machbar.
`game_body_push` gibt einem Körper im laufenden Spiel einen Stoß
(Geschwindigkeit in m/s, höchstens 50); das Level bleibt unverändert.

### Spielregeln, Spielstände und Figuren (M5, M9, M6)

```text
logic_set_variable {"variable":{"id":"lives","initial":3,"label":"Leben","hud":true,"min":0}}
logic_set_rule {"rule":{"id":"hit","when":{"event":"npc_touch","source":"chase-1-1"},"then":[{"do":"add","target":"lives","value":-1},{"do":"teleport","target":"checkpoint"}]}}
logic_set_rule {"rule":{"id":"dead","when":{"event":"variable","source":"lives"},"if":[{"variable":"lives","compare":"<=","value":0}],"then":[{"do":"lose","text":"Keine Leben mehr"}],"once":true}}
game_play
game_step {"ticks":60,"move":[0,-1]}
game_save {"slot":"test"}
game_load {"slot":"test"}
```

Ereignisse (`when.event`): `start`, `zone_enter`, `zone_exit`, `npc_touch`, `timer`, `variable`.
Aktionen (`do`): `set`, `add`, `message`, `timer_start`, `timer_stop`, `win`, `lose`, `hide`,
`show`, `teleport`, `servo`. Vergleiche in `if`: `==`, `!=`, `<`, `<=`, `>`, `>=`. Das ganze Format
steht im [Konzept Spiellogik](../concepts/game-logic.md).


## Quest-Graphen bearbeiten (QE-02D.1)

Im gespeicherten, gestoppten Spielprojekt:

```text
quest_list
quest_node_catalog
quest_create {"id":"delivery"}
project_save
quest_open {"asset":"delivery"}
quest_inspect
quest_validate
quest_save
quest_close {"discard":false}
```

`quest_batch {"operations":[...]}` bearbeitet Knoten, Kanten,
Deklarationen und Revision atomar; `quest_replace {"definition":{...}}`
ersetzt den vollständigen Graphen mit gleicher Asset-ID.
`quest_undo`/`quest_redo` arbeiten in der separaten Quest-History.
Kein automatisches Save, kein Schreiben aus Play. Die Tool-Argumente
und der Beispiel-Batch stehen im [Questgraph-Konzept](../concepts/quest-graph.md#quest-authoring-über-session--mcp-qe-02d1).


## Quests ohne Konsole bearbeiten (QE-02D.2)

Im Reiter **Quests** eine gespeicherte Quest öffnen oder mit stabiler ID anlegen.
Eine Kante wählen und einen Warte-, Ziel- oder Zweigknoten einfügen. Knotenwerte
mit **Wert übernehmen** ändern, Kanten mit **Ziel verbinden** umleiten.
**Quest Undo / Quest Redo** arbeiten getrennt vom Projekt-Undo; **Prüfen**
validiert den Graphen, **Quest Save** schreibt ihn und **Verwerfen** schließt
ohne Speichern. Dieselben Commands stehen über Konsole/MCP zur Verfügung.
**Graph öffnen** zeigt die Quest als Bild mit Formularen und Testlauf: [Tutorial 50](50-quest-graph.md),
Befehle dazu: [Quest-Editor](../concepts/quest-editor.md).
Alle Quests zusammen zeigt `quest_overview`; Vorlagen nennt `quest_templates`, zum Beispiel `quest_create {"id":"gefallen","template":"talk"}`.
