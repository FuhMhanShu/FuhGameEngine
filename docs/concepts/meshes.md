# Meshes eines Spiels: ansehen, ändern, importieren

Der Reiter **Meshes** im Editor zeigt alle 3D-Modelle eines Projekts:

- **aus dem Spiel:** Modelle, die ein natives Spielmodul in C++ baut (etwa Zombie und Turm in FuhTowerDefense)
- **importiert:** eigene GLB-Dateien

Beide lassen sich ändern. Editor, Spieltest und Player benutzen dieselbe Klasse
`project::MeshLibrary` (`<fuhgame/project/mesh_library.hpp>`), also sieht das Spiel aus wie die Vorschau.

![Reiter Meshes mit einem importierten Modell](../images/tutorial/meshes.png)

## Spielmodul anmelden

```cpp
module.id = "native.tower-defense";
module.models = [] {                       // std::vector<project::ModelMesh>
    return std::vector<fuhgame::runtime::Model>{{"zombie", zombieBilder(), 1.1f}, {"tower", {turm()}, 0.f}};
};
```

- Der Name ist die stabile ID (Kleinbuchstaben, Ziffern, `-`, `_`, `.`) und im ganzen Projekt eindeutig.
- Die Funktion läuft erst, wenn jemand Meshes braucht, danach liegt das Ergebnis im Speicher. Sie
  braucht keinen Grafikkontext und muss immer dasselbe liefern.
- Mauerwerk mit Relief: `ModelMesh::surface` und `surfaceMaterial`, siehe
  [Parallax Mapping](lod.md#relief-ohne-dreiecke-parallax-mapping). Der Editor zeigt es ohne Textur in der Durchschnittsfarbe.
- Der Player lädt diese Meshes von selbst. Ein eigenes System, das `runtime::Model` in die Registry
  legt, ist nur noch für Modelle nötig, die erst im Spiel entstehen. Auch für sie gelten Änderungen mit
  demselben Namen, der Editor kann sie aber nicht anzeigen.
- Den Editor startet das Spiel über seinen eigenen Host (`host::runEditor` mit demselben Katalog).
  Der allgemeine `fuhgame_editor` kennt den C++-Code des Spiels nicht.

## Befehle (Konsole und MCP)

| Befehl | Zweck |
| --- | --- |
| `mesh_list` | alle Meshes mit Herkunft (`module`, `import`, `replaced`), Dreiecken, Bildern, Größe und Änderungen |
| `mesh_import` | `path` einer `.glb`/`.gltf` im Projektordner, optional `id` und `animation`. Mit der ID eines vorhandenen Meshes ersetzt die Datei dieses |
| `mesh_set` | `id` und `percent` (1–100), `scale` (0,001–1000), `yaw` (Grad), `tint` (drei Farbfaktoren 0–4), `animation` (Name oder `none`), `stride` (Meter je Schrittfolge, 0 = automatisch) |
| `mesh_reset` | Änderungen verwerfen; ein ersetztes Spiel-Mesh ist danach wieder das Original |
| `mesh_remove` | importiertes Mesh aus dem Projekt nehmen (nicht, solange es im offenen Level steht) |
| `mesh_place` | als Prefab `mesh-<id>` mit der Komponente `mesh.model` ins Level stellen |

Alle Änderungen sind mit Rückgängig umkehrbar und werden mit `project_save` gespeichert. Dateien, die ein
Import kopiert hat, bleiben wie bei `geo_import` auf der Platte.

Befehle nehmen nur Dateien aus dem Projektordner. Nur die Oberfläche holt Dateien von außen: Pfad
eintragen oder die Datei ins Fenster ziehen. Sie wird nach `assets/models/` kopiert, nie überschrieben.

## Speicherformat

Optionales Feld `meshes` in `project.json` (Version 2). Nur Abweichungen stehen darin:

```json
"meshes": [
  {"id": "zombie", "percent": 40, "tint": [1.2, 1, 1]},
  {"id": "baum", "file": "assets/models/baum.glb", "scale": 2},
  {"id": "zombie-attack", "file": "assets/models/figur.glb", "animation": "Attack"}
]
```

Ohne Änderungen fehlt das Feld. Ältere Engine-Stände lehnen ein Projekt mit diesem Feld ab. Der Export
nimmt die Dateien mit. Fehlt eine Datei, öffnet das Projekt trotzdem: Der Editor zeigt einen Platzhalter
und `mesh_list` nennt das Problem.

## Was der Import macht

- Alle Teile der Datei werden ein Mesh, auf dem Boden, mittig, Blick nach −Z.
- Materialfarben und Farbtexturen werden in Vertexfarben umgerechnet. Feine Texturen verlieren dabei Details.
- Fehlen Normalen, wird flach schattiert. Höchstens 2 Millionen Dreiecke.

## Animationen

Knochen- und Knotenanimationen rechnet der Import in 12 bis 24 Einzelbilder um. Das ist dasselbe Format wie
bei den Modellen der Spielmodule, deshalb laufen sie im Player ohne Zusatzcode.

![Importierter Läufer als Zombie in FuhTowerDefense](../images/tutorial/meshes-animation.png)

- **Welche Animation?** Enthält die Datei mehrere, wählt `mesh_import` nach dem Namen des Meshes
  (`zombie-attack` → „Attack…“, `zombie-death` → „Death…“), sonst die erste. Der Knopf „Animation“ schaltet weiter.
- **Figur ersetzen:** Dieselbe Datei je Mesh einmal zuordnen, also `zombie`, `zombie-attack` und `zombie-death`.
- **Laufen:** Bewegt sich die Figur in der Datei vorwärts, bleibt sie im Spiel auf der Stelle, und der Weg wird
  zur Schrittlänge. Läuft sie schon auf der Stelle, gilt die Schrittlänge des ersetzten Meshes. Rutschen die
  Füße, hilft der Regler „Schritt“.
- **Zyklus oder einmalig:** Endet eine Animation in ihrer Anfangspose, läuft sie nahtlos im Kreis. Sonst
  gehört die Endpose dazu, etwa beim Umfallen.
- **Hingestellte Meshes** spielen ihre Animation in Player und Spieltest ab. Beim Bearbeiten stehen sie still.
- Alle Bilder zusammen dürfen 4 Millionen Punkte haben. Größere Modelle bekommen weniger Bilder.

## Importierte Figuren im Spielmodul

Ein natives Modul nennt importierte Meshes beim Namen, genau wie seine eigenen: in `SpawnRequest`
(`model`, `deathModel`, `arriveModel`), `Prop` und `Attacker`. Ein neuer Gegner braucht so keinen
Modellcode, nur Einträge in `meshes` und ein Prefab mit `npc.agent`. Der Player lädt importierte Meshes
beim Levelstart; steht eines schon im Level, erst wenn das Modul es verlangt. Bei neuen Figuren die Schrittlänge (`stride`) selbst angeben.
Beispiel: Runner und Tank in FuhTowerDefense.

## Grenzen

- Formänderungen ohne Knochen (Morph Targets, in Blender „Shape Keys“) und Skelette mit mehr als 256 Knochen
  bewegen sich nicht. Zwischen den Einzelbildern wird nicht überblendet.
- Jedes Bild liegt im Grafikspeicher. Für den Raspberry Pi „Polygone“ kräftig senken.
- Zusammengehörige Meshes ändert man einzeln, zum Beispiel `zombie`, `zombie-attack` und `zombie-death`.
- „Größe“ ändert nur das Aussehen, nicht Reichweiten oder Laufwege. Platzierte Meshes stoßen als Kasten an.
- Draco-komprimierte Dateien und einzelne Punkte verschieben gehen nicht. Dafür Blender benutzen und neu importieren.
- Im Editor-Spieltest erscheinen Modelle aus dem Spielmodul weiterhin nicht, nur platzierte Meshes.
