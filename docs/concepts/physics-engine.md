# Ausbau zu einer vollwertigen 3D-Physik-Engine

Stand: 14.12.2026 · vorgezogenes M4-Teilprojekt, vor dem visuellen Asset-Browser.
Status: Planung, noch keine Bullet-Integration.

## Ziel

Spiele sollen dieselben grundlegenden Physikwerkzeuge wie bei Bullet/BulletSharp
nutzen können: starre Körper mit Drehung, Kräfte, Kollisionen, Gelenke und Sensoren.
Programmierer greifen auf eine eigene C++17-API der FuhGameEngine zu. Im Editor
sollen Kinder dieselben Funktionen über verständliche Voreinstellungen verwenden
können. Die Physik bleibt unabhängig von Grafik, GUI und Eingabe.

## Ausgangslage

- `physics::CollisionWorld`: statische Boxen, Terrain/Heightfield, gestreamte
  Kollisions-Chunks, Raycasts; `TriangleBvh` und der kinematische
  `CharacterController` sind bereits vorhanden.
- `physics::DynamicBodies`: fallende, springende und schiebbare Boxen und
  Kugeln, bisher ohne Drehung, mit achsenparallelen Kollisionen.
- `physics::TriggerZones`: Auslöser mit Eintritt-/Austritt-Ereignissen und
  Filterregeln. `runtime::PlayObjects` ist gemeinsam für Editor-Spielmodus
  und Player zuständig; `physics.body` und `trigger.zone` sind bereits
  im Projektschema und über MCP konfigurierbar.

Diese bewährten Funktionen werden nicht einfach ersetzt. Insbesondere das
Streaming von Gelände und der Charaktercontroller müssen weiterhin
funktionieren, auch wenn Chunks noch nicht geladen sind.

## Technische Richtung

[ADR 006](../adr/006-physics-backend.md) schlägt vor, das native
[Bullet Physics SDK](https://github.com/bulletphysics/bullet3) (C++) optional
hinter einer Engine-eigenen Welt-Schnittstelle einzusetzen. BulletSharp ist
ein .NET-Wrapper desselben Physikkerns und für dieses C++-Projekt nicht nötig.
Keine Bullet-Typen in öffentlichen Engine-Headern oder Spiel-Dateien.
Die bisherige leichte Physik bleibt zunächst als Referenz und Rückfall.
Die Auswahl eines Backends geschieht beim Start der Physikwelt, nicht
während eines laufenden Physik-Ticks. Unterstützte Fähigkeiten werden explizit
abgefragt; nicht verfügbare Gelenke oder Formen dürfen nicht stillschweigend
ignoriert werden.

Ein Physik-Tick bleibt Bestandteil der bestehenden Fixed-Step-Spielschleife.
Der Physikzustand (Position, Orientierung, lineare und Winkelgeschwindigkeit)
wird im Spiel an die Entity und ihre Darstellung übertragen. Kräfte,
Impulse und Zustandsänderungen laufen in die andere Richtung über definierte
Befehle. Der Player und die isolierte Editor-Play-Sitzung nutzen dieselbe API;
Stop verändert das bearbeitete Level-Dokument nicht.

## Reihenfolge und Abnahme

| Stufe | Lieferumfang | Nachweis |
| --- | --- | --- |
| P0 – Schnittstelle und Build | Welt, Handles, Lebensdauer, Backend-Auswahl, Fähigkeiten; Adapter für bestehende Körper; gepinnter Bullet-Build und Lizenzprüfung | Bisherige Tests und installierter SDK-Consumer funktionieren mit und ohne Bullet; Windows, Linux x64/ARM64, macOS |
| P1 – Starrkörper | Statisch, dynamisch, kinematisch; Box, Kugel, Kapsel, Zylinder, konvexe Hülle, zusammengesetzte Formen; Masse, Schwerpunkt, Trägheit, Gravitation, Reibung, Restitution; lineare und Winkelgeschwindigkeit, Dämpfung, Kräfte, Impulse und Drehmomente | Fallen, Rollen, Kippen, Stapeln, Impulse, Kollision mit gedrehten Körpern; stabile Handles nach Entfernen |
| P2 – Welt und Abfragen | Level-/Dungeon-/Geo-Kollision, statische Dreiecksnetze und Terrain; Layer und Masken, Raycast, Sweep, Overlap, stabile Kontakt-/Sensor-Ereignisse; dynamische Broadphase, Schlafzustand, CCD | Charakter-Parcours, Chunk-Wechsel ohne Durchfallen, Trigger Enter/Stay/Exit, schnelle Kugel gegen dünne Wand, bestehende Welten und Play/Stop |
| P3 – Gelenke | Fest, Scharnier, Schieber, Kugelgelenk; Feder/Dämpfer, Grenzen, Motoren; Lösen bei definierter Bruchkraft | Pendel, Tür, Kette, federnde Plattform und Motor; Constraint-Lebensdauer/Entfernen eines Körpers |
| P4 – Editor, SDK und KI | Physik-Reiter, Form-Vorschau, Material-Presets, Drag-and-Drop, Collider-/Kontakt-/Ray-Debug, Gizmos, gemeinsamer Inspector-/MCP-Command, Undo/Redo | Echter Editor-Smoke, Speichern/Öffnen/Play/Stop, unveränderte Quelldateien, Screenshots bei großen/kleinen Fenstern |
| P5 – Erweiterungen | Ragdolls auf Skeletten und bewegte Plattformen, einfache Fahrzeug-Constraints; später Soft Bodies/Stoff nur bei tatsächlichem Bedarf | Ragdoll fällt plausibel; Performance separat belegt; optionale Features belasten kleine Projekte nicht |

P0–P4 bilden das nächste abgegrenzte Arbeitspaket. P5 kann nachgeliefert
werden, damit Asset-Browser und weitere Editor-Roadmap nicht durch optionale
Spezialfunktionen blockiert werden.

## Daten und Editor-Bedienung

Alte Projektdateien bleiben lesbar. Fehlende neue Eigenschaften erhalten die
bisherigen Defaults; migrationsbedürftige Änderungen werden versioniert,
getestet und erst nach einer expliziten Datenmigration übernommen. Die
bisherige Platzierung mit Bodenkontakt (Ursprung unten) muss erhalten bleiben,
während der Solver intern am Schwerpunkt arbeitet.

Einfache Oberfläche:

- **Fest**: bleibt an seiner Stelle (Boden, Wand).
- **Fällt und rollt**: bewegliches Objekt (Ball, Kiste).
- **Bewegt sich geführt**: bewegte Plattform oder Tür.
- **Auslöser**: merkt, wenn etwas hindurchläuft.
- **Material**: beispielsweise Holz, Stein, Gummi; die Zahlenwerte können in
  der Expertenansicht angepasst werden.
- **Verbinden**: Scharnier, Feder oder feste Verbindung zwischen zwei Objekten.

Fortgeschrittene Einstellungen wie Dämpfung, Filter, Motor, Gelenkgrenzen,
CCD und Debug-Layer liegen in der Expertenansicht. Die Presets erzeugen dieselben
validierten Projektdaten und Commands wie die Expertenansicht und MCP. Jede
Änderung ist rückgängig machbar. Die Transformationsgriffe sollen später auch
die Kollisionsform korrekt drehen, nicht nur das sichtbare Mesh.

## Qualität und Plattformen

- GL-freie Unit-Tests für jeden Backend-Vertrag, zusätzlich Bullet-spezifische
  Integrations- und Regressionstests. Keine Annahme identischer Ergebnisse
  zwischen Backends oder Architekturen; Wiederholbarkeit auf derselben
  Plattform bei festem Build und Input prüfen.
- 60-Hz-Fixed-Step, Ziel aus PHY-9: 500 aktive Körper stabil. CPU-Zeit pro Tick,
  Speicher, Anzahl aktiver/schlafender Körper und Kontakte messen; keine
  zugesicherte Leistung ohne Messung auf Zielhardware.
- Linux x64/ARM64, Windows, macOS und Raspberry Pi 5; Pi 4 bleibt gesonderte
  Hardware-Abnahme. Kein GPU- oder Desktop-Zwang für Physics/SDK.
- Ein separater kleiner Physik-Spielplatz demonstriert Fallen, Rollen,
  Gelenke, Auslöser und Debug-Ansicht. Jede sichtbare Editor-Lieferung erhält
  echte Screenshots; diese Planungsstufe verändert noch keine Oberfläche.

## Grenzen

Noch offen: API-Detailentwurf, Bullet-Version und Lizenzdateien im SDK,
CollisionWorld-Brücke und Leistungs-/Determinismusmessungen. Die vorhandene
Physik bleibt bis zum bestandenen Kompatibilitäts- und Plattformtest aktiv.
