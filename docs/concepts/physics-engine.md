# Ausbau zu einer vollwertigen 3D-Physik-Engine

Stand: 14.12.2026 · vorgezogenes M4-Teilprojekt, vor dem visuellen Asset-Browser.
Status: **P0/P1 in Arbeit**. Native Bullet-Integration und erste öffentlich
verfügbare 3D-Starrkörper-Schnittstelle implementiert; bestehender Player/Editor
noch nicht auf die neue Runtime-Welt migriert.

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

[ADR 006](../adr/006-physics-backend.md) legt fest, das native
[Bullet Physics SDK](https://github.com/bulletphysics/bullet3) (C++) standardmäßig
hinter der Engine-eigenen Welt-Schnittstelle einzusetzen. BulletSharp ist
ein .NET-Wrapper desselben Physikkerns und für dieses C++-Projekt nicht nötig.
Keine Bullet-Typen in öffentlichen Engine-Headern oder Spiel-Dateien.
Die bisherige leichte Physik bleibt zunächst als Referenz und Rückfall für
die noch nicht migrierte Runtime. `World::backendAvailable` gibt an, ob das
native Backend im Build enthalten ist; ein Build ohne Bullet liefert
`nullptr`, kein stillschweigendes anderes Verhalten. Fähigkeiten und weitere
Backend-Adapter werden mit der Migration ausgebaut.

Ein Physik-Tick bleibt Bestandteil der bestehenden Fixed-Step-Spielschleife.
Der Physikzustand (Position, Orientierung, lineare und Winkelgeschwindigkeit)
wird im Spiel an die Entity und ihre Darstellung übertragen. Kräfte,
Impulse und Zustandsänderungen laufen in die andere Richtung über definierte
Befehle. Der Player und die isolierte Editor-Play-Sitzung nutzen dieselbe API;
Stop verändert das bearbeitete Level-Dokument nicht.

## Erste Lieferung: native Bullet-Welt

- **Default:** `physics::World::create()` erzeugt eine Bullet-Welt, wenn
  Bullet verfügbar ist. `WorldBackend` ist explizit, ohne Bullet-Typen in
  öffentlichen Headern. Ein Solver pro Welt; RAII für Körper, Collider und
  Motion States, nicht wiederverwendete Handles, auch zwischen Welten.
- **Körper:** statisch, dynamisch, kinematisch; Box, Kugel, Kapsel und
  Y-Zylinder. Schwerpunkt-Pose mit Quaternion, Masse/Trägheit,
  Reibung/Restitution/Dämpfung, Kräfte, Impulse, Drehmomente und
  Winkelgeschwindigkeiten. Kinematische Ziel-Pose, explizites Teleportieren
  und Entfernen von Körpern; Invalidierung von Handles und Aufwecken
  ruhender Körper bei Geometrieänderung.
- **Abfragen:** gefilterter nächster Raycast, Layer-Masken einschließlich
  hoher Bits, Broadphase (DBVT), Schlafzustand. Ein expliziter Fixed Step;
  Eingaben werden vor Übergabe an den Solver validiert.
- **Build:** Nur BulletDynamics, BulletCollision und LinearMath, statisch
  unter engine-spezifischen Bibliotheksnamen. Gepinnte Revision 3.25
  (`2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5`). Installed-SDK-Consumer
  benötigt keine Bullet-Header und keine separat installierte Bullet-Library.
  Attribution und ergänzende Lizenzen: [THIRD_PARTY.md](../../THIRD_PARTY.md).
- **Fork:** Der öffentliche [FuhMhanShu/bullet3](https://github.com/FuhMhanShu/bullet3)
  ist jetzt die Standard-Bezugsquelle. Die bereits getestete Revision
  [2c204c49](https://github.com/FuhMhanShu/bullet3/commit/2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5)
  bleibt unverändert. Kein automatischer Wechsel auf einen beweglichen Branch.
  Bereits konfigurierte Build-Verzeichnisse behalten explizite Cache-Werte;
  dort setzt `cmake -S . -B build -U FUHGAME_BULLET_REPOSITORY` die
  Repository-Auswahl auf den neuen Standard zurück. Andere Checkouts bleiben
  über die CMake-Optionen möglich.

### Build und Beispiel

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build -L unit --output-on-failure
# Ohne Bullet (bisherige Runtime, kein World-Backend):
cmake -S . -B build-light -DFUHGAME_ENABLE_BULLET=OFF
# Lokaler Bullet-Checkout:
cmake -S . -B build -DFUHGAME_BULLET_DIR=/pfad/zu/bullet3
```

```cpp
#include <fuhgame/physics/world.hpp>
using namespace fuhgame::physics;

auto world = World::create(); // Default = Bullet
if (world) {
    RigidBodyDescription box;
    box.pose.position = {0, 5, 0};
    if (auto id = world->add(box)) {
        world->applyTorqueImpulse(*id, {0, 0, 1});
        world->step(1.f / 60.f);
        auto state = world->state(*id);
        world->remove(*id);
    }
}
```

### Physik-Spielplatz – tatsächliche Render-Aufnahmen

Der kleine eigenständige SDK-Spielplatz zeichnet die Posen aus dem
Bullet-Solver, nicht aus geskripteten Grafikbewegungen. Links ein Turm
mit einem fallenden/drehenden Körper; rechts eine statisch gedrehte
Rampe mit einer rollenden Kugel.

![Physik-Spielplatz vor dem ersten Tick](../images/physics-bullet-0.png)

![Physik-Spielplatz nach 90 Ticks (1,5 Sekunden)](../images/physics-bullet-90.png)

```bash
# Interaktiv:
./build/fuhgame_physics_playground
# EGL/Mesa, echte Framebuffer-Aufnahme:
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  ./build/fuhgame_physics_playground --screenshot bullet-90.ppm --ticks 90
```

Lokal: **22/22 Unit-Tests mit Bullet**, **22/22 ohne Bullet**, separater
installierter SDK-Consumer mit und ohne Bullet erfolgreich. Vollständiger
Editor-EGL-Smoke (bestehende Runtime, Auswahl, Undo/Redo und unveränderte
Projektdateien) ebenfalls erfolgreich. `physics_world_test`
prüft insbesondere Validierung, Fall/Schlafzustand, Kräfte/Drehimpulse,
kinematische Pose, Raycast/Masken, Entfernen, nicht wiederverwendete
Handles, Entfernen einer Auflage und Wiederholbarkeit im selben Build.
Beide Screenshots stammen aus dem echten EGL-Framebuffer. Noch offen:
CI für den Fork-Abruf, Fremd-Hardware, Legacy-Adapter/Terrain-Brücke,
komplexe Formen, Kontakte/Trigger/CCD, Gelenke und Editorintegration.

## Reihenfolge und Abnahme

| Stufe | Lieferumfang | Nachweis |
| --- | --- | --- |
| P0 – Schnittstelle und Build (teilweise geliefert) | Welt, Handles, Lebensdauer, Backend-Auswahl, gepinnter Bullet-Build aus dem Maintainer-Fork und Lizenzprüfung implementiert; Legacy-Adapter und weitere Fähigkeiten offen | Lokale Unit-Tests und SDK-Consumer; Windows, Linux x64/ARM64, macOS mit derselben Bullet-Revision aus Upstream erfolgreich; neuer Fork-Abruf noch per CI zu bestätigen |
| P1 – Starrkörper (teilweise geliefert) | Statisch, dynamisch, kinematisch; Box, Kugel, Kapsel, Zylinder, konvexe Hülle, zusammengesetzte Formen; Masse, Schwerpunkt, Trägheit, Gravitation, Reibung, Restitution; lineare und Winkelgeschwindigkeit, Dämpfung, Kräfte, Impulse und Drehmomente | Fallen, Rollen, Kippen, Stapeln, Impulse, Kollision mit gedrehten Körpern; stabile Handles nach Entfernen |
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

Noch offen: restlicher API-Ausbau, CollisionWorld-Brücke,
Gelenke, Editor-Anbindung und Leistungs-/Determinismusmessungen auf Zielhardware.
Die vorhandene Runtime-Physik bleibt bis zum bestandenen Kompatibilitäts- und
Plattformtest aktiv.
