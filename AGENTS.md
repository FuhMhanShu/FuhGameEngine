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

## Schutzrechte, Herkunft und kommerzielle Nutzung — verbindlich für alle KI-Helfer

Ziel ist eine kommerziell nutzbare, eigenständige Software mit nachvollziehbarer Herkunft. Diese Regeln gelten für eigenen und KI-generierten Code, Shader, Algorithmen, Assets, Build-Werkzeuge, Bibliotheken, Beispiele und Abhängigkeiten. Sie gelten zusätzlich zu den bestehenden Architektur-, Test- und Dokumentationsregeln. Eine technische Vorprüfung ist keine rechtliche Freigabe (Freedom to Operate, FTO).

### 1. Vor der Implementierung: Prüfbedarf bestimmen

- Bei neuen oder wesentlich geänderten technischen Verfahren, insbesondere Rendering, Beleuchtung (Voxel-GI, HBAO, Raytracing), TAA, Upscaling, Culling, Kompression/Codecs, prozeduraler Generierung, Animation, Physik und GPU-Optimierungen: zuerst vorhandenen Code und die technische Literatur prüfen, dann eine gezielte Patentrecherche durchführen, **bevor** die Methode integriert wird. Gilt auch für neue Varianten, die eine KI vorschlägt.
- Bei bekannten Standardverfahren oder Routineänderungen (Bugfix, Refactoring, UI, Tests ohne neues Verfahren) genügt eine kurze nachvollziehbare Begründung; nicht jede kleine Änderung braucht eine neue Vollrecherche. Bei Unsicherheit vertieft prüfen. Wiederverwendung einer früheren Prüfung setzt unveränderte Methode, Version, Märkte und einen ausreichend aktuellen Rechtsstand voraus.
- Unabhängig davon stets prüfen, ob fremder Code, Shader, Modelle, Texturen, Fonts, Audio, Geodaten, SDKs oder andere Inhalte hinzugefügt oder deren Version, Lizenz oder Verteilung geändert werden. Herkunft und Nutzungsrechte sind unverzichtbar.

### 2. Patentrecherche und technische Abgrenzung

- Suche nach Funktionsprinzip, wesentlichen Merkmalen, Synonymen, englischen Fachbegriffen, Patentfamilien und relevanten Patentinhabern. Beginne mit Deutschland (DPMA), europäischen Patenten (EPA) und USA (USPTO); berücksichtige zusätzlich die tatsächlichen Zielmärkte und Vertriebswege. Bei einem weltweiten Store-Release sind weitere Länder nicht automatisch abgedeckt.
- Nutze insbesondere [DPMAregister](https://register.dpma.de/DPMAregister/), [Espacenet](https://worldwide.espacenet.com/), das [Europäische Patentregister](https://register.epo.org/), [USPTO](https://www.uspto.gov/patents/search) und [WIPO PATENTSCOPE](https://patentscope.wipo.int/). Suchmaschinen und wissenschaftliche Veröffentlichungen dürfen die Suche ergänzen, ersetzen aber nicht die Anspruchs- und Rechtsstandsprüfung.
- Lies die relevanten unabhängigen Patentansprüche und bei Bedarf abhängige Ansprüche. Vergleiche die Merkmale mit der konkreten Implementierung (Datenstrukturen, Shader, Schritte, Schnittstellen). Ein ähnlicher Titel oder dieselbe Technologiebezeichnung ist keine ausreichende Begründung für eine Verletzung oder Entwarnung.
- Prüfe pro relevanter Patentfamilie, wo ein Schutzrecht erteilt, anhängig, erloschen oder noch unklar ist und ob es im jeweiligen Zielmarkt wirkt. Insbesondere nationale Wirksamkeit europäischer Patente prüfen. Eine Anmeldung ist nicht mit einem erteilten Patent gleichzusetzen. Keine Treffer bedeuten nicht, dass keine Rechte existieren; unveröffentlichte Anmeldungen und Suchlücken bleiben möglich.
- Bekannte Publikationen, eigenständige Implementierung, KI-generierter Code, alte Algorithmen oder eine permissive Softwarelizenz sind für sich allein kein Nachweis der Patentfreiheit. Keine rechtlichen Garantien abgeben und keine angeblichen Quellen, Prüfungen oder Freigaben erfinden.

### 3. Entscheidung und Eskalation vor Integration

- **Keine konkrete Kollision in der Vorprüfung erkennbar:** die dokumentierte, eigenständige Variante kann technisch umgesetzt werden; die Aussage ist ausdrücklich vorläufig.
- **Unklarer oder relevanter Treffer, fehlender Recherchezugang oder nicht prüfbarer Rechtsstand:** den Eigentümer unverzüglich informieren. Eingrenzen, welche Merkmale offen sind; eine funktional gleichwertige, unabhängig recherchierte Alternative vorschlagen. Keine ungeprüfte Variante als produktionsreif integrieren, aktivieren oder verteilen.
- **Plausibler Anspruchstreffer oder ungeklärte Nutzungsrechte:** nicht übernehmen oder ausliefern; die betroffene Änderung zurückstellen und Rechteklärung bzw. eine Prüfung durch einen qualifizierten Patentanwalt/Rechtsanwalt empfehlen. Ein technischer Unterschied ist keine verbindliche rechtliche Bewertung.
- Experimente nur nach Abstimmung und getrennt vom kommerziellen Release (z. B. getrenntes Build-Target, isolierter, bei ungeklärten Rechten nicht öffentlicher Entwicklungszweig und getesteter Fallback). Die Auslieferung ungeklärter Verfahren einschließlich eingebetteter Shader, Binärdateien und Assets muss ausgeschlossen werden; ein standardmäßig ausgeschalteter Schalter reicht dafür allein nicht. Keine bestehende Funktion pauschal löschen oder reduzieren; Alternativen und Auswirkungen mit dem Eigentümer abstimmen.

### 4. Lizenz- und Herkunftsprüfung

- Verwende bevorzugt eigenständig implementierten Code oder nachweislich kompatible permissive Lizenzen (z. B. MIT, BSD, zlib, Apache-2.0), jeweils anhand der tatsächlichen Lizenz der konkreten Version überprüfen. Bei Apache-2.0 und anderen Lizenzen auch Patentklauseln, NOTICE und weitere Pflichten beachten. Keine Lizenz als pauschale Patentfreigabe behandeln.
- Version/Commit, Upstream-Quelle, Lizenz/SPDX-Kennung soweit verfügbar, Copyright, erforderliche Notices, transitive Abhängigkeiten und Umfang der Verteilung (statisch/dynamisch, Build-Zeit/Laufzeit, SDK/Assets) dokumentieren. Lizenztexte und Credits im bestehenden Inventar pflegen; bei Bedarf SBOM/Lizenzscanner verwenden und Ergebnisse manuell prüfen.
- Bei Copyleft, nichtkommerzieller oder unbekannter Lizenz, proprietären SDKs, Codec-/Patentpoolbedingungen oder nicht nachweisbaren Asset-Rechten: vor der Übernahme den Eigentümer und gegebenenfalls einen Rechtsberater einbeziehen. Keine Rechte stillschweigend annehmen, keine fremden proprietären Implementierungen oder Assets rekonstruieren, keine Lizenzhinweise entfernen. Die repositoryeigenen Lizenztexte bleiben unverändert, sofern nicht ausdrücklich anders beauftragt.
- KI-generierte Ergebnisse ebenfalls auf auffällige Übereinstimmungen, fremde Lizenzhinweise, Abhängigkeiten und Herkunft prüfen. Herkunft eines externen Bausteins nicht als eigene Entwicklung ausgeben. Keine vertraulichen Projektinhalte an externe Recherche- oder Analyse-Dienste übertragen.

### 5. Nachweis und kommerzielle Release-Freigabe

- Für jede prüfpflichtige Änderung einen technischen Nachweis führen: Datum, Repository/Commit und betroffene Dateien, Verfahren/Version, Zielmärkte, tatsächlich verwendete Quellen und Suchbegriffe, relevante Patentnummern/Ansprüche mit Rechtsstandsquelle, Merkmalsvergleich, Lizenzprüfung, offene Punkte, gewählte Variante, Tests/Fallback und nächste Prüfschritte. Bei Routineänderung "nicht prüfpflichtig" begründen.
- In PR/ADR nur sachliche, nicht vertrauliche Verfahrens- und Lizenznachweise und den Prüfstatus festhalten. Detaillierte potenzielle Anspruchskollisionen, rechtliche Bewertungen, vertrauliche Kommunikation und unveröffentlichte Erfindungen dem Eigentümer über einen nicht öffentlichen Kanal melden; nicht ins öffentliche Repository oder öffentliche Issues schreiben. Eine fehlende Prüfung ausdrücklich als offen markieren.
- Vor kommerziellem Release (auch Update, DLC, SDK oder Weitergabe): die exakten auszuliefernden Versionen aller eigenen und fremden Komponenten, Binärdateien, eingebetteten Shader, Assets, Codec-Nutzung und Zielmärkte erneut abgleichen; Lizenzinventar, Notices, SBOM soweit vorhanden sowie offene Prüfpunkte prüfen. Bei ungeklärtem Risiko die betroffene Auslieferung blockieren und mit dem Eigentümer eine geprüfte Alternative oder fachkundige Rechteklärung vereinbaren. Keine eigenmächtige kommerzielle Freigabe; der Eigentümer entscheidet nach angemessener fachlicher Prüfung. Tests und Builds ersetzen diese Prüfung nicht.

### Anwendung in FuhGameEngine

- Vor neuen Engine-Verfahren die Wiederverwendung bereits vorhandener Abstraktionen in FuhGlGraphics/FuhGLCore prüfen; deren exakte Versionen, Rechte und Prüfergebnisse nachvollziehen, nicht ungeprüft auf die Engine übertragen.
- Bei Änderungen an Player, Profilen, Plug-ins, Codecs oder Asset-Import prüfen, welche Implementierung tatsächlich standardmäßig oder optional nutzbar ist und welche Komponenten verteilt werden. Lizenzinventar: [THIRD_PARTY.md](THIRD_PARTY.md), [LICENSING.md](LICENSING.md), `licenses/`.
