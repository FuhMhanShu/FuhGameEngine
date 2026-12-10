# FuhGameEditor – Konzept

**Status:** Zielarchitektur, Umsetzung ab M3. Es existiert noch keine vollständige
FuhGameEditor-Anwendung. [ADR 004](../adr/004-editor-first.md) dokumentiert die Entscheidung.

## Warum

Ein Spieleentwickler soll ein Projekt in einem unabhängigen Verzeichnis anlegen,
Inhalte entwerfen, wiederverwenden, testen und ausliefern können. Eine Seed-Welt
ist eine Content-Option, keine technische Voraussetzung. Die vorhandenen
FuhGlGraphics-Komponenten für Viewport, Szenendokument, Gizmos, AssetDatabase,
Commands, UI und MCP bilden die Grundlage. Kein zweiter Szenengraph.

## Bedienziel: Ein Kind kann ein eigenes Spiel erstellen

Der Standard ist ein verständlicher, visuell geführter Spielbau ohne Vorwissen in
Programmierung, ECS, Shadern, CMake oder Dateiformaten. Einfachheit darf erfahrene
Entwickler nicht einschränken.

| Modus | Sichtbare Werkzeuge |
| --- | --- |
| Anfänger (Standard) | Startassistent, Spielvorlagen, Asset-Vorschau, Drag-and-drop, einfache Eigenschaften, Play/Stop, Undo/Redo; ab M5 visuelle Regeln |
| Fortgeschritten | Komponenten, Prefabs, Generatorparameter, vollständiger Logikgraph und Fach-Editoren je Meilenstein |
| Experte | Alle registrierten Komponenten und Debug-Werkzeuge, native C++-Erweiterungen, Shader und APIs entsprechend dem jeweiligen Funktionsstand |

Die Modi sind umschaltbare Ansichten auf **dasselbe** Projekt, dieselben Schemata,
Commands und Runtime-Daten. Ein Wechsel darf ausgeblendete Eigenschaften nicht
löschen. Expertenfunktionen werden schrittweise eingeblendet. Native Erweiterungen
bleiben bewusst geladene, vertrauenswürdige Module.

### Bedienregeln

- Startseite mit „Neues Spiel“, „Öffnen“, Vorlagen und optionalen kurzen
  Schritt-für-Schritt-Tutorials; ein leeres Projekt bleibt möglich.
- Figuren, Gebäude, Gegenstände und Landschaft mit Bild, Name, Suche und
  Kategorien direkt in die Szene ziehen; alternative Bedienung per Tastatur.
- Eigenschaften wie Größe, Geschwindigkeit, Lebensenergie oder Schaden mit
  verständlichen Namen, Einheiten, sicheren Standardwerten und kontextbezogener
  Hilfe, sofern das entsprechende Modul verfügbar ist.
- Ein Klick auf „Spielen“ startet die Szene. Stop kehrt sicher zurück.
  Fehler erklären Ursache und nächsten Schritt in Alltagssprache; technische
  Diagnosen sind aufklappbar. Autosave/Recovery schützt Entwürfe.
- Skalierbare, lesbare UI, sichtbarer Tastaturfokus, Text neben Symbolen,
  Status nicht allein durch Farbe. Deutsch und Englisch als Startsprachen.
- Assistenten für Level/Generatoren ab M3; für Figuren, Quests und andere
  Spielmechaniken mit den jeweiligen Modulen. Assistenten bleiben optional
  und erzeugen regulär editierbare Daten; Vorschau und Bestätigung vor
  destruktiven Änderungen, mehrstufige Schritte als Undo-Transaktion.

### Visuelle Regeln ab M5

Eine leicht lesbare Wenn/Dann-Ansicht (mit optionaler Bedingung) nutzt dieselben
typisierten Knoten und denselben Interpreter wie der vollständige Logikgraph.
Beispiel mit späteren Inventar-Bausteinen: „Wenn Spieler Truhe berührt“ →
„Falls Schlüssel vorhanden“ → „Truhe öffnen und 100 Gold vergeben“.
Unpassende Verbindungen werden erklärt und verhindert. Ein Moduswechsel
verändert die Semantik nicht; nicht einfach darstellbare Graphen werden als
solche angezeigt, nicht stillschweigend vereinfacht.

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

Das folgende Layout ist ein Vorschlag, kein bereits unterstütztes Dateiformat.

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

### Bedienbarkeits-Abnahme

- M3: Aus einer Vorlage Figur, Hindernis und Ziel platzieren, Eigenschaften
  ändern, Fehler rückgängig machen, Play/Stop und Save/Reload durchführen;
  kein Terminal, keine manuelle JSON-Bearbeitung.
- M5: In einem kleinen Original-Sammelspiel ein Objekt einsammeln, Punkte
  erhöhen und beim Ziel eine Meldung anzeigen, allein über visuelle Regeln.
- M10: Ein eigenes Spiel aus dem Editor exportieren und außerhalb starten.
  Genre-Vorlagen für die unterstützten Spieltypen werden schrittweise ergänzt.
- Zielwert M5: Mindestens 4 von 5 erstmals testenden Personen ohne
  Programmierkenntnisse schaffen die Sammelspiel-Aufgabe innerhalb von
  30 Minuten mit integrierter Hilfe, ohne Eingriff einer erfahrenen Person.
  Zeiten, Blocker und Verbesserungsvorschläge werden dokumentiert.
  Freiwillig und mit Einverständnis der Erziehungsberechtigten wird die
  Verständlichkeit zusätzlich mit Kindern im Zielalter von ca. 10–12 Jahren
  erprobt. Ohne diesen Test gilt Kindgerechtheit nicht als nachgewiesen.
- Automatisiert: Moduswechsel und Daten-Roundtrip, Vorlagenvalidierung,
  Undo/Redo, Recovery, Eingabe- und Fokusnavigation, Regel-/Graph-Parität,
  unzulässige Verbindungen und Play-Isolation. Usability-Tests ersetzen
  diese Tests nicht. Alle diese Abnahmen sind geplant, nicht bereits belegt.

Siehe [Anforderungen ED-1–ED-24](../requirements.md#611-editor-und-mcp),
[Roadmap](../roadmap.md) und [Referenzprojekte](../reference-projects.md).
