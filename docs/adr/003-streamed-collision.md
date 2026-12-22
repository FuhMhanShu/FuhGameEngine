# ADR 003 – Statische Kollision in gestreamten Welten

## Entscheidung

Der Engine-Adapter verwendet `world::buildChunk` aus FuhGlGraphics.
`prepareChunk` erstellt auf der CPU sowohl die Renderdaten als auch einen
statischen Dreiecks-BVH aus LOD 0. Das Terrain bleibt unabhängig als
globales Höhenfeld verfügbar; Vegetation, Dekoration und Terrain-Skirts
sind absichtlich keine Dreieckskollider. Instanzierte Häuser sind für diese
erste Variante nicht unterstützt und werden ausdrücklich abgelehnt.

Der BVH teilt die Dreiecke anhand der längsten Achse am Median; Blätter
enthalten maximal acht Dreiecke. Raycasts testen erst die AABBs und dann
die Dreiecke, Körperüberlappungen den Separating Axis Test.
Layer-Masken werden auch an inneren Knoten geprüft.
Fehlerhafte Renderdaten ersetzen keinen bestehenden Collider.

Die Demo `--streamed` nutzt einen kleinen Forward-Renderer-Adapter:
ein CPU-Job gleichzeitig, höchstens ein vollständiger Chunk-Upload pro
Frame. Erst nach dem Upload werden Renderknoten und BVH gemeinsam
veröffentlicht. Beim Entladen wird zuerst der Collider entfernt; beim
Beenden wird der Worker gejoint. Eine Lade-/Entladehysterese verhindert
ständiges Umschalten. Eine vollständig residente Nachbarschaft von
einem Chunk um den Körper ist Voraussetzung für horizontale Bewegung.
Damit decken wir an Nachbar-Chunks überlappende, nach Schwerpunkt oder
Platzierung zugeordnete Geometrie ab, nicht jedoch beliebig große Objekte.

## Grenzen

- Der Character Controller verwendet konservative Körper-AABBs, mehrere
  Fuß-/Kopf-Raycasts, begrenzte Substeps und keine exakte Capsule-CCD.
- Kein allgemeiner Rigidbody-Solver, keine dynamischen Kollisionskörper
  und keine garantierte Begehbarkeit aller prozeduralen Innenräume.
- Der Demo-Adapter zeigt Gelände-LOD ([LOD](../concepts/lod.md)), aber ohne die Materialien, Instanzierung und
  inkrementellen Uploads des vollwertigen FuhGlGraphics WorldStreamer.
  Für die Produktion sollen Lifecycle-Hooks am WorldStreamer die
  vorübergehende Adapterlogik ablösen.
- Pi-5-Messungen für diesen neuen Pfad stehen noch aus; Pi 4 bleibt offen.

## Akzeptanz

CPU-Tests prüfen die BVH-Selektion (10.000 Dreiecke), Layer, exakte
Dreieck-/Box-Überlappung, fehlerhafte Eingangsdaten, Mesh-Extraktion,
Rampe, Brücke, Wand und Entladen mit Terrain-Fallback.
Die Linux-CI führt beide Varianten der Demo mit erzwungenem Desktop-GL 3.1
aus und verifiziert den gebundenen Spieler per Tiefenpuffer-Readback.
