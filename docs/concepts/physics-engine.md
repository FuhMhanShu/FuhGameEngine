# Ausbau zu einer vollwertigen 3D-Physik-Engine

Stand: 14.12.2026 · vorgezogenes M4-Teilprojekt, vor dem visuellen Asset-Browser.
Status: **P0/P1 und vier P2-Lieferungen implementiert**. Native Bullet-Integration,
3D-Starrkörper, statische komplexe Collider und die CollisionWorld-Brücke
stehen bereit. Player und Editor benutzen Bullet für dynamische Spielobjekte;
Charakterbewegung und Trigger-Abfragen nutzen nun ebenfalls native
Bullet-Formen; schnelle dynamische Körper erhalten nativen translatorischen
CCD-Schutz. Reine Leichtbau-Builds behalten CollisionWorld.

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
Die bisherige leichte Physik bleibt als Referenz und für Builds ohne Bullet. `World::backendAvailable` gibt an, ob das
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
Fremd-Hardware, Legacy-Runtime-Adapter, weitere komplexe Formen,
Kontakte/Trigger/CCD, Gelenke und Editorintegration. Der CI-Lauf
[49366871489](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/49366871489)
bestätigt den Fork-Abruf auf Linux x64/ARM64, Windows und macOS.

## P2 – statische Weltgeometrie (erste Lieferung)

- `World::addHeightfield`: echter Y-Heightfield-Collider. Grid und Höhen in
  Welt-Metern, rechteckige Ausdehnung und negative Höhen möglich. Der
  Rückgabekörper liegt in der Mitte des Höhenbereichs; Bullet besitzt eine
  eigene Kopie der Samples und einen Raycast-Beschleuniger. Die Diagonale
  00–11 stimmt mit dem gestreamten Terrain-Mesh überein.
- `World::addStaticMesh`: statisches konkaves Dreiecksnetz mit BVH und eigenen
  Vertex-/Indexdaten. Kein künstlicher Hüllkasten (offene Räume unter
  Brücken bleiben frei). Statische Collider unterstützen die vorhandenen
  Handles, Layer/Masken, Raycasts, Entfernen und Aufwecken von Körpern.
- `StaticWorldBridge`: Adapter vom bisherigen `CollisionWorld` zur neuen
  `World`. Er spiegelt die **ganze Terrain-Höhenkarte**, aktive statische
  Boxen und resident geladene, nach Layer getrennte Chunk-Dreiecke.
  Änderungen an Tür-Layern/Boxpositionen und Chunk-Revisionen werden jeweils
  vor dem Fixed-Step-Tick über `synchronize()` übernommen. Beim Entladen
  wird nur das betreffende Chunk-Netz entfernt. Unveränderte Bodies behalten
  Handles. Boxen auf dem dynamischen Layer sind Follower und werden absichtlich
  nicht gespiegelt; sonst würden sie doppelt mit dem Solver kollidieren.
- Die Eingabedaten werden geprüft; bei fehlgeschlagener Synchronisierung
  werden neu registrierte Körper entfernt und die alte Geometrie bleibt
  intakt. Bridge, Quelle und Solver werden im selben Thread verwendet;
  Quelle und Solver müssen die Bridge überleben. Ein fehlerhafter Sync kann
  ruhende Bodies aufwecken, nicht aber die bisherige Kollisionsgeometrie
  ersetzen.

```cpp
#include <fuhgame/physics/static_world_bridge.hpp>

// collision ist die bestehende CollisionWorld des Levels.
auto solver = fuhgame::physics::World::create();
if (solver) {
    fuhgame::physics::StaticWorldBridge bridge(*solver, collision);
    // Nach Door-/Chunk-Änderungen und vor dem Physik-Tick:
    if (bridge.synchronize()) {
        solver->step(1.f / 60.f);
    }
}
```

### Abnahme und Grenzen

`physics_world_test` prüft rechteckiges und flaches Terrain, nichtplanare
Zellen mit der Render-Diagonale, negative Höhen, Lebensdauer der Eingabedaten,
gefilterte Mesh-/Terrain-Rays einschließlich hoher Layer-Bits, physisches
Aufliegen auf einem Mesh, offene Fläche neben einem Dreieck, Türstatus,
unveränderte Handles, Chunk-Reload und Terrain-Fallback nach dem Entladen.
Ungültige Collider und Rollback der Geometrie werden ebenfalls geprüft.
Lokale Abnahme: 22/22 Unit-Tests mit Bullet, 22/22 ohne Bullet und
1/1 separater Installed-SDK-Consumer in beiden Konfigurationen.

Das Terrain des bisherigen CharacterControllers wird bilinear abgetastet;
Bullet benutzt dagegen planare Render-Dreiecke. Auf nichtplanaren Zellen
können die Höhen zwischen Gitterpunkten voneinander abweichen. Die bisherige
Charakterbewegung ist unverändert. Die erste P2-Lieferung wurde mit
[PR #47](https://github.com/FuhMhanShu/FuhGameEngine/pull/47) integriert;
[CI 49399967260](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/49399967260)
war auf Linux x64/ARM64, Windows und macOS erfolgreich. Die anschließende
Runtime-Migration ist unten beschrieben. Es gibt noch keine Streaming-
Leistungsmessung mit großen Welten; nur geänderte Chunk-Netze werden neu gebaut.

Der Physik-Spielplatz besitzt nun einen zweiten Modus, dessen sichtbares
Terrain und Rampen-/Brückennetz genau den Collider-Dreiecken entsprechen.
Die Screenshots sind echte EGL-Aufnahmen vor und nach 120 Solver-Ticks:

![Terrain und Dreiecksnetz vor der Simulation](../images/static-world-0.png)

![Körper auf Terrain und Dreiecksnetz nach zwei Sekunden](../images/static-world-120.png)

```bash
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  ./build/fuhgame_physics_playground --static-world --screenshot terrain.ppm --ticks 120
```

## P2 – dynamische Spielobjekte in Player und Editor

**Für den Spieler:** Bälle rollen und hüpfen, Kisten können kippen und
aufeinander liegen. Die vorhandenen Bausteine im Editor bleiben unverändert:
Spiel starten, ausprobieren, stoppen. Keine neuen Pflichtfelder im Projekt.

- `PlayObjects` wählt Bullet, wenn das Backend zum Build gehört. Bei
  `FUHGAME_ENABLE_BULLET=OFF` bleibt der alte, achsenparallele Solver aktiv.
  Ein Fehler eines vorhandenen Bullet-Backends führt nicht zum stillen
  Wechsel. Direkte `DynamicBodies`-SDK-Nutzer behalten das bisherige
  Verhalten und können vor dem ersten Körper `enableBullet(world)` wählen.
- Ein Solver pro Sammlung; `StaticWorldBridge` spiegelt Terrain, Boxen,
  Türen und residente Mesh-Chunks vor dem Tick. Ein Body erhält die Masse,
  Form, Reibung und Restitution seiner vorhandenen `physics.body`-Komponente.
  Die statischen Runtime-Materialien erhalten Restitution 1, damit Bullet
  beim Multiplizieren der Materialien den eingestellten Körper-Bounce
  nicht auf null setzt. Der Schwerpunkt bleibt oberhalb des Boden-Pivots.
- Der Spieler behält seinen bisherigen CharacterController. Seine Hülle
  wird zusätzlich als kinematische Box in Bullet gesetzt; vorhandene
  Schiebe-Impulse wirken auf die nativen Körper. Position, Quaternion
  und Geschwindigkeiten kommen nach einem Fixed Step ausschließlich aus
  Bullet. Rotierte Boxen besitzen eine konservative Follower-AABB für
  Charakter und Trigger; die native Welt spiegelt diesen Follower nicht.
- `World::contacts()` liefert Berührungen (Normalen von B nach A und
  Normalimpulse). Aufliegen wird über die Kontaktnormale ermittelt,
  `impacts` über die Summe der Impulse pro Masse und Tick (Näherung für
  Geräusche, keine exakte Kollisionsgeschwindigkeit). `game_state` nennt
  `bodies.backend` (`bullet`/`lightweight`) und die Quaternion XYZW jedes
  angezeigten Körpers. Editor und Player zeichnen dieselbe Solver-Pose.
- Im Editor wird weiterhin ausschließlich die isolierte Play-Sitzung
  verändert; die authored Platzierungen und Dateien bleiben erhalten.

### Tatsächliche Editor-Aufnahmen

Ein leeres Projekt enthält zwei übereinander angeordnete Kisten und einen
fallenden Ball. Links im Editor sind die vorhandenen Bausteine sichtbar;
`game_play`, `game_pause` und `game_step` fahren dieselbe Runtime wie die
Bedienung per Maus. Aufnahme jeweils bei angehaltener Spielzeit (0 / 90 Ticks,
1200 × 720, EGL/Mesa):

![Vor der Simulation: obere Kiste und Ball in der Luft](../images/physics-runtime-0.png)

![Nach 90 Ticks: gestapelte Kisten und gedrehter, springender Ball](../images/physics-runtime-90.png)

Die zweite `game_state`-Ausgabe meldet `backend: bullet`, vier Impulse,
die obere Kiste bei y = 1,8 m (vorher 3,0 m) und eine gedrehte Ball-Quaternion.
Die Bilder sind echte Framebuffer-Readbacks, keine nachgezeichnete UI.

Reproduktion (neuer, noch nicht existierender Projektpfad):

```bash
export FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1
./build/fuhgame_editor --new build/physik-projekt --name Physik-Spielplatz --template leer \
  --size 1200 720 --screenshot build/setup.ppm \
  --console 'body_create {"shape":"box","size":[1.2,1.2,1.2],"bounce":0,"translation":[-1.6,0,-4]}' \
  --console 'body_create {"shape":"box","size":[1.2,1.2,1.2],"bounce":0,"translation":[-1.1,2.4,-4]}' \
  --console 'body_create {"shape":"ball","size":[1,1,1],"bounce":0.6,"translation":[1.4,2.7,-3]}' \
  --console project_save
./build/fuhgame_editor build/physik-projekt --size 1200 720 \
  --screenshot build/runtime-0.ppm --console game_play --console 'game_pause {"paused":true}'
./build/fuhgame_editor build/physik-projekt --size 1200 720 \
  --screenshot build/runtime-90.ppm --console game_play --console 'game_pause {"paused":true}' \
  --console 'game_step {"ticks":90}'
./build/fuhgame_player build/physik-projekt --once
```

### Lokale Abnahme

22/22 Unit-Tests mit Bullet und 22/22 ohne Bullet; beide separat installierten
SDK-Consumer bestanden. `physics_dynamic_bodies` prüft die Backend-Auswahl,
Rollbewegung, tatsächliches Kippen, alle acht Ecken der gedrehten
Follower-AABB, Unterstützung, Plattform-Entfernung und weiter funktionierende
Trigger. `editor_session` prüft die MCP-Zustandsfelder sowie Play/Stop und
Speichern/Wiederöffnen. Player-Smokes mit echtem EGL/GL 3.1 für Geo-, Workshop-,
Dungeon- und Physik-Demo erfolgreich. Plattform-CI [49404207091](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/49404207091)
auf allen vier Plattformen erfolgreich; [PR #48](https://github.com/FuhMhanShu/FuhGameEngine/pull/48) in main.

### Grenzen dieser Lieferung

In dieser zweiten P2-Lieferung verwendeten CharacterController und
Trigger noch CPU-AABBs; die dritte Lieferung unten ersetzt diese Abfragen. Die
ursprüngliche Editor-Rotation einer Platzierung wird wie bisher nicht auf
die Collider übertragen; neu ist die **simulierte** Drehung beim Spielen.
Vollständige Entity-/Mesh-Kopplung, CCD, Gelenke, Collider-Gizmos,
genaue Kontakt-Ereignisse und Performance-Abnahme auf Pi 4/5 folgen.
Die alte und die native Physik haben bewusst keine identischen Trajektorien.


## P2 – native Charakterkapsel und Trigger (dritte Lieferung)

Editor-Spielmodus und Player teilen `PlayObjects::alignPlayer`, `movePlayer`
und `step`. Bei Bullet-Builds ist dieselbe native Welt für Starrkörper,
Charakter-Sweeps und Trigger zuständig. Kein zweiter Solver und keine
Bullet-Typen in öffentlichen Headern.

- `World::sweep` verschiebt eine konvexe Form (Box, Kugel, Kapsel, Zylinder)
  ohne Drehung und meldet den frühesten blockierenden Kontakt mit Handle,
  Normale, Position und Weganteil. Layer/Masken und ein optional zu
  ignorierendes Handle gelten wie bei den übrigen Weltabfragen. Tangentiale
  und trennende Kontakte bremsen nicht. `World::overlap` erkennt eine echte
  Formüberschneidung, nicht den Hüllkasten; Rückgabe sind eindeutige sortierte
  Handles. Beide registrieren keine zusätzlichen Simulationskörper.
- `CharacterController::capsuleAt` beschreibt eine aufrechte Kapsel (Radius
  0,35 m, Gesamthöhe 1,8 m in den Standard-Einstellungen). Die bisherige
  Spawn-Suche liefert einen Kandidaten, `alignNative` setzt ihn auf echte
  begehbare Unterstützung. Pro Fixed Step folgen X-/Z-Sweeps, bei Bedarf
  ein begrenzter Aufwärts-/Vorwärts-/Abwärtsversuch und vertikale Sweeps für
  Gravitation, Sprung, Decke und Boden. Die tatsächliche Kontakt-Höhe begrenzt
  die Stufenhöhe auch am runden Kapselrand. Geländegrenzen und die erforderliche
  Chunk-Kollisionsring-Freigabe bleiben erhalten; Tür- und Chunk-Änderungen
  werden vor der Abfrage synchronisiert.
- Der kinematische Spieler-Proxy benutzt dieselbe Kapsel auf `characterLayer`;
  Eigenkollision ist ausgeschlossen. Dynamische Körper reagieren auf Spieler
  und Schiebeprobe mit ihrer tatsächlichen Form. Editor und Player zeichnen
  die Kapsel statt des bisherigen Hüllkastens.
- Trigger sind nicht-blockierende Zonen: achsenparallel, oder als gedrehte Box,
  wenn die Platzierung gedreht ist (siehe [Gedrehte Auslösezonen](#gedrehte-auslösezonen)).
  Sie prüfen nach dem Physik-Tick per Form-Overlap auf Spieler, Dinge oder beide.
  Eine Kugel neben einer Zonenecke löst daher nicht bloß wegen ihrer AABB aus.
  `TriggerPhase` meldet `Enter`, `Stay` (optional für die SDK-API) und `Exit`
  beim Wechsel der **aggregierten Zonenbelegung**, nicht pro Einzelakteur.
  Einmal-Zonen melden nur den ersten Eintritt. Spielmeldungen entstehen nur
  beim Eintritt; `game_state.triggerEvents` enthält die Ereignisse des letzten
  einzelnen Ticks, `characterCollider` meldet `capsule` bzw. `envelope`.
- Der explizite Leichtbau-Build behält CPU-Kollisionen und die Hüllbox; das
  Ereignisformat ist identisch. Fehler der nativen Abfragen führen nicht zu
  einem stillen Backend-Wechsel.

### Tatsächliche Editor-Aufnahmen

Ein leerer Level mit einer wiederholbaren Spieler-Zone in z = −3 m.
Der grüne Rahmen ist bereit, der gelbe Rahmen signalisiert Belegung. Nach
36 Ticks (0,6 s) steht die Kapsel in der Zone; die echte MCP-Ausgabe meldet
`characterCollider: capsule`, `phase: stay`, `inside: true` sowie den Eintritt
bei Tick 20 mit der Meldung „Tor erreicht!“. Beide Bilder wurden im
1200 × 720 EGL-Framebuffer aufgenommen.

![Kapsel vor der grünen Auslöser-Zone](../images/physics-character-0.png)

![Kapsel in der gelben Zone mit Spielmeldung](../images/physics-character-36.png)

Reproduktion (neuer, noch nicht existierender Projektpfad):

```bash
export FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1
./build/fuhgame_editor --new build/sensor-projekt --name Sensor-Spielplatz --template leer \
  --size 1200 720 --screenshot build/setup.ppm \
  --console 'trigger_create {"who":"player","once":false,"message":"Tor erreicht!","size":[2,2,2],"translation":[0,0,-3]}' \
  --console 'level_set_camera {"camera":"above"}' --console project_save
./build/fuhgame_editor build/sensor-projekt --size 1200 720 \
  --screenshot build/character-0.ppm --console game_play --console 'game_pause {"paused":true}'
./build/fuhgame_editor build/sensor-projekt --size 1200 720 \
  --screenshot build/character-36.ppm --console game_play --console 'game_pause {"paused":true}' \
  --console 'game_step {"ticks":36,"move":[0,-1]}'
```

### Abnahme und Grenzen

Die neuen Regressionstests decken dünne Wände, niedrige/zu hohe Stufen,
Deckenkollision, Sprünge, begehbare und steile Hänge, Türen, noch nicht
residente Chunks, Layer/Masken, Kugel-Ecken, gedrehte Boxen, Zonenfilter
und Einmal-/Wiederhol-Ereignisse ab. Der Installed-SDK-Consumer verwendet
Sweeps, Überlappungen und Charakterbewegung ohne Bullet-Header.
Lokal: 22/22 Unit-Tests mit und ohne Bullet, beide Installed-SDK-Consumer
(je 1/1), Layering-Prüfung, vollständiger Editor-EGL-Smoke und
Player-Smokes für Geo-, Workshop-, Dungeon- und Sensor-Level bestanden.
Plattform-CI [49406583690](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/49406583690)
auf allen vier Plattformen erfolgreich; [PR #49](https://github.com/FuhMhanShu/FuhGameEngine/pull/49) in main.

Die Trigger prüfen diskret am Tick-Ende (kein Sensor-CCD); schnelle Körper
können schmale Zonen überspringen. Bewegte Plattformen, allgemeine
Penetrationskorrektur und Abrutschen an steilen Hängen
bleiben eigene Entwicklungsschritte. Translatorische dynamische CCD folgt in
der vierten Lieferung unten. Kamera und Tür-Schließlogik sind inzwischen
migriert (siehe [Runtime-Migration: Kamera und Türen](#runtime-migration-kamera-und-türen));
die Kandidatensuche beim Spawn verwendet weiterhin die CollisionWorld, prüft jeden Kandidaten aber zusätzlich nativ (siehe [Spawn-Kandidaten](#spawn-kandidaten-nativ-geprüft)). Die Platzierungsrotation
erreicht inzwischen die Collider (siehe [Editor-Drehung](#editor-drehung-erreicht-die-collider)). Plattform-CI und Performance-Tests
auf Zielhardware bleiben erforderlich.


## Runtime-Migration: Kamera und Türen

Die letzten Laufzeitabfragen, die bei Bullet-Builds noch die konservativen
Follower-AABBs der CollisionWorld nutzten, laufen jetzt über denselben
Solver wie Körper, Charakter und Trigger:

- `PlayObjects::raycast` ist der gemeinsame Strahl-Einstieg für Player und
  Editor-Play-Sitzung: mit Bullet die exakten (auch gedrehten) Formen des
  synchronisierten Solver-Spiegels, ohne Bullet die CollisionWorld wie bisher.
  Die Abfrage ist rein lesend; sie tickt und synchronisiert nicht.
- `ThirdPersonCamera::follow(RayQuery, ziel)` nimmt eine beliebige
  Strahlabfrage. Der Player übergibt `PlayObjects::raycast` ohne den
  Charakter-Layer, damit die eigene Kapsel den Kameraarm nie verkürzt.
  Die bisherige Überladung mit `CollisionWorld` bleibt für SDK-Nutzer.
  Ein Ball neben dem Spieler verkürzt den Arm nur noch, wenn der Strahl die
  Kugel selbst trifft, nicht schon ihre Hüllbox.
- `PlayObjects::occupied` prüft strikte Überlappung einer Box mit
  dynamischen Körpern und (nativ) der Spielerkapsel. `DungeonDoors::toggleNear`
  nimmt diese Abfrage optional entgegen: Eine Tür schließt nicht mehr auf
  einem Ball oder einer Kiste in der Türöffnung. Player und Play-Sitzung
  nutzen sie; die alte Überladung ohne Abfrage bleibt erhalten.

Tests: `dynamic_bodies` (`runtimeQueries`: Strahl durch Mitte und
Box-Ecke einer Kugel, Belegt/frei/falscher Layer/leere Box, beide Backends),
`character_controller` (Kamera mit eigener Abfrage und leerer Abfrage),
`editor_session` (Tür bleibt bei belegter Öffnung offen). Lokal 23/23
Unit-Tests mit Bullet und ohne Bullet, Player-Smokes (Geo, Editor-Demo, Dungeon)
mit EGL/GL 3.1.

### Editor-Drehung erreicht die Collider

Eine im Editor gedrehte Platzierung dreht jetzt auch ihre Kollisionsform,
nicht nur das sichtbare Mesh:

- `PlayObjects::bodyOrientation` liest die Drehung aus der Knotenmatrix
  (Skalierung entfernt; entartete oder gespiegelte Knoten behalten die
  Identität). `bodyCenter` dreht den Collider-Versatz mit dem Knoten um den
  Boden-Mittelpunkt; ohne Drehung bleibt alles wie bisher.
- **Dynamische Körper** starten im Bullet-Solver mit dieser Drehung
  (`DynamicBodies::add` mit Orientierung). Der achsenparallele
  Leichtbau-Solver ignoriert sie bewusst und behält die Identität.
- **Feste Halterungen** werden zu `StaticBox` mit `oriented`
  (`physics::OrientedBox`). Der Solver-Spiegel (`StaticWorldBridge`) legt die
  exakte gedrehte Box an; `bounds` ist die umschließende Box für
  CPU-Abfragen und den Leichtbau-Solver. `addBox` prüft, dass `bounds` die
  gedrehte Box enthält; `setBoxBounds` verwirft die exakte Form.
- Player, Editor-Vorschau und Physik-Debug zeichnen Halterungen und Vorschau
  mit derselben Drehung wie der Solver.

![Gedrehte und geneigte Halterung im Player (35° Gier, 20° Neigung), echte EGL/GL-3.1-Aufnahme](../images/physics-rotated-anchor.png)

Tests: `dynamic_bodies` (`rotatedPlacements`: umschließende Box, Validierung,
Zurücksetzen, Drehung aus skaliertem Knoten, mitgedrehter Versatz,
gedrehter Startkörper nur nativ, Strahl durch die Ecke der umschließenden Box
trifft nur den CPU-Rückfall). Lokal 23/23 Unit-Tests mit und ohne Bullet,
Player-Smokes (Geo, Editor-Demo, Dungeon, Halterungsprojekt) und Editor-EGL-Smoke.

Offen: Sensor-/Rotations-CCD. Die Klick-Auswahl im Editor trifft gedrehte
Körper und gedrehte Zonen als gedrehte Box (`orientedBoxHit`). Die Follower-AABBs
bleiben für den Leichtbau-Solver und als CPU-Rückfall.

## P2 – schnelle Körper: Continuous Collision Detection (vierte Lieferung)

Bei diskreter Kollision liegen die geprüften Positionen jeweils einen
Fixed Step auseinander. Ein schneller kleiner Ball kann dabei vollständig
über eine dünne Wand springen. Bullet prüft mit aktivierter CCD zusätzlich
den Bewegungspfad; die bestehende Solver-Pose bleibt autoritativ.

- **SDK:** `RigidBodyDescription::continuousCollision` ist standardmäßig
  `false` (bisheriger expliziter Welt-Vertrag). Nur dynamische konvexe Körper
  können CCD aktivieren. Box, Kugel, Kapsel und Y-Zylinder werden unterstützt.
  Der Adapter verwendet eine innere Sweep-Kugel: Radius `0,9 × r`,
  Bewegungsschwelle `0,5 × r` pro Tick. `r` ist der Kugel-/Kapselradius oder
  die kleinste Box-/Zylinder-Halbausdehnung. Die Kugel kann daher nicht über
  die eigene Form hinausragen. Die erlaubte CCD-Eindringtiefe ist 1 mm
  statt Bullet-Standard 4 cm, damit auch kleine Spielbälle geschützt werden.
  Bullet berechnet prädiktive Kontakte und begrenzt die Integration bei
  Bedarf. Keine zweite Simulation und keine Änderung des 60-Hz-Fixed-Step.
- **Runtime:** `BodySettings::continuousCollision` ist standardmäßig `true`.
  Sowohl Editor als auch Player übernehmen den optionalen booleschen
  Prefab-Wert `physics.body` v1 `ccd` (fehlt = `true`). Der Standard wird bei
  `body_create` nicht extra geschrieben, damit alte identische Prefabs weiterhin
  wiederverwendbar bleiben. `ccd:false` schaltet den nativen Schutz gezielt ab.
  Alte Projekte müssen nicht migriert werden. Sie können bei sehr schnellen
  Körpern jetzt andere, kollisionsgerechtere Trajektorien erhalten.
- **Bedienung und KI:** Im Reiter „Spiel“ schützt die voreingestellte Checkbox
  „Schutz vor Durchrutschen“ neue Bälle und Kisten. Sie setzt denselben
  `body_create`-Parameter `ccd` wie MCP. `game_state.bodies.list` liefert
  `ccd` (gewünscht) und `ccdActive` (nativer Schutz für einen lebenden Körper
  konfiguriert). Der zweite Wert sagt nicht, dass in jedem Tick ein Sweep
  ausgeführt wurde. Im Leichtbau-Build ist `ccdActive:false`; dort bleiben
  die bestehenden adaptiven CPU-Substeps aktiv, auch bei `ccd:true`.

```cpp
fuhgame::physics::RigidBodyDescription ball;
ball.collider = fuhgame::physics::ColliderType::Sphere;
ball.radius = 0.2f;
ball.continuousCollision = true;
// In der nativen Welt: world->add(ball), Kräfte/Impulse wie bisher.
```

```text
body_create {"shape":"ball","size":[0.4,0.4,0.4],"ccd":true,"translation":[0,3,-2]}
```

### Tatsächliche Render-Abnahme

Der SDK-Spielplatz zeigt zwei gleiche Kugeln (Radius 0,35 m), zwei identische
8 cm dünne Wände und 480 m/s horizontale Geschwindigkeit bei 60 Hz. Orange
(hintere Bahn) verwendet diskrete Abfragen, Blau (vordere Bahn) CCD. Die
Geschwindigkeit ist absichtlich extrem, um den Fehler in genau einem Tick
reproduzieren zu können. Ausgangspunkt x = −4 m; nach einem Tick befindet
sich die orange Kugel bei x = +4 m hinter der Wand und die blaue Kugel bei
ca. x = −0,355 m unmittelbar davor. Dies sind gemessene Solver-Posen und
unveränderte echte EGL-Framebuffer-Screenshots:

![Identische Kugeln vor dem ersten Tick](../images/physics-ccd-0.png)

![Nach einem Tick: Orange hinter, Blau vor der Wand](../images/physics-ccd-1.png)

![Editor-Reiter Spiel mit aktiviertem Kollisionsschutz](../images/physics-ccd-editor.png)

```bash
export FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1
./build/fuhgame_physics_playground --ccd --ticks 0 --screenshot build/ccd-0.ppm
./build/fuhgame_physics_playground --ccd --ticks 1 --screenshot build/ccd-1.ppm
# Interaktiv: Leertaste = ein Fixed Step, R = Reset.
./build/fuhgame_physics_playground --ccd
# Editor-Aufnahme (neuer Projektpfad):
./build/fuhgame_editor --new build/ccd-projekt --name Kollisionsschutz --template leer \
  --size 1200 720 --screenshot build/ccd-setup.ppm \
  --console 'body_create {"shape":"ball","size":[0.8,0.8,0.8],"translation":[-2,1,-2]}' \
  --console 'body_create {"shape":"box","translation":[2,0,-2]}' \
  --console project_save
./build/fuhgame_editor build/ccd-projekt --size 1200 720 \
  --screenshot build/ccd-editor.ppm --click Spiel
```

### Abnahmegrenzen

`physics_world` prüft alle vier konvexen Formen gegen eine 4 cm dünne Wand,
kleine Kugeln (Radius 5 cm), Layer-Filter, native Heightfields und Dreiecksnetze,
Wiederholbarkeit sowie explizites Teleportieren. `physics_dynamic_bodies`
prüft die schnelle Kugel in der echten CollisionWorld-Brücke und den
Opt-out; `editor_session` und Editor-Smoke prüfen Default, gültige/ungültige
MCP-Werte, Wiederverwendung und die gespeicherte Checkbox. Der separate
Installed-SDK-Consumer verwendet CCD ohne Bullet-Header.
Lokal: 22/22 Unit-Tests mit Bullet, 22/22 ohne Bullet, beide Installed-SDK-
Consumer (je 1/1), Layering-Prüfung, vollständiger Editor-EGL-Smoke (inklusive
Checkbox-Opt-out) und vier EGL-Player-Smokes bestanden. Plattform-CI für
diese Lieferung steht noch aus.

Der native Sweep ist eine inskribierte Kugel, kein vollständiger Cast einer
rotierenden Form. Bei sehr länglichen Körpern, reiner Winkelbewegung,
schnell aufeinander zufliegenden/rotierenden Körpern und extremen
Geschwindigkeiten bleiben Durchdringungsfälle möglich. Die Sensor-Zonen
sind weiterhin diskret (kein Sensor-CCD); Teleports sind explizite
Positionsänderungen ohne Sweep. Vollständige Kontakt-Ereignisse und
Performance-Abnahme für 500 Körper, CCD in bewegten Plattformen und auf Pi
bleiben offen. Kein plattformübergreifendes Bitgleichheitsversprechen.


## P3.1 – Feste Verbindungen und Scharniere im SDK

Die erste Gelenk-Lieferung ergänzt den GL-freien World-Vertrag um
`JointDescription`, `JointHandle` und `JointState`. Ein Spiel kann zwei
vorhandene Körper verbinden, ohne Bullet-Header einzubinden. Fest sperrt
alle sechs relativen Freiheitsgrade; Scharnier lässt die Drehung um die
lokale +Z-Achse des Verbindungsrahmens zu. Der Rahmen liegt beim Anlegen in
Weltkoordinaten (Meter), wird in beide Schwerpunkt-Koordinatensysteme
umgerechnet und definiert die anfängliche Nullstellung. Winkel sind rad,
positiv nach der Rechte-Hand-Regel von Körper B relativ zu A. Optionale
Grenzen müssen Null enthalten und innerhalb (-π, π) liegen. Ohne Grenzen
kann sich ein Scharnier frei drehen; der gelesene Winkel ist gewickelt.

```cpp
// bodyA (z. B. statischer Pfosten) und bodyB (dynamische Tür)
// sind gültige BodyHandles derselben World.
fuhgame::physics::JointDescription hinge;
hinge.type = fuhgame::physics::JointType::Hinge;
hinge.a = bodyA;
hinge.b = bodyB;
hinge.worldFrame.position = {2.f, 1.f, 0.f};
// Z der Verbindungsframe in Richtung der gewünschten Scharnierachse drehen.
hinge.hingeLimits = fuhgame::physics::HingeLimits{-1.2f, 0.3f};
if (auto joint = world->addJoint(hinge)) {
    world->step(1.f / 60.f);
    auto state = world->jointState(*joint);
    world->removeJoint(*joint);
}
```

Der native Bullet-Adapter besitzt die Constraints exklusiv und meldet sie
vor dem Zerstören der Körper beim Solver ab. Das Entfernen eines Körpers
entfernt alle seine Gelenke automatisch; veraltete, fremde und gleiche
Handles sowie nicht-dynamische Paare werden zurückgewiesen. Das explizite
Lösen gibt die Körper frei, ohne sie zu löschen. Verbundene Körper kollidieren
standardmäßig nicht miteinander, können mit `collideConnected=true` jedoch
weiter Kontakte erzeugen. Falls mehrere Verbindungen dasselbe Paar verbinden,
genügt eine kollisionsunterdrückende Verbindung für die Unterdrückung. Die
Kollisionsabfragen (Raycast, Overlap, Sweep) behalten ihre bisherigen
Layer/Mask-Semantiken. Änderungen der Topologie wecken dynamische Körper.

**Spielplatz:** Links ein fest verbundenes blaues Tragwerk mit Last,
rechts das frei um seine Gelenkachse schwingende orangefarbene Pendel.
Beide Aufnahmen stammen aus dem echten GL-Framebuffer, nicht aus einem
Mockup. Die Verbindung bleibt stabil, während das Scharnier rotiert.

![Gelenk-Spielplatz vor der Simulation](../images/physics-joints-0.png)

![Gelenk-Spielplatz nach 45 festen Physik-Ticks](../images/physics-joints-45.png)

```sh
./build/fuhgame_physics_playground --joints
# Reproduzierbare EGL-Aufnahmen:
FUHGL_BACKEND=surfaceless EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  ./build/fuhgame_physics_playground --joints --ticks 45 --screenshot joints.ppm
ctest --test-dir build -R physics_joints --output-on-failure
```

Der neue GL-freie Test prüft ungültige Beschreibungen, feste Verbindung
unter Kraft/Drehmoment, Scharnierrotation und Grenzen, Kontaktunterdrückung
und deren Aufhebung sowie explizite und kaskadierende Constraint-Lebensdauer.
Der Installed-SDK-Consumer verwendet das neue Gelenk ohne Bullet-Header.
Ohne Bullet bleibt der bisherige Lightweight-Pfad unverändert; World meldet
das fehlende Backend. Lokale Plattform-Abnahme: Linux mit und ohne Bullet jeweils 23/23
Unit-Tests, beide SDK-Consumer (je 1/1) sowie Layering-Test und
Spielplatz-Readback bestanden.

Noch nicht in P3.1: Gelenk-Presets/Serialisierung für Level, Inspector/MCP,
Motoren, Federn, Schieber, Kugelgelenke oder Bruchgrenzen. Die Solver-Joints
sind eine SDK-Grundlage; Editor-Spielobjekte werden in einer nachfolgenden
Runtime-Lieferung auf diese Handles abgebildet. Plattform-CI steht aus.

## P3.2 – Verbindungen im Level und Editor

P3.1 bleibt die einzige Quelle für native Joint-Handles. P3.2 legt eine
serialisierbare `LevelJoint`-Beschreibung im Level-Dokument an. Editor,
MCP und Player verwenden stabile Placement-IDs, keine solverabhängigen
Identitäten. `PlayObjects` validiert die materialisierten Endpunkte und
löst sie nach dem Erzeugen aller Körper in Body-Indizes auf.
`DynamicBodies::connect` hält die Zuordnung zu den nativen Handles intern
und delegiert an `World::addJoint`. Ein neuer Play-Lauf baut alle Handles
aus dem aktuellen Level neu auf, Stop verwirft den Lauf vollständig.
Wird ein Körper im Solver entfernt (z. B. aus der Welt gefallen), erkennt
`game_state` den abgelaufenen Joint-Handle.

Der automatische Pivot ist der Mittelpunkt der initialen Schwerpunkte.
Scharnierachsen X/Y/Z und symmetrische Grenzen in Grad werden in
World-Frame-Quaternionen und Rad umgerechnet. Verbundene Körper kollidieren
nicht miteinander; alle anderen Kollisions-/Sensorregeln bleiben erhalten.
Ein Level mit Verbindungen kann ohne Bullet bearbeitet, aber nicht mit dem
Lightweight-Solver gespielt werden (kein stilles Ignorieren der Constraints).

**Abnahme:** Beide Typen lassen sich über echte GUI-Klicks und die
MCP-Befehle erstellen und lösen. Der Editor rendert goldene/lila
Verbindungsvorschauen auch bei Transform-Gesten; die Markierungen haben
keinen Collider. Tests prüfen Validierung, Dokument-Roundtrip, Undo/Redo,
kaskadierendes Löschen, Native-Winkel/Zustand, Spielisolation und
erneuten Start. Der eigenständige Player liest dasselbe gespeicherte Level.

![Editor mit zwei Verbindungen](../images/editor-level-joints.png)

![Testlauf der verbundenen Körper](../images/editor-level-joints-play.png)

Siehe [Level-Daten](levels.md#physik-verbindungen-optionales-v2-feld) und
[Editor-Anleitung](editor.md#verbindungen). Noch offen sind statische
Weltanker, freier Pivot, mehrere Körper einer Platzierung, generierte
Endpunkte, Motoren, Federn, Schieber, Kugelgelenke und Bruchgrenzen.
Diese Lieferung erweitert nicht die bestehenden Projekt-Prefab-Komponenten.

## P3.3 – Feste Halterungen und verschiebbare Gelenkpunkte

`physics.body` v1 erhält das optionale Boolean-Feld `stationary` (Standard
`false`). Eine stationäre Box ist eine reguläre `CollisionWorld`-Kollisionsbox
mit `staticLayer`, kein dynamischer Körper mit extrem hoher Masse. Sie bleibt
außerhalb von `DynamicBodies`, wird nicht gestoßen und löst keine Sensoren für
bewegliche Körper aus. Auch ohne Bullet kann sie Spieler und andere Körper
abstützen. Die Grenze von 512 Gameplay-Körpern gilt gemeinsam für
dynamische Körper und Halterungen. Die Form bleibt wie die bestehenden authoring-Boxen achsenparallel.

`StaticWorldBridge::boxHandle` löst die unveränderte Quellbox nach der
Synchronisierung in genau ihren nativen Collider auf. `DynamicBodies::connectToStatic`
verbindet ihn mit einem lebenden dynamischen Handle, ohne zusätzliche Proxybox.
Mindestens ein Endpunkt muss dynamisch sein; A/B-Reihenfolge und Winkelsinn bleiben
auch bei vertauschter Halterung erhalten. Der native Solver unterdrückt nur
Kontakte zwischen den beiden direkt verbundenen Körpern. Beim Entfernen eines
Handles entfernt er dessen Gelenke. `PlayObjects` und beide Renderer verwenden
identische statische Boxen und Restzentren; `Connection.a/b` sind optionale
dynamische Body-Indizes (leer für eine Halterung). `game_state.anchors` gibt die festen
Objekte getrennt von den beweglichen Körpern aus.

Ein optionaler `LevelJoint.pivotOffset` verschiebt den Rest-Mittelpunkt in
Weltkoordinaten (XYZ in Metern, ±1.000.000). Ohne Offset ist das alte Verhalten
unverändert. `PlayObjects::jointPivot` berechnet denselben Punkt für GUI und
Solver. Der Editor bietet drei einfache Positionen oder eigene XYZ-Werte, zeigt
zwei farbige Arme und einen Würfel am Pivot. Ein Offset folgt dem Mittelpunkt
beim Umplatzieren; er ist keine absolute Weltkoordinate. Alte Level ohne das
Feld bleiben lesbar. Das neue Feld ist nicht mit älteren Readern kompatibel.

**Abnahme:** Tests für feste Stütze in beiden Solvern, Pendel-Radius über
120 Ticks, Fixierung, A/B-Reihenfolge, fehlerhafte Verbindungen, Undo/Redo,
Speichern/Laden und den fehlenden Bullet-Backend. Echter GUI-Smoke zieht eine
Halterung, klickt die Pivot-Vorgaben, tippt XYZ über native Eingabeereignisse und
prüft die gespeicherte Verbindung. Der Player lädt dasselbe Level.

![Editor mit versetztem Gelenk](../images/editor-anchor-offset.png)

![Pendel an Halterung im echten Spielmodus](../images/editor-anchor-play.png)

Nicht enthalten: Gelenkpunkt direkt mit Maus-Gizmo verschieben, beliebige
Deko-/Dungeon-Geometrie als Anker, mehrere Körper einer Platzierung, Motoren,
Federn, Schieber, Kugelgelenke oder Bruchgrenzen.

## P3.4 – Scharniermotoren

`HingeMotor` ist Teil der optionalen Scharnierbeschreibung im öffentlichen
Physik-SDK: Ziel-Winkelgeschwindigkeit in rad/s (±2π), positives maximal
zulässiges Drehmoment in Nm (0,01–100.000). Fehlend bedeutet passiv, eine
Zielgeschwindigkeit von null wirkt als drehmomentbegrenzte Bremse.
`World::setHingeMotor` und `DynamicBodies::setHingeMotor` ändern einen
bestehenden nativen Constraint, ohne Handles neu zu erzeugen. Ungültige
Werte, feste Gelenke und veraltete Handles werden abgewiesen.

Der Bullet-Adapter verwendet `btHingeConstraint::enableAngularMotor`. Bullet
erwartet als Obergrenze einen Winkelimpuls, deshalb wird bei **jedem**
Physikschritt mit dessen tatsächlicher Dauer multipliziert:
`maxMotorImpulse = maxTorque * seconds`. Somit hängt die gewünschte
Drehmomentgrenze nicht von der Simulationsfrequenz ab. Der Solver respektiert
die Winkelgrenzen, die Trägheit, die Kollisionen und die Masse der verbundenen
Körper. Angetriebene dynamische Endpunkte werden wach gehalten; das
Ausschalten beendet den Antrieb unmittelbar. Positive Geschwindigkeit ist
die Bewegung von B relativ zu A um die Scharnierachse. Der gemessene
Winkelgeschwindigkeitsvektor-Unterschied wird auf die Weltachse projiziert;
er ist nicht einfach die Soll-Geschwindigkeit.

`LevelJoint.motor` verwendet Grad/s und Nm. `PlayObjects` wandelt die
Einheiten einmal beim Erstellen oder Live-Ändern um. Die Session trennt
`joint_set_motor` (Dokument, Undo/Redo, Batch, Save) von
`game_joint_motor` (nur isolierte Laufzeit). Ohne Bullet wird ein Level mit
Gelenken weiterhin ausdrücklich abgelehnt. Alte Level ohne Motor bleiben
unverändert lesbar. Keine automatische Positionierung, keine linearen
Antriebe, Servo-Zielwinkel oder Trigger-Motor-Verknüpfungen in dieser Stufe.

**Abnahme:** native Tests für beide Endpunkt-Reihenfolgen, Winkelgrenzen,
Vorwärts-/Rückwärtslauf, Bremse, ungültige und entfernte Handles und
vergleichbare Beschleunigung bei 60/120 Hz. Session-Tests prüfen Persistenz,
Undo/Redo, Batch-Rollback, laufenden Motorwechsel und unveränderte
Level-Dateien. Der echte Editor-Smoke klickt die Motorvorgaben, zeigt
den Dreharm im Spiel und startet dasselbe gespeicherte Level im Player.

![Motor im Editor](../images/editor-motor-edit.png)

![Angetriebener Dreharm in der Runtime](../images/editor-motor-play.png)

## P3.5 – Schieber und lineare Kraftantriebe

`JointType::Slider` ist ein natives prismatic joint. Im öffentlichen SDK
beschreibt die lokale +Z-Achse des Weltrahmens die Bewegungsrichtung.
Der Bullet-Adapter transformiert diesen Rahmen mit einer Rotation um Y
um −90 Grad in den nativen +X-Rahmen des `btSliderConstraint`.
Mit Reference A ist positive Bewegung die Verschiebung von B relativ zu A.
Alle drei relativen Rotationsfreiheitsgrade und beide Querachsen werden
gesperrt. `SliderLimits` beschreiben den optionalen Fahrweg als
`lowerMeters` und `upperMeters`, die Null enthalten (±1000 m, mindestens
0,01 m Gesamtweg); ohne Grenzen konfiguriert der Adapter freien linearen Weg.

`SliderMotor` beschreibt die Sollgeschwindigkeit (±20 m/s) und
maximale Kraft (0,01–100.000 N). Anders als bei der Bullet-Hinge-Schnittstelle
erwartet `setMaxLinMotorForce` unmittelbar die Kraft; der native Solver
wandelt sie selbst mit der Schrittfrequenz in einen Linearimpuls um. Eine zusätzliche Multiplikation mit dt wäre falsch.
`setSliderMotor` ändert oder deaktiviert den Drive am bestehenden Constraint.
Die Endpunkte werden bei einem aktiven Motor aufgeweckt, passive Gelenke
können schlafen. Grenzen bleiben bei jedem Motorwechsel erhalten.
Ein Null-Sollwert ist eine Bremse, keine Positionsregelung.

`JointState.displacementMeters` ist die Projektion der aktuellen
Differenz der beiden Welt-Gelenkrahmen auf die Achse von A; der Messwert
stammt nicht aus einem veralteten Solver-Cache. `metersPerSecond` misst
die auf die Achse projizierte Differenz der Punktgeschwindigkeiten an diesen
Rahmen, einschließlich Rotationsanteilen. Dadurch werden alte Hinge-Werte
nicht als Meter missinterpretiert. Beim Entfernen eines Endpunkt-Handles
endet wie bisher auch die native Verbindung.

`LevelJoint.travelMeters` und `LevelJoint.sliderMotor` sind optionale
Dokumentfelder. `joint_set_slider_motor` ist undo-fähig, während
`game_joint_slider_motor` nur die Play-Sitzung verändert. `game_state`
liefert gemessenen Weg und Geschwindigkeit sowie die aktive
Motorkonfiguration. Die einfachen GUI-Vorgaben begrenzen den Fahrweg;
KI/MCP kann asymmetrische Wege (beispielsweise [0,2] m) angeben.
Der Player nutzt denselben `PlayObjects`-Pfad; ohne Bullet werden Level
mit Verbindungen weiterhin ausdrücklich abgelehnt.

**Abnahme:** beide Endpunkt-Reihenfolgen, X/Z-Achsen und vertikaler
Aufzug unter Gravitation, Translationsanschläge, Sperrung der Drehung,
positive/negative Geschwindigkeit, Bremsen und passiv, Kraftgrenze bei 60/120 Hz,
ungültige/abgelaufene Handles, Dokument-Roundtrip und Batch-Rollback,
Spielpause und Neustart. GUI-Smoke klickt Verbindungsart und Motor,
prüft Bildschirm-Aufnahmen der Plattform vor/nach Ticks und Live-Motorwechsel.
Die Aufnahmen sind echte GL-Framebuffer, keine Mockups.

![Aufzug mit begrenztem Fahrweg im Editor](../images/editor-slider-edit.png)

![Plattform im Spielbetrieb](../images/editor-slider-play.png)

Noch offen: Positionsservos, automatische Zielwahl (Etagen, Trigger),
spezielle Mitfahr-/Plattformlogik für die Spielerfigur, Kugelgelenke,
Federn und Bruchgrenzen. Dieses Paket stellt einen physischen
Schiebeantrieb bereit, keinen vollständigen Fahrstuhl-Gameplay-Controller.

## P3.6 – Positionsziele und Auslöser

Ein optionaler `LevelServo` ersetzt den konstanten Winkel-/Linearmotor
durch einen positionsabhängigen Geschwindigkeitsregler. Der Regler liegt
bewusst in der GL-freien gemeinsamen Runtime `PlayObjects`, nicht in einem
speziellen Türen-/Aufzugssystem: Er arbeitet gleichermaßen mit beliebigen
authored Hinge-/Slider-Gelenken, statischen oder dynamischen Endpunkten.
Pro Tick liest er den gemessenen Winkel bzw. Weg aus `JointState` und setzt
die Sollgeschwindigkeit auf `clamp(6 * Zielfehler, -maxSpeed, +maxSpeed)`.
Die konstante Verstärkung hat die Einheit 1/s. Bei freien Scharnieren
wird der kürzeste Winkelweg gewählt; bei begrenzten Scharnieren/Schiebern
ist der Fehler eine vorzeichenbehaftete Koordinatendifferenz. Bullet erhält
den vorhandenen Drehmoment-/Kraftgrenzwert und löst Kollisionen und Anschläge.
Kein Teleport, keine Garantie das Ziel bei übergroßer Last zu erreichen.

Jedes Gelenk kann eine unabhängig konfigurierbare Liste von bis zu 32
`ServoAction`-Regeln besitzen (Placement-ID, enter/exit, Ziel).
Native Triggerereignisse werden nach dem Physikschritt in stabiler
Zonenreihenfolge verarbeitet; bei mehreren passenden Ereignissen gewinnt
das letzte. Das neue Ziel beeinflusst erst den nächsten Tick. Die
Once- und Who-Filter der Zone bleiben maßgeblich; kein dauerhaftes
Stay-Polling. Beim Löschen eines Auslösers werden seine Regeln
transaktional entfernt; Undo restauriert sie. Die Runtime besitzt eine
eigene Kopie von Ziel und Regeln. `joint_set_servo` ist authored und
undo-fähig, `game_joint_servo` ändert nur Play/Pause. Der direkte Motorbefehl
wechselt bewusst auf Geschwindigkeitsmodus und entfernt den Servo in
der entsprechenden Ebene. Entfernte native Handles bleiben inaktiv.

**Abnahme:** Zielanfahrt und Halten von Hinge/Slider, Enter-/Exit-Wechsel,
gültige und ungültige Targets, Auslöser-Zuordnung, Save/Reload, Undo,
Live-Überschreiben und Neustart; reale GUI-Eingaben und MCP-Aufrufe.
Siehe [Tutorial 11](../tutorials/11-mechaniken-und-ziele.md).
Die physikalische Mitfahrlogik wird in P3.7 ergänzt.

![Frei einstellbarer Ziel-Inspector](../images/editor-servo-edit.png)

![Zielanfahrt im realen Play-Modus](../images/editor-servo-play.png)

## P3.7 – Mitfahren auf dynamischen Körpern

Die Figur bleibt eine aufrechte, kinematisch gesteuerte Kapsel. Die gemeinsame
Runtime verwendet jetzt `PlayObjects::tickPlayer` im Editor **und** im
eigenständigen Player. Der Tick besteht aus:

1. Eingabe, Schwerkraft, Sprung und die bisherigen Kapsel-Sweeps ausführen.
2. Wenn die Figur am Boden steht, mit einem kurzen Kapsel-Sweep die echte
   begehbare Auflage und ihren stabilen Handle ermitteln. Nur ein lebender
   dynamischer Spielkörper ist ein Mitfahr-Kandidat. Die ursprüngliche Pose
   dieses Körpers wird vor dem Solver-Tick gelesen.
3. Bullet löst alle Körper und Verbindungen. Nur die gegenseitige Kollision
   zwischen dem kinematischen Spieler-Proxy und seiner eigenen Auflage
   wird während dieses Ticks ausgesetzt: Ein Aufzug kann die Figur von unten
   tragen, statt an der alten Proxy-Position zu blockieren. Alle anderen
   Körper-Kollisionen bleiben aktiv. Es entsteht keine persistente Verbindung.
4. Transformiere den Mittelpunkt der unteren Kapselhalbkugel aus der alten
   Auflage-Pose in die tatsächlich gelöste neue Weltpose. Das erfasst
   Translation und Rotation, unabhängig davon ob die Bewegung durch
   Kräfte, Stöße, Motor, Servo, Schwerkraft oder eine Verbindung entsteht.
   Die Figur selbst bleibt aufrecht. Ein Capsule-Sweep gegen alle anderen
   Collider und die Prüfung aktiver Chunks begrenzen die Bewegung.
5. Prüfe erneut Auflage und strikte Überlappungen; aktualisiere den
   nativen Spieler-Proxy, danach Trigger-Ereignisse und Spielzustand.
   Sensoren sehen damit dieselbe Endposition wie Darstellung und Kamera.

Springen, Herunterlaufen, entfernte Auflagen oder zu steile Flächen lösen
die Mitfahrt ohne festes Parenting. Bei einer Wand wird der Weg gekürzt,
nicht durch die Wand teleportiert. Ist der Raum zwischen der Auflage und
einem Hindernis physikalisch zu klein, wird der Tick als blockiert gemeldet
und der Editor beendet den Testlauf sicher. Noch keine Gameplay-Regel
für Quetschschaden oder dynamische Last des kinematischen Charakters;
beim Absprung gilt weiterhin die eigenständige Charakterbewegung ohne
vererbten Horizontalimpuls. Es handelt sich nicht um vollständige
Rotations-CCD oder einen Solver für beliebig extreme Bewegung binnen
eines Ticks. Ohne Bullet bleibt der bisherige Leichtbau-Controller
verfügbar, ohne native Mitfahrt.

Es sind **keine neuen Level-Felder, Plattform-Klassen, Fahrstrecken oder
Pflicht-Aktivatoren** notwendig. Ein Körper, der tatsächlich begehbar ist,
kann tragen. Designer können Bewegung und Auslöser unabhängig kombinieren.
`game_state.supportPlacement` und `game_step` zeigen nach einem Tick die
Placement-ID der dynamischen Auflage oder null. Beide SDK-Einstiegspunkte
`movePlayer` und `step` bleiben für bestehende Nutzer verfügbar; für
Mitfahrt und Sensor-Konsistenz in eigenen Runtime-Schleifen
`tickPlayer` verwenden.

**Abnahme:** lineare und rotierende native Körper, Wand, Decke, Absprung,
Verlassen und Entfernen der Auflage; Servo-Aufzug in der gemeinsamen Runtime,
Sensorereignis, Rückfahrt, GUI/MCP/Player und unveränderte Leveldatei.
Siehe [Tutorial 12 – Bewegliche Plattformen](../tutorials/12-bewegliche-plattformen.md).

![Figur auf der unteren Plattform](../images/editor-platform-board.png)

![Figur nach der physikalischen Mitfahrt](../images/editor-platform-ride.png)

## P3.8 – Freie Kugelgelenke

`JointType::Ball` verwendet nativ `btPoint2PointConstraint`. Zwei
Körper teilen einen Verbindungspunkt, ohne eine Drehachse festzulegen.
Alle drei relativen Translationen am Punkt sind beschränkt; alle drei
relativen Rotationen bleiben frei. Die Körper können statisch/dynamisch
oder dynamisch/dynamisch verbunden sein, und mehrere unabhängige
Verbindungen dürfen ein Netz bilden. Das bisherige Verbot der Kollision
unmittelbar verbundener Körper und die Lebensdauer der Handles gelten
auch hier. Entfernen eines Endpunktes entfernt seine Constraints.

Der authored Weltpunkt wird aus den Körpermittelpunkten plus freiem
XYZ-Offset in Metern berechnet. Beim Aufbau konvertiert Bullet den Punkt
in die jeweiligen lokalen Körperkoordinaten, inklusive ihrer anfänglichen
Rotation. Während der Simulation folgt jeder lokale Punkt der Pose seines
Körpers. `JointState::ballPivots` enthält beide tatsächlich berechneten
Weltpunkte. MCP meldet `pivotA`, `pivotB` und `pivotErrorMeters` (Abstand
der beiden Werte); ein kleiner numerischer Solverfehler ist möglich.
Es gibt keinen eindeutigen skalaren Winkel oder Schieberweg.

In Level/Editor/MCP: `kind: "ball"`, optional `pivotOffset`.
Die bestehende Achse z ist lediglich der kanonische Formatwert, keine
physikalische Beschränkung; andere Achsen, Scharnier-/Schiebergrenzen,
Motoren und Servos werden für Kugelgelenke abgelehnt. Kegel-/Twistgrenzen
sind noch nicht implementiert. Die GUI blendet keine neue Pflichtstruktur
oder vorgeschriebene Mechanik ein; rosa markiert die freien Gelenke.
Native Simulation benötigt Bullet; ohne Bullet bleiben authored Daten
bearbeitbar, Play meldet die fehlende Unterstützung.

**Abnahme:** freie Rotation um alle drei Achsen, native Punktbindung,
versetzte Pivots mit gedrehten Ausgangsposen, Mehrkörperkette,
Kollisionsfilter, Entfernen und Handle-Lebensdauer, JSON-Validierung,
Undo/Redo, SDK, Editor/MCP/Player und unveränderte Leveldatei.
Siehe [Tutorial 13 – Freie Kugelgelenke](../tutorials/13-kugelgelenke.md).

![Frei platzierbarer Kugelgelenkpunkt im Editor](../images/editor-ball-joint-edit.png)

![Kugelgelenk während der nativen Simulation](../images/editor-ball-joint-play.png)

## P3.9 – Federn und Dämpfer

Eine passive, axial geführte Feder ist eine eigene Verbindung
(`JointType::Spring` / `kind: "spring"`). Bullet löst sie als
`btGeneric6DofSpring2Constraint` entlang der lokalen +Z-Achse des
gemeinsamen Gelenkrahmens (SDK: beliebige räumliche Orientierung,
Level: X/Y/Z). Die anderen beiden Translationen und alle relativen
Drehungen sind gesperrt. Anders als ein Motor gibt eine Feder kein
Zieltempo und keine konstante Kraft vor. In der idealisierten
eindimensionalen Gleichung wirkt auf B relativ zu A:

`F = -k * (x - x0) - c * v`

- `stiffnessNewtonsPerMeter` (k, N/m): 0 bis 100.000
- `dampingNewtonSecondsPerMeter` (c, N·s/m): 0 bis 100.000
- `equilibriumMeters` (x0, m): −1000 bis +1000 relativ zur
  Ausgangsposition; positives Vorzeichen entlang der Rahmenachse.
  Bei k=0 hat die Ruhelage keine Kraftwirkung. Beide Koeffizienten
  dürfen einzeln null sein, nicht gleichzeitig.
- Optional `travelMeters` wie beim Schieber: untere und obere Grenze
  mit Null und Ruhelage im Intervall, mindestens 0,01 m breit.

Alle Werte müssen endlich sein. Der Solver begrenzt intern die
effektive Steifigkeit und Dämpfung abhängig von Zeitschritt und
Körpermassen; numerisch zu steife Federn werden dadurch weicher, Werte
im Level werden **nicht** verändert. Die Gleichung ist ein
Entwurfsmodell, keine Garantie exakter Kräfte bei beliebigen Massen,
Kollisionen oder großen Zeitschritten. Für hohe Steifigkeit kleinere
feste Physikticks und geeignete Massen wählen. `JointState.spring`
liefert die angeforderten Werte; `displacementMeters` und
`metersPerSecond` messen reale relative Gelenkrahmen. MCP meldet
`spring`, `displacementMeters`, `linearSpeedMetersPerSecond`
für aktive Verbindungen. Keine Live-Regelung, keine Winkel- oder
Rotationsfeder. Keine Kombination mit Motor/Servo auf derselben
Verbindung, jedoch freie Kombination verschiedener Verbindungen und
Körper in Netzen (wie bisher eine authored Verbindung je Körperpaar). Native Simulation benötigt Bullet.

GUI: **Spiel → Verbindungen → Feder / Dämpfer**, Eingabefelder für
k, c und Ruhelage, **Feder ändern** für die gewählte Verbindung. Der
MCP-/Konsolenbefehl `joint_set_spring` bearbeitet authored Werte
undo-fähig, auch in einer Batch-Transaktion. Eine bewusste Änderung des
Dokuments während Play via MCP ändert den laufenden Snapshot nicht;
erst erneuter Spielstart übernimmt sie. Freie Weggrenzen und Werte
über `joint_create`, kein implizites Speichern. Es gilt weiterhin
die Kollisions- und Handle-Lebensdauer anderer Gelenke.

**Abnahme:** Ruhelagenverschiebung, reine Dämpfung, unabhängige
Verbindungen, lokale Achse, Sperrung der übrigen Freiheitsgrade,
hohe Koeffizienten bei leichter Masse mit Stops, strikte
JSON-Validierung, Undo/Redo, SDK, GUI/MCP/Player und unveränderte
Leveldatei. Siehe [Tutorial 14](../tutorials/14-federn-und-daempfer.md).

![Federwerte im echten Verbindungs-Inspector](../images/editor-spring-edit.png)

![Native Feder mit abgesenktem Gewicht](../images/editor-spring-play.png)

## P3.10 – Brechbare Verbindungen

Jede vorhandene Verbindungsart (fest, Scharnier, Schieber,
Kugelgelenk und axiale Feder) kann unabhängig eine
`JointBreakLimits`-Konfiguration bekommen. Mindestens eine der
beiden endlichen Schwellen ist notwendig:

- `forceNewtons`: Betrag der resultierenden Solver-Reaktionskraft
  in N (größerer Betrag an Körper A/B).
- `torqueNewtonMeters`: Betrag des resultierenden Solver-
  Reaktionsmoments um den jeweiligen **Körpermassenschwerpunkt**
  in N·m (größerer Betrag an A/B). Ein versetzter Pivot kann
  aufgrund des Hebelarms ein Moment erzeugen, auch ohne
  winkelbegrenzendes Gelenk.

Jeweils 0,01 bis 100.000.000; fehlende Schwelle bedeutet nicht
überwacht, nicht Null. Fehlt das komplette Objekt, ist die
Verbindung wie bisher unzerbrechlich. Sind beide angegeben, reicht
eine erreichte/überschrittene Schwelle. Messdaten stammen aus
`btJointFeedback` des nativen Solvers: über alle gelösten
Constraint-Zeilen summierte Vektorimpulse geteilt durch den
tatsächlichen festen Zeitschritt. Kraft und Moment werden getrennt
behandelt, keine dimensionswidrige Umrechnung von N in N·m.
Die Last ist keine externe Kraftmessung, keine Spannung im
Material und kein Moment um den beliebigen Welt-Pivot. Die
Kräfte aus Kontakt, Gravitation, Antrieben und Federn wirken über
die tatsächlichen Constraint-Reaktionen. Bei schlafenden, in
diesem Tick nicht gelösten Gelenken wird keine alte Last wiederverwendet.

Der Solver beendet zunächst den Tick mit dem Constraint, danach
werden überlastete Constraints in stabiler Handle-Reihenfolge
entfernt. Beide Körper bleiben bestehen; die bisherige gegenseitige
Kollisionsunterdrückung dieser Verbindung entfällt für den nächsten
Solver-Tick. Der Handle verfällt, Motor/Servo kann das Gelenk nicht
erneut antreiben. Manuelles Löschen/Entfernen eines Körpers ist kein
Bruchereignis. Keine Teilbeschädigung, Materialermüdung oder
Subtick-Bruchzeit; bei sehr schnellen Stößen ist die gemessene
Tick-Mittellast zeitschrittabhängig. Der Tick wird nicht auf die
Schwelle begrenzt. Für kleine Bruchzeiten feinere feste Ticks
und realistische Massen wählen.

**Schnittstellen:**

- SDK: `JointDescription.breakLimits`, `JointState.load` für
  überwachte Gelenke, `World::jointBreakEvents()` für genau den
  letzten erfolgreich gelösten Tick. Jedes Ereignis enthält
  abgelaufenen Joint-Handle, beide damaligen Body-Handles, Last
  und getrennte Grenzflags. Alte Events vor neuem Tick kopieren.
- Gemeinsame Runtime: `PlayObjects::jointBreakEvents()` hält eine
  Folge der einmaligen Ereignisse mit Tick und stabilen Level-IDs
  während dieser Spielsitzung (höchstens eine je Verbindung).
  Editor zeigt Meldung und Zustand an; Player meldet den Bruch.
- Level: optional `breakLimits`; `joint_set_break` ändert
  nur authored Einstellungen undo-fähig, auch per Batch/MCP.
  `game_state` / `game_step`: `active`, `broken`, `load` am
  Gelenk und `jointBreakEvents` seit Spielstart. Dadurch gehen
  Ereignisse bei mehreren Ticks pro Aufruf nicht verloren.
  `load` ist null bei unüberwachten Gelenken; beim Bruch bleibt
  die letzte Bruchlast im Runtimezustand. Beim nächsten Spielstart
  gelten wieder die authored Verbindungen und Grenzen. Keine
  automatische Änderung oder Speicherung der Leveldatei.

**Abnahme:** Kraftgrenze für alle fünf Gelenktypen bei 60/120 Hz,
separate Drehmomentgrenze, unabhängige starke/schwache Verbindungen,
Kollision nach Bruch, sichere Handle-Lebensdauer, abgelaufene
Servos, Replay und unveränderte Leveldatei, validierte JSON-Werte,
Undo/Redo, SDK, GUI/MCP/Player. Native Simulation benötigt Bullet.
[Tutorial 15](../tutorials/15-brechbare-verbindungen.md).

![Bruchgrenzen einer frei gewählten Verbindung im Editor](../images/editor-break-edit.png)

![Verbindung tatsächlich gebrochen, Gewicht fällt und Meldung erscheint](../images/editor-break-play.png)

## Reihenfolge und Abnahme

| Stufe | Lieferumfang | Nachweis |
| --- | --- | --- |
| P0 – Schnittstelle und Build (teilweise geliefert) | Welt, Handles, Lebensdauer, Backend-Auswahl, gepinnter Bullet-Build aus dem Maintainer-Fork und Lizenzprüfung implementiert; Legacy-Adapter und weitere Fähigkeiten offen | Lokale Unit-Tests und SDK-Consumer; Fork-Abruf unter Windows, Linux x64/ARM64 und macOS erfolgreich |
| P1 – Starrkörper (teilweise geliefert) | Statisch, dynamisch, kinematisch; Box, Kugel, Kapsel, Zylinder, konvexe Hülle, zusammengesetzte Formen; Masse, Schwerpunkt, Trägheit, Gravitation, Reibung, Restitution; lineare und Winkelgeschwindigkeit, Dämpfung, Kräfte, Impulse und Drehmomente | Fallen, Rollen, Kippen, Stapeln, Impulse, Kollision mit gedrehten Körpern; stabile Handles nach Entfernen |
| P2 – Welt und Abfragen (teilweise geliefert) | Statische Dreiecksnetze, Terrain und CollisionWorld-Brücke einschließlich Türen und residenten Chunks vorhanden; Layer/Masken und Raycast; Dynamische Runtime-Objekte und Kontakt-Normalen integriert; native Character-Sweeps und exakte diskrete Sensoren und translatorische Starrkörper-CCD vorhanden; Sensor-/Rotations-CCD offen | Terrain/Fallback, Mesh-Raycasts, Türen, entladene/neugeladene Chunks und Körper auf Dreiecksflächen getestet; Runtime-Rollbewegung, Plattform entfernen, Character-Parcours, exakte diskrete Trigger und Play/Stop lokal geprüft; CCD gegen dünne Wände/Mesh/Terrain lokal geprüft; Sensor-/Rotations-CCD, weitere Kontakt-Ereignisse und Plattform-CI offen |
| P3 – Gelenke (P3.10 geliefert) | Fest und Scharnier mit optionalen Grenzen, statischen Box-Halterungen und versetztem Pivot sowie drehmomentbegrenzten Scharniermotoren und kraftbegrenzten Schiebern in SDK, Level, Runtime, Editor und MCP; Positionsservos, freie Trigger-Zuordnungen und physikalische Mitfahrt in der Runtime; freie Kugelgelenke, axiale Feder/Dämpfer und brechbare Verbindungen mit N/N·m-Schwellen und Runtime-Events | Pendel, Tür, Kette, Aufzug und Scharniermotor; Mitfahrt, Absprung, Kollision und Sensor-Endpose; freie räumliche Drehung und Punktbindung; Feder-Ruhelage und Dämpfung; Kraft-/Momentbruch und Ereignisse; Constraint-Lebensdauer/Entfernen eines Körpers |
| P4 – Editor, SDK und KI (P4.1–P4.3 geliefert) | Zentraler Physik-Reiter plus Kollisionsform-Vorschau, Instanzwerte für Masse, Rückprall, Reibung, CCD, Geometrie, gemeinsame Inspector-/MCP-Commands, Undo/Redo; Materialvorlagen und feste Kontaktflächen; Collider-/Kontakt-/Ray-Debug und erweiterte Gizmos folgen | `project_level`, `editor_session`, SDK, echter Editor-Smoke, Speichern/Öffnen/Play/Stop, unveränderte Quelldateien, Screenshots bei großen/kleinen Fenstern |
| P5 – Erweiterungen | Ragdolls auf Skeletten und erweiterte Plattformmechaniken, einfache Fahrzeug-Constraints; später Soft Bodies/Stoff nur bei tatsächlichem Bedarf | Ragdoll fällt plausibel; Performance separat belegt; optionale Features belasten kleine Projekte nicht |

P0–P4 bilden das nächste abgegrenzte Arbeitspaket. P5 kann nachgeliefert
werden, damit Asset-Browser und weitere Editor-Roadmap nicht durch optionale
Spezialfunktionen blockiert werden.

## P4.1 – Zentraler Physik-Inspector

Die bisherige Erstellung im Reiter **Spiel** bleibt erhalten. Der neue Reiter
**Physik** bearbeitet existierende, dynamische Körper über ihre Placement- und
Prefab-Entity-ID. Bei mehreren Bodies in derselben Instanz sind diese einzeln
wählbar. `LevelBodyProperties` kapselt validierte Werte in SI-Einheiten bzw.
dimensionslosen Koeffizienten; derselbe Parser wird für gespeicherte Level und
Editor-Kommandos benutzt. `instantiateLevel` überträgt Instanzwerte auf die
aufgelöste `GameBody`-Komponente vor `collectGameObjects` und `PlayObjects::build`.
Damit gelten sie in der GL-freien Vorschau, im Bullet- oder Lightweight-Spiel
und im Player, ohne globale Änderungen an wiederverwendeten Prefabs.

Die Instanzwerte haben Vorrang vor Varianten, Änderungen und Rücksetzen sind
normale `DocumentEdit`-Transaktionen. Ungültige Entity-IDs oder feste Körper
scheitern atomar. Die GUI nimmt Komma oder Punkt als Dezimalzeichen an,
Tooltips erklären Einheiten und frei wählbare Grenzen. Unbearbeitete
Textfelder bewahren die ursprünglichen Werte. Kein automatischer Umbau der
Collider oder Umwandlung von statisch zu dynamisch. Form-Vorschau/-Bearbeitung,
Materialvorlagen, Gelenk-Gizmos und Debug-Daten werden separat geliefert.

![Physik-Inspector bei schmalem Editorfenster](../images/editor-physics-inspector-small.png)

![Schreibgeschützter Inspector während des Spiels](../images/editor-physics-inspector-play.png)

[Tutorial 16](../tutorials/16-physik-inspector.md) und die
[Level-Referenz](levels.md#körper-eigenschaften-je-instanz-optionales-feld-seit-p41)
erklären Bedienung und Datenaustausch. Die Screenshots entstehen im realen
EGL-Framebuffer des Editors: `tools/editor/smoke.py` bearbeitet eine Kopie,
prüft die andere Kopie desselben Prefabs, speichert explizit und testet Player/MCP.

## P4.2 – Kollisionsformen und 3D-Vorschau

`LevelCollider` ist unabhängig von `LevelBodyProperties`; der strikte
JSON-Parser wird für die Level-Map und `body_set_collider` verwendet.
`instantiateLevel` löst die Form pro Entity nach dem Prefab/der Variante auf.
`PlayObjects::bodySettings`, `bodyCenter` und `bodyMesh` konvertieren
dieselben effektiven Daten für Runtime, Player, Edit-Vorschau und Picking
(Picking bei Kapseln/Zylindern konservativ per AABB). Die gelbe Drahtform
benutzt ein gemeinsames Bar-Mesh, keine neue GPU-Allokation beim Tippen.
Gültige Entwürfe werden nur angezeigt, bis der normale undo-fähige Command
bestätigt wird. Ungültige Zwischeneingaben zeigen den ursprünglichen Körper.

Bullet nutzt native `btBoxShape`, `btSphereShape`, `btCapsuleShape` und
`btCylinderShape` über `RigidBodyDescription`. Kapsel-Höhe bezeichnet
die gesamte Höhe; an Bullet wird der gerade Mittelteil
(Gesamthöhe minus Durchmesser) übergeben. Die Runtime skaliert volle
Abmessungen wie bisher mit den Node-Spaltenlängen. Kugelradien nutzen das
Maximum aller drei Skalierungsachsen, Kapsel/Zylinder das Maximum aus X/Z.
Eine skalierte Kapsel bleibt mindestens so hoch wie ihr Durchmesser.
Runtime-Grenze: effektive Maße 0,1–100 m; außerhalb lehnt Spielaufbau ab.
Versatz wird in den bestehenden weltparallelen Körperachsen vor Skalierung
interpretiert; Startrotation des Colliders bleibt wie bisher aufrecht,
Bullet darf danach physikalisch drehen. Feste Körper bleiben Kisten, ihre
Formgröße und Offset werden genau wie die vorhandenen statischen Boxen
gespiegelt. Kein automatischer Wechsel des Bewegungsmodus.

Der Lightweight-Solver verwendet für Kapsel und Zylinder die konservative
AABB-Hülle; er simuliert keine Rotation. Er bleibt kompatibel, bietet aber
keine exakten runden Kontakte wie Bullet. Die erzeugten Spielkörper sind
weiterhin zugleich sichtbare primitive Platzhalter und Collider; unabhängige
importierte Mesh-Optik, Compound-Collider, initiale Rotations-Offsets und
allgemeine Collider-/Kontakt-Debugging-Ansicht sind nicht Teil dieser Stufe.
Es gibt keine vorgeschriebene Platzierungsreihenfolge, Level-Route oder
Genre-Beschränkung.

![Kapselentwurf im 3D-Editor](../images/editor-collider-preview.png)

![Schmaleres Fenster mit angewendeter Kollisionsform](../images/editor-collider-small.png)

![Echte Kapsel und Zylinder im laufenden Spiel](../images/editor-collider-play.png)

Regressionstests prüfen JSON-Validierung, unabhängige Instanzen, Multi-Entity/
Varianten, Undo/Redo/Batch, Offset und effektive Runtime-Abmessungen,
tatsächlich runde Bullet-Kollisionen (Raycast außerhalb der Kreisfläche)
und Fall-/Bodenkontakt mit und ohne Bullet. Der SDK-Consumer verwendet den
neuen Parser; Editor/MCP/Player-Smokes überprüfen konkrete Formdaten und
echte Framebuffer-PNGs. [Tutorial 17](../tutorials/17-kollisionsformen.md).

## Daten und Editor-Bedienung

Alte Projektdateien bleiben lesbar. Fehlende neue Eigenschaften erhalten
dokumentierte Defaults (nativer Kollisionsschutz `ccd`: true); migrationsbedürftige Änderungen werden versioniert,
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
Debug-Layer liegen in der Expertenansicht. Der einfache Kollisionsschutz ist für neue Bälle und Kisten direkt verfügbar und standardmäßig an. Die Presets erzeugen dieselben
validierten Projektdaten und Commands wie die Expertenansicht und MCP. Jede
Änderung ist rückgängig machbar. Die Transformationsgriffe drehen auch
die Kollisionsform (Bullet), nicht nur das sichtbare Mesh.

## Qualität und Plattformen

- GL-freie Unit-Tests für jeden Backend-Vertrag, zusätzlich Bullet-spezifische
  Integrations- und Regressionstests. Keine Annahme identischer Ergebnisse
  zwischen Backends oder Architekturen; Wiederholbarkeit auf derselben
  Plattform bei festem Build und Input prüfen.
- 60-Hz-Fixed-Step, Ziel aus PHY-9: 500 aktive Körper stabil. CPU-Zeit pro Tick,
  Speicher, Anzahl aktiver/schlafender Körper und Kontakte messen; keine
  zugesicherte Leistung ohne Messung auf Zielhardware.
- Linux x64/ARM64, Windows, macOS und Raspberry Pi 5; Pi 4 nur optional (sehr niedrige Priorität) als
  Hardware-Abnahme. Kein GPU- oder Desktop-Zwang für Physics/SDK.
- Ein separater kleiner Physik-Spielplatz demonstriert Fallen, Rollen,
  Gelenke, Auslöser und Debug-Ansicht. Jede sichtbare Editor-Lieferung erhält
  echte Screenshots; diese Planungsstufe verändert noch keine Oberfläche.

## Grenzen

Noch offen: restlicher API-Ausbau, weitere Gelenktypen und fortgeschrittene Runtime-Anbindung, vollständige Editor-Anbindung und Leistungs-/Determinismusmessungen auf Zielhardware.
Die vorhandene Runtime-Physik bleibt bis zum bestandenen Kompatibilitäts- und
Plattformtest aktiv.

## P4.3 – Kontaktmaterialien

`LevelContactMaterial` enthält genau zwei endliche dimensionslose Koeffizienten
(0–1) und wird gemeinsam von Level-Parser und Editor-Kommandos validiert.
Die Level-Map `materialPresets` speichert optionale benannte Startwerte
(64 benutzerdefinierte Vorlagen); `bodyMaterials` speichert vollständige
Kontaktwert-Kopien je stabiler Entity-ID. Die vier eingebauten IDs sind
reserviert. Kein Verweis auf eine Vorlage ist zur Laufzeit notwendig.
Auflösung: Prefab/Variante → vollständige dynamische Körperwerte →
Kontaktmaterial; Geometrie bleibt unabhängig. Diese Schichtung arbeitet
auch mit generierten Replacement-Overrides. Setzen/Reset der vollständigen
Körperwerte ersetzt bzw. entfernt eine separate Kontaktüberschreibung.

Statische Körper erhalten ihre expliziten Koeffizienten über
`CollisionWorld::StaticBox::material` (Typ `SurfaceMaterial`).
`StaticWorldBridge` berücksichtigt die Werte bei Erzeugung und
Wiederverwendung nativer Boxen. Bullet kombiniert Körperkoeffizienten
multiplikativ. Dauerhaft feste Körper ohne Überschreibung behalten die
bisherige Standard-Reibung 0,5 und Rückprall 1 der Spiel-Runtime.
Im SDK kann ein anderer Bridge-Standard gelten. Ohne Bullet multipliziert
der vereinfachte Solver den Rückprall beim Kontakt mit einer expliziten
festen Fläche und die Bodendämpfung mit deren Reibung. Bei mehreren
Unterstützungsflächen zählt der größte Koeffizient im Tick; ungeänderte
Flächen behalten den bisherigen Faktor 1. Keine Änderung der bisherigen
vereinfachten dynamisch-dynamischen Reibung und kein neues Rutschmodell
des kinematischen Spieler-Controllers. Terrain/Chunk-Meshes bleiben unverändert.

Der Inspector wählt Vorlagen nur als Entwurf, verarbeitet explizit
Übernehmen/Reset und speichert eigene Vorlagen per DocumentEdit. Keine
Änderung an Geometrie, visuellen Materialien oder laufenden Spielzuständen.
Tests vergleichen die Gleitstrecke und Rückprallgeschwindigkeit zweier
identischer Körper auf unterschiedlichen Oberflächen mit und ohne Bullet,
sowie Validierung, Isolation, Persistenz, Undo und MCP/Player.
[Tutorial 18](../tutorials/18-kontaktmaterialien.md).

![Kontaktmaterial-Entwurf im realen Editor](../images/editor-material-draft.png)


## P4.4 – Gelenkgeometrie

Die grafische Bearbeitung verwendet dieselbe Startpunktberechnung wie
`PlayObjects::jointPivot`: Schwerpunkt-Mittelpunkt plus Weltachsenversatz.
XYZ-Translation bearbeitet ausschließlich diesen Offset. Scharnierbogen
und lineare Wege sind Orientierungshilfen für die hinterlegte Grenze,
keine Behauptung über die tatsächliche Bewegung bei Kollisionen.
Die Solver-Implementierung und fünf nativen Gelenkarten ändern sich nicht.
Freie gültige Zahlenwerte statt fester Presets; weiterhin drei
kartesische Achsen und symmetrische Scharniergrenzen. Die Session
validiert das vollständige Gelenk nach dem Teilupdate, einschließlich
aller bestehenden Servoziele, Feder-Ruhelagen, Antriebe und Bruchgrenzen.
Spiel-Snapshots werden nicht umgebaut. Kein neuer Lightweight-Fallback.
Abnahme: Geometry-Parser/Transaktion aller fünf Typen, Undo/Redo,
Rollback/Save/Reload, tatsächlicher Start mit Bullet und explizite
Ablehnung ohne Bullet; GUI-Gesten einschließlich Escape, Resize,
MCP und Standalone-Player. [Tutorial 19](../tutorials/19-gelenkgeometrie.md).

## P4.5 – Physik-Debug

Die editorseitige, GL-freie Schnittstelle `capturePhysicsDebug(Session)`
liefert Werte statt Solver-Zeigern. Im Entwurf werden Startformen dargestellt;
im Play-Modus stammen Mittelpunkt und Quaternion aus der isolierten Runtime.
Gezeichnet werden die expliziten festen/dynamischen Körper und die
Spielerhülle (keine Terrain- oder generierten Dreiecksmesh-Drahtmodelle).
Lightweight verwendet für Kapsel/Zylinder konservative AABB-Hüllen.

`DynamicBodies` merkt sich bis zu 256 Kontakte des zuletzt ausgeführten
nativen Solver-Ticks; die volle Anzahl bleibt sichtbar. Jeder Eintrag enthält
den tatsächlichen Weltpunkt auf B, die Normale von B nach A und den vom
Solver gemeldeten Normalimpuls in N·s. Der Quotient durch die Tickdauer ist
eine äquivalente mittlere Normalkraft in N, keine gesamte Kraftbilanz;
bei schlafenden Körpern können Solverwerte aus dem Kontaktcache stammen.
Die Gewichtskraft ist die nominale Masse mal g (9,81 m/s²). Lightweight
besitzt keine gemessenen Solverimpulse; vor dem ersten Tick oder im
Entwurf sind keine Kontaktmessungen verfügbar.

`tracePhysicsDebugRay` prüft ein frei definiertes endliches Segment in
Weltmetern (je Komponente ±1.000.000; verschiedene Endpunkte). Bitmaske:
1 Terrain, 2 fest, 4 dynamisch, 8 Charakter; 1–15 zulässig.
Bullet befragt die bereits synchronisierte native Kollisionswelt;
Lightweight die bestehende CPU-Kollisionswelt (Hüllen und Terrain-Sampling,
keine exakten runden Raycast-Formen). Nur der nächste Treffer wird geliefert:
Segmentanteil, Weltposition, Normale und Layer; bei nativ zuordenbarem
dynamischem Körper zusätzlich Placement/Entity. Ein Fehlschuss liefert
`hit: null`. Abfragen verändern weder Solver noch Zeit, Undo oder Level.
Die Stichprobe ist auf 512 Collider und 256 Kontaktpunkte begrenzt, mit
vollständigen Zählwerten und Trunkierungsindikatoren. GUI und MCP verwenden
dieselbe Schnittstelle. [Tutorial 20](../tutorials/20-physik-debug.md).

## P4.6 – KI-Steuerung und Bedienung (erste Lieferung)

Eine KI (oder ein Testskript) soll den Physik-Aufbau eines Levels prüfen und
im Spiel gezielt ausprobieren können, ohne das Level zu verändern.

- **`physics_check`** (MCP und Konsole, rein lesend, ohne Spielstart):
  meldet typische Aufbaufehler mit betroffenen Placements und einem
  Lösungshinweis.
  - `start_overlap`: zwei Körper beginnen ineinander (feste Halterungen
    untereinander und verbundene Paare zählen nicht). Konservativer
    Boxtest; gedrehte Formen werden umschlossen, sich berührende Flächen
    (bis 2 cm) gelten nicht als Überlappung.
  - `mass_ratio`: ein Gelenk zwischen zwei dynamischen Körpern mit mehr als
    100-fachem Massenunterschied (weicher, zitternder Solver).
  - `tunneling_risk`: dynamischer Körper unter 20 cm mit ausgeschaltetem
    Kollisionsschutz (CCD).
  Antwort `{"ok": bool, "issues": [...]}`, höchstens 64 Einträge. Die Logik
  liegt GL-frei in `PlayObjects::check` und ist damit auch für SDK und Player
  nutzbar.
- **`physics_fix`** `{"code","placement"}`: behebt einen Hinweis von
  `physics_check` mit einem Klick, als ganz normale rückgängig machbare
  Änderung. `placement` ist ein Placement, das der Hinweis nennt.
  - `tunneling_risk`: Kollisionsschutz (CCD) des Körpers einschalten.
  - `mass_ratio`: den schwereren Körper auf das 50-Fache des leichteren setzen.
  - `start_overlap`: den beweglichen Körper des Paars (bei zwei beweglichen den
    zweiten) entlang der Achse mit der kleinsten Überlappung herausschieben.
  Schlägt fehl, wenn der Hinweis nicht (mehr) besteht oder der Körper ein
  eigenes Kontaktmaterial hat (dann `body_set_properties`). Der Editor-Knopf
  im Reiter „Physik prüfen“ ruft denselben Befehl auf.
- **`game_body_push`** (nur laufendes oder pausiertes Spiel): addiert eine
  Geschwindigkeitsänderung (XYZ in m/s, Betrag höchstens 50) zum ersten
  lebenden Körper eines Placements und wirkt im nächsten Tick. Beide Solver;
  Level, Undo-Verlauf und Dateien bleiben unverändert
  (`PlayObjects::pushPlacement`, `PlaySession::pushBody`).

```text
physics_check
game_play
game_step {"ticks":20}
game_body_push {"placement":"ball-1","velocity":[6,0,0]}
game_step {"ticks":30}
game_state
game_stop
```

Tests: `dynamic_bodies` (`physicsCheck`: Überlappung, Halterungspaare,
verbundene Paare, Massenverhältnis mit Gelenk-ID, Tunnelrisiko, Grenze,
berührende Flächen) und `editor_session` (`physicsAssistChecks`: Meldung,
Behebung durch Löschen, Push nur im Spiel, Ablehnung unbekannter Placements,
zu großer und unvollständiger Vektoren, Leveldatei unverändert).

**Editor-Seite „Physik prüfen“** (Reiter Physik): dieselbe Prüfung
(`PlayObjects::check`) mit kindgerechten Titeln und Erklärungen, Knöpfe
„Zeigen“ für jedes betroffene Objekt (Auswahl und Kamerafokus) und
„Schutz einschalten“ für `tunneling_risk` (setzt über `body_set_properties`
nur CCD, rückgängig machbar; Körper mit eigenem Material werden an den
Physik-Reiter verwiesen). Umbrochene Texte im Editor-Stil haben nun
Zeilenabstand. Der Editor-Smoke prüft die Seite per echtem Klick bei
1120 × 720 und 800 × 480 und dass die Leveldatei unverändert bleibt.
[Tutorial 21](../tutorials/21-physik-pruefen.md).

![Physik prüfen im Editor, echte EGL-Aufnahme](../images/editor-physics-check.png)

Offen für P4.6: weitere Ein-Klick-Lösungen (z. B. Körper auseinanderschieben)
und die Anbindung an die laufende GUI-Sitzung (Live-KI, Roadmap-Schritt 7).

## P4.7 – Integrationstests und Beispielwelt (erste Lieferung)

`examples/physics_demo` („Physik-Parcours“) ist eine kleine,
genreunabhängige Beispielwelt, die mehrere Physikbausteine zusammen zeigt.
Sie wurde ausschließlich über die öffentlichen Editor-/MCP-Befehle gebaut
(`body_create`, `level_set_transform`, `trigger_create`, `joint_create`,
`material_set_preset`, `body_set_material`) und meldet bei `physics_check`
keine Hinweise.

| Station | Bausteine | Erwartetes Verhalten |
| --- | --- | --- |
| Rampe | feste, um 15° geneigte Halterung (gedrehte Kollisionsform), Ball, Auslöser „things“ | Ball rollt hinunter und löst einmal „Ball im Ziel!“ aus |
| Motortür | feste Säule, Türflügel, Scharnier um Y mit 90°-Grenze und Motor 45°/s | Tür öffnet sich selbst bis zur Grenze |
| Gummimatte | feste Matte mit Vorlage „gummi“ (Reibung 0,9, Rückprall 1), Ball mit Rückprall 0,9 | Ball springt dauerhaft weiter |

**Integrationstest** `editor_session` (`physicsDemoChecks`): öffnet eine Kopie,
`physics_check` ohne Hinweise, spielt 180 Ticks headless und prüft Ballposition
hinter der Rampe, genau eine Ziel-Meldung, Türwinkel 85–91°, einen echten
Rücksprung über 1 m nach dem Aufprall und die unveränderte Leveldatei. Ohne
Bullet wird der Spielstart mit klarer Meldung abgelehnt (Gelenke brauchen
Bullet). Die CI startet zusätzlich `fuhgame_player examples/physics_demo --once`
unter GL 3.1. [Tutorial 22](../tutorials/22-physik-parcours.md).

![Physik-Parcours im Editor nach 100 Ticks mit Kollisionsformen](../images/physics-demo-editor.png)

**Weitere Beispielwelten** (`editor_session`: `physicsHingesChecks`,
`physicsDominoChecks`; CI-Smoke je `fuhgame_player … --once`;
[Tutorial 23](../tutorials/23-scharniere-und-dominos.md)):

| Welt | Inhalt | Geprüft |
| --- | --- | --- |
| `examples/physics_hinges` | Pendel (Scharnier um Z, Grenze 80°), Wippe (Grenze 20°), Ball von der Rampe | Pendelausschlag 12–81°, Wippe erreicht ihre Grenze, Ball rollt weiter |
| `examples/physics_domino` | 14 Dominosteine (je 0,4 kg), Rampe mit Ball, Zielzone | alle 14 Steine liegen, genau eine Ziel-Meldung |

## Klang aus der Welt (`audio.source`)

Eine Komponente `audio.source` v1 lässt ein Objekt Geräusche machen. Felder:
`sound` (Asset-ID des Projekts), `bus` (effects, music, voice, ambient),
`gain` 0–2, `loop`, `min-distance`/`max-distance` (Meter) und `occlusion`.

- **Sounds sind Projekt-Assets** (Eintrag in `project.json`): `.wav`, `.ogg`
  oder `.sound.json`, ein kleines Rezept für den Klang-Generator
  (`type` impact/tone/noise/melody/ambience, `seconds`, `frequency`, `seed`,
  `lowpassHz`, `decaySeconds`). `runtime::loadSoundAsset` liest nur unterhalb
  des Projektordners und rechnet auf die Geräterate um.
- **`runtime::PlayAudio`** startet für jede Quelle eine 3D-Stimme (höchstens
  64 pro Level), setzt den Hörer auf Kopfhöhe des Spielers (1,6 m) und lässt die
  Quelle ihrem Körper folgen (`PlayObjects::placementOffset`).
- **Automatische Verdeckung:** pro Tick geht ein Physik-Strahl vom Hörer zur
  Quelle (`PlayObjects::raycast`, Gelände, feste und bewegliche Körper). Ist
  etwas dazwischen, steigt die Okklusion weich auf 0,8 (6 pro Sekunde), sonst
  fällt sie auf 0. Eine Quelle, die weniger als 0,75 m hinter dem Hindernis
  liegt (z. B. im eigenen Körper), gilt als frei.
- **Standard stumm:** `PlaySession::setAudio(true)` schaltet den Ton ein; der
  Player und das Editor-Fenster tun das, `--mcp` und Tests nicht. Ohne
  Audiogerät läuft das Spiel still weiter. `game_state` zeigt unter `audio`
  Quellen mit Position, Abstand und Okklusion.

Noch offen: Quellen aus Wetter, Feuer und Wasser (AUD-5 vollständig),
Sound-Assets mit Import-Einstellungen und Hot Reload in der `AssetDatabase`
(AUD-7), Bedienung im Editor-Reiter „Spiel“. `examples/physics_hinges` hat ein
leises Summen am Pendel. Test: `editor_session` (`audioSourceChecks`).

## Spawn-Kandidaten nativ geprüft

`findStreetSpawn` und `findDungeonSpawn` suchen weiter mit der `CollisionWorld`,
nehmen aber einen optionalen Prüfer `SpawnAccept` entgegen. Er sieht jeden
Kandidaten, darf ihn verfeinern und mit `false` ablehnen; dann geht die Suche
nach außen weiter, statt den ganzen Start scheitern zu lassen. `PlaySession`
und `fuhgame_player` übergeben `PlayObjects::alignPlayer`, sodass der Spieler
nur dort startet, wo er auch nativ auf tragfähigem Boden steht (z. B. nicht in
einem Körper, der nur der Solver kennt). Ohne Prüfer verhalten sich beide
Funktionen wie bisher. Test: `spawn_search_test`.

## Gedrehte Auslösezonen

Ist die Platzierung eines `trigger.zone` gedreht, ist die Zone eine echte
gedrehte Box (`TriggerZone::oriented`, `OrientedBox`) und dreht sich mit dem
Knoten um den Mittelpunkt der Unterseite. Der native Weg fragt den Solver mit
dieser Box ab; der Leichtbau-Weg testet die Box exakt gegen die Körper-AABBs
(Separating-Axis-Test, `overlaps(OrientedBox, Aabb)`). `bounds` ist dann nur die
umschließende Hülle (Anzeige, Grobtest). Ungedrehte Zonen bleiben unverändert
achsenparallel. Der Editor zeichnet die gedrehte Zone im Spiel mit gedrehtem
Rahmen. Test: `rotatedTriggers` und `playObjects` in `dynamic_bodies_test`.
