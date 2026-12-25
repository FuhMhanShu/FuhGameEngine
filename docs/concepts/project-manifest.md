# Projektmanifest v2 (M3)

Editor und Player verwenden denselben Headless-Loader aus
`<fuhgame/project/manifest.hpp>`. Ein Projekt ist ein Verzeichnis, keine
Anwendung und kein Engine-Quellbaum. Der Dateiname lautet `project.json`.

```json
{
  "formatVersion": 2,
  "projectId": "my-game",
  "name": "Mein Spiel",
  "engineVersion": "0.1.0",
  "startLevel": "levels/start.json",
  "modules": ["inventory"],
  "assets": [
    {"id": "stone-wall", "path": "assets/Stone Wall.fasset"},
    {"id": "medieval-crate-3", "path": "prefabs/props/medieval-crate-3.json",
     "category": "kisten", "tags": ["medieval", "crate"]}
  ]
}
```

- **Spiele aus mehreren Leveln** (nur Version 2, optional): `levels` ist die Liste weiterer
  spielbarer Level neben `startLevel` (höchstens 256, keine Doppelten, nur mit `startLevel`),
  `game` der Pfad des Spiel-Dokuments (`game.json`: spielweite Werte, Gegenstände, Regeln),
  `audio` der des [Klang-Dokuments](audio.md) (`audio.json`).
  Beide werden nur geschrieben, wenn gesetzt. Siehe [Spiel über mehrere Level](game-world.md).
- **Version 2** ergänzt je Asset die optionalen Felder `category` (kurze ID,
  höchstens 32 Zeichen) und `tags` (höchstens 12 eindeutige IDs). Sie dienen nur
  dem Finden im Asset-Browser. Eine Datei in Version 1 wird weiter geladen und im
  Speicher auf Version 2 gehoben (ohne Kategorien); gespeichert wird immer
  Version 2. Version 1 darf die neuen Felder nicht enthalten.
- Ohne `category` gilt die Art der Datei: `ton` (.wav, .ogg, .sound.json),
  `effekte` (`.vfx.json`, siehe [VFX-Assets](effect-definition.md)),
  `physik` (`prefabs/game/`), `props` (`prefabs/props/`), `bausteine` (andere
  Prefabs), `bild`, `karte` oder `sonstiges`. Neue Dinge (`prop_create`) bekommen
  `moebel`, `tueren`, `werkzeug`, `kisten` oder `lampen` plus die Tags Epoche und Art.
- Alle anderen Felder sind verpflichtend. Ein leeres Projekt nutzt `null` für
  `startLevel` und leere Arrays für `modules` und `assets`.
- Die explizite Formatversion ist unabhängig von der Engine-Version. Andere
  Formatversionen (außer 1 und 2), unbekannte Felder und doppelte JSON-Schlüssel
  werden abgewiesen.
- Projekt-, Modul- und Asset-IDs sind stabile, vom Aufrufer vergebene IDs
  (1–128 Zeichen aus `a-z`, `0-9`, `-`, `_`, `.`; nicht `.` oder `..`).
  Modul- und Asset-IDs müssen jeweils eindeutig sein. Modul-IDs sind keine
  Ladeanweisungen. Seit TD-01A wählen IDs mit dem Präfix `native.` explizit
  verlinkte, im Host registrierte Module aus; andere IDs bleiben Metadaten.
  [Native Gameplay-Module](native-modules.md).
- Name und Engine-Version sind nichtleere UTF-8-Strings. Die Engine-Version
  ist Metadatum, noch keine automatische Kompatibilitätsprüfung.
- V1 verwendet bewusst portable ASCII-Dateipfade mit `/` als Trennzeichen.
  Erlaubt sind Buchstaben, Ziffern, Leerzeichen, Punkt, Bindestrich und
  Unterstrich. Absolute Pfade, Laufwerks-/UNC-Pfade, leere Komponenten,
  `.`/`..`, Windows-Gerätenamen, abschließende Punkte/Leerzeichen und
  doppelte Assetpfade (case-insensitive) werden abgewiesen.
- `validateReferences` prüft, dass Startlevel und Assets existierende reguläre
  Dateien innerhalb des kanonischen Projektverzeichnisses sind. Symbolische
  Links, die aus dem Projekt hinausführen, werden abgewiesen. Die eigentliche Level-Dateistruktur wird mit [Level v1](levels.md) und
  die Prefab-Struktur mit [Prefab v1](prefabs.md) separat validiert.
- Die Manifestgröße ist auf 1 MiB begrenzt.

- **Meshes** (nur Version 2, optional): `meshes` hält importierte Modelle und Änderungen an Modellen der
  Spielmodule, siehe [Meshes](meshes.md#speicherformat).

## Verwendung

```cpp
#include <fuhgame/project/manifest.hpp>

fuhgame::project::Manifest project;
project.projectId = "my-game";
project.name = "Mein Spiel";
project.engineVersion = "0.1.0";
std::string error;
// Das Projektverzeichnis muss bereits existieren.
if (!fuhgame::project::saveManifest("MyGame", project, error)) {
    // Fehler anzeigen, nicht stillschweigend ignorieren.
}
```

`loadManifest` und `decodeManifest` lassen den vorherigen Projektzustand bei
Fehlern unverändert. `validateReferences` ist absichtlich getrennt: Der Editor
kann ein syntaktisch gültiges Projekt mit fehlenden Dateien öffnen und
reparierbare Fehler anzeigen; Play/Export dürfen erst nach erfolgreicher
Referenzprüfung folgen. `saveManifest` validiert vor dem Schreiben, benutzt
eine eigene temporäre Datei und ersetzt das Manifest erst nach erfolgreichem
Schreiben. Ein verlinktes `project.json` wird nicht gelesen oder überschrieben.
Die Pfadprüfung schützt nicht gegen konkurrierende Manipulationen am
Dateisystem zwischen Prüfung und Nutzung; sie ist keine Sicherheits-Sandbox.
Es werden weder Assets geändert noch Module ausgeführt. Eine harte
Crash-Durability-Garantie (fsync) ist noch nicht Bestandteil der API.

`project_manifest` prüft leere und gefüllte Projekte, deterministischen
JSON-Roundtrip, Speichern/Ersetzen/Laden, ungültige Daten und Pfade, fehlende
Referenzen, symbolische Links (soweit das OS sie zulässt) und den Erhalt des
vorherigen Zustands. Der installierte Paket-Consumer verwendet dieselbe API.

Das ist die erste Teilabnahme von ED-8, kein fertiger Editor. Die Headless-
Bausteine [Prefabs v1](prefabs.md) und [Level v1](levels.md) ergänzen inzwischen
Szenenbindung, AssetDatabase-Importdaten und das Laden des Startlevels.
Projektbrowser, vollständiger Import-Workflow, Engine-Kompatibilitätsregeln
sowie Play/Stop bleiben offen.

## Entwicklungsnachweis M3.1

![Tatsächlich ausgeführter Manifest-Roundtrip](../images/m3-project-manifest.png)

[Originalausgabe](../images/m3-project-manifest.txt). Die PNG-Datei zeigt die
Ausgabe der tatsächlich ausgeführten Demo, keine Editor-Oberfläche. Erneute
Aufnahme: siehe [Reproduktion](prefabs.md#reproduktion-der-entwicklungsnachweise).
