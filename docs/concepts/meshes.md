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
- Holz, Stroh, Stein, Stoff und mehr mit Relief: `ModelMesh::materials`, siehe
  [Relief ohne Dreiecke](lod.md#relief-ohne-dreiecke-parallax-mapping).
  Der Desktop-Player nutzt diese Regeln in der Grafikstufe `high` auch bei statisch platzierten
  `mesh.model`-Modellen ohne getrennte `surface`. Dabei erhält nur die hochgeladene Renderkopie
  die Atlas-UVs; Kollisionsbox, Editor und Standardprofil bleiben unverändert. Eine Farbänderung
  über `mesh_set tint` ändert auch die Referenzfarben der Detailregeln.
  Animierte Platzierungen und Modelle mit separater `surface` behalten ihren bisherigen Fallback.
- Laternen und Fackeln: `ModelMesh::lamp` (Ort im Modell, Farbe, Stärke, Reichweite) leuchtet nachts mit.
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
| `mesh_set` | `id` und `percent` (1–100), `scale` (0,001–1000), `yaw` (Grad), `tint` (drei Farbfaktoren 0–4), `animation` (Name oder `none`), `stride` (Meter je Schrittfolge, 0 = automatisch), `marks` ([Animationsmarker](animation-marker.md)) |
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

## Modulmodelle in Bauansicht und Spieltest

![Burg, Kiste und Laternen aus FuhTowerDefense in der Bauansicht](../images/tutorial/module-models-build.png)

**Bauansicht:** Der Editor zeichnet jedes `runtime::Prop`, das ein Modul beim Spielstart anlegt, an seiner Platzierung.
Du kannst das Modell anklicken, verschieben und drehen. Dafür laufen die Systeme des Moduls nach jeder Änderung
einen Tick lang auf einer Wegwerf-Kopie des Levels (`Session::moduleProps`); Projekt und Dokument bleiben unberührt.
Props, die ein Modul erst später anlegt, fehlen. Platzierungen ohne Modell behalten ihren Würfel.

![Zombies im Editor-Spieltest](../images/tutorial/module-models-play.png)

**Spieltest:** `runtime::ModuleScene` führt `SpawnRequest`, `DespawnRequest`, `VariableRequest`, `SpendRequest` und
`Attacker` aus wie der Player. Figuren laufen mit ihrem Modell, Türme drehen sich und schießen, Besiegte fallen um.
`Obstacle` sperrt den Weg, `RoutePreview` zeigt ihn als Pfeile.
Legt das Modul eine `StrategyView` an, startet der Editor in dieser Kamera:

| Eingabe | Wirkung |
| --- | --- |
| Klick | wählt ein `PickTarget` (`Picked`) |
| WASD, Ziehen, Mausrad | schieben, drehen und neigen, zoomen |
| Buchstabentasten | gehen als `Command` an das Modul, in FuhTowerDefense etwa N |
| C | zur Figur und zurück |

Per Konsole oder MCP: `game_step {"ticks":60,"key":"n"}` und `game_step {"ticks":5,"pick":"tower-slot-1"}`. `game_state` nennt
unter `moduleModels` die gezeigten Modelle, erschienene und entfernte Figuren und Probleme.

## Grenzen

- Formänderungen ohne Knochen (Morph Targets, in Blender „Shape Keys“) und Skelette mit mehr als 256 Knochen
  bewegen sich nicht. Zwischen den Einzelbildern wird nicht überblendet.
- Jedes Bild liegt im Grafikspeicher. Für den Raspberry Pi „Polygone“ kräftig senken.
- Zusammengehörige Meshes ändert man einzeln, zum Beispiel `zombie`, `zombie-attack` und `zombie-death`.
- „Größe“ ändert nur das Aussehen, nicht Reichweiten oder Laufwege. Platzierte Meshes stoßen als Kasten an.
- Draco-komprimierte Dateien und einzelne Punkte verschieben gehen nicht. Dafür Blender benutzen und neu importieren.
- Bauansicht und Editor-Spieltest zeigen Modulmodelle ohne Detailstufen und Relieftextur. `runtime::Model`, `Lamp` und
  `Daylight` (Tageszeit, Wetter) zeigt nur der Player.
- Anders als der Player räumt der Editor Pflanzen rund um Platzierungen nicht weg, sie können Modelle verdecken.

## Optionale Übergänge für NPCs

`SpawnRequest::motion` nimmt ein gemeinsam genutztes, unveränderliches
`std::shared_ptr<const NpcMotionProfile>` an. Ohne dieses Profil bleibt
die bisherige Auswahl der Modelle und Einzelbilder unverändert.

- `walkStride` entspricht der Schrittlänge des normalen Meshes.
- `attacksFromWalk`: vollständige Angriffsclips in der Reihenfolge der
  Gangphase `i/N`. Der erste Angriff nimmt den nächsten dieser Anker.
  Er läuft auf derselben Angriffszeit wie der gewöhnliche Clip; spätere
  Angriffsrunden verwenden wieder `arriveModel`.
- `recoveryFromAttack`: kurze Rückkehrclips von der Angriffsphase
  `i/(N-1)` zur Gangpose null (bei einem Eintrag Phase null).
  `recoverySeconds` setzt deren rein visuelle Zeit; danach beginnt der
  Gangzyklus bei null. Ein neuer Angriff unterbricht diese Clips sofort.
- `deathsFromWalk` und `deathsFromAttack`: vollständige Sterbeclips nach
  demselben Ankerschema. Die bisherige Sterbezeit, Liegezeit und Abgangsregie
  ändern sich nicht. Während eines Rückkehrclips gilt das normale Sterbemodell.

Die Namen verweisen auf vorhandene Modelle mit denselben Materialien,
Maßen und Ausrüstungshaltepunkten. Leere Listen/Einträge verwenden die
normalen Clips. Ein Profil muss die tatsächliche Gang-Schrittlänge
verwenden, sonst passen die gewählten Anker nicht zur Pose. Fernkämpfer
mit `ranged.range > 0` bleiben unverändert, weil ihr Wurf mit der
Freigabe des Geschosses beginnt. Bei Mauern beginnt der erste animierte
Schlag des opt-in Profils in Phase null; die Schadenslogik bleibt gleich.

`NpcMotionState` ist die gemeinsame, vom Grafik-Kontext unabhängige
Zustandswahl für Player und Editor-Spieltest. Es gibt pro Figur weiterhin
genau ein Modellbild pro Takt, kein Skinning, keine Vertex-Interpolation
und keinen zusätzlichen Zeichenaufruf pro Figur. Mehr verschiedene
vorgefertigte Bilder können jedoch die Zahl der Instanzgruppen und
den Speicherbedarf erhöhen. Die Übergänge sind eine Annäherung an die
Quellpose; ein Anker ersetzt kein exaktes Laufzeit-Blending.

Routineänderung: Auswahl bereits vorhandener Einzelbildanimationen
und Zeitsteuerung mit einem endlichen Zustandsautomaten; kein neues
Animations-/Renderverfahren, keine neue Abhängigkeit oder fremder Inhalt.

Tests: `runtime_npc_motion` (Phasen, Auswahl, Unterbrechung, Rückfall,
Slot-Reuse, Messung der reinen Auswahl bei 200 simulierten Figuren),
`editor_module_scene` (echte editorseitige Spawn-, Mauer-, Rückkehr-
und Sterbeabläufe auch mit Profil). Ein vollständiger Grafikbenchmark
gehört separat zur Abnahme des jeweiligen Spiels.
