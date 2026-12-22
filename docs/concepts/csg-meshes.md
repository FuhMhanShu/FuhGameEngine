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

Die Füße stehen bei `y = 0`, die Figur blickt nach `-Z` wie `NpcAgents::mesh`. Jedes
Körperteil ist ein eigenes Mesh: So bekommt es seine eigene Farbe und Auflösung und lässt
sich später einzeln bewegen. Das Bein wird nur einmal erzeugt und zweimal gezeichnet.

```cpp
#include <fuhgl/render/solid.hpp>
using namespace fuhgl::render;

SolidPtr leg = translated(makeCylinder(0.09f, 0.8f), {0.f, 0.4f, 0.f}); // Knoten bei x = -0.13 und 0.13
SolidPtr torso = translated(makeCube({0.27f, 0.33f, 0.16f}), {0.f, 1.1f, 0.f});
SolidPtr helmet = makeCube({0.16f, 0.18f, 0.16f})
                - translated(makeCube({0.11f, 0.03f, 0.1f}), {0.f, 0.03f, -0.16f}); // Sehschlitz

MeshData legMesh = leg->buildMeshData(10, {0.25f, 0.27f, 0.32f});
MeshData torsoMesh = torso->buildMeshData(8, {0.25f, 0.3f, 0.45f});
MeshData helmetMesh = helmet->buildMeshData(12, {0.7f, 0.72f, 0.76f});  // Knoten bei y = 1.61
```

![Der Ritter aus dem Beispiel](../images/csg-knight.png)

*Echtes Bild, mit FuhGLCore gerendert (Software-Grafik Mesa).*

`buildMeshData` braucht keinen Grafikkontext und lässt sich deshalb im Test prüfen.
Zum Zeichnen lädt `Mesh::setMeshData` die Daten hoch. Der Test `tests/csg_mesh_test.cpp`
baut dieselbe Figur und sucht nach falsch herum gedrehten Dreiecken.

## Achtung: mögliche Löcher im Mesh

FuhGLCore (Stand `2e5f0ab`) dreht bei manchen Formen einzelne Dreiecke falsch herum. Sie
werden dann nicht gezeichnet und sehen aus wie Löcher. Betroffen sind vor allem:

- Teile oder Schlitze, die dünner als etwa 3 Rasterzellen sind,
- Ausschnitte in runden Körpern (Kugel oder Zylinder minus Quader), auch bei hoher Auflösung.

So gehst du damit um: Körperteile einzeln erzeugen, Ausschnitte möglichst in Quader schneiden
und **jede neue Form prüfen**: mit `reversedEdges` aus dem Test und mit einem Bild. Eine
höhere Auflösung allein behebt es nicht immer. Dauerhaft gehört die Korrektur nach FuhGLCore.

## Grenzen

- **Keine Drehung und keine Skalierung** von Teilkörpern, nur `translated`. Eine eigene
  Form geht als Unterklasse von `Solid` (`inside`, `aabbMin`, `aabbMax`). Das ganze Mesh
  drehst du wie gewohnt über den Szenenknoten.
- **Runde Flächen sind sichtbar stufig,** gerade Quader nicht. Die Fläche entsteht aus einem Raster. Teile, die dünner
  als eine Rasterzelle sind, können verschwinden. Zelle = längste Kante / Auflösung.
- **Kein Skelett.** Für Bewegung baust du Körperteile als getrennte Meshes und bewegst ihre
  Knoten. Für laufende Menschen gibt es bereits `gameplay::HumanFigures`.
- **Keine Kollision.** Dafür weiter einfache Formen wie Box oder Kapsel verwenden.
- **Nur C++.** Es gibt noch keinen MCP-Befehl, kein Prefab-Feld und keine Editor-Oberfläche.
  Player und Editor zeichnen NPCs weiter mit ihren eigenen Meshes, bis C++-Code das ändert.

## Hardware schonen

- **Auflösung klein halten.** Doppelte Auflösung heißt etwa viermal so viele Dreiecke und
  achtmal so viele Rasterpunkte. Gemessen am Ritter oben:

  | Auflösung | Bein | Rumpf | Helm |
  | --- | --- | --- | --- |
  | 8 | 480 | **1.704** | 2.532 (Löcher) |
  | 10 | **592** | 2.536 | 4.252 (Löcher) |
  | 12 | 920 | 3.808 | **6.228** |
  | 16 | 1.768 | 6.744 | 10.652 |
  | 24 | 3.544 | 15.680 | 24.684 |

  Fett: im Beispiel benutzt, zusammen 9.116 gezeichnete Dreiecke.
- Einen einfachen Quader ohne Ausschnitt nicht mit CSG bauen, wenn es auf jedes Dreieck ankommt:
  Als normale Box braucht der Rumpf 12 statt 1.704 Dreiecke.
- Die 48 aus dem FuhGLCore-Tutorial ist für Schaustücke gedacht, nicht für viele Figuren.
- Einmal beim Laden erzeugen und wiederverwenden, nie in jedem Bild neu.
- Große Figuren in Teile zerlegen: Jeder Teil bekommt sein eigenes, passendes Raster.

## Stand und offene Punkte

Stand 22.12.2026: C++-Funktion nutzbar, Anleitung für KI-Modelle (`AGENTS.md`) und Hinweis im
MCP-Server (`initialize`, Feld `instructions`) vorhanden. Der Test `render_csg_mesh` prüft
das Beispiel auf Löcher und Dreiecksbudget, `editor_session` prüft den MCP-Hinweis.

Noch nicht vorhanden und nicht terminiert: Korrektur der Dreiecksrichtung in FuhGLCore, CSG-Formen als Daten im Prefab, ein MCP-Befehl
mit Schema, Validierung und Undo, eine Editor-Oberfläche. Wer etwas davon baut, passt diese
Seite, `AGENTS.md` und den Hinweistext in `src/editor/mcp.cpp` im selben PR an.

Mehr dazu: [CSG-Tutorial in FuhGLCore](https://github.com/FuhMhanShu/FuhGLCore/blob/main/docs/de/tutorials/18-solids-and-csg.md)
mit Bildern, UV-Arten und Hüllkörpern.
