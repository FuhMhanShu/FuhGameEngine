# LOD: weniger Dreiecke in der Ferne

LOD heißt *Level of Detail* (Detailstufe). Was weit weg ist, wird mit einem gröberen Mesh
gezeichnet. Stufe 0 ist das volle Detail. Es gibt zwei fertige Systeme; bitte kein drittes bauen.

| Wofür | Was | Woher |
| --- | --- | --- |
| Einzelne Meshes (NPC-Teile, Türme, Felsen) | `makeLodMesh`, `buildLodChain`, `LodMesh` | FuhGLCore |
| Landschaft (Gelände, Gebäude, Pflanzen) | `physics::StreamedScene` mit `LandscapeLod` | FuhGameEngine, baut auf dem Chunk-Bau von FuhGlGraphics auf |

## Meshes

```cpp
#include <fuhgl/render/simplify.hpp>
using namespace fuhgl::render;

// 3 Stufen, jede mit etwa 35 % der Dreiecke der vorigen. Braucht einen Grafikkontext.
LodMesh turm = makeLodMesh(turmDaten, 3, 0.35f);
node.attach<fuhglgraphics::scene::MeshComponent>().addLodMesh(turm); // statt addMesh
```

- Der Renderer wählt die Stufe in jedem Bild nach Kameraabstand, in `standard` und `high`.
- Die Umschaltabstände folgen aus der Größe des Meshes. Eigene setzt `turm.setDistances({40.f, 90.f})`.
- `turm` muss länger leben als der Knoten.
- Ohne Grafikkontext, etwa im Test oder Worker: `buildLodChain(daten, 3, 0.35f)`.
- Passt zu [CSG-Meshes](csg-meshes.md). Der Ritterhelm aus dem Beispiel: 6.228 → 2.178 → 762 Dreiecke
  (Test `render_csg_mesh`).
- Einmal beim Laden erzeugen, nie in jedem Bild. Das Vereinfachen kostet Rechenzeit.
- Nicht für Figuren, deren Mesh sich in jedem Bild verformt (`HumanFigures`).
- Animationsbilder (`ModelMesh::frames`) vereinfacht der Player gemeinsam mit `simplifyFrames`: schneller und ohne Flimmern.

## Polygone reduzieren

`reduceMesh` macht ein zu feines Mesh dauerhaft leichter, auch aus der Nähe. Flache Stellen werden
grob; Rundungen, harte Kanten, Farbgrenzen und UVs bleiben fein.

```cpp
MeshData leicht = reduceMesh(meshDaten);  // findet die Anzahl selbst

ReduceOptions o;
o.tolerance = 0.001f;    // erlaubte Abweichung, Anteil der Objektgröße (Standard 0.0005)
o.maxTriangles = 4000;   // Obergrenze, geht vor Genauigkeit (0 = keine)
MeshData grob = reduceMesh(meshDaten, o);
```

Gemessen an einer bemalten Figur mit 140.276 Dreiecken, Bildfehler = mittlere Farbabweichung (0 bis 1):

| | Dreiecke | Bildfehler |
| --- | --- | --- |
| `reduceMesh`, Standard | 7.444 | 0,045 |
| 4.000 Dreiecke, nur Form (`simplifyMesh`) | 4.000 | 0,090 |
| 4.000 Dreiecke, mit Detailschutz | 4.000 | 0,057 |

- Dauert bei dieser Figur etwa 1 s. Einmal beim Laden oder im Worker, nie in jedem Bild.
- Die Toleranz ist ein Richtwert, keine garantierte Obergrenze. Neue Modelle im Bild prüfen.
- Bilder in Texturen sieht die Funktion nicht, nur Vertexfarben und UVs.
- Nicht für Meshes mit Skelett: Gelenke und Gewichte werden nicht mitgeführt. Fertige
  Animationsbilder (`frames`) gehen.
- Im Editor geht es für [Epochen-Objekte](editor.md#polygone-eines-objekts-reduzieren) mit dem Regler
  „Polygone“ oder dem Befehl `prop_set_detail`.
- Für Detailstufen: `makeLodMesh(daten, 3, 0.35f, 60.f, false, 1.f)`; die letzte 1 schaltet den
  Detailschutz ein. Der Player nutzt das für Modul-Modelle.

## Relief ohne Dreiecke: Parallax Mapping

Mauerfugen, Ziegel und Bretter gehören in eine Textur, nicht ins Mesh. Fertige Texturen mit
Relief macht FuhGlGraphics (`makeFacadeTextures`, `makeRoofTextures`). Ein Modul gibt den
glatten Teil eines Modells als `runtime::Model::surface` mit UVs in Metern und
`surfaceMaterial` an: für Wände `brick`, `plaster`, `stone`, `wood`, `adobe`, `concrete`, für Dächer
`clay-tiles`, `slate`, `shingles`, `roof-thatch`, `metal`, `membrane` (V läuft den Hang hinauf). Das Relief
erscheint im Bild „high“ mit vielen Schritten, in „standard“ einfacher und nur in der Nähe. Der Turm in FuhTowerDefense fiel so von 13.588 auf 6.292 Dreiecke.

**Für alles andere: `ModelMesh::materials`.** Das Modul nennt zu seinen Eckpunktfarben ein Material, die Engine legt das
Relief darüber. UVs sind nicht nötig, ein Modell bleibt ein Zeichenaufruf:

```cpp
model.materials = {{{0.33f, 0.21f, 0.11f}, "bark"}, {{0.66f, 0.54f, 0.33f}, "thatch"}, {{0.24f, 0.25f, 0.28f}, "iron"}};
```

Es gibt `planks`, `timber`, `bark`, `thatch`, `hay`, `rock`, `iron`, `cloth`, `skin`, `leaves`, `soil`, `masonry`, `rags` (zerschlissene Kleidung), `decay` (tote Haut mit Adern und Wunden), `leather`, `fur`, `wool`, `feathers`, `scales`, `horn`, `brass`, `glow` und `plain`. `glow` leuchtet selbst (Augen, Glut, Kristalle), nachts stärker, wirft aber kein Licht: Dafür gibt es `ModelMesh::lamp`.
Jede Fläche nimmt die ähnlichste Farbe, Helligkeit zählt wenig. Bei Animationsbildern mit gemeinsamer
Topologie bleibt die Projektion an der Oberfläche befestigt. Bei neu erzeugten Netzen projiziert die
Grafikbibliothek jedes Bild separat; dabei kann die Textur etwas wandern. Der High-Player verwendet die
Rastergröße der Bibliothek (5 × 5 statt 4 × 4); Standard bleibt unverändert. Die RGB-Farbzuordnung
benötigt keine zusätzlichen Dreiecke, kann aber Vertexkopien an UV-Grenzen erzeugen.
Das bestehende PBR-Modell gibt Eisen und den neuen Materialien passende Rauheit/Metallwerte.
Der Atlas ist bei unveränderter Zellauflösung 56,25 % größer; GPU-Bildqualität und Last sind noch abzunehmen. Damit reichen einfache Körper (`MeshBuilder`): In
FuhTowerDefense hat der Turm 604 statt 6.292 Dreiecke, die Truhe 556 statt 7.128. Was sich gegen den Himmel abhebt, braucht
weiter echte Form. Boden, Feldwege, Ackerreihen und Fachwerkbalken einer Landschaft bekommen ihr Relief von selbst.
Technik: [Relief materials](https://github.com/FuhMhanShu/FuhGlGraphics/blob/main/docs/concepts/relief-materials.md).

## Landschaften

`StreamedScene` teilt die Welt in Chunks. Der Player benutzt es für jede Geo-Welt und jedes
Level ohne Dungeon. **Gelände-LOD ist dort Standard**, es gibt nichts einzuschalten.

```cpp
#include <fuhgame/physics/streamed_scene.hpp>
// Gelände bis zu 4 Stufen (Standard), Objekte 1 Stufe = volles Detail (Standard)
physics::StreamedScene scene(world, graph.root(), collision, chunks, physics::LandscapeLod{4, 1});
```

| Einstellung | Wirkung | Standard |
| --- | --- | --- |
| `LandscapeLod::terrain` 1–4 | Geländeraster mit Schrittweite 1, 2, 4, 8. Umschalten bei 1 / 2 / 3,5 Chunk-Längen | 4 |
| `LandscapeLod::objects` 1–3, Player: `--object-lod` | Gebäude, Pflanzen, Felsen vereinfacht ab 0,75 / 1,75 Chunk-Längen | 1 (aus); im Player 3 unter OpenGL 3.3 |

- **Kollision, NPC-Wege und Spiellogik** nutzen immer das volle Detail.
- **Ränder:** Schürzen verdecken Lücken zwischen Chunks mit verschiedener Stufe.
- **Straßen** bleiben voll. Grobes Gelände würde sie stellenweise verdecken, deshalb senkt
  `prepareChunk` es genau dort ab.
- `scene.triangles(auge)` sagt, wie viele Dreiecke gezeichnet werden. Der Player gibt das bei
  `--once` als `Landscape LOD: …` aus.

### In FuhTowerDefense und anderen Spielen

Wer den Player über `host::runPlayer` startet, bekommt Gelände-LOD ohne eigenen Code, sobald
`engine.commit` auf einen Stand mit dieser Seite zeigt. Objekt-LOD zum Ausprobieren:

```sh
build/fuh_tower_defense . --object-lod 3
```

### Gemessen

Level Adorf aus FuhTowerDefense (800 m, 1.449 Gebäude), Startansicht, 22.12.2026, Desktop-CPU
ohne Grafikkarte:

| | ohne LOD | Gelände (Standard) | Gelände + `--object-lod 3` |
| --- | --- | --- | --- |
| Geländedreiecke | 68.298 | 18.690 | 18.690 |
| Alle Dreiecke | 3.266.282 | 3.216.674 | 2.026.485 |
| Chunk-Daten | 199 MB | 200 MB | 454 MB |
| Chunk-Bau (Rechenzeit) | 0,2 s | 0,2 s | 5,5 s |

Chunk-Daten und Bauzeit gelten für den Chunk-Bau ohne Kollision und Straßenkorrektur.

**Ehrlich eingeordnet:** Gelände ist hier nur rund 2 % aller Dreiecke. Die meisten stecken in
Gebäudedetails, Büschen und Bäumen. Gelände-LOD allein macht dieses Level daher nicht spürbar
schneller; es hilft vor allem bei großen, feinen Geländerastern. Auf echter Grafikhardware und
dem Raspberry Pi wurde noch nicht gemessen.

## Grenzen

- **Objekt-LOD ist experimentell:** Bei vereinfachten Dächern sind Löcher und Risse sichtbar.
  Auf Geräten mit wenig Speicher aus lassen.
- **Fensterscheiben** behalten immer volles Detail, sonst leuchtet nachts kein Fenster.
- **Bäume** vereinfacht `project::simplifiedPlant`: Stamm und dicke Äste zuerst, wenige größere Blätter und neun grobe Körper in der Krone, damit niemand hindurchsieht.
- **Gebäude** behalten in der Ferne ihre Form: `StreamParams::objectLodError` begrenzt, wie weit eine Stufe Flächen verschiebt.
- **Büsche und Bäume** lassen sich so kaum vereinfachen. Dafür bietet FuhGlGraphics Instanzen
  (`instancedVegetation`), die `StreamedScene` noch nicht nutzt.
- LOD vergrößert die **Sichtweite nicht**. Chunks werden nur um die Spielfigur geladen
  (zwei Chunk-Längen), auch wenn die Strategiekamera woanders ist.
- Dinge weit weg können auf grobem Gelände leicht schweben oder einsinken.
- Der **Editor** zeichnet die Welt weiter mit vollem Detail.
- Kein MCP-Befehl, kein Prefab-Feld, keine LOD für Figuren, Epochen-Objekte und Dungeons.

## Modelle aus Spielmodulen

Einzelbilder und Mauerteile unter 3.000 Dreiecken und Animationen unter 2.000 bleiben ganz: Bei wenigen großen Flächen fehlt
sonst sichtbar etwas. Unter 20 Grad Bildwinkel (Teleobjektiv, `view:`) zeigt der Player immer die volle Stufe.
Der Player lädt jedes `runtime::Model` eines Moduls mit drei Detailstufen (`makeLodMesh`,
Verhältnis 0,5, mit Detailschutz).

Die Vereinfachung rechnet der Player nur beim ersten Start. Danach liest er `simpler.bin` aus dem Cacheordner
(`runtime::cacheDirectory`, neben den Spielständen oder `$FUHGAME_CACHE_DIR`). Ein neues Programm rechnet neu.

**Für große Mengen:** Eine Figur aus vielen Einzelteilen lässt sich automatisch kaum unter 700 Dreiecke bringen. Gib ihr dann
`ModelMesh::distant` mit: dieselben Haltungen, aus wenigen Dreiecken gebaut, eine je Bild in `frames`. Der Player zeigt sie ab etwa
20 m Entfernung. Aus einer `sculpt`-Form entsteht sie am einfachsten mit gröberem Raster: Kleinteile verschwinden dabei von selbst. Siehe [Entwickler-Doku](../entwickler.md). Nicht im Editor-Play.

Wer etwas davon ändert, passt diese Seite, `AGENTS.md` und den Hinweistext in
`src/editor/mcp.cpp` im selben PR an.

## Bepflanzte Landschaften im Editor

Ab 2.000 Bäumen und Büschen zeichnet der Editor jede Pflanzensorte vereinfacht (`clusterSimplify`, höchstens
etwa 200 Dreiecke, wo das Raster es zulässt). Der Adorfer Markt mit 13.000 Pflanzen brauchte vorher über 6 GB
Arbeitsspeicher, jetzt etwa 580 MB. Player und Spielstand sind davon nicht betroffen.
