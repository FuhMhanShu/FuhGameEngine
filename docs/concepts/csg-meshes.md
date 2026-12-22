# CSG-Meshes: komplexe Formen aus einfachen Körpern

CSG heißt *Constructive Solid Geometry*: Du setzt einfache Körper zusammen oder schneidest
sie auseinander und bekommst ein fertiges Mesh. Die Funktion steckt in **FuhGLCore**
(`<fuhgl/render/solid.hpp>`) und ist über FuhGameEngine direkt nutzbar.

| Schreibweise | Bedeutung | Beispiel |
| --- | --- | --- |
| `a \| b` | vereinigen | Kopf auf den Körper setzen |
| `a - b` | ausschneiden | Sehschlitz in den Helm |
| `a & b` | nur der gemeinsame Teil | Kugel an den Seiten abflachen |

## Beispiel: ein Ritter-NPC

Die Füße stehen bei `y = 0`, die Figur blickt nach `-Z` wie `NpcAgents::mesh`. Jede Farbe
ist ein eigener Körper, weil `buildMeshData` pro Aufruf genau eine Farbe setzt.
Der Test `tests/csg_mesh_test.cpp` baut dieselbe Figur.

```cpp
#include <fuhgl/render/solid.hpp>
using namespace fuhgl::render;

SolidPtr legs = translated(makeCylinder(0.09f, 0.8f), {-0.13f, 0.4f, 0.f})
              | translated(makeCylinder(0.09f, 0.8f), { 0.13f, 0.4f, 0.f});
SolidPtr torso = translated(makeCube({0.27f, 0.33f, 0.16f}), {0.f, 1.1f, 0.f});
SolidPtr helmet = translated(makeSphere(0.2f), {0.f, 1.6f, 0.f})
                - translated(makeCube({0.14f, 0.03f, 0.1f}), {0.f, 1.62f, -0.18f}); // Sehschlitz

MeshData body = (legs | torso)->buildMeshData(16, {0.25f, 0.27f, 0.32f});
MeshData head = helmet->buildMeshData(12, {0.7f, 0.72f, 0.76f});
```

`buildMeshData` braucht keinen Grafikkontext und lässt sich deshalb im Test prüfen.
Zum Zeichnen lädt `Mesh::setMeshData` die Daten hoch.

## Grenzen

- **Keine Drehung und keine Skalierung** von Teilkörpern, nur `translated`. Eine eigene
  Form geht als Unterklasse von `Solid` (`inside`, `aabbMin`, `aabbMax`). Das ganze Mesh
  drehst du wie gewohnt über den Szenenknoten.
- **Kanten sind leicht stufig.** Die Fläche entsteht aus einem Raster. Teile, die dünner
  als eine Rasterzelle sind, können verschwinden. Zelle = längste Kante / Auflösung.
- **Kein Skelett.** Für Bewegung baust du Körperteile als getrennte Meshes und bewegst ihre
  Knoten. Für laufende Menschen gibt es bereits `gameplay::HumanFigures`.
- **Keine Kollision.** Dafür weiter einfache Formen wie Box oder Kapsel verwenden.
- **Nur C++.** Es gibt noch keinen MCP-Befehl, kein Prefab-Feld und keine Editor-Oberfläche.
  Player und Editor zeichnen NPCs weiter mit ihren eigenen Meshes, bis C++-Code das ändert.

## Hardware schonen

- **Auflösung klein halten.** Doppelte Auflösung heißt etwa viermal so viele Dreiecke und
  achtmal so viele Rasterpunkte. Gemessen am Ritter oben:

  | Auflösung | Körper (Dreiecke) | Helm (Dreiecke) |
  | --- | --- | --- |
  | 8 | 520 | 1.896 |
  | 12 | 1.248 | 4.424 |
  | 16 | 2.184 | 7.972 |
  | 24 | 5.084 | 17.464 |
  | 48 | 21.332 | 70.756 |

- Für NPC-Teile mit 8–16 beginnen. Mehr nur für einzelne große, nahe Objekte. Die 48 aus dem
  FuhGLCore-Tutorial ist für Schaustücke gedacht, nicht für viele Figuren.
- Kompakte Teile wie Köpfe brauchen eine kleinere Auflösung als lange, schmale.
- Einmal beim Laden erzeugen und wiederverwenden, nie in jedem Bild neu.
- Große Figuren in Teile zerlegen: Jeder Teil bekommt sein eigenes, passendes Raster.

## Stand und offene Punkte

Stand 22.12.2026: C++-Funktion nutzbar, Anleitung für KI-Modelle (`AGENTS.md`) und Hinweis im
MCP-Server (`initialize`, Feld `instructions`) vorhanden. Der Test `render_csg_mesh` prüft
das Beispiel und sein Dreiecksbudget, `editor_session` prüft den MCP-Hinweis.

Noch nicht vorhanden und nicht terminiert: CSG-Formen als Daten im Prefab, ein MCP-Befehl
mit Schema, Validierung und Undo, eine Editor-Oberfläche. Wer etwas davon baut, passt diese
Seite, `AGENTS.md` und den Hinweistext in `src/editor/mcp.cpp` im selben PR an.

Mehr dazu: [CSG-Tutorial in FuhGLCore](https://github.com/FuhMhanShu/FuhGLCore/blob/main/docs/de/tutorials/18-solids-and-csg.md)
mit Bildern, UV-Arten und Hüllkörpern.
