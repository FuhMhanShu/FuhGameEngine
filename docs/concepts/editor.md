# FuhGameEditor – Konzept

**Status:** M3.4 liefert eine erste Qt-freie Editor-Shell mit deutscher Oberfläche und gemeinsamen GUI-/MCP-Befehlen. Keine vollständige Entwicklungsumgebung. Die Bedienung erklären die [Tutorials](../README.md); diese Seite beschreibt Technik und Befehle. [ADR 004](../adr/004-editor-first.md) dokumentiert die Entscheidung.

## Warum

Ein Spieleentwickler soll ein Projekt in einem unabhängigen Verzeichnis anlegen,
Inhalte entwerfen, wiederverwenden, testen und ausliefern können. Eine Seed-Welt
ist eine Content-Option, keine technische Voraussetzung. Die vorhandenen
FuhGlGraphics-Komponenten für Viewport, Szenendokument, Gizmos, AssetDatabase,
Commands, UI und MCP bilden die Grundlage. Kein zweiter Szenengraph.

## Arbeitsbereiche

| Werkzeug | Erste Lieferung | Aufgaben |
| --- | --- | --- |
| Projektbrowser / Assets | M3 | Manifest, Import, stabile IDs, Abhängigkeiten, Vorschau, fehlende Referenzen |
| Szenen- und Level-Editor | M3 | Hierarchie, Auswahl, Transform-Gizmo, Grid/Snapping, Licht/Kamera, Spawnpunkte |
| Prefab-/Komponenteninspektor | M3 | Schemata, Felder, Defaults, Varianten, Overrides, Wiederverwendung |
| Generator-Workbench | M3 | Seed, Raum-/Dungeon-Module, Epochen-Objekte, vorhandene Weltgeneratoren, Vorschau, manuelle Overrides |
| Play-/Debug-Fenster | M3 | Play/Pause/Step/Stop, Logs, Debug-Overlay; getrennte Runtime-Sitzung |
| Physik-/Kamera-Inspector | M4 | Kollisionsformen, Trigger, Eigenschaften, Input-Mapping, Kamera-Rigs |
| Logikgraph | M5 | Typisierte Pins, Events, Bedingungen, Variablen, Actions, Untergraphen, Breakpoints |
| Navigation/Verhalten | M6 | Navmesh-/Pfad-Overlay, Spawn/Patrouille, Verhaltensdaten |
| Animationseditor | M7 | Clips, Zustände, Übergänge, Marker, Skeleton und Vorschau |
| UI-Editor | M7 | Layout, Styles, Bindings, Auflösungs-/Lokalisierungsvorschau |
| Effekt-/Audioeditor | M7 | Partikel, Licht, Decals, Sound-Events, Vorschau, Tier-Budgets |
| Gameplay-Dateneditor | M8 | Attribute, Fähigkeiten, Items, Beute, Dialoge, Quest-/Encounter-Regeln |
| Projekt-Export | M10 | Plattform, Profil, Abhängigkeiten, Build-Log, Player und Lizenzhinweise |

## Datenmodell und Grenzen

Das [Projektmanifest](project-manifest.md), die [Komponenten- und Prefab-Dokumente](prefabs.md) und [Level-Dokumente](levels.md) sind als Headless-Formate v1 implementiert. Die Materialisierung verwendet vorhandene SceneBindings und AssetDatabase-Importdaten. Die übrigen Dokumentformate und Verzeichnisse sind Zielstruktur.

```text
MyGame/
  project.json          # Projekt-ID, Formatversion, Engine-Version, Startlevel, Module
  assets/               # Quellassets und Importmetadaten
  levels/               # authored | procedural | hybrid, stabile Asset-IDs
  prefabs/              # Entity-Schema + Szenenteilbaum + Overrides
  gameplay/             # optionale Logikgraphen und Moduldaten
  settings/             # Eingabe, Grafik, Spielparameter
  cache/                # abgeleitete, verwerfbare Daten
  build/                # Export, getrennt von Quellassets
```

Der Editor und der Player benutzen dieselben versionierten Daten und
validierenden Loader. Stabile Projekt-/Asset-IDs sind nicht flüchtige ECS-Handles.
Referenzen dürfen nicht auf absolute Entwicklerpfade angewiesen sein.
Der vorhandene `.fasset`-Pfad für Grafikdaten bleibt erhalten; Gameplay-Schemas
erweitern ihn über Referenzen. Generatoren speichern Seed, Version, Parameter
und manuelle Overrides, nicht zwangsläufig jedes erzeugte Dreieck. Ein
handgebautes Level kommt ohne Seed und Generator aus.

## Editing und Play

1. Auswahl/Gizmo/Inspector erzeugt eine validierte Command-Operation.
2. Der Command aktualisiert Projekt-/Szenendaten, markiert Änderungen und ist rückgängig machbar.
3. Play materialisiert eine eigene Runtime-Sitzung aus dem Projektzustand; keine implizite
   Rückschreibung. Pause/Step betreffen den Gameplay-Takt.
4. Stop räumt laufzeitbesessene Entities, Jobs und Ressourcen auf; explizite Übernahme
   einzelner Änderungen ist ein eigener Undo-fähiger Command.
5. Der Player lädt dasselbe Projekt ohne Editor-Module. Endgültige Cook-/Export-Schritte in M10.

Die MCP-Werkzeuge verwenden dieselbe autorisierte Command-Schicht und
Validierung wie die UI. Read-only-Abfragen brauchen keine Mutation.
Graphen sind typisierte Daten mit Register bekannter Knoten, Schrittbudget und
Diagnose; sie können Headless laufen. Native Erweiterungen sind bewusst geladene,
vertrauenswürdige Module, nicht beliebige ausführbare Asset-Daten.

## M3.4: Erste Editor-Shell und KI-Bedienung

```sh
./build/fuhgame_editor                                   # Startseite: neues Projekt oder öffnen
./build/fuhgame_editor --new mein-spiel --template dungeon
./build/fuhgame_editor examples/editor_demo
./build/fuhgame_editor --mcp examples/editor_demo
./build/fuhgame_editor examples/editor_demo --screenshot editor.ppm --console 'level_select {"id":"platform"}'
```

Die GL-3.3-Oberfläche nutzt die gepinnten FuhGlGraphics-Widgets und den FuhGLCore-ForwardRenderer. Projekt, Startlevel, Platzierungen, Prefab-Entity-IDs und vorhandene Manifest-Assets sind sichtbar. Der Viewport zeichnet bewusst farbige Platzhalter aus dem tatsächlich materialisierten Node-Teilbaum, noch keine importierten Spielmodelle. Die neun TRS-Werte im Reiter „Objekt“ werden mit „Übernehmen“ als ein Command übernommen.

Aufbau des Fensters (Referenzgröße 1120 × 720, dynamisch skalierbar): oben Titel, Status (Projekt, Level, gespeichert/Spiel läuft) und die Knöpfe Spielen/Stopp, Pause/Weiter, Rückgängig, Wiederholen, Speichern und Hilfe; links „Szene“ (Platzierungen) und „Bausteine“ (Manifest-Assets); in der Mitte die „3D-Ansicht“; rechts als aufklappbare Kopfzeilen untereinander (Werkzeugkasten wie `QToolBox`) die Reiter „Objekt“ (Inspector), „Welt“ (Dungeon-Generator), „Räume“ (Raum-Overrides und Spawn-Regeln), „Dinge“ (Epochen-Objekte), „Spiel“ (Bälle, Kisten, Auslöser), „Physik“ (Eigenschaften ausgewählter Körper) und „Orte“ (interaktive Karte für den Geo-Import); unten „Meldungen“ mit Befehlszeile. Knöpfe haben Tooltips, Meldungen erscheinen als deutsche Sätze (Konsolenbefehle zeigen `OK >`/`FEHLER >` mit JSON). Tastenkürzel: Strg+Z, Strg+Y, Strg+S, Entf (Objekt löschen), Esc (Hilfe schließen). Der Laufzeitpfad für Spiele bleibt GL 3.1. Details zur [Fensteranpassung, Mausumrechnung und 3D-Projektion](editor-window.md) mit Screenshots und Regressionstests. Die [frei steuerbare Editor-Kamera](editor-camera.md) bietet Drehen, Verschieben, Zoom, Übersicht und Objekt-Fokus getrennt vom Spiel.

Die Konsole akzeptiert `tool {json}`; das getrennte GL-freie `--mcp`-Programm nutzt newline-delimited JSON-RPC 2.0 mit `initialize`, `ping`, `tools/list` und `tools/call`. Beide verwenden dieselbe Session und dieselben stabilen IDs, Validierungen und Commands. Kein Fernzugriff auf eine bereits geöffnete GUI und keine gleichzeitige Bearbeitung desselben Projektordners: der MCP-Host öffnet eine eigene Session. Der Host akzeptiert keine beliebigen Pfade oder ausführbaren Skripte. `project_save` schreibt das Manifest (nur wenn geändert) und das offene Level. `effect_save` speichert ausdrücklich das geöffnete VFX-Rezept; Effektentwürfe besitzen eine eigene begrenzte Historie. Ausnahmen zu reinen Speicher-Edits sind außerdem die von `geo_import` heruntergeladenen Dateien und `project_export`, das nur außerhalb des Projektordners schreibt. Undo/Redo laufen über die `CommandStack` aus FuhGlGraphics: jede Dokumentänderung ist ein Command mit vollständigem Vorher-/Nachher-Zustand des Level-Dokuments, begrenzt auf 32 Schritte; ein Log hält die letzten 256 Execute-/Undo-/Redo-Einträge. Ein fehlgeschlagenes Undo oder Redo lässt das Dokument unverändert. Undo/Redo stellen auch die Auswahl wieder her. `command_batch` führt bis zu 64 Edit-Edit-Commands (`level_set_transform`, `level_place`, `level_delete`, `level_duplicate`, `level_snap_to_ground`, `world_set_dungeon`, `world_clear`, `level_set_camera`, `dungeon_room_override`, `dungeon_spawn_rules`, `joint_create`, `joint_set_geometry`, `joint_delete`, `joint_set_motor`, `joint_set_slider_motor`, `joint_set_servo`) als eine Transaktion aus: alle gelingen und bilden einen Undo-Schritt, sonst ändert sich nichts. Änderungen ohne Wirkung erzeugen keinen Eintrag. Die Replay-Datensätze (`{"cmd", "arguments"}`) aus `command_history` bauen das Dokument auf dem ungespeicherten Ausgangsprojekt in derselben Reihenfolge wieder auf. Generierte Platzierungen werden über Hybrid-Overrides geändert; Generatoren müssen nativ registriert sein (die Shell liefert noch keine Fachgeneratoren mit).

| Tool | Zweck |
| --- | --- |
| `project_info` | Projekt, Startlevel, Asset-Status, Dirty-State, Welt (beim Dungeon mit Räumen, Portalen, Hash) |
| `level_list` | Aufgelöste Platzierungen und Auswahl |
| `level_select`, `level_inspect` | Stabile Placement-ID, native Prefab-Entity-IDs |
| `level_set_transform` | ID, translation, rotation-degrees und scale (je 3 Zahlen) |
| `level_delete` | Platzierung löschen; generierte Inhalte erhalten einen Entfernen-Override |
| `level_snap_to_ground` | Höhe einer Platzierung auf den Boden der Level-Welt an ihrem X/Z setzen |
| `level_place` | Prefab-Asset als neue authored Platzierung setzen (`id` optional, sonst `<prefab>-1`, `-2` …; TRS optional), wird ausgewählt |
| `level_duplicate` | Kopie als neue authored Platzierung (`newId` optional, sonst `<id>-copy`), wird ausgewählt |
| `world_set_dungeon` | Level-Welt zu einem modularen Dungeon machen oder dessen Parameter ändern; fehlende Felder bleiben |
| `dungeon_room_override` | Raum `room` mit `tag` kennzeichnen (null entfernt), mit `clearProps` leeren und/oder mit `type` umwidmen (null: generierte Rolle) |
| `dungeon_spawn_rules` | [Spawn-Regeln](levels.md#spawn-regeln) des Dungeons ersetzen (`rules`: `tag`, `roomType`, `prefabAsset`, `count`) |
| `world_clear` | Level-Welt (Geo oder Dungeon) entfernen; Platzierungen bleiben |
| `level_set_camera` | Start-Kamera des Levels (`behind`, `above`, `eyes`); im Level-Dokument als optionales `camera`, fehlt = `behind` |
| `prop_catalog` | Epochen-Objekte einer Epoche (`era`) mit Generator-Schlüssel und Familie |
| `prop_create` | Epochen-Objekt als Prefab `prefabs/props/<id>.json` anlegen und registrieren; mit `translation` zugleich platzieren ([Epochen-Objekte](#epochen-objekte)) |
| `audio_get`, `audio_generate`, `audio_analyze`, `audio_play`, `audio_stop`, `audio_set`, `audio_delete` | Klänge und Musik des Projekts ([Erzeugen](audio-erzeugen.md)) |
| `cinematic_list`, `cinematic_get`, `cinematic_at`, `cinematic_set`, `cinematic_create` | [Zwischenszenen](cinematics.md#stand) lesen, einen Moment prüfen, ersetzen und anlegen |
| `mesh_list`, `mesh_import`, `mesh_set`, `mesh_reset`, `mesh_remove`, `mesh_place` | Meshes des Projekts ansehen, ändern, importieren und platzieren ([Meshes](meshes.md#befehle-konsole-und-mcp)) |
| `prop_set_detail` | Polygone eines platzierten Epochen-Objekts reduzieren: `id`, `percent` 5–100 (100 = alle); Undo, Batch und MCP ([Polygone](#polygone-eines-objekts-reduzieren)) |
| `body_create` | Kugel, Kiste, Kapsel, Zylinder oder Halterung (`physics.body`, `stationary:true` für eine feste Box) als Prefab anlegen; mit `translation` zugleich platzieren; `ccd` (Standard `true`) konfiguriert den nativen Kollisionsschutz ([Spiel-Bausteine](#spiel-bausteine)) |
| `body_inspect` | Wirksame Material- und Collider-Eigenschaften je Entity einer Platzierung, mit Override-Status |
| `body_set_properties` | Masse, Reibung, Abprallen und CCD einer beweglichen Körperinstanz setzen oder mit null zurücksetzen |
| `material_list` | Eingebaute und eigene Kontaktmaterial-Vorlagen lesen |
| `material_set_preset` | Eigene Level-Vorlage speichern oder mit null löschen |
| `body_set_material` | Kontaktwerte eines festen oder beweglichen Körpers setzen (Werte, Vorlagen-ID oder null) |
| `body_set_collider` | Geometrie, Maße und Versatz einer Körperinstanz setzen oder mit null zurücksetzen; Undo, Batch und MCP |
| `joint_set_geometry` | ID und Teilmenge von pivotOffset, axis, limitDegrees, travelMeters; atomar/Undo, Antriebe bleiben erhalten |
| `joint_set_break` | `id`, `breakLimits`: Kraft-/Momentgrenze für jede Verbindung, null deaktiviert; Undo, laufender Snapshot unverändert |
| `joint_set_spring` | Authored Federwerte per ID ändern (k, c, Ruhelage); undo-fähig, laufender Snapshot bleibt unverändert |
| `joint_list` | Gespeicherte Verbindungen mit stabilen Platzierungs-IDs lesen |
| `joint_create` | Zwei authored Bausteine verbinden (mindestens einer dynamisch); `id`, `a`, `b`, `kind` (fixed/hinge/slider/ball/spring), optional `axis` (x/y/z, Standard z), `limitDegrees` (1–179 oder null), `pivotOffset` (XYZ-Abstand vom Mittelpunkt), `motor` (Scharnier), `travelMeters`, `sliderMotor` (Schieber), `spring` (Federwerte in SI), `breakLimits` (N/Nm) |
| `joint_set_motor` | `id`, `motor`: Scharnier-Antrieb ändern (Undo) oder mit null ausschalten |
| `joint_set_slider_motor` | `id`, `sliderMotor`: Schiebeantrieb ändern (Undo) oder mit null ausschalten |
| `joint_set_servo` | `id`, `servo`: Ziel, Tempo, Kraft und optionale Trigger-Regeln setzen, null deaktiviert; Undo |
| `joint_delete` | Verbindung anhand ihrer ID lösen, Körper bleiben; Undo möglich |
| `trigger_create` | Auslöser-Zone (`trigger.zone`) als Prefab `prefabs/game/trigger-<n>.json` anlegen; mit `translation` zugleich platzieren |
| `npc_create` | Figur (`npc.agent`: `behavior` patrol/chase/guard, `speed`, `sight`, `patrol`, `radius`, `height`) als Prefab `prefabs/game/<behavior>-<n>.json` anlegen; mit `translation` zugleich platzieren ([Spiellogik](game-logic.md#figuren-und-navigation-m6-grundlage)) |
| `logic_get` | Regeln, Werte und Timer des Levels plus `ruleTexts` (deutsche Sätze) |
| `logic_set_variable`, `logic_set_timer`, `logic_set_rule` | Wert, Timer oder Regel anlegen bzw. mit gleicher `id` ersetzen; strikt geprüft, Undo ([Format](game-logic.md#regeln-im-level-dokument)) |
| `logic_delete` | `kind` (variable/timer/rule), `id`; noch benutzte Werte und Timer werden abgelehnt; Undo |
| `game_get` | `game.json` (spielweite Werte, Timer, Gegenstände, Regeln, `keepLevels`), `ruleTexts`, `file`, alle Level (`path`, `id`, `start`, `open`) ([Spiel über mehrere Level](game-world.md)) |
| `game_set`, `game_delete` | `kind` (variable/timer/item/rule) mit `value` bzw. `id`; gegen alle Level geprüft und sofort gespeichert (kein Undo); legt `game.json` beim ersten Mal an |
| `game_options` | `keepLevels` (bool), sofort gespeichert |
| `level_create` | `id`: leeres `levels/<id>.json` anlegen und in `levels` eintragen; Datei und Manifest sofort gespeichert; nur ohne ungespeicherte Änderungen |
| `level_open` | `id` (Level-ID oder Pfad): anderes Level des Projekts öffnen; nur ohne ungespeicherte Änderungen; stoppt das Spiel, Undo beginnt leer |
| `geo_import` | Echtes Gelände und OSM-Daten für einen Ort (bbox, Ortsname oder Mittelpunkt + Radius) laden und als Level-Welt setzen |
| `command_batch` | Mehrere Edit-Commands als eine Transaktion und ein Undo-Schritt |
| `command_undo`, `command_redo` | Dokumentzustand und Auswahl rückgängig/wiederherstellen |
| `command_history` | Undo-Tiefe, Execute-/Undo-/Redo-Log, Replay-Datensätze |
| `game_play`, `game_stop` | Isolierte Play-Sitzung des aktuellen (auch ungespeicherten) Levels starten/beenden; ohne Welt auf flachem Boden |
| `effect_set_timeline` | `{"duration":10,"loop":false}`: Dauer und Loop gemeinsam ändern, bestehende Schichtfenster bleiben unverändert. Zeitfenster mit `effect_patch_layer` bearbeiten. |
| `effect_open`, `effect_inspect`, `effect_patch_layer`, `effect_replace` | Registriertes VFX-Rezept als isolierten Entwurf öffnen, lesen und validiert bearbeiten. |
| `effect_create {id,name,template}` | Erstellt ein neues Rezept aus `fire` oder `sparks` in `effects/`; sichere, getrennte Datei, undo-fähige Registrierung; danach `project_save` vor `effect_open`. |
| `effect_undo`, `effect_redo`, `effect_save`, `effect_close` | Rezept-Historie, explizit speichern oder bewusst schließen ([Tutorial 33](../tutorials/33-effekt-bearbeiten.md)). |

Der Reiter **Effekte** (B.2.1) verwendet diese Session-Befehle direkt. Asset-/Schichtauswahl erfolgt anhand stabiler IDs, nicht anhand von Anzeigenamen. Eingabefelder übernehmen Zahlen gemeinsam als einen Patch; die Farbvorgaben ändern RGB unter Erhalt der Deckkraft. Rezept-Historie und Speichern sind von der Level-Historie getrennt. Nur Partikel und Licht sind derzeit im Inspektor einstellbar. [Tutorial 34](../tutorials/34-effekt-inspektor.md) erklärt die grafische Bedienung.
| `game_effect_start` | `{"asset":"embers","position":[-1.6,0.55,-5]}`: registriertes VFX-Rezept im laufenden Spiel auslösen; gibt `effectHandle` (Slot, Generation als Zeichenkette) zurück |
| `game_effect_move` | `{"slot":0,"generation":"1","position":[0,1,-2]}`: Emissionsursprung und Licht verschieben |
| `game_effect_stop` | `{"slot":0,"generation":"1"}`: aktive Instanz stoppen; alte Handles werden abgelehnt. Alle drei Befehle ändern keine Projektdatei |
| `game_pause` | `{"paused": bool}`: Spieltakt anhalten/fortsetzen |
| `game_step` | `ticks` (1–600 feste 1/60-s-Schritte), optional `move` [x, z], `jump`, `interact` (nächste Tür öffnen/schließen und „benutzen“ für `zone_use`) und `item` (Taste 1–9 für `item_use`), für native Module `key` (Buchstabentaste) und `pick` (Klick auf ein `PickTarget`); auch pausiert. Ein `level_load` öffnet das Ziel-Level im Editor und spielt dort weiter |
| `game_joint_motor` | `id`, `motor`: Antrieb im laufenden/pausierten Spiel ändern, ohne das Level zu ändern |
| `game_joint_slider_motor` | `id`, `sliderMotor`: Schiebeantrieb nur im laufenden/pausierten Spiel ändern |
| `game_joint_servo` | `id`, `servo`: Zielsteuerung nur in der laufenden/pausierten Play-Sitzung ändern |
| `game_restart` | Laufendes Spiel stoppen und neu starten |
| `game_logic_set` | `variable`, `value`: Wert nur im laufenden Spiel setzen (spielweite als `game.<id>`) |
| `game_item_set` | `item`, `count`: Gegenstand nur im laufenden Spiel setzen |
| `game_save`, `game_load`, `game_saves` | Spielstand im Slot speichern (mit Spielzustand), laden (Level des Spielstands öffnen, Neustart + Laden) und auflisten ([Spielstände](game-logic.md#spielstände-runtimesavegame)) |
| `game_state` | Laufend/pausiert, Ticks, Spielerposition, aktive Effekte (`effectsActive`), Kollisions-Chunks, Entities, Türen, Körper (`backend`, `total`, `moving`, `impacts`, `list` mit Position, Quaternion XYZW und `ccd`/`ccdActive`), Zonen (`fired`, `inside`), `characterCollider` (`capsule`/`envelope`), `triggerEvents` (`enter`/`stay`/`exit` des letzten Ticks) Halterungen (`anchors`: Placement-ID, Mittelpunkt) und Verbindungen (`joints`: `active`, `angleDegrees`, `angularSpeedDegreesPerSecond`, `runtimeMotor`, `displacementMeters`, `linearSpeedMetersPerSecond`, `runtimeSliderMotor`; bei Kugelgelenken auch `pivotA`, `pivotB`, `pivotErrorMeters`), die letzten zehn Meldungen, Figuren (`npcs`, `navigation`), bei nativen Modulen `moduleModels` und bei Regeln `logic` (Ergebnis, Werte, Timer, HUD, Meldungen, Verstecktes), `level` und bei einem Spiel `game` (Werte, Timer, Gegenstände, `useKeys`, Spielzeit, Ergebnis) |
| `project_save` | Explizit speichern: Manifest (falls geändert), dann das offene Level |
| `project_export` | Gespeichertes Projekt als Spielordner ausgeben (`folder`: absolut, neu oder leer, außerhalb des Projekts): Player, `game/` (Manifest, alle Level, `game.json`, Manifest-Assets samt Sidecar und Hinweisdateien), `start.sh`/`start.bat`, `LIESMICH.txt`, `licenses/`; abgelehnt bei ungespeicherten Änderungen. Die Kopie wird zur Probe geladen, ein Fehler entfernt den Ordner. GUI: **Weitergeben** |

Der Headless-Test `editor_session` prüft Validierung, Rollback, Undo/Redo, Transaktionen, Log, Replay, History-Grenze, Save/Reload und MCP. Der Ubuntu-Smoke startet echte StdIO-MCP-Requests und rendert den Editor vor und nach einem KI-Command in einen GL-Framebuffer. `tools/editor/smoke.py` prüft Pixel und die unveränderten Projektdateien und erzeugt PNG-Aufnahmen. Der [Player](../entwickler.md#player-mit-geo-welt) startet ein so gespeichertes Projekt. Noch offen: Live-Nachweis der Overpass-Abfrage, Wasserflächen und Materialien in der Geo-Vorschau, vollständige Abnahme großer Welten, vollständiger Szenenbaum, assetbasierte Mesh-/Materialvorschau, Asset-Import, weitere Komponenten, langfristige Performance. Der Dungeon-Stil bleibt unabhängig. Die [direkte Objektbearbeitung](editor-gizmos.md) ergänzt die Shell um Picking und transaktionale Transformationsgriffe.

### Neues Projekt

Ohne Projektordner zeigt der Editor eine Startseite. Links legt „Anlegen und öffnen“ ein Projekt aus einer
Vorlage an: der Name wird zur Projekt-ID und zum Ordnernamen (`project::projectIdFromName`: Kleinbuchstaben,
Ziffern, `-`, Umlaute transkribiert), die Vorlage ist „Leer“ (Platzierung `spawn` auf flachem Boden) oder
„Dungeon“ (mittelalterlicher Dungeon, Seed 1, Start im Eingangsraum). Rechts stehen alle Projekte im
Projektordner und dessen `examples` (`project::findProjects`). Projektordner ist das aktuelle Verzeichnis
oder `--projects DIR`. `--new DIR [--name NAME] [--template leer|dungeon]` legt ohne Startseite an.

`project::createProject` aus `<fuhgame/project/project_template.hpp>` (die Engine-Version gibt der Aufrufer mit) schreibt `project.json`,
`levels/start.json` und `prefabs/marker.json` nur in einen neuen oder leeren Ordner und räumt bei einem
Fehler alles wieder ab. Für Skripte füllen `--start-name` und `--start-click LABEL` die Startseite aus
(nur mit `--screenshot`). Der Test `editor_session` prüft die M3-Abnahme: leeres Projekt → zwei Räume aus
einem Seed → Spawn → Play → Stop ohne Dateiänderung → Speichern → erneut öffnen; außerdem die
Dungeon-Vorlage und abgewiesene Namen/Ordner.

![Startseite](../images/tutorial/start.png)

### Löschen und Duplizieren

`level_delete` entfernt eine authored Platzierung. Eine generierte Platzierung erhält einen
Override mit `replacement: null`; ihre ID bleibt reserviert. `level_duplicate` kopiert
Prefab, Variante und Transform in eine neue authored Platzierung und wählt sie aus, auch bei
generierten Vorlagen. Der Reiter „Objekt“ hat dafür die Knöpfe „Kopieren“ und „Löschen“. Beide
Commands sind undo-fähig und in `command_batch` erlaubt. „Auf Boden“ (`level_snap_to_ground`) setzt die ausgewählte Platzierung auf den
Boden der Level-Welt; ohne Welt meldet der Command einen Fehler.

### Drag-and-Drop

Ein Prefab aus „Bausteine“ lässt sich mit gedrückter linker Maustaste in den
3D-Viewport ziehen. Ab 6 px Bewegung beginnt der Drag; die Konsole zeigt den Zielpunkt und ein
oranger Vorschau-Würfel steht am Boden. Der Zielpunkt kommt aus einem Strahl durch den
Mauszeiger: mit Geo-Welt geschnitten mit dem Höhenfeld (Ray-March plus Bisektion), sonst mit
dem Boden y = 0. Beim Loslassen ruft der Editor `level_place` mit der auf Zentimeter
gerundeten Position auf; die neue Platzierung ist ausgewählt und per Undo entfernbar. Loslassen
außerhalb des Bodens oder Escape bricht ab. Welt-Assets („(Welt-Daten)“, Höhenkarte und OSM-Daten)
und fehlende Assets lassen sich nicht ziehen. Für Skripte und den Smoke-Test spielt
`--drag ASSET X Y` (Viewport-Pixel, nur mit `--screenshot`) die Geste über die echte
UI-Ereignisverarbeitung ab.

### Dungeon-Generator

Der Reiter „Welt“ zeigt alle [Parameter](levels.md#dungeon-welt-v2):
Epoche (Mittelalter/Antike/Moderne), Zufallszahl (Seed), Felder B/T (Raster), Räume/Rundwege, Feldgröße,
die Schieberegler „Große Räume“ und „Türen“ sowie „Möbel“ und „Verzierungen“. „Erzeugen“ (bei vorhandenem
Dungeon „Übernehmen“) schickt alle Felder als einen `world_set_dungeon`-Aufruf: ein Undo-Schritt,
Bereichsprüfung in der Session, Fehler unter „Meldungen“. „Würfeln“ erhöht nur den Seed, „Entfernen“ ruft
`world_clear`. Eine Geo-Welt ersetzt der Knopf nur ausdrücklich („Geo-Welt ersetzen“, per Undo umkehrbar).
Darunter stehen Anzahl von Räumen und Möbeln.

Der Reiter „Räume“ listet jeden Raum mit Nummer, deutschem Typ und Zellgröße, Markierung `[Start]`/`[Ziel]`,
Name (`<boss>`), geleerten Räumen (`(leer)`) und umgewidmeten Räumen (`(war Kammer)`). Ein Klick auf einen
Raum in der Liste oder in der 3D-Ansicht (Strahl auf den Boden) wählt ihn, markiert ihn gelb und öffnet den
Reiter. Namensfeld, Typ-Auswahl („wie erzeugt“ = generierte Rolle; bei Ein- und Ausgang gesperrt), „Leer“
und „Raum ändern“ setzen einen [Raum-Override](levels.md#raum-overrides) (`dungeon_room_override`, ein
Undo-Schritt). Ändern neue Parameter den Raumgraphen, verwerfen „Übernehmen“/„Würfeln“ die Overrides und
melden ihre Anzahl. Darunter zeigt „Was erscheint in den Räumen?“ die [Spawn-Regeln](levels.md#spawn-regeln)
(`2x boss in <boss>`) und als letzte Zeile „(neue Regel)“. Zwei Auswahllisten wählen die Räume (alle, ein
vorhandener Name oder ein Raumtyp) und das Prefab, das Feld „Stück“ die Anzahl 1–4; „Hinzufügen“ hängt eine
neue Regel an, „Ändern“ ersetzt die gewählte, „Löschen“ entfernt sie. Jede Änderung schickt die ganze Liste
an `dungeon_spawn_rules` (ein Undo-Schritt).
Die Felder folgen dem Dokument, also auch Undo/Redo;
ohne Dungeon zeigen sie die Standardwerte. Während einer Play-Sitzung sind sie gesperrt.

Dieselben Änderungen gehen per Konsole oder MCP, z. B.
`world_set_dungeon {"era":"antique","roomCount":14,"gridWidth":7}`; fehlende Felder behalten ihren
Wert. Das zuletzt erzeugte Ergebnis bleibt im Cache. `project_info` listet Räume mit Typ,
Mitte, Größe und Abstand zum Eingang, die Spawns (ID, Raum, Prefab, Position, Blickrichtung) sowie
`topologyHash`, `entrance` und `exit`. Spawn-Regeln setzt `dungeon_spawn_rules`; der Viewport zeigt
jeden Spawn als violetten Pfosten, die Play-Sitzung instanziiert sie. Der Viewport
zeigt Architektur und Requisiten von schräg oben ohne Decken, beleuchtet von den Fackeln und
Lampen des Dungeons (die 60 nächsten zum Blickpunkt bzw. zur Figur, leichtes Flackern); Drag-and-Drop und „Auf Boden“ setzen
Platzierungen auf den Boden (y = 0). Die Play-Sitzung startet im Eingangsraum mit steiler Kamera.
Für Skripte und den Smoke-Test öffnet `--generator` den Reiter „Welt“, `--room N` wählt einen Raum aus der Liste, `--rule N` eine Spawn-Regel, `--view-click X Y` klickt in den Viewport und `--click LABEL` drückt einen
sichtbaren Button über die echte UI-Ereignisverarbeitung.

![Reiter „Welt“ mit generiertem Dungeon](../images/tutorial/dungeon-bauen.png)

<sub>`fuhgame_editor examples/dungeon_demo --generator --screenshot` (Seed 7, Mittelalter, 9 Räume, 228 Möbel, 8 Spawns aus einer Regel).</sub>

Noch offen: Schatten der Dungeon-Lichter. Raumgrößen folgen dem Raumgraphen (Seed, Raster,
`largeRoomChance`) und haben keinen eigenen Override.

#### Türen

Im Spiel sind geschlossene Türen Kollisionsboxen über der ganzen Portalbreite. Taste E im
Editor-Play und im Player (`interact` in `game_step`) öffnet oder schließt die nächste Tür
in 2,2 m Reichweite. Eine Tür gleitet in 0,4 s seitlich in die Wand und gibt den Durchgang
erst frei, wenn sie ganz offen ist; beim Schließen sperrt sie sofort. Eine
Tür schließt sich nicht, während die Figur darin steht. Der Header zeigt „E: Tür auf“ bzw. „E: Tür zu“, wenn eine Tür
in Reichweite ist; `game_state` meldet `doors` mit `total`, `open` und `inReach`. `project_info`
listet die Portale mit Position, verbundenen Räumen und ob sie eine Tür haben. Der Türzustand
gehört zur Play-Sitzung, nicht zum Dokument: jeder Start beginnt mit geschlossenen Türen.
Die Logik steckt in `runtime::DungeonDoors` (GL-frei, auch vom Player genutzt).

### Epochen-Objekte

Der Reiter „Dinge“ bietet alle 90 Epochen-Objekte der FuhGlGraphics-Generatoren (PA-2: Möbel, Türen,
Werkzeug, Behälter, Licht; je 30 für Mittelalter, Antike, Moderne) mit deutschen Namen, Filter nach
Familie, Zufallszahl (Seed), „Abwechslung“ (`variation`) und „Abnutzung“ (`wear`). Ein Eintrag lässt sich
wie ein Baustein in die 3D-Ansicht ziehen (Vorschau des echten Meshes am Zielpunkt) oder mit „In die Mitte
stellen“ setzen (im Dungeon in den Eingangsraum). Beides ruft `prop_create` mit `translation` auf.

`prop_create` schreibt ein Prefab mit einer Entity `base` (`scene.transform` und `prop.period`) nach
`prefabs/props/<id>.json` (Standard-ID `<era>-<kind>-<seed>`, `_` wird `-`), trägt es ins Manifest ein
und setzt optional die Platzierung, alles als ein Undo-Schritt. Wie bei `geo_import` ist die Datei die
Ausnahme vom expliziten Speichern: sie wird sofort geschrieben, nie überschrieben (andere Inhalte unter
derselben ID werden abgewiesen), ein identisches Objekt wird wiederverwendet, und Undo entfernt nur die
Manifest-Referenz. Die Komponente `prop.period` v1 (`<fuhgame/project/period_prop.hpp>`) speichert nur
Parameter (`era`, `kind`, `seed`, `variation`, `wear`). `bakeLevelPeriodProps` erzeugt beim Materialisieren
LOD 0 als ein Mesh, die Weltmatrix des Knotens, eine Welt-AABB und die Lichthinweise. Der Editor zeichnet
das Mesh statt des Platzhalters (Auswahl als orangefarbene Platte), beleuchtet mit den Lichthinweisen;
Play-Sitzung und Player setzen die AABB als statische Kollisionsbox, der Player zeichnet Mesh und Licht.
Für Skripte zieht `--drag thing:KIND X Y` ein Objekt der aktuell gewählten Epoche.

![Reiter „Dinge“](../images/tutorial/dinge.png)

#### Polygone eines Objekts reduzieren

Ist ein Epochen-Objekt ausgewählt, zeigt der Reiter „Objekt“ den Regler „Polygone“ (5–100 %) und die
Zahl der Dreiecke. Beim Ziehen ändert sich nur die Vorschau in der 3D-Ansicht. Beim Loslassen ruft der
Editor einmal `prop_set_detail` auf, das ist ein Undo-Schritt. Pfeiltasten gehen auch.

- Der Wert gilt nur für diese Platzierung und steht als [`meshDetail`](levels.md#polygone-je-platzierung-meshdetail)
  im Level. Kopien übernehmen ihn, das Prefab bleibt unverändert.
- Play-Sitzung und Player zeichnen dasselbe reduzierte Mesh. Die Kollisionsbox bleibt gleich.
- Form, Farben und harte Kanten sind geschützt ([`simplifyMesh` mit `preserveDetail`](lod.md#polygone-reduzieren)).
- Die Truhe im Bild: 2.956 → 739 Dreiecke (25 %). 50 % ist bei ihr kaum zu sehen, bei 10 % gibt es sichtbare Schäden.
- `level_inspect` und `prop_set_detail` melden `percent`, `triangles` und `fullTriangles`.
- Für Skripte: `--detail PROZENT` zieht den Regler, `--detail-hold PROZENT` hält ihn nur (Vorschau).

![Regler „Polygone“ mit einer Truhe bei 25 %](../images/tutorial/polygone.png)

Noch offen: bewegliche Teile (Türflügel, Deckel) als Gameplay, LOD-Wechsel, feinere Kollisionsformen.

### Spiel-Bausteine

Der Reiter „Spiel“ bietet Ball, Kiste, schwere Kiste (20 kg), Auslöser-Zone, Halterung und die Figuren
Wache, Jäger und Wächter (`npc_create`, [Tutorial 26](../tutorials/26-figuren.md)); darunter führen
Knöpfe zu „Verbindungen“, „Ziele“ und „Spielregeln“ ([Tutorial 24](../tutorials/24-spielregeln.md)). Einstellungen: „Größe“
(0,2–3 m), „Starthöhe“ (0–8 m über dem Zielpunkt), „Sprungkraft“ (`bounce`) sowie für Zonen „Meldung“,
„Nur einmal“ und wer auslöst („nur Spieler“, „nur Dinge“, „alle“).
Die Checkbox „Schutz vor Durchrutschen“ ist für Bälle/Kisten standardmäßig an. Sie setzt den
MCP-/Prefab-Wert `ccd` und hilft schnellen Körpern, nicht durch dünne Wände zu tunneln.
Im Build ohne Bullet bleiben die CPU-Substeps aktiv; dort ist `ccdActive` immer `false`. Ziehen (mit Vorschau) und „In die
Mitte stellen“ rufen `body_create` bzw. `trigger_create` mit `translation` auf. Beide schreiben wie
`prop_create` sofort ein Prefab (Entity `base` mit `scene.transform` und der Komponente) nach
`prefabs/game/`, registrieren es und setzen optional die Platzierung, als ein Undo-Schritt. Ohne `id`
wird ein inhaltsgleiches Prefab (`ball-1`, `box-2`, …) wiederverwendet, sonst die erste freie Nummer;
fremde Dateien werden übersprungen, mit `id` abgewiesen, nie überschrieben.

Der Viewport zeichnet Körper in ihrer Form mit gestrichelter Fall-Linie und Zonen als grünen Rahmen;
in der Play-Sitzung fallen und drehen sich native Körper, belegte Zonen werden gelb, verbrauchte
Einmal-Zonen grau. Beim Eintritt erscheint die Nachricht unter „Meldungen“. `runtime::PlayObjects`
verbindet die GL-freie Physik mit den Komponenten: Standard ist Bullet (native Starrkörper, Kapsel-Sweeps,
exakte diskrete Sensor-Overlaps), der explizite Build ohne Bullet behält die frühere Hüllkasten-Abfrage.
Der Player verwendet denselben Adapter. Für Skripte zieht `--drag game:ball|box|heavy|trigger|anchor|patrol|chase|guard X Y` einen
Baustein. Details und reproduzierbare Screenshots: [Physik-Konzept](physics-engine.md#p2--native-charakterkapsel-und-trigger-dritte-lieferung).

![Reiter „Spiel“](../images/tutorial/spiel-bausteine.png)

![Feste Halterung aus der Spiel-Bausteinliste](../images/editor-anchor-toolbox.png)

![Native Charakterkapsel in einer aktiven Zone](../images/physics-character-36.png)

![Kollisionsschutz im Reiter Spiel](../images/physics-ccd-editor.png)

Noch offen: vollständige Rotations-/Sensor-CCD, weitere Gelenktypen, Collider-Gizmos und Leistungsabnahme. Aktionen beim Betreten einer Zone übernehmen die [Spielregeln](game-logic.md).

### Physik-Inspector (P4.1)

Wähle eine Platzierung in der Szene oder in der 3D-Ansicht und öffne
**Physik**. Der Reiter bleibt bei der Wahl eines anderen Objekts offen.
Bei einem Prefab mit mehreren `physics.body`-Entities lässt sich jeder
Körper einzeln wählen. Feste Halterungen, Auslöser und Objekte ohne
Physikkörper werden nicht versehentlich als beweglich behandelt.
Masse (kg), Abprallen und Reibung (je 0–1) sowie der native Kollisionsschutz
lassen sich frei ändern. Der Befehl `body_set_properties` speichert alle
vier Werte für genau diese Instanz; `body_inspect` liefert die wirksamen
Werte samt stabiler Entity-ID und Override-Status. **Bausteinwerte zurück**
entfernt die Instanzwerte inklusive Kontaktüberschreibung und stellt die Prefab-/Variantenwerte wieder her.
MCP, Konsole, GUI und Undo/Redo verwenden denselben Dokumentpfad.
Im Spiel zeigt der Reiter die authored Werte schreibgeschützt. Eine explizite
Konsolenänderung betrifft nur das nächste Spiel. `game_state` berichtet die
im laufenden Solver verwendeten Masse-, Rückprall-, Reibungs- und CCD-Werte.

![Zentraler Physik-Inspector bei breitem Editorfenster](../images/editor-physics-inspector.png)

**Kollisionsform bearbeiten** öffnet die P4.2-Formseite für den gewählten
Körper. Form, Maße (volle Meter vor Skalierung) und Versatz lassen sich
einstellen; die gelbe Drahtvorschau zeigt den gültigen Entwurf im 3D-Fenster,
ohne ihn zu speichern. Erst **Form übernehmen** ist ein Undo-Schritt;
**Form zurücksetzen** stellt nur die Geometrie des Bausteins/der Variante
wieder her. Die Formseite bleibt bei einer neuen Objektauswahl offen; die
Felder werden für den neuen Körper geladen (unbestätigte Entwürfe entfallen).
Neue Körper/Auslöser und Verbindungen bleiben über den Physik-Reiter erreichbar.

![Gelbe Kollisionsform-Vorschau im echten Editor](../images/editor-collider-preview.png)

Dynamische Körper: Kiste, Kugel, Kapsel und Zylinder; feste Halterungen
bleiben die vorhandenen achsenparallelen Kisten. Kugel: X ist Durchmesser,
Kapsel/Zylinder: X Durchmesser, Y Gesamthöhe; Z folgt X. Die Kapsel-Höhe ist
mindestens der Durchmesser. Feldwerte dürfen ohne Presets gewählt werden.
Im Play-Modus sind die Bearbeitungsfelder gesperrt. Der native Player nutzt
die exakte Form, Lightweight Kapsel/Zylinder als AABB-Hülle.
[Tutorial 17](../tutorials/17-kollisionsformen.md) zeigt den vollständigen Ablauf.
[Tutorial 16](../tutorials/16-physik-inspector.md) zeigt den vollständigen Ablauf.

### Verbindungen

Zwei Spiel-Bausteine können zusammenbleiben oder sich wie ein Gelenk drehen.
Eine blaue **Halterung** bleibt an ihrer Position; ein Ball oder eine Kiste kann daran hängen.

1. Stelle zwei Spiel-Bausteine hin. Öffne im Reiter **Spiel** die Schaltfläche **Verbindungen**.
2. Wähle den ersten und zweiten Baustein. „Fest“ verbindet sie wie Kleber.
   „Scharnier 90 Grad“ lässt sie um bis zu 90 Grad in jede Richtung drehen;
   „Scharnier frei“ begrenzt die Drehung nicht. Bei Scharnieren wählst du die Drehachse.
3. Wähle den Punkt: **In der Mitte**, **Am ersten**, **Am zweiten** oder **Selbst bestimmen**.
   Für den letzten Fall gib X/Y/Z-Abstände in Metern von der Mitte ein; Y ist die Höhe.
   Drücke **Verbinden**. Eine goldene Linie (fest) oder eine lila Linie
   (Scharnier) zeigt die Verbindung im Bearbeitungsmodus.
4. Spiele das Level. **Verbindung lösen** trennt die markierte Verbindung,
   ohne eines der Objekte zu löschen. Rückgängig funktioniert auch hier.

![Feste Verbindung und Scharnier im echten Editor, breites Fenster](../images/editor-level-joints.png)

![Verbundenes Baustein-Trio im Spielbetrieb nach 90 Physik-Ticks](../images/editor-level-joints-play.png)

Die Linien sind Editor-Markierungen, keine zusätzliche Kollisionsgeometrie.
Der Spielbetrieb verwendet native Bullet-Verbindungen und zeigt die echten
Körperposen. Ohne Bullet bleibt das Erstellen möglich; das Spielen eines
Levels mit Verbindungen meldet ausdrücklich, dass das Backend fehlt.
Der farbige Würfel zeigt den tatsächlichen Verbindungspunkt. Ein eigener Punkt ist ein
Abstand vom Mittelpunkt und folgt ihm beim Verschieben der Objekte. Auch eine Halterung
ist eine echte Kollisionsbox; nur die direkt verbundenen Körper kollidieren nicht miteinander.
Zwei Halterungen können nicht verbunden werden. Um einen vorhandenen Punkt neu zu setzen,
löse die Verbindung und verbinde erneut.

![Feste Halterung und versetztes Scharnier im Editor](../images/editor-anchor-offset.png)

![Pendel während der Simulation](../images/editor-anchor-play.png)

KI und GUI nutzen denselben undo-fähigen Commandpfad, beispielsweise:

```text
joint_create {"id":"link","a":"box-1-1","b":"box-1-2","kind":"fixed"}
joint_create {"id":"hinge","a":"box-1-2","b":"ball-1-1","kind":"hinge","axis":"z","limitDegrees":90}
body_create {"shape":"box","stationary":true,"translation":[0,3,0]}
joint_create {"id":"swing","a":"anchor-1-1","b":"ball-1-1","kind":"hinge","axis":"z","pivotOffset":[-1,0.5,0]}
joint_list
joint_delete {"id":"hinge"}
```

`joint_create`, `joint_delete`, `joint_set_motor` und `joint_set_slider_motor` können in eine `command_batch`-Transaktion
aufgenommen werden. `game_state` meldet die tatsächlich aktiven Verbindungen
und bei Scharnieren den Solverwinkel in Grad; ein verlorener Körper lässt
seine native Verbindung auslaufen (`active=false`). Die Screenshots werden
durch echte GUI-Events und OpenGL-Readback in `tools/editor/smoke.py` erzeugt.

#### Freie Kugelgelenke

Wähle **Kugelgelenk frei** und einen beliebigen Verbindungspunkt (auch
**Selbst bestimmen** mit XYZ in Metern). Die rosa Markierung zeigt das
Gelenk. Es gibt keine auswählbare Drehachse, Winkelgrenze, keinen Motor
und keinen Servo für diese Verbindungsart. Die Körper können sich in
alle Richtungen um den gemeinsamen Punkt bewegen. Kombiniere mehrere
Gelenke frei mit anderen Bausteinen. Details und reproduzierbares
Beispiel: [Tutorial 13](../tutorials/13-kugelgelenke.md).

#### Federn und Dämpfer

Wähle **Feder / Dämpfer** und eine Achse sowie einen freien Pivot.
Die Felder k (N/m), c (N·s/m) und Ruhe (m) ersetzen den Motor.
Die Werte sind frei innerhalb der validierten Bereiche. Mit **Feder ändern**
bearbeitest du die markierte Feder, ohne sie neu verbinden zu müssen.
Die GUI erzeugt freie Weglänge; eigene Weggrenzen lassen sich per
`joint_create` mit `travelMeters` setzen. Cyan markiert die Feder.
Die beiden Körper bewegen sich elastisch entlang der Achse, ohne
relative Drehung. Ohne aktive Antriebe; andere Gelenke bleiben frei
kombinierbar. [Tutorial 14](../tutorials/14-federn-und-daempfer.md).

#### Brechbare Verbindungen

Öffne **Spiel → Verbindungen → Bruchgrenzen**. Wähle eine beliebige
bestehende Verbindung und gib Kraft (N) und/oder Moment (Nm) ein.
Null im GUI bedeutet deaktivierte Einzelgrenze; gültig sind positive
Werte von 0,01 bis 100.000.000. **Grenzen setzen** übernimmt die
authored Konfiguration. Im Play-Modus zeigen Status und Last
die gemessene Reaktion, nach einem Bruch die Bruchlast.
Die Körper bleiben bestehen; die Leveldatei ändert sich durch
das Spielen nicht. [Tutorial 15](../tutorials/15-brechbare-verbindungen.md).

#### Motoren

Ein Scharnier kann sich jetzt selbst drehen, z. B. als Karussell, Dreharm oder
angetriebene Tür. Wähle im Verbindungsreiter ein Scharnier, die Achse, den
Gelenkpunkt und unter **Motor** eine Vorgabe: Aus, Langsam vor/zurück
(45 Grad/s), Schnell vor/zurück (180 Grad/s) oder Bremsen (0 Grad/s).
Alle Vorgaben verwenden höchstens 100 Nm. Grün markiert einen authored Motor;
Lila bleibt ein passives Scharnier. Nach dem Verbinden kannst du es in der Liste
auswählen, eine andere Vorgabe einstellen und **Motor ändern** drücken.
Im Spiel ändert dieser Knopf nur den laufenden Antrieb; nach Stopp gelten
die gespeicherten bzw. aktuellen authored Einstellungen wieder.

![Scharniermotor mit einfacher Geschwindigkeitsvorgabe](../images/editor-motor-edit.png)

![Dreharm im laufenden Spiel nach 45 festen Physik-Ticks](../images/editor-motor-play.png)

Die KI kann eigene Geschwindigkeiten und Drehmomentgrenzen setzen. Das
Dropdown zeigt dann „Eigene Werte (KI)“ an und verändert sie nicht automatisch.
Die Werte stehen in Grad/s (±360) und Nm (0,01–100.000):

```text
joint_set_motor {"id":"hinge","motor":{"speedDegreesPerSecond":90,"maxTorque":100}}
game_play
game_joint_motor {"id":"hinge","motor":{"speedDegreesPerSecond":-90,"maxTorque":100}}
game_step {"ticks":30}
game_joint_motor {"id":"hinge","motor":{"speedDegreesPerSecond":0,"maxTorque":100}}
game_joint_motor {"id":"hinge","motor":null}
game_stop
```

`joint_list` liefert die authored Konfiguration, `game_state.joints` zusätzlich
den tatsächlich aktiven `runtimeMotor` (null = aus) und die gemessene relative
Winkelgeschwindigkeit. Ein ausgeschalteter Motor bremst nicht; er lässt das
Scharnier frei. Die Drehmomentgrenze und vorhandene Winkelgrenzen gelten auch
für die Laufzeitsteuerung. Eine fixe Verbindung hat keinen Motor.

#### Schieber: Aufzug oder Schiebetür bauen

1. Stelle eine **feste Halterung** und eine **Kiste** als bewegliche Plattform auf.
2. Öffne **Spiel → Verbindungen**, wähle beide Bausteine und als Art
   **Schieber +/- 1 m** oder **Schieber +/- 3 m**. Der Weg ist ab der
   Anfangsposition in beide Richtungen begrenzt; **Schieber frei** hat keine Anschläge.
3. Wähle die Achse: Y für hoch/runter, X oder Z für eine Schiebetür.
   Der blaue Strich zeigt den Weg, die kleinen Würfel seine Enden
   (nur bei begrenztem Weg). Die Markierungen sind keine Kollisionsobjekte.
4. Wähle unter Motor **Langsam vor/zurück** (0,5 m/s), **Schnell vor/zurück**
   (2 m/s), **Bremsen** oder **Aus**. Die Standardkraft ist 100 N.
5. Drücke **Verbinden**, dann **Spielen**. Wähle die Verbindung und ändere
   den Motor auch während des Spiels; dadurch ändert sich nicht das Level.

![Schieber mit blauem Fahrweg und grünem Motor im echten Editor](../images/editor-slider-edit.png)

![Angetriebene Plattform im Spiel nach 45 festen Physik-Ticks](../images/editor-slider-play.png)

Die Vorwärtsrichtung ist B relativ zu A entlang der positiven Achse. Bei
einem vertikalen Aufzug sollte der erste Baustein die Halterung sein. Die
Kraft muss groß genug sein, um das Gewicht zu heben; Ausschalten bedeutet
nicht Festhalten. Bremsen ist kraftbegrenzt und kein Positionsservo.
Eine Schiebetür stoppt am Anschlag; automatisches Öffnen durch Auslöser
oder Fahrstuhl-Etagensteuerung sind im folgenden Abschnitt als Positionsziele beschrieben.

Für eigene Wege und Kräfte kann die KI z. B. einen Aufzug nach oben bauen:

```text
joint_create {"id":"lift","a":"anchor-1-1","b":"box-1-1","kind":"slider","axis":"y","travelMeters":[0,2],"sliderMotor":{"speedMetersPerSecond":1.5,"maxForce":100}}
joint_set_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":1,"maxForce":100}}
game_play
game_joint_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":-1,"maxForce":100}}
game_step {"ticks":30}
game_joint_slider_motor {"id":"lift","sliderMotor":null}
game_stop
```

`game_state.joints` meldet die tatsächlich gemessenen
`displacementMeters` und `linearSpeedMetersPerSecond` sowie den aktiven
`runtimeSliderMotor`. Die authored Konfiguration heißt `sliderMotor`.
Scharnierwerte sind davon getrennt. Eigene Motorwerte werden nicht auf
Editor-Vorgaben gerundet; **Eigene Werte (KI)** zeigt sie an.

#### Auf einer Plattform mitfahren

Eine begehbare dynamische Kiste kann die Spielerfigur automatisch tragen.
Dazu muss sie weder als Aufzug noch als spezieller Plattformtyp markiert
werden: Form, echte Kollisionen und die aktuelle Bewegung zählen. Du kannst
einen Schieber, ein Drehgelenk oder einen frei bewegten Körper verwenden.
Teste ausreichende Kopffreiheit, sichere Zu- und Abgänge und die benötigte
Motorkraft im Spielmodus. Springen oder Verlassen beendet die Mitfahrt.
`game_state.supportPlacement` meldet die Placement-ID der dynamischen Auflage
nach dem letzten Tick (null ohne dynamische Auflage). Die Datei bleibt
unverändert. [Tutorial 12](../tutorials/12-bewegliche-plattformen.md) zeigt
eine mögliche Anordnung, keine Vorgabe für dein Level.

#### Ziele und Auslöser

Der zusätzliche Reiter **Spiel → Ziele** bietet einfache Start-/Ende-Vorgaben
und freie numerische Ziel-, Tempo- und Kraftwerte. Die Einheiten wechseln mit
der Verbindung. Eine Zone kann beim Betreten und Verlassen verschiedene
Ziele wählen; weitere Zonen und Gelenke sind frei kombinierbar.
**Regel hinzufügen** ersetzt eine vorhandene Regel für dieselbe Zone/Phase;
**Regel löschen** entfernt nur die gewählte Zuordnung.
**Ziel setzen** übernimmt die Werte samt vorhandenen Regeln; **Automatik aus**
entfernt den Servo. Während Play/Pause ändern dieselben Knöpfe nur die Runtime.
Es gibt keine fest codierten Tür-, Aufzug- oder Levelpfade.
`game_state.joints` meldet authored `servo` und `runtimeServo`; dessen Ziel
kann sich durch einen Trigger ändern, ohne das Level zu ändern.
Siehe [Tutorial 11](../tutorials/11-mechaniken-und-ziele.md) mit Screenshots.

### Play-Sitzung

`runtime::PlaySession` (`<fuhgame/runtime/play_session.hpp>`) ist ein GL-freier Spiellauf mit
eigener Registry, eigenem Szenengraph, eigener Kollision und Spielerfigur. `game_play` kopiert
Level und Manifest beim Start; Edits, Undo/Redo und Speichern erreichen eine laufende Sitzung
nicht, und die Sitzung ändert weder Dokument noch History noch Projektdateien. `game_stop` gibt
alle Laufzeit-Entities, Knoten und Collider frei; ein neues `game_play` startet wieder vom
Dokumentstand. Die Figur startet wie im Player auf der nächsten Straße bei der Platzierung
`spawn`. Kollisions-Chunks um die Figur werden synchron nachgeladen.

In der GUI schalten „Spielen/Stopp“ und „Pause/Weiter“ die Sitzung; der Viewport folgt der Figur von
hinten, W/A/S/D oder die Pfeiltasten bewegen sie (Blick nach Norden), die Leertaste springt. Ein
Level ohne Welt läuft auf einer flachen Grundfläche (`runtime::buildPlayWorld`, wie im Player);
sie existiert nur zur Laufzeit und ändert das Dokument nicht. Der Test `editor_session` prüft Isolation,
Pause und Einzelschritt, Freigabe beim Stop und unveränderte Projektdateien.

### Geo-Import (Overpass API)

```text
geo_import {"id":"plauen","place":"Plauen, Germany","zoom":15,"grid":257}
```

`geo_import` übernimmt den Geo-Import aus FuhGlGraphics in den Editor (Konsole, GUI und MCP).
Neben `id`, `zoom` (8–15), optional `features` (Standard `true`) und `grid` (33–1025, Standard 257)
wird **genau eine** Ortsangabe erwartet — `bbox`, `place` oder `center` + `radiusMeters`:

1. Prüft die Argumente. `bbox` ist WGS84 `[lonMin, latMin, lonMax, latMax]` (höchstens 0,25° pro
   Seite). `place` wird über `geocode.py` (Nominatim) in eine bbox aufgelöst. `center` ist
   `[lon, lat]` und `radiusMeters` der Radius in Metern (1–100000); die bbox wird daraus per
   Haversine-Metrik berechnet.
2. Lädt die Höhendaten (AWS Terrain Tiles) und die OSM-Daten (Overpass API) mit
   `fetch_terrarium.py` und `fetch_osm.py` aus `tools/geo_prep` von FuhGlGraphics, zunächst in
   einen Staging-Ordner. Die Skripte laufen als Kindprozess ohne Shell; ihre Ausgabe geht auf
   stderr, der MCP-Kanal bleibt sauber.
3. Verschiebt erst vollständige Downloads nach `assets/geo/<id>.png|.json|_osm.json`. Vorhandene
   Dateien werden nie überschrieben.
4. Trägt `<id>-heightmap` und `<id>-osm` ins Manifest ein und setzt die [Level-Welt](levels.md#geo-welt-v2)
   als ein Undo-Schritt. Undo entfernt nur die Referenzen; die Dateien bleiben.

Der Viewport zeigt Gelände, Straßen und Gebäude aus den Chunk-Daten des FuhGlGraphics-Streamings.
Die erzeugte Welt wird zwischengespeichert, damit Platzierungs-Commands und Undo/Redo sie nicht
neu berechnen. Der Download braucht Python 3 und Netzwerkzugang. Den Pfad legt der Build fest
(FuhGlGraphics-Quellen); `FUHGAME_PYTHON` und `FUHGAME_GEO_PREP_DIR` überschreiben ihn. Ohne beides
meldet `geo_import`, dass Downloads nicht eingerichtet sind. Bei veröffentlichten Ergebnissen
die Daten nennen: © OpenStreetMap contributors, ODbL; Terrain Tiles (AWS Open Data, Mapzen/Tilezen).

Im Reiter „Orte“ geht derselbe Import interaktiv: Ortsname über `geocode.py` (Nominatim) auflösen,
Vorschaubarte um die Mitte über `map_preview.py` (OSM-Rasterkacheln, Web-Mercator-Georeferenz im
Sidecar) laden, per Maus-Rechteck einen Ausschnitt wählen und als `bbox` an `geo_import` schicken.
Die Auswahl wird in Bildpunkten der Karte gehalten, unabhängig davon, wie groß die Karte im Reiter erscheint.
Die Karte liegt als temporäres PNG unter dem Temp-Verzeichnis und wird beim `FUHGAME_EDITOR_NO_AUTO_MAP=1`
nicht automatisch nachgeladen (Smoke-Test). Der Welt-Typ „Landschaft“ im Reiter „Welt“ öffnet
zum Geo-Import direkt den Reiter „Orte“.

Der Test `editor_session` prüft den Ablauf offline mit einem 65 × 65 px-Ausschnitt der
FuhGlGraphics-Plauen-Beispieldaten (`examples/geo_demo/assets/geo`): Validierung, abgebrochener Download
ohne Reste, Import, Welt-Cache, Undo/Redo, kein Überschreiben, Speichern und erneutes Öffnen — sowie die
Ortsformen `place` (injizierter Resolver) und `center` + `radiusMeters` samt ihrer Validierung.

![Plauen im Editor](../images/tutorial/echter-ort.png)

Das Bild zeigt `examples/geo_demo`. Der Import selbst lief am 12.12.2026 in einer Cloud-Sandbox, Mesa/EGL surfaceless. Die Höhendaten kamen live
von den AWS Terrain Tiles. Overpass war aus der Sandbox nicht erreichbar (Verbindungsabbruch auch
mit curl), daher lief `fetch_osm.py` mit der gespeicherten echten Overpass-Antwort aus
FuhGlGraphics (`geo-data/plauen_overpass_raw.json`, `--input`). Eine Live-Abfrage über Overpass
ist noch nicht belegt. Höhendaten: Terrain Tiles (AWS Open Data, Mapzen/Tilezen). Kartendaten:
© OpenStreetMap contributors, ODbL.

### Framebuffer-Aufnahmen

Die Bilder der [Tutorials](../README.md) (`docs/images/tutorial/`) sind echte GL-Readbacks des Editors
mit `--screenshot`, Mesa/EGL surfaceless, 1120 × 720 Pixel, keine Mockups; in `editor-ueberblick.png` sind
nur die nummerierten Kreise nachträglich eingezeichnet. Die CI erzeugt bei jedem Lauf frische Aufnahmen
(`tools/editor/smoke.py` schreibt sie nach `build/editor-screenshots`) und prüft die Änderung der Viewport-Pixel, die
MCP-Operation und die unveränderte Level-Datei. Sie belegen die Oberfläche und den Software-Rendering-Smoke,
keine Raspberry-Pi-Hardware- oder Performance-Abnahme.

## Beispiel und Abnahme

Ein Entwickler importiert Wand-, Boden- und Türmodule, baut zwei Räume oder
generiert sie anhand eines Seeds, platziert eine Spieler-Entity und Kamera,
speichert, startet Play, stoppt und öffnet das Projekt erneut. M5 ergänzt eine
Türlogik aus Trigger, Bedingung, Aktion und Timer; M6 eine Wegfindung.
M7 ergänzt UI/Animation/Effekte. Die Kernlogik läuft ohne UI; Tests prüfen
Roundtrip, Fehlerfälle, Undo/Redo, Play-Isolation, Headless-Graph und Grenzen.
Alle späteren Fach-Editoren müssen den Projekt-Workflow statt eigener
inkompatibler Dokumentformate nutzen.

Siehe [Anforderungen ED-1–ED-18](../requirements.md#611-editor-und-mcp),
[Roadmap](../roadmap.md) und [Referenzprojekte](../reference-projects.md).


### Kontaktmaterialien (P4.3)

**Physik → Material bearbeiten** öffnet die Kontaktseite für den gewählten
Körper. Optionale Vorlagen Holz, Metall, Gummi, Eis sind nur Startwerte.
Eigene Werte 0–1 lassen sich frei editieren, per ID im Level speichern
und neu laden. Erst Übernehmen ändert den Körper; Zurücksetzen erbt
darunterliegende Werte. Auch feste Körper sind editierbar, während des
Spiels bleiben Eingaben gesperrt. [Tutorial 18](../tutorials/18-kontaktmaterialien.md).



### Gelenkgeometrie (P4.4)

**Spiel → Verbindungen → Gelenk bearbeiten** bearbeitet das gewählte
Gelenk per ID. Die XYZ-Griffe nutzen Projektion und Ziehlogik des
Transform-Gizmos in logischen Pixeln; der Vorschaupunkt liegt am
tatsächlichen Start-Pivot. Numerische Eingaben und 25-cm-Raster sind
optional. Hinge-Winkel und Schieber-/Federwege werden in der Startpose
gezeichnet. Der Entwurf bleibt lokal, Escape setzt den laufenden Zug
zurück. Übernehmen erzeugt einen einzelnen `joint_set_geometry`-Command
mit normaler Parser-Validierung und Undo/Redo. Ungültige Geometrie kann
nicht übernommen werden; gespeicherte Linien bleiben sichtbar. Kein
Gelenk wird neu erstellt, und im Play-Modus sind die Felder gesperrt.
[Tutorial 19](../tutorials/19-gelenkgeometrie.md).

### Physik-Debug (P4.5)

Unter **Physik → Physik-Debug** unabhängig zuschaltbare Ebenen:
Kollisionsformen (Türkis bzw. Amber für approximierte Laufzeithüllen),
Kontaktpunkte und Normalen (Grün), nominale Gewichtskraft (Rot) und aus
Solverimpulsen abgeleitete Kontaktkraft (Pink). Die Diagnose ist eine
X-Ray-Drahtansicht, kein Ersatz für die normale Material-/Geometrieansicht.
Alle Linien nutzen die letzte tatsächliche Renderkamera mit
Frustum-Clipping vor der perspektivischen Division und dem
Viewport-Clip, auch bei Resize und HiDPI. Die sichtbaren Kraftpfeile sind
bei 10 N pro Meter auf 2 m Länge gekappt; MCP liefert ungekappt gemessene
Werte. Ein Teststrahl wird mit Start/Ziel (XYZ in m) und frei wählbaren
Layern explizit ausgelöst. Gelb bis zum ersten Treffer, Grau danach,
weiße Treffernormale; die Messung bleibt am angezeigten Tick, bis sie
gelöscht, neu gemessen oder das Spiel gestoppt wird. Im Entwurf können
Startformen sichtbar gemacht werden; Teststrahlen benötigen eine laufende
oder pausierte Play-Sitzung. Kein Undo-Eintrag, keine Leveldateiänderung.
[Tutorial 20](../tutorials/20-physik-debug.md).

### Effektvorschau: zu einer Phase springen

Im Zeitachsenbereich die Zielzeit in Sekunden eingeben und **Springen (s)**
klicken. Der gemeinsame Command `effect_preview_seek` und der bestehende
Runtime-Takt bilden die Position ohne Dateischreiben nach. Bei langen
Effekten zeigt der Editor den Fortschritt; Pause/Weiter ist während des
Replays deaktiviert. **Vorschau Stopp** bricht sofort ab. Details und
Headless-MCP: [Tutorial 39](../tutorials/39-effekt-scrubbing.md).


## Quest-Bedingungsinspektor (QE-04C.3.1)

Die Baumansicht öffnet sich aus dem Reiter Quests für den ausgewählten
Guard. Definitionen werden ausschließlich über bestehende QuestDraft-
Session-Batches bearbeitet; Auswahlpfade gehören zur Ansicht, nicht zum
persistierten Graphen. [Tutorial 47](../tutorials/47-quest-bedingungen.md)
führt Schritt für Schritt durch die Bedienung; das
[Condition-Konzept](conditions.md) dokumentiert Typen und Validierung.


### Schema- und Faktadress-Auswahl (QE-04C.3.2)

`quest_node_catalog` liefert am Guard zusätzlich `facts` (Label, Typ,
strukturierte Adresse) aus den eingebauten Verträgen und den vom Manifest
selektierten nativen Provider-/Narrativ-Metadaten; `predicates` liefert
ID, Version und Argumenttypen. Die Formulare nutzen diese Daten ohne
Simulation. Sie ändern erst beim Übernehmen der Bedingung bzw. des
Prädikats den bestehenden QuestDraft. [Tutorial 47](../tutorials/47-quest-bedingungen.md)
zeigt beide Bedienabläufe.
