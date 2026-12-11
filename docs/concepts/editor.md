# FuhGameEditor – Konzept

**Status:** Zielarchitektur, Umsetzung ab M3. Es existiert noch keine vollständige
FuhGameEditor-Anwendung. [ADR 004](../adr/004-editor-first.md) dokumentiert die Entscheidung.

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
