# FuhGameEditor – Konzept

**Status:** M3.4 liefert eine erste Qt-freie Editor-Shell mit gemeinsamen GUI-/MCP-Befehlen. Keine vollständige Entwicklungsumgebung. [ADR 004](../adr/004-editor-first.md) dokumentiert die Entscheidung.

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
./build/fuhgame_editor examples/editor_demo
./build/fuhgame_editor --mcp examples/editor_demo
./build/fuhgame_editor examples/editor_demo --screenshot editor.ppm --console 'level_select {"id":"platform"}'
```

Die GL-3.3-Oberfläche nutzt die gepinnten FuhGlGraphics-Widgets und den FuhGLCore-ForwardRenderer. Projekt, Startlevel, Platzierungen, Prefab-Entity-IDs und vorhandene Manifest-Assets sind sichtbar. Der Viewport zeichnet bewusst farbige Platzhalter aus dem tatsächlich materialisierten Node-Teilbaum, noch keine importierten Spielmodelle. Die neun TRS-Werte im Inspector werden mit „Apply transform“ als ein Command übernommen. Der Laufzeitpfad für Spiele bleibt GL 3.1.

Die Konsole akzeptiert `tool {json}`; das getrennte GL-freie `--mcp`-Programm nutzt newline-delimited JSON-RPC 2.0 mit `initialize`, `ping`, `tools/list` und `tools/call`. Beide verwenden dieselbe Session und dieselben stabilen IDs, Validierungen und Commands. Kein Fernzugriff auf eine bereits geöffnete GUI und keine gleichzeitige Bearbeitung desselben Projektordners: der MCP-Host öffnet eine eigene Session. Der Host akzeptiert keine beliebigen Pfade oder ausführbaren Skripte. `project_save` schreibt ausschließlich das Startlevel; alle anderen Commands bleiben im Speicher. Undo/Redo laufen über die `CommandStack` aus FuhGlGraphics: jede Dokumentänderung ist ein Command mit vollständigem Vorher-/Nachher-Zustand des Level-Dokuments, begrenzt auf 32 Schritte; ein Log hält die letzten 256 Execute-/Undo-/Redo-Einträge. Ein fehlgeschlagenes Undo oder Redo lässt das Dokument unverändert. Undo/Redo stellen auch die Auswahl wieder her. `command_batch` führt bis zu 64 Edit-Commands als eine Transaktion aus: alle gelingen und bilden einen Undo-Schritt, sonst ändert sich nichts. Änderungen ohne Wirkung erzeugen keinen Eintrag. Die Replay-Datensätze (`{"cmd", "arguments"}`) aus `command_history` bauen das Dokument auf dem ungespeicherten Ausgangsprojekt in derselben Reihenfolge wieder auf. Generierte Platzierungen werden über Hybrid-Overrides geändert; Generatoren müssen nativ registriert sein (die Shell liefert noch keine Fachgeneratoren mit).

| Tool | Zweck |
| --- | --- |
| `project_info` | Projekt, Startlevel, Asset-Status, Dirty-State |
| `level_list` | Aufgelöste Platzierungen und Auswahl |
| `level_select`, `level_inspect` | Stabile Placement-ID, native Prefab-Entity-IDs |
| `level_set_transform` | ID, translation, rotation-degrees und scale (je 3 Zahlen) |
| `command_batch` | Mehrere Edit-Commands als eine Transaktion und ein Undo-Schritt |
| `command_undo`, `command_redo` | Dokumentzustand und Auswahl rückgängig/wiederherstellen |
| `command_history` | Undo-Tiefe, Execute-/Undo-/Redo-Log, Replay-Datensätze |
| `project_save` | Explizit speichern |

Der Headless-Test `editor_session` prüft Validierung, Rollback, Undo/Redo, Transaktionen, Log, Replay, History-Grenze, Save/Reload und MCP. Der Ubuntu-Smoke startet echte StdIO-MCP-Requests und rendert den Editor vor und nach einem KI-Command in einen GL-Framebuffer. `tools/editor/smoke.py` prüft Pixel und die unveränderten Projektdateien und erzeugt PNG-Aufnahmen. Noch offen: vollständiger Szenenbaum, assetbasierte Mesh-/Materialvorschau, Asset-Import, Gizmos, frei navigierbare Kamera, weitere Komponenten, Play/Stop-Isolation und langfristige Performance. Der Dungeon-Stil bleibt unabhängig.

### Dokumentierte Framebuffer-Aufnahmen

Aus dem [Ubuntu-x64-Job des PR-CI-Laufs 48813008048](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/48813008048/job/150081125685) für Commit `0b133aa7eb74368e395ae3f1bf8e4c549f6c3bfa`, Mesa/EGL surfaceless, 1120 × 720 Pixel. Es sind echte GL-Readbacks der Anwendung, keine Mockups. Die CI prüft die Änderung der Viewport-Pixel, die MCP-Operation und die unveränderte Level-Datei.

**Startzustand** – Projekt, native Prefab-Teilbäume als Platzhalter und Inspector:

![FuhGameEditor im Startzustand](../images/m3-editor-shell.png)

**KI-Befehl** – `level_select` und `level_set_transform` verschieben und skalieren die Plattform; Inspector und Vorschau zeigen denselben Zustand. Der Status bleibt UNSAVED.

![FuhGameEditor nach einem KI-Befehl](../images/m3-editor-ai.png)

| Aufnahme | SHA-256 |
| --- | --- |
| Startzustand | `7b8bf0ed19e02cc80cf688bcb8a01279d34c80f05e6c2e5e108c4f6e663654dc` |
| KI-Befehl | `3f94187811780d14ee69399b95452077ace920635f6053804e9683eaf134cce7` |

Diese Aufnahmen belegen die Oberfläche und den Software-Rendering-Smoke; sie sind keine Raspberry-Pi-Hardware- oder Performance-Abnahme.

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

