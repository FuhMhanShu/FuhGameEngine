# 006 – Erweiterbarer 3D-Physik-Backend-Vertrag

**Status und Datum:** Angenommen, 14. Dezember 2026. Bullet ist der Standard
der neuen Schnittstelle; die bisherige Runtime migriert erst bei nachgewiesener
Kompatibilität. Maintainer-Fork angefordert, Erstellung steht noch aus.
**Bezug:** E-2, PHY-1–PHY-13, vorgezogenes M4-Teilprojekt.

## Ausgangslage

Der vorhandene C++-CharacterController und CollisionWorld sind eng an
Terrain, Streaming und die Weltgeneratoren gebunden. DynamicBodies löst
einfache achsenparallele Körper, aber Drehungen, konvexe Kollisionen,
Gelenke, breitphasige Dynamik und CCD benötigen einen umfassenderen Solver.

## Entscheidung

Ein eigener C++17-Backend-Vertrag (`physics::World`) kapselt den Solver.
Das native Bullet Physics SDK ist das Standard-Backend dieser Schnittstelle
und ist standardmäßig im Build enthalten; BulletSharp (.NET) wird nicht
benötigt. Die ältere `DynamicBodies`-/CollisionWorld-Runtime bleibt bis zur
Migration verfügbar. Ein Build ohne Bullet liefert über `World::create`
explizit keinen Solver, statt inkompatible Funktionen vorzutäuschen.

- Eigener Solver: maximale Kontrolle, jedoch erhebliche Entwicklungs- und
  Validierungsarbeit für Kollisionsalgorithmen, Constraints und Stabilität.
  Die vorhandene Minimal-Physik bleibt als leichte Referenzimplementierung
  außerhalb des neuen Vertrags erhalten.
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

- Bullet 3.25 ist auf `2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5`
  festgesetzt. Standard: `FUHGAME_ENABLE_BULLET=ON`; explizites Opt-out OFF.
  Der gewünschte Fork `FuhMhanShu/bullet3` wird als Standard-Quelle
  gesetzt, sobald seine Verfügbarkeit und dieser Commit verifiziert sind.
  Bis dahin verweist der Repository-Cache-Eintrag transparent auf Upstream.
  Lokaler Checkout und Repository/Revision sind per CMake überschreibbar.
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
- Migration von Player und Editor auf die neue Welt erst nach bestandenem
  Terrain-/Chunk-/Charakter- und Plattform-Kompatibilitätstest; keine
  gleichzeitige Simulation der gleichen Objekte in zwei Welten.

**Upstream-Quellen:** [Bullet C++ SDK](https://github.com/bulletphysics/bullet3),
[Bullet-Lizenz](https://github.com/bulletphysics/bullet3/blob/master/LICENSE.txt),
[BulletSharpPInvoke](https://github.com/AndresTraks/BulletSharpPInvoke).
