# Anleitung für KI-Helfer (alle Modelle)

Diese Datei gilt für jede KI, die an FuhGameEngine arbeitet: Claude, Codex/GPT, Gemini,
Copilot, Mistral, Cursor und andere. `CLAUDE.md`, `GEMINI.md` und
`.github/copilot-instructions.md` verweisen nur hierher. Regeln bitte nur hier ändern.

## Komplexe Meshes: zuerst an CSG denken

**FuhGLCore hat eine fertige CSG-Funktion** (Constructive Solid Geometry: Körper
zusammensetzen, ausschneiden, schneiden). Nutze sie für komplexe NPCs, Monster, Waffen,
Möbel, Gebäudeteile und andere Meshes, statt Dreiecke von Hand zu schreiben oder eine
eigene CSG-Lösung zu bauen.

- Header: `#include <fuhgl/render/solid.hpp>`, Namensraum `fuhgl::render`
- Grundkörper: `makeCube(halbeKanten)`, `makeSphere(r)`, `makeCylinder(r, h)`,
  `makeCone(r, h)`, `makeTorus(R, r)`; verschieben mit `translated(koerper, versatz)`
- Verknüpfen: `a | b` (vereinigen), `a - b` (ausschneiden), `a & b` (Schnittmenge)
- Mesh erzeugen: `koerper->buildMeshData(aufloesung, farbe, uv)` (nur CPU, ohne Grafikkontext)
  oder `buildMesh(...)` (lädt direkt auf die Grafikkarte)

```cpp
using namespace fuhgl::render;
auto helm = makeCube({0.16f, 0.18f, 0.16f}) - translated(makeCube({0.11f, 0.03f, 0.1f}), {0.f, 0.03f, -0.16f});
MeshData mesh = helm->buildMeshData(12, {0.7f, 0.7f, 0.75f});
```

**Vor dem Einsatz lesen:** [CSG-Meshes](docs/concepts/csg-meshes.md) mit NPC-Beispiel,
Grenzen und Hinweisen für alte Hardware.

Zwei Fallen:

- **Löcher:** Dünne Teile und Ausschnitte in runden Körpern können falsch gedrehte Dreiecke
  ergeben. Körperteile einzeln erzeugen und jede Form mit Test und Bild prüfen.
- **Zu viele Dreiecke:** Auflösung klein halten, für NPC-Teile etwa 8–16.

Wichtig: CSG gibt es bisher **nur in C++**. Der Editor hat dafür noch keinen MCP-Befehl
und kein Prefab-Feld. Erfinde keine; `tools/list` zeigt, was es wirklich gibt.

## Kurz zum Projekt

- C++17 und OpenGL. FuhGameEngine baut auf FuhGlGraphics auf, das auf FuhGLCore aufbaut.
  Prüfe erst, ob es eine Funktion dort schon gibt.
- Bauen und testen: [Entwickler-Seite](docs/entwickler.md)
- Den Editor per MCP steuern: [Tutorial 10](docs/tutorials/10-befehle.md)
- Schone die Hardware: Zielgeräte sind auch ältere PCs und der Raspberry Pi.
- Dokumentiere jede Änderung im selben PR: Konzeptseite in `docs/concepts`, Nachweis in
  [traceability.md](docs/traceability.md) und bei neuen Funktionen die passende Übersicht.
