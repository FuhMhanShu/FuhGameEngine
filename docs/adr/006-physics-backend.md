# 006 – Erweiterbarer 3D-Physik-Backend-Vertrag

**Status und Datum:** Vorgeschlagen, 14. Dezember 2026.
**Bezug:** E-2, PHY-1–PHY-13, vorgezogenes M4-Teilprojekt.

## Ausgangslage

Der vorhandene C++-CharacterController und CollisionWorld sind eng an
Terrain, Streaming und die Weltgeneratoren gebunden. DynamicBodies löst
einfache achsenparallele Körper, aber Drehungen, konvexe Kollisionen,
Gelenke, breitphasige Dynamik und CCD benötigen einen umfassenderen Solver.

## Entscheidungsvorschlag

Ein eigener C++17-Backend-Vertrag (`physics::World` bzw. eine klar
abgegrenzte Schnittstelle zur bestehenden CollisionWorld) soll als Adapter
für die Runtime dienen. Das native Bullet Physics SDK ist die bevorzugte
Option für den vollständigen Solver; BulletSharp ist lediglich die
.NET-Anbindung und wird nicht in das C++-Projekt aufgenommen.

- Eigener Solver: maximale Kontrolle, jedoch erhebliche Entwicklungs- und
  Validierungsarbeit für Kollisionsalgorithmen, Constraints und Stabilität.
  Die vorhandene Minimal-Physik bleibt als leichter Referenz-Backend erhalten.
- Bullet: bewährter C++-Solver, breite Funktionsbasis, geringere
  Eigenentwicklungsarbeit. Integration, SDK-Paketierung und deterministische
  Wiederholbarkeit müssen trotzdem eigenständig geprüft werden.
- Jolt oder weitere Solver: zukünftige Optionen, wenn sie den gleichen
  Engine-Vertrag erfüllen. Kein doppeltes öffentliches Physik-API.

Die Backend-Implementierung besitzt Solver-Objekte über RAII. Der öffentliche
Vertrag verwendet eigene beschreibende Typen und validierte, langlebigkeitssichere
Handles; keine nativen Zeiger oder Bullet-Header in der Projekt-API. Dadurch
bleiben Editor, MCP, serialisierte Daten und Gameplay unabhängig vom Solver.

## Folgen und Prüfung

- Pin eines geprüften Upstream-Commits, optionaler CMake-Build, keine
  Pflichtabhängigkeit für bestehende Projekte bis zur Abnahme.
- Bullet-Kern ist laut Upstream unter zlib lizenziert (Ausnahmen bei Extras
  und Drittbibliotheken); Lizenztexte und konkrete eingebundene Dateien
  vor Paketierung prüfen. Nur notwendige Solver-Module einbinden,
  keine Demos/Bindings. SDK-Export und externer Consumer testen.
- Bestehende Terrain-/Chunk-Kollision ohne GPU-Abhängigkeit, ein einziger
  autoritativer Rigidbody-Zustand, konsistente Abfragen und Kontakte.
  Keine parallele Simulation derselben Körper.
- Engine-eigener Fixed-Step und klare Backend-Kompatibilität. Keine
  plattformübergreifende Bitgleichheit versprechen.
- [Stufen und Abnahmekriterien](../concepts/physics-engine.md).
- Erst nach bestandenem Kompatibilitäts- und Plattformtest endgültige
  Backend-Entscheidung und gegebenenfalls Änderung des Standard-Backends.

**Upstream-Quellen:** [Bullet C++ SDK](https://github.com/bulletphysics/bullet3),
[Bullet-Lizenz](https://github.com/bulletphysics/bullet3/blob/master/LICENSE.txt),
[BulletSharpPInvoke](https://github.com/AndresTraks/BulletSharpPInvoke).
