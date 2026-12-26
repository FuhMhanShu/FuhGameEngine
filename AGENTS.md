# Anleitung für KI-Helfer (alle Modelle)

Diese Datei gilt für jede KI, die an FuhGameEngine arbeitet: Claude, Codex/GPT, Gemini,
Copilot, Mistral, Cursor und andere. `CLAUDE.md`, `GEMINI.md` und
`.github/copilot-instructions.md` verweisen nur hierher. Regeln bitte nur hier ändern.

## Die Engine bleibt allgemein

FuhGameEngine kennt kein einzelnes Spiel. **Bilder, Modelle, Schriften, Texte, Namen und Zahlen eines Spiels gehören in dessen Repo**, nie als
fester Code hierher. Braucht ein Spiel etwas Neues, baue eine abstrakte Schnittstelle mit neutralem Standardwert, die auch andere Spiele und
Anwendungen nutzen können, und dokumentiere sie in [Schnittstellen für Spiele](docs/concepts/spiel-schnittstellen.md).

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

Worauf du achten musst:

- **Zu viele Dreiecke:** Auflösung klein halten, für NPC-Teile etwa 8–16.
- **Zu dünne Teile:** Was dünner als eine Rasterzelle ist, kann verschwinden. Körperteile
  einzeln erzeugen und jede neue Form mit einem Bild prüfen.

Wichtig: CSG gibt es bisher **nur in C++**. Der Editor hat dafür noch keinen MCP-Befehl
und kein Prefab-Feld. Erfinde keine; `tools/list` zeigt, was es wirklich gibt.

## Struktur kommt aus Texturen, nicht aus Dreiecken

Fugen, Maserung, Stroh, Dellen und Spurrillen gehören nicht ins Mesh. Nimm einfache Körper und gib den Farben mit
`ModelMesh::materials` ein Material: Die Engine legt Parallax und Normal Map darüber
([Relief ohne Dreiecke](docs/concepts/lod.md#relief-ohne-dreiecke-parallax-mapping)). CSG nur, wenn eine Form
wirklich Ausschnitte oder weiche Übergänge braucht.

## Zu viele Polygone: `reduceMesh` nutzen

`#include <fuhgl/render/simplify.hpp>`, Namensraum `fuhgl::render`:
`MeshData leicht = reduceMesh(meshData);`. Das entfernt Dreiecke, die man kaum sieht, und schützt
Form, Farben, harte Kanten und UVs. Eine Zielzahl ist nicht nötig. Einmal beim Laden aufrufen, nie
in jedem Bild. Einstellungen und Messwerte: [LOD](docs/concepts/lod.md#polygone-reduzieren).
Für platzierte Epochen-Objekte gibt es den MCP-Befehl `prop_set_detail` (`id`, `percent` 5–100) und
im Editor den Regler „Polygone“. Für alle anderen Meshes eines Projekts gilt der nächste Abschnitt.

## Meshes eines Spiels ansehen, ändern, importieren

Es gibt eine fertige Mesh-Bibliothek ([Meshes](docs/concepts/meshes.md)): `mesh_list`, `mesh_import` (GLB/glTF),
`mesh_set`, `mesh_reset`, `mesh_remove`, `mesh_place`, dazu der Editor-Reiter „Meshes“. Spielmodule melden ihre
Modelle über `NativeModule::models` an. Baue keinen zweiten Importer und kein eigenes Format.
Knochenanimationen werden beim Import zu Einzelbildern (`importGltfModel`). Für animierte Gegner dieselbe Datei
je Mesh importieren (`zombie`, `zombie-attack`, `zombie-death`); Morph Targets gehen nicht.

## Detailstufen (LOD): schon vorhanden, nicht neu bauen

Entfernte Dinge werden mit weniger Dreiecken gezeichnet. Dafür gibt es zwei fertige Systeme:

- **Einzelne Meshes** (FuhGLCore, `#include <fuhgl/render/simplify.hpp>`):
  `LodMesh lod = makeLodMesh(meshData, 3, 0.35f);`, dann `component.addLodMesh(lod)` statt
  `addMesh`. Der Renderer wählt die Stufe nach Abstand. `lod` muss länger leben als der Knoten.
  Ohne Grafikkontext: `buildLodChain(...)`. Passt auch zu CSG-Meshes.
- **Landschaften** (`#include <fuhgame/physics/streamed_scene.hpp>`): `physics::StreamedScene`
  mit `physics::LandscapeLod{gelaende, objekte}`. Der Player nutzt es schon: Gelände-LOD ist
  Standard. `--object-lod 2|3` schaltet Gebäude und Pflanzen dazu (experimentell, unter OpenGL 3.3 schon an).
  Spiele wie FuhTowerDefense bekommen das über `host::runPlayer` ohne eigenen Code.

**Vor dem Einsatz lesen:** [LOD](docs/concepts/lod.md) mit Messwerten und Grenzen.
Kollision und Spiellogik nutzen immer das volle Detail, nie eine LOD-Stufe.
Es gibt keinen MCP-Befehl und kein Prefab-Feld für LOD. Erfinde keine.

## Grafik: zuerst nachsehen, was FuhGlGraphics schon kann

Bevor du Details ins Mesh baust oder einen Effekt schreibst, prüfe `render/`, `procedural/` und
`weather/` in FuhGlGraphics. Schon angebunden sind Parallax-Relief für Wände, Dächer und Modelle
([LOD](docs/concepts/lod.md#relief-ohne-dreiecke-parallax-mapping)) sowie Wind, Gras, dichte
Vegetation und Tiere ([Landschaft](docs/concepts/levels.md#landschaft-pflanzen-wind-tiere-epoche)).

## Klänge und Musik: nur Namen und Dateien

Ein Spiel nennt Klänge in `audio.json`, die Engine spielt sie zum Geschehen ab ([Klänge und Musik](docs/concepts/audio.md)). Kein eigener Mixer und
keine Klänge eines Spiels in der Engine. Prüfen mit `--audio DATEI.wav` und der Ausgabezeile `Cues:`.
Neue Klänge und Musik erzeugt der MCP-Befehl `audio_generate` aus einem Rezept und misst sie gleich ([Anleitung](docs/concepts/audio-erzeugen.md)). Lass den
Menschen das Ergebnis mit `audio_play` hören, Messwerte ersetzen kein Ohr.

## Kurz zum Projekt

- C++17 und OpenGL. FuhGameEngine baut auf FuhGlGraphics auf, das auf FuhGLCore aufbaut.
  Prüfe erst, ob es eine Funktion dort schon gibt.
- Bauen und testen: [Entwickler-Seite](docs/entwickler.md)
- Den Editor per MCP steuern: [Tutorial 10](docs/tutorials/10-befehle.md)
- Schone die Hardware: Zielgeräte sind auch ältere PCs und der Raspberry Pi.
- Dokumentiere jede Änderung im selben PR: Konzeptseite in `docs/concepts`, Nachweis in
  [traceability.md](docs/traceability.md) und bei neuen Funktionen die passende Übersicht.
