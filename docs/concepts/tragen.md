# Tragen: Ausrüstung an Figuren

Helme, Schilde, Waffen oder Rucksäcke sind eigene 3D-Modelle. Jede Figur mit **Haltepunkten** kann sie tragen: die Heldin, ein anderer Held oder ein
NPC. Die Engine setzt das Stück an die richtige Stelle, streckt es auf das Maß der Figur und bewegt es mit.

## So greift es ineinander

| Teil | Sagt | Wo |
| --- | --- | --- |
| `project::ModelSocket` | „Hier ist mein Kopf, so groß ist er, dort sitzt er in jedem Bild.“ | `ModelMesh::sockets` der **Figur**, für jede ihrer Bewegungen |
| `ModelMesh::fit` | „Ich bin für einen Kopf von 21 × 29 × 22 cm gemacht.“ | am **Gegenstand** |
| `runtime::Wear` | „Diese Figur trägt diesen Gegenstand.“ | `Hero::wears`, `SpawnRequest::wears` |

Gestreckt wird um `size / fit`, je Achse. Fehlt eine der Angaben, behält das Stück seine Größe. Der Ursprung eines Gegenstands ist die Mitte des
Körperteils, Blick nach -Z.

## Einen Gegenstand anlegen

```cpp
hero.wears = {{"axe", "hand.r"}, {"helmet", "head", {0.1f, 0.05f, 0.f}}}; // der Helm schimmert
hero.wears.push_back({"mail"}); // ohne Haltepunkt: alle Modelle "mail.chest", "mail.arm.l", "mail.arm.r", ...
```

Die Liste darf sich jederzeit ändern. Was keinen passenden Haltepunkt findet, wird nicht gezeichnet. Große Stücke, die über Gelenke gehen, zerlegt man
in ein Modell je Körperteil.

## Einer Figur Haltepunkte geben

Mit einem Skelett aus `fuhgl::render::sculpt` rechnet `project::modelSockets()` die Lage je Bild aus denselben Posen wie `pose()`:

```cpp
#include <fuhgame/project/model_sockets.hpp>
const std::vector<project::SocketPlace> places{{"head", headJoint, {0.f, 1.70f, 0.02f}, {0.21f, 0.29f, 0.22f}}, /* ... */};
model.sockets = project::modelSockets(places, bones, posesOfAllFrames);
ModelMesh helmet = project::socketPiece("helmet.head", meshModelledOnTheFigure, places[0]);
```

`socketPiece()` macht aus einem Netz, das am ruhenden Körper modelliert ist, einen Gegenstand mit Ursprung und Maß. Ein Modell aus einer GLB-Datei
bekommt sein `fit` im Modul.

**Namen:** frei wählbar. Damit Gegenstände zwischen Spielen und Figuren passen, nimm für Zweibeiner: `head`, `chest`, `hips`, `arm.l`, `arm.r` (Oberarm),
`fore.l`, `fore.r` (Unterarm), `hand.l`, `hand.r`, `shin.l`, `shin.r`.

## Figur in der Anzeige

`HudInventory::hero = true` stellt den `runtime::Hero` mit allem, was er trägt, beleuchtet in das [Inventar](native-modules.md#gezeichnetes-hud)
(`runtime::FigureView`).

## Grenzen

- Ein Teil ist starr. Weicher Stoff über einem Gelenk braucht ein eigenes Modell der Figur.
- Jedes Teil ist ein eigener Zeichenaufruf mit Schatten. Für Schwärme gib nur wenigen etwas, etwa Wächtern und Bossen.
- GLB-Dateien bringen noch keine Haltepunkte aus ihren Knochen mit; das Modul trägt sie nach.
