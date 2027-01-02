# FuhGameEngine – Roadmap M0–M10

Stand: 29.12.2026. **Universelle Spieleentwicklungsumgebung**, nicht ein einzelnes Spiel.
Die Anforderungs-IDs und Prioritäten in [requirements.md](requirements.md) bleiben maßgeblich.
Eine Etappe kann teilweise umgesetzt sein, ohne sämtliche Ziele erreicht zu haben.
Die [Nachweisübersicht](traceability.md) trennt vorhandene Tests von geplanten Abnahmen.

## FPS-Bausteine

- M4/M8: [Blickabfrage](concepts/eye-aim.md) für native Module; Test für Verdeckung/Entfernung, Player-Integration. Eingabe, Feedback und Editor-Parität sind separate Schritte.

## Reihenfolge und Lieferkriterien

| Etappe | Ergebnis | Abnahme |
| --- | --- | --- |
| M0 · Gerüst | C++17, CMake-Paket, gepinnte Bibliotheken und CI | Externes Spiel findet und linkt das installierte SDK; Windows, Linux x64/ARM64, macOS |
| M1 · Laufzeit | Application, Fixed Step, Eingabe, Logging, JSON-Konfiguration, RNG | Gleiches Bewegungsresultat bei verschiedenen Frameraten; Headless-Test |
| **M2 · Begehbare Welt** | ECS, statische Kollision/BVH, Streaming, Character Controller, einfache Kamera und Figur | Rampe, Stufe, Brücke und Wand ohne Durchfallen; lokaler GL-3.1-Smoke und Pi-5-Prüfung |
| **M3 · FuhGameEditor** | Projektmanifest, Asset-Import, Prefabs, Szenen, Level-Generator/Overrides, Startlevel, Play/Pause/Stop, Inspector, Undo | Leeres Projekt → zwei Räume aus Modulen oder Seed → Spawn/Kamera → Play → Save/Reload; Projektdateien bleiben nach Stop unverändert |
| M4 · Laufzeitbausteine | dynamische Körper, Trigger, Raycasts, Kamera (Iso/Ego/Third), Input-Kontexte, Audio, Debug | Ball/Objekt fällt und kollidiert, Trigger löst einmal aus, Controller/Kamera wechseln, Sound spielt; Editor-Parameter |
| M5 · Logik | Native Gameplay-API, typisierter Logikgraph, Timer/Events, Debugger, registrierte Knoten | Schalter/Tür/Timer ohne C++-Änderung erstellen; gleiche Ereignisse Headless, Play und Player |
| M6 · Navigation/KI | Navmesh/Grid für statische Levels und Chunks, Klick-Bewegung, Steuerung, NPCs, Verhalten | Dungeonraum und Seed-Welt navigierbar; Pfad um Wand und durch Tür; deterministischer Verhaltenstest |
| M7 · Fach-Editoren | Animation/Marker/IK, UI-Layouts, universeller VFX-/Audioeditor (mehrschichtige visuelle Effekte) | HUD skaliert, Angriff blendet und feuert Marker; Feuer, Zauber und frei gestaltete Effekte im Editor konfigurieren, speichern und im Player auslösen |
| M8 · Gameplay-Module | Fähigkeiten, Attribute, Ausrüstung, Beute, Kampf, Dialoge/Quests/Encounter ([QE-01–QE-16](#qe)), weitere Genre-Bausteine | Eigenständige isometrische Dungeon-RPG-Referenz mit eigenem Inhalt; keine RPG-Abhängigkeit im Engine-Kern |
| M9 · Persistenz/Netzwerk | Versionierte Spielstände, Snapshots, Migrationen, optionale Koop-/Netzwerkadapter | Save/Load-Roundtrip mit Inventar, Dungeon und authored Level; Netzwerk optional, Einzelspieler funktioniert alleine |
| M10 · Auslieferung | Projektvorlagen, Build-/Export-Panel, Cook, Player, Releases, Genre-Demos | Aus Editor exportiertes Spiel startet ohne Editor oder Quell-Assets; reproduzierbare Builds, Tier-Tests und Lizenzhinweise |

## Lieferstrategie

- M0/M1 haben lauffähige Grundlagen; Restanforderungen bleiben offen. M2 wird abgeschlossen,
  sobald die Engine- und Pi-5-Prüfungen belegt sind.
- **Raspberry Pi 4: sehr niedrige Priorität** (Stand 18.12.2026). Der Pi 5 ist die ARM-Referenz
  und Abnahmegerät für Tier L. Pi-4-Arbeiten (Spike, Messungen, Abnahme) werden nur nebenbei
  oder gar nicht erledigt; sie blockieren keine Etappe und werden eventuell gestrichen.
- M3 startet mit einem kleinen vollständigen Authoring-Workflow. Kein monolithischer
  Editor-Neubau. Der erste Player kann dieselbe Runtime aus einer Projektdatei starten,
  zunächst als Entwicklungs-Build; vollständige Paketierung folgt in M10.
- Ab M3 entwickelt jede neue konfigurierbare Runtime-Funktion gleichzeitig Schema,
  Validierung, Headless-Tests und eine angemessene Editor-Oberfläche. Spezialisierte
  Werkzeuge folgen in M5/M7/M8.
- Grafik-/Content-Grundlagen (Meshgeneratoren, Dungeonmodule, historische Objektsets,
  Materialien, Vorschau) gehören zu FuhGlGraphics. Spielregeln, Gameplay-Entities,
  Prefabs, Navigation und Editor-Orchestrierung zur Engine. Upstream-Anforderungen
  sind in [Abschnitt 8](requirements.md#8-anforderungen-an-fuhglgraphics-upstream) erfasst.
- Komplexe Formen wie NPCs entstehen bevorzugt mit der vorhandenen CSG-Funktion von
  FuhGLCore ([CSG-Meshes](concepts/csg-meshes.md), bisher nur C++). Prefab-Daten,
  MCP-Befehl und Editor-Oberfläche dafür sind offen und noch nicht terminiert.
- Detailstufen für Meshes und Landschaften sind vorhanden ([LOD](concepts/lod.md)). Offen und
  nicht terminiert: saubere Dächer bei Objekt-LOD, Pflanzen als Instanzen, Messung auf dem Pi.
- Jede Etappe besitzt Tests, dokumentierte Grenzen, Akzeptanzkriterien und einen
  reproduzierbaren Demo-Lauf. Die tatsächlich unterstützten Hardware-Features werden
  gemessen; kein FPS-Versprechen ohne Messung.

## Web-Plattform (W0–W5, geplanter Parallelstrang vom 15.12.2026)

FuhGameEngine und FuhGlGraphics sollen zusätzlich als Web-Anwendungen und
Spiele im Browser laufen. Der gemeinsame C++17-Kern bleibt erhalten:
Emscripten/WebAssembly, WebGL 2 als Kompatibilitätsbasis und später optional
WebGPU für leistungsfähige Geräte. Desktop-, ARM- und Pi-Ziele bleiben unverändert.
Eine Web-App ist kein zweiter Engine-Kern und kein eigenes Projektformat.

**Reihenfolge:** Die laufenden M3-/M4-Aufgaben, insbesondere P4.3–P4.7 und die
offene Bullet-Runtime-Migration, werden in ihrer bestehenden Reihenfolge
weiterbearbeitet; danach Asset-Browser, Einsteiger-/Expertenansicht und
Live-KI-Anbindung, dann M5/M6. Nicht bis M10 mit der Portabilität warten:
FuhGLCore beginnt unabhängig mit einem kleinen WebGL-2-Spike, danach folgt
FuhGlGraphics. Die GameEngine startet die frühe WASM-/Player-Abnahme, sobald
ein stabiler Upstream-WebGL-Pfad und die gemeinsame Physik-Runtime vorhanden
sind. Den vollständigen Web-Editor erst mit stabilem Editor-Workflow und
gemeinsamem Command-/Datenmodell portieren. WebGPU ist kein Blocker für WebGL,
Editor- oder Gameplay-Meilensteine.

| Stufe | Aufgabe | Abnahme |
| --- | --- | --- |
| W0 · Grundlagen jetzt upstream | Browser-Fenster, Eingabe, nicht blockierende Frame-Schleife, WebGL 2 und GLSL ES 300 in [FuhGLCore](https://github.com/FuhMhanShu/FuhGLCore/blob/main/docs/ROADMAP.md) | Reproduzierbarer CMake/WASM-Build, echtes Browser-Bild, Resize/HiDPI, native CI weiterhin grün |
| W1 · Grafik upstream | Reuse von Generatoren, Szenen, CPU-Fallbacks, kompaktem Renderpfad und Editor-Grundlagen in [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics/blob/main/docs/project/roadmap.md) | Seed-Welt, Dungeon und Figur im Browser; deterministische CPU-Welttests, Feature- und Speichergrenzen dokumentiert |
| W2 · Engine/Player | C++-Runtime, Fixed Step, ECS, Projekt-/Prefab-/Level-Loader und bestehender Bullet-Fork (LinearMath, BulletCollision, BulletDynamics) mit Emscripten; browserfähige Plattform-Adapter | Dieselbe Referenzwelt nativ/headless und im Browser spielbar; Bewegung, Collider, dynamische Körper, Trigger, Speicher-/Reload-Test; kein editorabhängiger Player |
| W3 · Web-Editor | Gemeinsame GUI-/MCP-Commands, Undo/Redo, Play/Stop, Projekt/Asset-I/O (Browser-Speicher, Import/Export), Touch, Web Audio und asynchroner Geo-Import; optional installierbare PWA | Leeres Projekt → eigene/erzeugte Szene → bearbeiten → spielen → speichern/öffnen in Web und Desktop; echte Tutorials & Screenshots; Einsteiger- und Expertenansicht ohne Genre-Zwang |
| W4 · Web-Export (M10) | Reproduzierbares Build-/Export-Ziel aus demselben Projekt, nur benötigte Runtime und Assets, statisches HTTPS-Paket, optional Offline/PWA | Exportiertes Spiel startet per URL ohne Editor/Compiler; Update-, Cache-, Import/Export- und Lizenzprüfung; keine Pflicht zu einem Server für Einzelspieler |
| W5 · High-End optional | WebGPU nach Upstream-Spike, automatische/konfigurierbare Qualitätsprofile | Identische Spielzustände/Projektformate auf WebGL/WebGPU/Native; belegte Grafik- und Performance-Matrix, Fallback bei fehlender Unterstützung |

### Verbindliche Portabilitätsleitlinien für neue Arbeiten

- Plattformabhängiges I/O, Fenster/Input, Audio, Zeit, Jobs und externe Prozesse
  hinter kleinen Adaptern halten; Browser-Loop und asynchrones Laden ermöglichen.
  Erst kooperative/single-threaded Ausführung, später Workers bei Bedarf.
- Keine neue Pflichtabhängigkeit auf Compute/SSBO, native Dateipfade oder Python/
  stdio-Prozesse im Gameplay-Kern; Web Audio und sichere HTTP-/MCP-Adapter für
  Web-Funktionen. Browser-Sandbox respektieren; keine AI-API-Schlüssel im Client,
  ausdrückliche Autorisierung und die bestehende Command-Validierung beibehalten.
- Dieselben Projekt-/Level-/Prefab-Schemata, Fixed-Step-Semantik und physikalischen
  Regeln verwenden; numerische Physik-Toleranzen und deterministische CPU-Hashes
  explizit testen, nicht bitgenaue Bullet-Parität ungeprüft versprechen.
- Neue konfigurierbare Funktionen liefern Schema, UI, Commands und Unit-Tests wie
  bisher. Browser-Build und Smoke-Tests werden ab W2 zusätzlich in der CI geführt.
  Native CI, Pi-Abnahmen und genreunabhängiger Editor bleiben Lieferkriterien.
- Ziel: kompatible Browser auf Desktop, Chromebook, Tablet und Pi/ARM; tatsächlich
  unterstützte Geräte erst nach Tests benennen. Chromium-Smoke zuerst, Firefox,
  Safari und Touch/ARM separat abnehmen. Ladezeit, RAM, Framezeiten messen.
  Keine FPS-Garantie oder vollständige WebGL/WebGPU-Effektgleichheit vor Nachweis.

**Status:** Planung, kein WASM-Build oder Browsertest der Engine nachgewiesen.
Details zur Zielplattform siehe [Anforderungen](requirements.md#44-web-plattform).

## Direkt nach M2: konkrete M3-Reihenfolge

1. Projektmanifest, sichere relative Pfade, Versionierung, Validierung und Roundtrip.
2. Komponenten-Schema und Prefabs über ECS, SceneBinding und AssetDatabase.
3. Level-Dokument mit handgebauten, generierten und hybriden Szenen.
4. FuhGameEditor-Shell: erste Lieferung mit Projektbrowser, Placement-Viewport, Inspector, Asset-Liste und gemeinsamen GUI-/MCP-Commands; vollständiger Szenenbaum und Import bleiben offen; direkte Gizmos siehe Vertiefung Schritt 3.
5. Transaktionale Commands, Undo/Redo, Drag-and-Drop sowie unabhängige Play-Sitzung. Geliefert: Command-Stack mit Log, Replay und Batch-Transaktionen, Löschen/Duplizieren von Platzierungen, Geo-Import (Gelände + OSM über Overpass) als Level-Welt, `fuhgame_player` startet die Geo-Welt eines Projekts (Vorgriff auf Schritt 7), isolierte Play-Sitzung im Editor (GUI + MCP), Level ohne Welt spielbar auf flachem Boden, Drag-and-Drop von Prefabs aus dem Asset-Browser in den Viewport (`level_place`).
6. Modularer Raum-/Dungeongenerator (Upstream) und Generator-/Epochen-Asset-Panels (Editor). Geliefert: Dungeon als Level-Welt (`kind: "dungeon"`, Parameter + Seed im Dokument), `world_set_dungeon`/`world_clear`, Generator-Panel mit allen Parametern, Raumliste und Reroll im Editor, Raum-Overrides (Tag, Raum leeren; an den Raumgraphen gebunden), spielbar in Play-Sitzung und `fuhgame_player` mit Kollision; Schiebetüren, Fackellicht, Spawn-Regeln (Prefabs auf Raum-Sockeln nach Tag/Raumtyp); Spawn-Regeln auch im Editor; Raumtyp-Overrides (FuhGlGraphics `roomTypes`); deutsche Oberfläche mit Reitern „Objekt“, „Welt“, „Räume“, Hilfe und Tastenkürzeln; Epochen-Asset-Panel: Reiter „Dinge“ mit allen 90 Epochen-Objekten (Komponente `prop.period`, `prop_create`), im Editor, in der Play-Sitzung und im Player sichtbar und kollidierbar.
7. Erster projektgetriebener Laufzeitstart, reproduzierbarer Abnahmetest und Tutorial. Geliefert: zunächst zehn [Tutorials](../README.md) (heute 39) mit Glossar für Einsteiger (auch Kinder); Startseite im Editor mit „Neues Projekt“ aus Vorlagen (leer, Dungeon) und Projektliste; M3-Abnahme (leeres Projekt → Räume aus Seed → Spawn → Play → Stop → Save/Reload) als Test in `editor_session`.

### M3 – Erweiterung: Prozedurale Seed-Welt (Landschaftsgenerator)

Als dritter Welt-Typ neben Geo (echte Orte) und Dungeon: eine frei generierte
Landschaft aus dem FuhGlGraphics-Upstream (`procedural::generateWorld`). Ziel:
`kind: "seed"` im Level-Dokument mit Parametern (Seed, Weltgröße, Terrain-Grid,
Siedlungsanzahl, Vegetation, Epoche) und eigenem Generator-Panel im Reiter
„Welt“, analog zu `world_set_dungeon`/`world_clear`. Geliefert: `world_set_seed`,
deterministische Regenerierung aus Seed, spielbar in Play-Sitzung und
`fuhgame_player` mit Terrain-Kollision (`heightAt`), async mit Fortschrittsanzeige
(GP-2), Speicher-/Lade-Roundtrip über Seed + `worldHash` (SAV-1). Editor-Panel
zeigt Vorschau, Biome, Siedlungen, Straßen und Flüsse; Overrides für
Siedlungs-/Vegetationsdichte pro Chunk. Deutsche Oberfläche, Tutorial
„Landschaft bauen“.

## M3 – Vertiefung der Editor-Bedienung (Reihenfolge vom 14.12.2026)

Die Arbeit an der Editor-Oberfläche bleibt unabhängig von der Dungeon-Grafik
(FuhGlGraphics). Jede Lieferung erhält verständliche GUI-Beschriftungen,
Tests, Dokumentation und echte Screenshots. Bedienung und Datenwege sollen
auch für Kinder verständlich sein; komplexe Optionen bleiben freiwillig.

1. **Fenster- und Oberflächenbasis:** Koordinaten, Resize/HiDPI und
   responsive Retro-Bedienelemente ([Dokumentation](concepts/editor-window.md)).
2. **Editor-Kamera:** freie Orbit-/Pan-/Zoom-Navigation, Übersicht und
   Objekt-Fokus, ohne Spielzustand oder Level zu verändern.
   Implementiert: [Kamera, Tests und Screenshots](concepts/editor-camera.md).
3. **Direkte Objektbearbeitung:** 3D-Auswahl, Verschieben/Drehen/Skalieren über
   sichtbare Griffe, Fangraster. Implementiert: [Bedienung, Architektur, Tests und
   Screenshots](concepts/editor-gizmos.md). Eine Änderungsgeste = ein Command,
   Undo/Redo, gemeinsame Inspector-/MCP-Commands; identische Verschiebung bei
   drei Fenstergrößen im EGL-Smoke. Native HiDPI-Abnahme bleibt offen.
4. **Vorgezogenes M4-Physikpaket:** [vollwertige 3D-Physik wie Bullet](concepts/physics-engine.md)
   mit nativem C++-Bullet-Backend als Default der eigenen Schnittstelle
   (erste Lieferung, Fork-Pin, statische Mesh-/Terrain-Collider und
   CollisionWorld-Brücke implementiert; Runtime-Migration für Charakter, Trigger,
   Kamera, Türen und Platzierungsdrehung geliefert, Spawn-Suche und gedrehte
   Auslösezonen offen),
   starren Körpern samt Drehung, Kräften, erweiterten Kollisionen und Gelenken,
   Physik-Editor, Debug-Visualisierung, MCP und plattformübergreifender Abnahme.
   P0–P4 vor dem Asset-Browser; Ragdolls/Fahrzeug-/Soft-Body-Erweiterungen
   (P5) nach Bedarf. Vorhandene Kollision/Charakterbewegung bleiben erhalten.
5. **Visueller Asset-Browser:** kategorisierte Vorschaubilder, Suche, Drag &
   Drop, verständliche Anzeige fehlender Assets. Nutzt die vorhandene
   AssetDatabase, keine doppelte Asset-Verwaltung.
   *Geliefert (Daten und KI):* Manifest v2 mit `category`/`tags` (v1 wird migriert),
   `asset_list`, `asset_info`, `asset_set_info` ([Manifest](concepts/project-manifest.md)). Offen:
   Vorschaubilder, Kachelraster mit Suchfeld und Warnsymbol im Editor.
6. **Einsteiger- und Expertenansicht:** dieselben Spiel-Daten und Commands,
   schrittweise Hilfen und einfache Defaults; erweiterte Steuerung optional.
7. **Live-KI-Bedienung:** die bereits bestehenden MCP-Commands sicher mit der
   aktiven GUI-Session verbinden, sofort sichtbare Ergebnisse und Undo.
   Keine konkurrierenden Schreibzugriffe; keine beliebige Code-Ausführung.
8. **M5 visuelle Logik**, dann **M6 Navigation/Verhalten** gemäß den
   Lieferkriterien oben. Grundlagen von M5, M6 und M9 sind geliefert (siehe
   [unten](#m5-m6-und-m9-grundlagen--stand-20122026)). M4-Restarbeiten (z. B. Audio-Backend) bleiben davon
   unabhängige Runtime-Aufgaben.

## Physik-Editor: P4-Ausbaustufen

| Teilstufe | Umfang |
| --- | --- |
| P4.1 – geliefert | Physik-Inspector für dynamische Körper: einzelne Instanzwerte, freie Eingabe, Rücksetzen, gemeinsame GUI/MCP-Commands, Undo/Redo |
| P4.2 – geliefert | Kiste/Kugel/Kapsel/Zylinder, Maße und Versatz je Körper, echte ungecommitete 3D-Vorschau, native Bullet-Formen und dokumentierte Lightweight-Hülle, Stationär-Kiste, GUI/MCP/Undo |
| P4.3 – geliefert | Optionale Kontaktmaterialien und eigene Level-Vorlagen, freie Koeffizienten je Körper einschließlich fester Flächen, GUI/MCP/Undo, Bullet und dokumentierte Lightweight-Approximation |
| P4.4 – geliefert | Grafische Gelenkgeometrie, XYZ-Pivot-Griffe mit Raster und Vorschau, frei wählbare Weltachsen und numerische Grenzen innerhalb der unterstützten Gelenktypen, atomare GUI/MCP-Änderung ohne Verlust von Antrieben und Bruchgrenzen |
| P4.5 – geliefert | Optionale Collider-Drahtmodelle mit tatsächlicher Laufzeitpose, gemessene Bullet-Kontakte und Kraftindikatoren, frei definierbare Raycast-Segmente (Layerfilter, Treffer/Normale/Tick), GUI/MCP ohne Dokumentänderung |
| P4.6 – teilweise geliefert | KI-Steuerung und Bedienungsoptimierung: `physics_check` (Aufbaufehler ohne Spielstart), `game_body_push` (Körper im Spiel anstoßen) und Editor-Seite „Physik prüfen“ mit Ein-Klick-Lösungen für alle drei Hinweise (`physics_fix`: Schutz einschalten, Massen angleichen, Auseinanderschieben) geliefert; weitere Hinweisarten offen |
| P4.7 – geliefert | Integrationstests, genreunabhängige Beispielwelten, Tutorials: Beispiel `examples/physics_demo` (Rampe, Ziel-Zone, Motortür, Gummiball) mit Headless-Integrationstest, Player-Smoke in der CI und Tutorial 22; dazu `examples/physics_hinges` (Pendel, Wippe) und `examples/physics_domino` (14 Steine, Zielzone) mit Tests, Smokes und Tutorial 23 |

## M4: Laufzeitbausteine – Stand

Der Ausbau der 3D-Physik wird als [eigenes Paket](concepts/physics-engine.md)
vor dem visuellen Asset-Browser bearbeitet. Die bestehenden Bausteine
bleiben bis zur Abnahme des neuen Backends aktiv.

1. Dynamische Körper und Trigger. Geliefert: `physics::DynamicBodies` (Box/Ball, Masse, Sprungkraft,
   Reibung, Stapeln, Schieben durch den Spieler, deterministisch, Substeps gegen Durchtunneln),
   `physics::TriggerZones` (Enter/Exit, „nur einmal“, Filter Spieler/Dinge/alle), Komponenten
   `physics.body` und `trigger.zone`, `runtime::PlayObjects` für Play-Sitzung und Player, Editor-Reiter
   „Spiel“ mit Ziehen, Größe, Fallhöhe, Sprungkraft und Auslöser-Meldung, `body_create`/`trigger_create`
   (MCP), [Tutorial 7](tutorials/07-baelle-und-ausloeser.md).
2. Kamerawechsel. Geliefert: `gameplay::CameraMode` (von hinten, von oben, aus den Augen) mit
   Taste C im Player und in der Play-Sitzung des Editors. Ego-Nickwinkel unabhängig vom Orbit, ±85° (FPS-01A).
3. Geliefert: Start-Kamera pro Level (`camera` im Level-Dokument, `level_set_camera`, Auswahl im Reiter „Spiel“).
4. Audio-Grundgerüst. Geliefert: `audio::Device` (abstraktes Backend, `NullDevice` headless, miniaudio-Schnittstelle via ADR 005),
   `audio::Mixer` (Busse Master/Musik/Effekte/Sprache/Umgebung mit Gain+Mute), `audio::AudioEngine` (Wiedergabe, 3D-Distanzdämpfung,
   Voice-Management mit max. 48 Stimmen, Listener), `audio::SoundGenerator` (prozedurale Sounds: Impact, Tone, Noise, Melody, Ambience sowie die Weltklänge Rain, Wind, Fire, Water, Thunder, Birds, Crickets;
   deterministisch pro Seed, die Loops nahtlos), `audio::decodeWavFile`/`decodeWavMemory` (WAV PCM 8/16/24/32-bit int + IEEE float, mono/stereo,
   Resampling, ohne externe Abhängigkeiten – AUD-2), `MiniaudioDevice` (echtes Backend hinter `FUHGAME_HAS_MINIAUDIO`, Header
   vendored unter `third_party/miniaudio/` – AUD-1), Okklusion pro Stimme via `setOcclusion` (0..1, dämpft Gain – AUD-4),
   Latenz-Messung via `measureLatency()`/`latencyMs()` (AUD-9), `audio::AudioBank`/`AudioEvent` (benannte Events mit
   Varianten, Pitch-/Gain-Streuung, Cooldown – AUD-8), `audio::decodeOggFile`/`decodeOggMemory` (OGG Vorbis via vendored
   stb_vorbis – AUD-2), Mixer-Effekte (Ducking, Tiefpass, Hall pro Bus – AUD-3). Okklusion automatisch per Physik-Raycast, Komponente `audio.source` (Klang folgt seinem Körper)
   und Sound-Assets im Projekt (`.wav`, `.ogg`, `.sound.json`) – erste Lieferung von AUD-5/AUD-7, siehe
   [Physik-Konzept](concepts/physics-engine.md#klang-aus-der-welt-audiosource).
   Welt-gebundene Klangquellen (AUD-5): `audio::WorldSoundscape` (Regen, Wind, Vögel/Grillen nach Tageszeit als Loops, deren Pegel dem
   Wetter folgt; Donner nach `Entfernung / Schallgeschwindigkeit` hinter dem Blitz; 3D-Loops für Feuer und Wasser an den nächsten
   Quellen) mit den Adaptern `weatherAudioFrom`, `fireEmittersFrom`, `riverEmittersFrom` (`world_audio_bridge.hpp`).
   Die Engine spielt Loops jetzt fehlerfrei (vorher Lesezugriff hinter dem Sample-Ende), rampt Pegeländerungen und beachtet die
   Sample-Rate eines Sounds.
   In der Spielsitzung: Ein Level bekommt optional ein Ambiente (`ambience` mit Wetter clear/cloudy/rain/storm, Tageszeit, Wind;
   MCP `level_set_ambience`, mit Undo). `PlayAudio` füttert damit die WorldSoundscape; ein Sturm blitzt deterministisch alle 6–22 s
   (Donner 0,4–3,5 km entfernt). Wasser kommt aus der Spielwelt: Küste und Seeufer aus dem Wasserstand (`shoreEmittersFrom`),
   importierte Seen und Flüsse (`worldWaterEmittersFrom`); pro Tick bekommen nur Quellen in Hörweite eine Stimme.
   Sound-Assets haben Import-Einstellungen im Manifest (`sound`: `gainDb` −24…+12, `normalize`, `mono`; MCP `asset_set_sound`,
   mit Undo) und werden im laufenden Spiel neu geladen, wenn sich die Datei ändert (`PlayAudio::reloadChanged`,
   `AudioEngine::replaceSound`; eine kaputte Datei behält den alten Klang und meldet den Fehler).
   Offen: Feuer in der Spielsitzung (es gibt dort noch keine Feuerquellen), Wetterwechsel im Spiel, Bedienung der Ambiente- und
   Sound-Einstellungen in der Editor-Oberfläche (heute nur über MCP/Konsole) und ein echtes Audio-Backend, das beim
   Hot Reload den Zugriff der Audio-Schiene absichert.
   Offen außerdem: Input-Kontexte, Raycast-Abfragen fürs Gameplay, Debug-Darstellung,
   Drehung der Körper, Schlafzustand und Broadphase für viele Körper (PHY-9: 500 Körper).

## M5, M6, M7, M8, M9 und M10: Grundlagen – Stand 20.12.2026

Damit aus einem begehbaren Level ein Spiel wird, sind von sechs späteren Etappen die Grundlagen
vorgezogen. Technik: [Spiellogik, Spielstände und Figuren](concepts/game-logic.md); Bedienung:
Tutorials [24](tutorials/24-spielregeln.md), [25](tutorials/25-spielstaende.md),
[26](tutorials/26-figuren.md), [28](tutorials/28-mehrere-level.md); mehrere Level:
[Spiel über mehrere Level](concepts/game-world.md).

1. **M5 – Regel-Baukasten (geliefert, Grundlage).** Werte, Timer und Wenn-dann-Regeln im
   Level-Dokument (`logic`), strikte Validierung, deterministische Laufzeit `runtime::GameLogic`
   mit FIFO-Ereignissen und Schrittbudget (256 je Tick), Aktionen Wert/Meldung/Timer/Sieg/
   Niederlage/Verstecken/Beamen/Servo. Spielzustand gewonnen/verloren mit Neustart (R), HUD in
   Editor und Player, Editor-Seite „Spielregeln“ mit Vorlagen, `logic_*`- und
   `game_restart`/`game_logic_set`-Befehle, Beispiel `examples/treasure_hunt`.
   *Offen:* visueller, typisierter Logikgraph mit Untergraphen (GP-11, ED-11), Breakpoints/Watch
   (GP-13), registrierbare native Knoten (ED-17), Regeln auf generierte Platzierungen.
   Abnahme „Schalter/Tür/Timer ohne C++“ ist mit Zone + Servo + Timer machbar; gleiche Ereignisse
   headless und im Editor sind getestet, im Player per Smoke.
2. **M6 – Navigation und Figuren (geliefert, Grundlage).** Komponente `npc.agent`
   (Wache, Jäger, Wächter), Navigationsgitter über die Kollision (0,5 m, A\*, begradigt), Sicht
   mit Sichtlinie, Zustandsmaschine patrol/chase/search/return, Logik-Ereignis `npc_touch`,
   `npc_create`, Figuren im Reiter „Spiel“, Vorlage „Gefangen“, Darstellung in Editor und
   Player, Beispiel `examples/night_watch`. Pfad um Wand und deterministischer Verhaltenstest
   sind belegt.
   *Offen:* Gitter pro Chunk und Streaming (AI-3), Türen und dynamische Hindernisse (AI-4),
   Steering/Ausweichen (AI-5), Gehör (AI-6), Bevölkerung aus der Welt (AI-8), KI-LOD (AI-9),
   Debug-Anzeige (AI-10), Klick-Bewegung (GEN-R5), Navigation in Dungeons durch Türen.
3. **M9 – Spielstände (geliefert, Grundlage).** Versionierte JSON-Spielstände (Spieler, Körper,
   Zonen, Türen, Regeln, Figuren) mit Level-Fingerprint, atomares Schreiben, Slots im
   Benutzerordner, F5/F9 im Player, `game_save`/`game_load`/`game_saves`. Spielstände überstehen
   geänderte Level und Spielwerte, eine Sicherungskopie schützt vor beschädigten Dateien.
   *Offen:* Prüfsumme/Autosave (SAV-3), Simulationsfelder und
   Seed-Welt-Hash (SAV-1/-4), Vorschaubild (SAV-6), Gelenkbrüche und Laufzeit-Motoren, Netzwerk
   (NET-1). Gegenstände und Spielwerte über Level hinweg sind seit Punkt 7 im Spielstand.

4. **M10 – Export (geliefert, Grundlage).** `project_export` und der Knopf **Weitergeben**
   machen aus dem gespeicherten Projekt einen Spielordner: Player, `game/` nur mit den Dateien
   des Manifests (plus Sidecar und Hinweisdateien der Asset-Ordner), Startskripte, `LIESMICH.txt`
   mit Steuerung und Nennung „Powered by FuhGameEngine by FuhMhanShu“, `licenses/` mit allen
   Lizenztexten. Der Player startet ohne Argument den `game/`-Ordner neben sich. Die Kopie wird
   zur Probe geladen; CI exportiert die Nachtwache und startet den Ordner. Bedienung:
   [Tutorial 27](tutorials/27-weitergeben.md).
   *Offen:* Cook (gebackene/komprimierte Assets, Pak-Datei), Export für andere Betriebssysteme
   (Cross-Export), Web-Export (W4), Icon/Programmname, signierte Pakete und Installer,
   reproduzierbare Release-Builds mit Prüfsummen. Alle Level und `game.json` kommen mit (Punkt 7).

5. **M7 – Startbild und Pausenmenü (geliefert, Grundlage).** `runtime::PlayMenu` (GL-frei,
   getestet) und `PlayHud::drawMenu`: Startbild mit Spielname, Spielen/Weiterspielen/Beenden und
   Engine-Nennung; Pausenmenü (Esc) mit Weiter, Speichern, Laden, Neu anfangen, Beenden; Tastatur
   und Maus; die Simulation steht hinter einem Menü still.
   *Offen:* Einstellungen (HUD-2: Grafik, Audio, Steuerung, Sprache), gestaltbare Menüs aus dem Editor,
   Gamepad, Lokalisierung (HUD-3).

6. **M7 – Figuren als animierte Menschen (geliefert, Grundlage).** `gameplay::HumanFigures`:
   pro Figur ein bekleideter Avatar aus dem Human-Generator von FuhGlGraphics (Seed aus der
   Platzierungs-ID), CPU-Skinning, Gangzyklus aus der echten Bewegung; in Player und Editor,
   Farbscheibe fürs Verhalten, höchstens 16 Menschen je Lauf.
   *Offen:* Animationsgraph mit Zuständen und Übergängen, Blend-Spaces (Gehen/Rennen),
   Root-Motion, Drehen auf der Stelle, Gesten (Fangen, Umsehen), Spielfigur als Mensch im Player,
   GPU-Skinning und LOD für viele Figuren, eigene Aussehen-Einstellungen im Editor.

7. **M8/M10 – Spiel über mehrere Level, Gegenstände, Leben (geliefert, Grundlage).**
   Generisch, ohne Genre-Annahmen: `game.json` mit spielweiten Werten, Timern (`game.<id>`),
   Gegenständen und Spielregeln; Manifest-Liste `levels`; neue Ereignisse `zone_stay`,
   `zone_use` (E), `item`, `item_use` (Tasten 1–9), Bedingung auf Gegenstände, Aktionen
   `item_give`/`item_take`/`level_load` (mit Ankunftsort), `cooldown` je Regel; `GameState` über
   Level hinweg, `keepLevels` (Level gehen beim Wiederkommen weiter), Prüfung des ganzen Spiels
   (`loadGameProject`), Levelwechsel in Player und Editor, Spielstände über Level hinweg, Export
   aller Level. Editor: `game_get`/`game_set`/`game_delete`/`game_options`, `level_create`/
   `level_open`, `game_item_set`, fünf spielweite Vorlagen, Level-Auswahl. Beispiel
   `examples/castle_quest`, durchgespielt im Test `gameplay_world`.
   *Offen:* Inventar-Bildschirm, Gegenstände mit eigenen Werten (Haltbarkeit, Ausrüstungsplätze,
   Stapel), Fähigkeiten und Kampfwerte als Bausteine, Dialoge und Quests, Gegenstände als Körper
   in der Welt, gemerkte Körper und Türen je Level, Bearbeiten von `game.json` mit Undo und
   eigener Seite im Editor.

<a id="m7-vfx"></a>

## M7 – Universeller visueller Effekt-Editor (VFX-1–VFX-5, ED-14; geplant 20.12.2026)

Ziel: eindrucksvolle, mehrschichtige Effekte ohne Programmierung erstellen, bearbeiten und
wiederverwenden, z. B. mächtige Zauber in einem Action-RPG, Feuer, Explosionen, Maschinenfunken,
Rauch, Wetter, Heilung, Portale oder atmosphärische Effekte. Ein Zauber ist ein Anwendungsfall,
kein fest verdrahtetes Genre oder eine Pflichtmechanik.

- **Einsteiger:** Vorlagen mit Live-3D-Vorschau und wenigen verständlichen Reglern (Farbe, Größe,
  Dauer, Tempo, Intensität); Platzierung in der Welt oder Bindung an ein Ereignis mit wenigen Klicks.
- **Experten:** frei kombinierbare Effekt-Schichten, Emitter und Meshes, Kurven und Zeitachsen,
  Texturen/Materialien, Spawn-Bursts, Trails/Strahlen, Leuchten/Licht, Rauch, Decals und Sound.
  Mehrphasige Effekte können Aufladung, Auslösung, Flug, Einschlag und Ausklingen koordinieren.
- **Integration:** eigene versionierte Effekt-Assets im bestehenden Projekt-/Asset-System,
  Objekt- und Knochen-Anker, Vorschau/Player mit derselben Laufzeit, gemeinsame validierte GUI-/MCP-
  Commands und Undo/Redo. Gameplay-Regeln (Schaden, Treffer, Heilung) bleiben separat von der Optik.
- **Technik:** FuhGlGraphics stellt die wiederverwendbaren Render-, Partikel-, Material-, Licht-,
  Decal- und Trail-Bausteine bereit und erweitert sie nur bei konkretem Bedarf; FuhGameEngine
  besitzt Effekt-Assets, Fach-Editor, Ereignisbindung, Laufzeit-Lebenszyklus, Audio und Export.
  Kein zweiter Renderer und keine doppelte Asset-Verwaltung.
- **Skalierbarkeit:** GPU-Effekte nur bei gemessener Unterstützung; CPU-/vereinfachte Rückfälle
  für Pi 5 und WebGL 2, Pools, Budgets, LOD; Intensitäts-, Flacker- und Kamerawackel-Optionen.

| Inkrement | Lieferung | Abnahme |
| --- | --- | --- |
| VFX-A | **A.1 implementiert:** [VFX-Rezept v1](concepts/effect-definition.md), Manifest-Assets, strikte Validierung, Zeitfenster und Headless-Uhr mit Start/Stop/Loop; Export-Prüfung. **A.2 Basis implementiert:** parallele logische Instanzen (128), generationengesicherte Handles, Start-/Stop-Übergänge, Manifest-Katalog, PlaySession-Cleanup und Emitter-/Licht-Parameteradapter. **A.3 implementiert:** gepinnter Forward-Partikelpass, begrenzte GPU-/CPU-Systeme, dynamische Punktlichter in Player und Play-Ansicht, temporäre Start/Move/Stop-Befehle und zwei Referenzrezepte. **A.4 implementiert:** optionale, streng geprüfte Emitterparameter (Box, Richtung, Rate, Lebensdauer, Wind, Dämpfung, Flammen, Alpha-Rauch und Bewegungsstreifen) mit zwei weiteren Referenzrezepten. **A.5 implementiert:** optionaler lesender Adapter für einen bestehenden Graphics-AssetDatabase-Cache (stabile IDs, typisierte Referenzen, Quellen-/Importprüfung, unveränderliche deduplizierte Snapshots im Effekt-Pool); Player und Editor unterstützen den expliziten Diagnosemodus. **A.6 implementiert:** kontextgebundener Wiederverwendungspool für vorhandene Graphics-Partikelsysteme inklusive Shader-/Buffer-Ressourcen, deterministischer Reset, Gesamtbudget 16 aktive und ruhende Systeme. **A.7 implementiert (02.01.2027):** [Dateien eines Effekts](concepts/effect-definition.md#dateien-eines-effekts-vfx-a7) direkt aus dem Projekt in Spiel, Spielprobe und Vorschau, Import per Drag-and-drop und MCP, Neu laden | Headless-Roundtrip, fehlende Assets, Start/Stop, Pooling, Cleanup bei Levelwechsel, Export |
| VFX-B | **B.1 implementiert:** validierter, separater Rezeptentwurf mit Schichten-Patch, vollständigem Rezept-Replace, Undo/Redo, explizitem Speichern und Schutz vor externen Dateien; Konsole und MCP nutzen denselben Dispatcher. **B.2.1:** Effekte-Reiter für registrierte Rezepte, stabile Schichtauswahl, Stärke/Größe/Partikelrate, Farbvorgaben, eigene Undo/Redo-/Speichern-/Verwerfen-Schaltflächen. **B.2.2:** Feuer-/Funkenvorlagen, sicher neu anlegen via GUI/MCP mit eindeutiger Asset-ID, rückgängig machbarer Registrierung, explizitem Speichern. **B.2.3:** freie Partikel-/Lichtschichten mit eigenen Kennungen anlegen, entfernen, ordnen; gemeinsame validierte GUI/MCP-Commands und Rezept-Historie. **B.3:** ungespeicherte Live-3D-Vorschau auf neutraler Bühne, Start/Pause/Weiter/Neustart/Stopp über GUI/MCP und feste Einzelschritte über Konsole/MCP mit derselben Partikel-/Licht-Runtime. Weitere Schichtarten folgen in C/D (VFX-2, ED-14) | Feuer und Funken ohne Code bearbeiten, GUI/MCP/Undo/Redo, Screenshot und Tutorial |
| VFX-C | **C.1:** Zeitachsenansicht mit Schichtfenstern, Dauer und Loop über dieselben validierten GUI/MCP-Commands; unveränderte Fenster bei Daueränderung, Undo/Redo, echte Phasen in Vorschau und Player. **C.2:** Scrubbing per Zeitangabe, begrenztes deterministisches Replay ab null, GUI/MCP und Pausenstatus. **C.3.1:** optionale Lichtintensitätskurven mit normierten linearen Stützpunkten über den validierten Rezept-Patch, gemeinsame Vorschau-/Player-Lichtbridge. **C.3.2:** grafische Lichtkurvenseite mit normiertem Verlauf, Punkt-Navigation, Punktwerten, Einfügen/Entfernen, Puls-/Konstantvorlage, Vorschau/Scrubbing und derselben validierten Historie. **C.3.3:** optionale Partikel-Emissionskurve (normierter Faktor auf begrenzte Geburtenrate, bestehende Partikel leben weiter) über den gemeinsamen Rezept-Patch und Renderadapter. **C.3.4:** dieselbe grafische Kurvenseite für Partikel mit Ratenfaktor, Ansteigen-/Konstantvorlage, präzisen Punkten, Vorschau/Scrubbing und validierter Historie. **C.3.5:** optionale Größenkurve pro individuellem Partikelalter mit eigener grafischer Kurvenauswahl, Wiederverwendung des bestehenden Graphics-Billboard-Shaders und gemeinsamer Rezept-Historie. **C.3.6:** optionale Deckkraftkurve über das individuelle Partikelalter mit eigener grafischer Kurvenauswahl, gemeinsame Shader-/Rezept-Historie; Null blendet ohne Simulationsänderung aus. **C.3.7:** optionale RGB-Farbkurve pro individuellem Partikelalter mit gemeinsamer Kurvenseite, getrennt wählbaren Kanälen und unveränderter Deckkraft/Simulation. **C.4.1:** einzelne Spawn-Bursts mit relativen Sekunden und begrenzter Anzahl über validierten Rezept-Patch, dieselbe Vorschau-/Player-Runtime und vorhandene Graphics-CPU/GPU-Simulation; Wiederholen/Scrubbing ohne Geburtendopplung. **C.4.2:** grafische Burst-Liste mit Zeit-/Anzahlfeldern, Einfügen/Ändern/Entfernen und gemeinsamer Historie/Vorschau/Player. **C.5.3:** statische lokale Pfade/Strahlen als optionale Trail-Rezeptdaten, gemeinsamer Forward-/Deferred-Adapter, Zeitfenster und Rezeptentwurf. **C.5.4:** grafische XYZ-Punktliste für Trail-Rezepte mit Strahlstart, Einfügen/Ändern/Entfernen, Breite, Mischung, Undo/Redo, Vorschau/Scrubbing und gemeinsamem validiertem Rezept-Patch. **C.5.4b:** sichtbare Trail-Schichten direkt über GUI/MCP anlegen, gemeinsame Starter-Punkte, Validierung und Historie. **C.6.2:** vorbereitete glTF-/GLB-Importe als begrenzte unveränderliche CPU-Mesh-Snapshots über den bestehenden Graphics-Decoder. **C.6.3a:** Opt-in-Import-Snapshots auch für ungespeicherte Rezeptvorschau, wiederverwendet bei unveränderten Referenzen und Seek. **C.6.3b:** sichtbare statische Mesh-Schichten im vorhandenen Forward-Pfad (Rezeptvorschau, Editor-Play, Standard-Player), gemeinsame kontextgebundene GPU-Geometrie mit eigenem Budget. **C.6.3c:** derselbe Mesh-Adapter im High-/Deferred-Player, nach dem Scene-Batching mit neutralen parallelen Metadaten und ohne Schattenwurf. **C.6.4a:** geprüfte, begrenzte FGGT-Textur-Snapshots im gemeinsamen Importkatalog und der Entwurfsvorschau, ohne Kopie der RGBA8-Pixel. **C.6.4c:** importierte RGBA8-Partikel-Sprites im vorhandenen Forward-/Deferred-Pfad, unveränderliche Snapshot-Leases und getrenntes GPU-Budget mit untexturiertem Rückfall. **C.6.4e:** importierte statische Ribbon-Texturen über denselben RGBA8-Snapshot-Upload und dasselbe GPU-Budget wie Partikel, Forward/Deferred und untexturierter Rückfall. **C.6.5a:** neue Asset-Zuweisungen im gemeinsamen Rezept-Patch verwenden denselben Quelltypfilter wie der Importkatalog; ungültige Zuordnungen bleiben ohne Entwurfsänderung. **C.6.5b:** grafische Auswahl registrierter kompatibler Texturen für Partikel und statische Ribbons sowie glTF-/GLB-IDs für Mesh-Schichten, gemeinsamer Rezept-Patch, optionale Löschung, Undo/Redo und explizites Speichern. **C.6.6b:** begrenzte unveränderliche CPU-Material-/Bild-Snapshots aus dem vorhandenen FGGX-Trailer, primitive Zuordnung und atomare Katalogprüfung. **C.6.6c:** opake Materialfaktoren je Mesh-Primitive im bestehenden Forward-/Deferred-Material-Preset, gemeinsame Schichtfarbe und Intensität, Legacy-Fallback. **C.6.6d:** opake Base-Color-Texturen aus importierten Mesh-Materialien über bestehende Material-Presets, kontextgebundenes Bildbudget und Faktor-Rückfall. **C.6.6e:** opake Normalmaps mit glTF-Standardstärke über das vorhandene Material-Preset (High/Deferred, ForwardLook mit Relief), gemeinsames Bildbudget mit Base-Color und Rückfall ohne Normalmap. **C.7.2a:** gemeinsame GL-freie Decal-Boxen mit unveränderlicher Textur-Lease, Größe/Farbe/Deckkraft und maximal 16 Kandidaten im vorhandenen G8-Format; noch keine GPU-Bindung. **C.7.2b1:** opt-in-G8-Textur-Leases aus demselben begrenzten Kontext-Cache wie Partikel/Ribbons; bei Fehlern keine untexturierte Marke, Freigabe bei Stop/Deaktivierung. **C.7.2b2:** sichtbare Decal-Texturen im vorhandenen G8-High-Pass, mit unveränderter Material-ID-Maske und Partikel-Grafikschalter; Standard/Editor Forward lassen die Marken aus. **C.7.3a:** grafische Auswahl registrierter Decal-Texturen über denselben typisierten Rezept-Patch; die Pflichtreferenz bleibt erhalten. **C.7.3b:** Decal-Schichten direkt über GUI/MCP mit kompatibler registrierter Bild-ID anlegen, gemeinsame validierte Historie und Save/Reopen. **C.8:** [bewegte Spuren](concepts/effect-definition.md#bewegte-spuren-vfx-c8) hinter Effekten, mit Editorseite und Beispiel in `examples/forge`. **C.9:** [Klang-Schichten](concepts/effect-definition.md#klang-schichten-vfx-c9). **C.10 (02.01.2027):** [übrige Mesh-Karten und Ausschnitt](concepts/effect-definition.md#übrige-mesh-karten-und-ausschnitt-vfx-c10). Halb durchsichtige Modelle gibt es bewusst nicht, dafür sind Sprites, Bänder und Decals da. **C.11 (02.01.2027):** [Kamera-Ruck](concepts/effect-definition.md#kamera-ruck-vfx-c11). **C.12 (02.01.2027):** [räumliches Feuer und flimmernde Luft](concepts/effect-definition.md#räumliches-feuer-und-flimmernde-luft-vfx-c12), vom Eigentümer gewünscht, Patent-Vorprüfung ohne konkreten Treffer, vor dem Release zu ergänzen | Spektakulärer mehrphasiger Zauber mit eigener Optik, zusätzlich ein nicht-magisches Beispiel |
| VFX-D | **D.1 implementiert:** Ereignisbindung über Spielregeln – die Aktionen `effect`, `effect_stop` und `sound` in `level_logic`. `GameLogic` erzeugt `EffectRequest`/`SoundRequest` in `LogicRequests`, `PlaySession` löst die Position über die Level-Anker auf und startet/stoppt Instanzen im `EffectPool` (`stopByAsset`) bzw. spielt Sounds über das `AudioEngine` (3D an der Platzierung). Editor: Vorlagen „Effekt: Zone startet Effekt" und „Sound: Zone spielt Klang" mit Asset-Auswahl (Kategorie effekte/ton). Headless-Tests in `gameplay_logic`. **D.2 implementiert (01.01.2027):** [Animationsmarker](concepts/animation-marker.md) für Effekte und Klänge auf der Zeitachse einer Bewegung, Anker an Körperteilen (auch aus importierten glTF-Knoten), Effekte von Regeln und Quests folgen bewegten Objekten; Editor-Seite „Marker“, Befehl `mesh_set`, Beispiel `examples/forge`. | Spielregel oder Treffer-Marker startet Effekt/Sound; Vorschau und Player verwenden dieselben Daten; Gameplay unverändert ohne VFX |
| VFX-E | **Implementiert (01.01.2027):** [Effekt-Budget](concepts/effekt-budget.md) für Partikelmenge, Schichten und Effektlichter nach Rechner, Sparstufe, Wunsch und Abstand; ruhiges Licht ohne Blitze; Messwerkzeug `tools/vfx_stress.py`. **Offen:** Messung auf echter Grafikkarte und Pi 5, Browser (es gibt noch keinen Web-Player). | Gemessene Stressszene und dokumentierte Rückfälle; Unit-, Integrations-, Browser-/Hardware-Smokes soweit verfügbar |

Jedes Inkrement separat mit dokumentierten Grenzen, Unit-Tests, ggf. Player-/Editor-Smoke,
Tutorials und echten Screenshots. Kein Anspruch auf vollständige Grafikparität ohne Messungen.

### Priorisierung der parallelen Entwicklungsstränge (20.12.2026)

1. **Stabilität und Integration:** grüne Main-Branches, bewusst aktualisierte Abhängigkeits-Pins,
   Pi-5-Prüfung aktueller Engine-Versionen; Core-GPU-Culling-Fehler
   [#58](https://github.com/FuhMhanShu/FuhGLCore/issues/58) getrennt bearbeiten.
2. **Effekt-Editor (M7, hoch priorisiert):** VFX-A schließt an vorhandene Spielregeln und
   Asset-Formate an. Nach A.1 folgen der Instanz-Lebenszyklus (A.2), die erste sichtbare
   Vorschau (B) und anspruchsvolle mehrphasige Effekte (C–E). Die Grafik-Adapter bleiben
   FuhGlGraphics-Aufgaben; erweiterte GPU-Effekte blockieren nicht die Basis.
3. **Editor und Gameplay (M3–M8):** visueller Asset-Browser, Einsteiger-/Expertenansicht,
   Live-KI-Bedienung und Logikgraph sowie Animationsgraph, UI-Layouts, Spieler-Avatar,
   Inventar/Quests/Kampfwerte ([QE](#qe)) und M4-Reste (Input-Kontexte, Audio-Bedienung).
4. **Web-Parallelstrang:** WG0/WG2 und erster WASM-Player (W2), anschließend Web-Editor
   und Export. Gleiche Effekt-Rezepte und Gameplay-Daten nativ und im Browser, unabhängige
   Grafik-Qualitätsstufen. WebGPU und Pi 4 bleiben nachrangig.

Die Teilstränge dürfen unabhängig in kleinen PRs landen; gemeinsam genutzte Daten und
öffentliche Schnittstellen werden abgestimmt. VFX-A.3 liefert eine erste tatsächlich gerenderte Play-Ansicht (Konsole/MCP), A.4 erweitert die Emitterparameter. VFX-B.1 bis B.2.2 ergänzen validierte Rezeptentwürfe, deren grafische Bearbeitung und neue Feuer-/Funkenrezepte; B.2.3 ergänzt Strukturwerkzeuge für Partikel und Licht; B.3 ergänzt die ungespeicherte Live-3D-Vorschau. C.1 ergänzt Zeitfenster und Dauer/Loop im visuellen Baukasten; C.2 ergänzt das gezielte Springen in der Vorschau; C.3.1 ergänzt Lichtintensitätskurven; C.3.2 ergänzt ihre grafische Bearbeitung; C.3.3 steuert die Partikel-Geburtenrate zeitabhängig über den gemeinsamen Renderadapter. C.3.4 ergänzt die grafische Bearbeitung der Emissionskurve auf derselben Kurvenseite. C.3.5 ergänzt die tatsächliche Partikelgröße über das individuelle Alter mit demselben Kurvenbaukasten. C.3.6 ergänzt die individuelle Deckkraft über denselben Kurvenbaukasten. C.3.7 ergänzt RGB-Faktoren über das individuelle Alter mit Kanalwahl. Bursts und weitere Darstellungsarten folgen.

Keine weiteren Genres benötigen Anpassungen des Engine-Kerns. Die
[Referenzprojekte](reference-projects.md) überprüfen die Schnittstellen aus verschiedenen Blickwinkeln.


## TD-01–TD-08 – Genre-neutrale Grundlagen für Strategie und Tower Defense (22.12.2026)

Ziel ist ein eigenständiges, originales Tower-Defense-Spiel in einem **separaten
Repository**, das FuhGameEngine als SDK verwendet. Es ist ein zusätzlicher
Abnahmestrang für die vorhandenen Meilensteine, kein festes Genre im Engine-Kern.
Einsteiger können Vorlagen, Wege, Gegner und Bauplätze visuell kombinieren;
Profis dürfen eigene Geometrie, Routen, Regeln, Module und UI frei gestalten.
Alle neuen Authoring-Funktionen nutzen dieselben validierten GUI-/MCP-Commands
mit Undo/Redo; Laufzeitbefehle ändern keine Projektdokumente.

| Paket | Umfang und Abhängigkeit | Abnahme |
| --- | --- | --- |
| TD-01 · Externe Gameplay-Module (M3/M5/M8) | **TD-01A implementiert:** statisch verlinkte, explizit registrierte native Module, Komponentenschemata/Prefab-Factories, deterministische Fixed-Tick-Systeme; Custom-Host und Editor-PlaySession verwenden dieselbe API. **TD-01B.1 implementiert:** verlinkbarer grafischer Player/Editor-SDK-Host, gemeinsame native Fixed-/HUD-Runtime und lesbare MCP-Diagnose. **TD-01B.2a implementiert:** generischer Inspector für native Felder mit schema-validierten Instanzwerten, Undo/Redo, Speichern und gemeinsamen MCP-Befehlen. **TD-01B.2b offen:** eigene registrierbare MCP-Commands; eigene typisierte Events/Regeln, Modulzustand in Spielständen und eigener Export folgen schrittweise. | Unabhängig gebauter SDK-Consumer registriert ein eigenes Modul, lädt ein Prefab und führt echte feste Ticks aus; fehlende Module werden sicher abgewiesen. Vollständige Abnahme: externes Spiel im Editor, per MCP und ohne Editor mit identischer Logik starten, bearbeiten, testen und exportieren. |
| TD-02 · Laufzeitobjekte (M3/M4/M8) | Prefabs instanziieren, bewegen, zerstören; generationengesicherte Handles, Szenen-/Kollisions-/Audio-Lebenszyklus, transaktionale Fehlerbehandlung; wiederverwendbare Pools bei nachgewiesenem Bedarf. | Laufzeitobjekte erscheinen und verschwinden ohne Änderung an Projektdateien; kein Ressourcenleck nach Stop/Reload, gültige und ungültige Spawns getestet. |
| TD-03 · Strategie-Kamera und Auswahl (M4/M7) | Freie, perspektivische oder orthografische Kamera unabhängig von der Spielfigur; Pan, Zoom, optionale Rotation, Screen-to-World-Picking, Objekt-/Mehrfachauswahl und Input-Kontexte. | Gleiches Picking bei Resize/HiDPI; UI-Eingabe und Weltklick getrennt, Level ohne steuerbaren Avatar spielbar. |
| TD-04 · Zielnavigation (M6) | Ziel- und Wegpunkt-Komponenten, frei definierbare Routen, Ankunftsereignis, gemeinsame Pfade für Gruppen auf vorhandener Navigation. Dynamische Hindernisse und alternative Pfade als folgende Ausbaustufe. | Mehrere Gruppen erreichen verschiedene Ziele deterministisch, auch bei ungültigen/unbegehbaren Pfaden; grafische und MCP-Routenbearbeitung ohne vorgeschriebenes Raster. |
| TD-05 · Universeller Kampf (M8) | Opt-in Attribute (Leben, Schaden, Heilung), Teams, Zielabfragen, Abklingzeiten, Angriffe, Geschosse, Flächen- und Statuswirkungen, Treffer-/Besiegt-Ereignisse. | Nah-/Fernkampf, Flächeneffekt und Teamfilter unabhängig vom Genre und Rendering in Headless-Tests, keine RPG-/Tower-Abhängigkeit im Engine-Kern. |
| TD-06 · Bauplatzierung und Spiel-UI (M4/M7/M8) | Allgemeine Bauvorschau, Auswahl, Platzierungs-/Belegungsabfragen, frei definierbare Ressourcen, Buttons, Wertebindung, Fortschrittsbalken, responsive Layouts. Regeln für Kosten und zulässige Flächen im Spielmodul. | Maus/Tastatur und später Touch wählbar; gültige/ungültige Platzierung, Kostenabbuchung atomar, interaktive UI im Player. |
| TD-07 · Gameplay-Effekte (M7, VFX-D) | Bereits geplante Ereignis-/Animationsbindungen an Effekt-Assets, Ziel-/Objektanker und Audio wiederverwenden; Treffer, Flug und Einschlag nur als Beispiele. | Ein Treffer löst einen selbst gestalteten Effekt aus, auch ohne Grafikbudget läuft die Spielmechanik identisch. Keine zweite Effekt-Runtime. |
| TD-08 · Viele Entities (M6/M10) | Messungen mit großen Gegnergruppen, Zielabfragen, Navigation, Rendering und Effekten; Instancing/LOD/Pools nur nach Profiling; Pi 5 und Desktop, Browser nach W2–W4. | Reproduzierbare Lastszene mit 100 bzw. 500 Entities und dokumentierten Tick-/Framezeiten, Speicherbudgets und Hardwareprofilen; keine FPS-Garantie vor Messung. |

**Reihenfolge:** TD-01A eröffnet das separate Projekt mit einem eigenen nativen
Headless-Host; TD-01B.1 ergänzt den grafischen SDK-Host. Die vollständige
Authoring- und Export-Abnahme bleibt offen.
Ein kleiner Spielprototyp kann ab TD-02–TD-05 parallel entwickelt werden. Für den
ersten Tower-Defense-Prototyp genügen frei gezeichnete feste Routen, wenige
Bauflächen und eine kleine Gegnergruppe. Volle Web-Portierung, komplexes
visuelles Scripting und sämtliche VFX-C–E-Funktionen sind keine Startblocker.

Im Spiel-Repository bleiben Gegnerwellen, konkrete Türme, Kosten/Belohnungen,
Level, Balancing, Texte und Assets. Die Engine enthält nur wiederverwendbare
Mechaniken. Jeder abgeschlossene Teil erhält Unit-/Integrationstests,
SDK-/CI-Abnahmen, Dokumentation und bei sichtbaren Editor-Funktionen echte
Screenshots. TD-01B.1 weist native HUD-Ausgaben im grafischen Player und
Editor sowie über MCP nach.

Details: [Native Gameplay-Module](concepts/native-modules.md),
[Referenzprojekte](reference-projects.md).

<a id="qe"></a>

## QE-01–QE-16 – Generisches Quest-, Dialog- und Konsequenzsystem (29.12.2026)

**Ziel:** opt-in, genre- und plattformunabhängige narrative Workflows, mit
Entscheidungen von Spielern und NPCs, dauerhaften/zeitverzögerten Konsequenzen,
Quest-übergreifenden Abhängigkeiten und visueller Bearbeitung. Ein Spiel
registriert seine eigenen Regeln, Datenquellen, Aktionen und Inhalte; die
Engine kennt keine konkreten Orte, Figuren, Items, Wellen oder Balancingwerte.

**Ist-Stand / Architektur:** [QE-01 Soll–Ist-Analyse](concepts/quest-system.md).
Die bereits vorhandenen M5-Regeln (`LevelLogic`, `GameLogic`, FIFO,
Kaskadenbudget), GameState, ECS, NativeModuleCatalog, SaveGame und
Session/CommandStack sind die Grundlage. Dieser Strang konkretisiert
GP-4/GP-11–13, ED-11/15/17, GEN-2/GEN-A1/3/5 und SAV-1–3; er baut
keinen zweiten M5-Graphinterpreter, keine zweite World-State-/Save-Datenbank
und keinen separaten Editor. W0–W5 und M0–M10 bleiben gültig.
Status (30.12.2026): QE-01 Analyse gemergt (PR #243),
[ADR 008](adr/008-quest-graph-core.md) gemergt (PR #244).
QE-02A liefert das [Questgraph-Datenmodell v1](concepts/quest-graph.md) und
Instanz-Initialisierung (PR #245 gemergt). QE-02B ergänzt die GL-freie
Quest-Runtime mit Zustandsübergängen, Budget, Trace und Core-Snapshot;
vollständige CI-Abnahme ausstehend. QE-02C.1 bindet `QuestHost` an Player und PlaySession (Levelwechsel, Pause, expliziter Start und Objective-Signale, Save-Sperre bis QE-10). PR #247 gemergt (Linux x64/ARM und Windows erfolgreich, macOS abgebrochen). QE-02C.2 ergänzt versionierte NativeModuleCatalog-Flow-Deskriptoren, den gemeinsamen read-only Objective-Adapter auf ECS/Legacy-Regeln/Inventar und Tests; PR #250 gemergt (CI erfolgreich). QE-02D.1 liefert QuestDraft und Session/MCP-Authoring mit Create/Batch/Validate/Undo/Redo/Save, bestehender Asset-Registrierung und Play-Isolation; PR #252: CI vollständig erfolgreich (Run 52740130067). QE-02D.2 implementiert den listenbasierten Quest-Inspector mit Asset-Erstellung, Knoten-/Kanten-Auswahl, Wait/Objective/Branch-Einfügung, Feldeditor, validierten Verbindungen, Undo/Redo/Save und GUI-Smokes; PR #253 gemergt (CI/GUI-Smokes erfolgreich, Run 52750234122). QE-03A liefert einen GL-freien, typisierten World-Query-Vertrag und lesende Legacy-Provider für Spiel-/Levelvariablen, Inventar und Timer; PR #254 gemergt (Linux x64/ARM und Windows erfolgreich, macOS abgebrochen, Main-CI ausstehend). QE-03B.1 implementiert die stabile ECS-Referenzauflösung über die bestehende LevelInstance; PR #255 gemergt (Linux x64/ARM und Windows erfolgreich, macOS abgebrochen). QE-03B.2a implementiert manifestselektierte NativeModuleCatalog-Provider, Datenvertrag und gemeinsame Player-/PlaySession-Query-Brücke für native Quest-Objectives; CI ausstehend. QE-03B.2b.1/.2 liefern stabile dynamische Entity-/NPC-Owner; die Referenzspiel-Abnahme B.2b.3 bleibt offen. QE-03C.1/.2 liefern gezielte Änderungsnotifikation; PR #261 gemergt (CI erfolgreich, Run 52813704757). QE-03C.3 liefert den narrativen Owner mit Daten-Snapshot; QE-04–QE-16 bleiben offen. QE-02 wird gemäß ADR 008 in
A (Datenmodell), B (Core), C (Host-Integration) und D (erstes Authoring)
unterteilt.

| Paket | Umfang / Abhängigkeit | Verbindliche Abnahme |
| --- | --- | --- |
| QE-01 · Bestandsanalyse und Architektur (M3–M10) | Soll–Ist, Verantwortlichkeiten, bestehende Patterns und Schnittstellen, Anforderungen, offene ADRs: gemeinsamer Tick-/Event-/Action-Vertrag, Schema, Migration, Browser und NativeState. Keine produktive Änderung. | Analyse mit Revisionen/Dateipfaden, Review der Roadmap erfolgt (PR #243), [ADR 008](adr/008-quest-graph-core.md) vor QE-02 annehmen; geplante Nachweise klar getrennt. |
| QE-02 · Quest Core und gemeinsamer M5-Graph (M5/M8) | Nach QE-01: stabil versionierte Asset-/Node-/Pin-/Edge-IDs, Graphdefinition vs. Questinstanz, lokale Parameter, Start/Objective/Branch/Wait/Complete/Fail/Cancel, beschränkte Schritte, Definition/Runtime/Editor getrennt. Kompatibilitätsadapter für vorhandene Regeln; frühe generische Node-Registry am NativeModuleCatalog. | GL-freier SDK-Test: lineare und verzweigte Quest, getrennte Instanzen, Fehlpfad, unzulässiger Graph, Replay; Legacy `gameplay_logic/world` unverändert, Headless/PlaySession/Player nutzen denselben Step. |
| QE-03 · World State / Query Provider (M5/M8) | **A implementiert:** typisierter Query-Vertrag, Namespaces/Scopes, stabile Referenzform, geprüfte Asset-IDs, lesende GameLogic/GameState-Adapter. **B.1 implementiert:** stabile ECS-Referenzauflösung über LevelInstance und Registry, getrennte Unknown/Unloaded/Destroyed-Status, lesende Entity-Provider. **B.2a implementiert:** Native-Provider-Registrierung und gemeinsames Host-Wiring für native Objectives. **B.2b.1 implementiert:** stabile dynamische Native-Owner, Generation/Retirement und Scope-Isolation. **B.2b.2 implementiert:** run-lokale Host-NPC-Inkarnations-IDs, read-only NPC-Queries, Player-/PlaySession-Wiring. **B.2b.3 in Arbeit:** Referenzquest vorbereitet, Spiel-Engine-Pin und CI offen (Vogtland/FuhTowerDefense PR #133). **C.1 implementiert:** begrenzte exakte Query-Beobachtung mit geordnetem Änderungsbatch. **C.2 implementiert:** gemeinsame Run-Abhängigkeiten, NativeModule-Metadaten, Player-/PlaySession-Ticks und Batch-Zugriff für native Objectives; PR #261 gemergt, CI erfolgreich. **C.3 implementiert:** run-lokaler typisierter narrativer Owner, deklarierte Module, atomare Writes, lesende Provider und validierter Snapshot; PR #263 gemergt, Linux x64/ARM und Windows erfolgreich, macOS abgebrochen (Save-Datei/Migration QE-10). Kein doppeltes Inventar oder fremde Komponentenmutation. | A: zwei unabhängige Provider, Scope-Isolation, Unbekannt/Entladen/Zerstört-Vertrag, echte Legacy-Levelwechsel und Validierungsfehler getestet. B.1: reale Registry-Zerstörung/Indexwiederverwendung, Level-Root-Entladung/Neuerzeugung und echte LevelInstance-Materialisierung; B.2a: registrierte Modul-Queries, Scope/Typ/Namespace, gemeinsamer Probe-Adapter; B.2b.1: dynamische Owner, Status, Indexwiederverwendung und Root-Unload; B.2b.2: Host-NPC-ID, Name/Slot-Recycling, Defeat/Despawn und Levelwechsel; B.2b.3: Referenzspiel-Abnahme; C.1: deduplizierte Abhängigkeiten, Wert-/Statuswechsel, Tick-Reihenfolge und echter Levelwechsel; C.2: gemeinsame Host-Ticks, Änderungen ohne Quest, atomarer Probe-Fehler, Restart (CI erfolgreich); C.3: Typ-/Scope-Isolation, Snapshot-Rollback, native Objective-/Levelwechsel, Restart (Editor-CI offen). |
| QE-04 · Condition System (M5) | Nach QE-02–03: pure typisierte Prädikate, Composite AND/OR/NOT, Operatoren, Grenzwerte, Quest-/Entitäts-/Zeit-/Inventarabfragen, Registry mit Schemas; kurzer Condition-Inspector. | Verschachtelte/logische Bedingungen, Typfehler, fehlende Werte, deterministische Short-Circuit-Semantik und deklarierte Abhängigkeiten; alte AND-Regeln bleiben kompatibel. |
| QE-05 · Actions / Effects (M5/M8, TD-01/02/07) | Nach QE-03–04: registrierbare, schema-validierte Commands und Ergebnisse, Adapter für vorhandene set/add/item/timer/level/effekt/sound und ECS-Requests; Ausführungsbelege, Idempotenz, explizite Fehler/Retry/Compensation. | Mehrere Systeme reagieren auf dieselbe Entscheidung über ihre jeweilige Action-API; abgelehnte Kosten mutieren nichts, Retry zahlt Belohnung nicht doppelt, fehlende Capability diagnostiziert. |
| QE-06 · Events, globale Regeln und Konsequenzen (M5/M9) | Nach QE-02–05: typisierte Event-Payloads, Tick/Sequenz, Korrelation, Bridge von LogicInput/Requests und ECS-Ereignissen; Wait/Timer/Scheduler über Spielzeit, Once/Cooldown, persistent vorgesehene Jobs auch nach Questende. Geteiltes Kaskadenbudget statt zweiter Bus-Kaskade. | Zone, Modulereignis, Zustandsänderung und zeitversetzte Folge lösen deterministisch weitere Quest/Action aus; Pause, Levelwechsel, fehlendes Ziel und zyklische Kaskaden getestet; Save-Roundtrip QE-10. |
| QE-07 · Dialogsystem (M7/M8) | Nach QE-02–06: Sprecherbindung, verzweigte Zeilen/Optionen, Text-Keys/placeholders, Untertitel, optionale Audio-/Animationsrequests, Dialog-Presenter unabhängig vom HUD/Host; einfache Journal-/Zielansicht. | Dialog mit gesperrter Option und Folge, zwei Sprachen und Abbruch, keine Grafik-/Audio-Pflicht, gleiche Options-IDs in Headless und Player; Spieltexte bleiben Assets. |
| QE-08 · Decision System (M5/M6/M8) | Nach QE-04–07: Strategy-Schnittstelle für Player/regelbasierte/gewichtete RNG-/Utility-Entscheidung, optionale externe asynchrone KI mit strikt gültigen Options-IDs und Timeout. Entscheidungen am Fixed-Tick erneut prüfen. | Spieler und NPC wählen aus demselben Graphen; veraltete/unzulässige Wahl abgelehnt, Seed/Replay reproduzierbar, keine KI-/Netzpflicht. |
| QE-09 · Orchestrierung (M5/M8) | Nach QE-02–08: parallele Tokens und Join-Semantik, Subgraph/Subquest, optional Campaign/StoryArc, Abhängigkeiten zwischen Instanzen, Queststart aus globalen Guards, wiederholbare/parametrisierbare Quests. | Zwei gleichzeitig aktive Instanzen, verschachtelter Fork/Join, Teilquest, Cancel-/Fehlerausbreitung, qualifizierte Wiederholung und zyklische Abhängigkeit begrenzt; keine Kopplung an Genre. |
| QE-10 · Persistenz und Migration (M9) | Nach QE-02–09 (Snapshot-Vertrag bereits in QE-02/05/06): SaveGame/GameState erweitern um Definitionrevision, aktive Tokens, lokale Fakten, Historie, RNG, Scheduler und Action-Belege. NativeState-Save/Load-Parität in Editor/Player schließen; Save-/Fresh-/Mode-Lebenszeit und Migration. | Speichern mitten in Dialog/Wait/Parallelität, Neustart und Levelwechsel führen identischen Trace fort; alte Saves funktionieren oder begründete Migration, defekter Save/Backup, keine doppelte Belohnung. |
| QE-11 · Visueller Graph-Editor (M3/M5/M8, W3) | Nach QE-02 (kleine Authoring-Slices bereits dort): gemeinsamer ED-11-Logikgraph/Quest-Ansicht im FuhGameEditor, Knotenkatalog, typisierte Verbindungen, Zoom/Pan und Auswahl, Inspector, Asset-IDs, Undo/Redo/Batch/Draft. Kein Sofortschreiben wie aktuelles `game_set`. | Quest Start→Dialog→Choice→Action→Ende rein visuell und per MCP anlegen, bearbeiten, speichern/öffnen, undo/redo; invalid wiring verhindert, Play/Stop verändert keinen Entwurf, echte Screenshots. |
| QE-12 · Fach-Editoren (M7/M8, W3) | Nach QE-03–08/11: Dialog-, Condition-, Effect-, Global-Rule-Builder, schema-generierte Parameterformulare, Lokalisierungs-/Referenzauswahl, Journal-/Abhängigkeitsansicht, Vorlagen für Einsteiger. | Zwei Spielmodule registrieren unterschiedliche Felder/Actions ohne Editor-Sondercode; Bedingungen und verzögerte globale Folge via UI/MCP, fehlende Referenzen verständlich markiert, Draft/Undo/Reload. |
| QE-13 · Debugger und Simulator (M5/M8) | Nach QE-06/08–12: GP-13 Debugger, Breakpoints, Step/Watch, Trace/Correlation, sandboxed Provider/Actions, zeitlicher Sprung und begrenzte alternative Pfade; Wiedergabe ohne echte externe Effekte. | Konsequenzen bis in andere Quest verfolgbar, Seed/Input reproduziert Trace; Pause/Step und Branch-Explorer verändern weder echte Saves noch Projektdateien. |
| QE-14 · Validierung und Abnahme-Härtung (M5/M8/M10) | Validierung ab QE-02 verpflichtend; danach umfassende Typ-/Referenz-/Abhängigkeitsprüfung, Erreichbarkeit, Sofort-Zyklen/Ausführungsbudget, Join-/Subquest-Probleme, Import/Export und verständliche Diagnosen, Headless-Golden-/Pfadtests. | Fehlerhafte Graphen und Referenzen beim Laden/Export zuverlässig abweisen; Warnungen getrennt; begrenzte große Graphen/Queue, Legacy- und Migrations-Regression, identische Trace-Hashes auf CI-Plattformen. |
| QE-15 · Game Integration SDK und Portabilität (TD-01B, M10, W2–W4) | Extension-Verträge ab QE-02, abschließende stabile API: NativeModuleCatalog-Registrierungen, Metadaten/Capabilities, Host-Adapter und Paketconsumer, Export mit Quest-Assets; kein neues Plugin-/Skript-System. Browser W2 Runtime, W3 Editor, W4 Export abhängig vom Web-Strang. | Unabhängig installierter SDK-Consumer registriert Nodes/Provider/Actions/Events/Strategy, keine Engine-Änderung; fehlende Module sicher erkannt; Headless/Native/Browser soweit W-Stufen verfügbar mit demselben Input-/Save-/Trace-Test. |
| QE-16 · Referenzprojekte (M8/M9/M10) | **Implementiert (01.01.2027):** Nebenaufgabe „Kräuterfrau“ und Hordensturm-Aufgabe „Mutprobe“ in FuhTowerDefense (PR #136), neutrales Beispiel `examples/greenhouse` (QE-15). **Offen:** Pi 5 und Browser. Ursprünglicher Umfang: nach QE-02–15: zwei Szenarien in Call of the Vogt/FuhTowerDefense (Vogtland-Story und TD/Endlosmodus im selben Repo) plus neutrales unabhängig gebautes SDK-Beispiel; inkrementelle Adapter für `story`, `journey`, `waves`, `state`. | Verzweigte Nebenaufgabe mit dauerhafter Folge über Levelwechsel; TD-Entscheidung verändert Folge-Welle ohne Dialogzwang; unabhängiges Genre nutzt unveränderte Engine. Save/Migration, Tests, Tutorial, native CI, Pi-5-Messungen und Browser nach W2–4 dokumentiert. |

**Lieferstrategie:** Kleine PRs, in der Reihenfolge nach Abhängigkeiten.
QE-02 bis QE-10 liefern zuerst ein vollständiges minimal nutzbares
Runtime-Szenario; Graph-/Inspector-Authoring, Schema, Validierung und
Unit-Tests wachsen gemäß Editor-first bereits mit jedem konfigurierbaren
Slice. QE-11–QE-15 vervollständigen und stabilisieren, nicht erst dort
einführen. QE-16 schließt die Referenzabnahme; frühe Spieladapter-Proben
sind zulässig, sobald ihre API stabil ist. Keine neue Implementierung
vor Review der Analyse. Bestehende Stabilitäts-, VFX- und Web-Prioritäten
werden nicht umsortiert.

**QE-04 – Teillieferungen:** A liefert den [typisierten Composite-Kern](concepts/conditions.md)
mit vierwertigem Ergebnis, exakten Dependencies und deterministischem
Short-Circuit (PR #264 gemergt, Linux x64/ARM und Windows erfolgreich,
macOS abgebrochen). B liefert versionierte JSON-Condition-Dokumente,
Schema-/Registry-Metadaten, manifestselektierte Native-Prädikate und
atomare SDK-Registry (PR #265 gemergt, Plattform-CI erfolgreich, Run 52855814814).
C.1 bindet eingebaute Conditions an versionierte Quest-Guards, deren
Fixed-Tick-Auswertung, Snapshot-Identität und gemeinsame Host-Watches an
(PR #267 gemergt, Plattform-CI erfolgreich, Run 52863672815). C.2 ergänzt die manifestselektierten
Native-Prädikate in eingebetteten Guards (PR #269 gemergt, Linux x64/ARM und Windows erfolgreich, macOS abgebrochen, Run 52867162873).
C.3.1 liefert die visuelle Baumansicht für eingebaute Conditions mit Guard-Erstellung,
UND/ODER/NICHT, Vergleich/Status, Undo/Redo/Save und GUI-Smoke (PR #270 gemergt, Linux x64/ARM und Windows erfolgreich, macOS abgebrochen, Run 52870776135).
C.3.2 ergänzt die schema-gesteuerte Native-Prädikat- und Faktadress-Auswahl im Inspector, inklusive typisierter Argumente, ausgewählter Provider-Metadaten, Undo/Redo, Tutorial und GUI-Smoke für die Faktadress-Auswahl (PR #273 gemergt, alle vier Plattformen erfolgreich, Run 52933577888). Legacy-AND und vorhandene Boolean-Branches bleiben kompatibel.
Referenzspiel- und Browser-Abnahme bleiben offen.

**QE-05 – Teillieferungen:** A liefert den [Command-/Action-Vertrag](concepts/actions.md)
mit typisierten Pflichtargumenten, exakter Capability-Version, registrierten
Handlern, explizitem Ausführungsstatus und begrenztem run-lokalem,
idempotentem Beleg-Ledger (PR #274 gemergt, alle vier Plattformen erfolgreich, Run 52937246090).
B.1 bindet manifestselektierte NativeModule-Metadaten/Handler und den
vorhandenen NarrativeFacts-Owner an (typisierte Set/Unset-Capabilities,
aktive Registry-Auflösung, SDK-Integrationstest; PR #275 gemergt, Linux x64/ARM
und Windows erfolgreich, macOS abgebrochen, Run 52941336746). B.2a bindet
GameLogic-Variablen, Inventar und Timer mit kosten-/kapazitätsgeprüften
Commands, Scope-Schutz und geordneten Änderungsereignissen im bestehenden
Regelbudget an (PR #276 gemergt, alle vier Plattformen erfolgreich, Run 52947699181).
B.2b liefert sechs typisierte Host-Requests (Levelwechsel, Teleport, Effektstart/-stopp,
Sound und Servo) mit aktiver Level-/Asset-/Zielvalidierung, gemeinsamem Tick-Budget
und Schutz vor Travel-Konflikten (PR #278 gemergt, alle vier Plattformen erfolgreich, Run 52953363910).
C.1 liefert versionierte Action-Knoten mit typisierten Literalargumenten,
drei Pflichtausgängen (applied/rejected/error), ausgewählter Schema-Prüfung,
MCP-Metadaten/Batch-Authoring und SDK-QuestRuntime-Ausführung mit eigenem
Run-Ledger und Wiederholungsidentität (implementiert, Plattform-CI ausstehend).
C.2 verdrahtet die gemeinsame Player-/PlaySession-Fixed-Tick-Ausführung und ergänzt
Parameter-, Variablen- und Fakt-Bindings. Die schema-gesteuerte visuelle Konfiguration (C.3)
ist Teil von QE-11/12.

**QE-05C.2 bis QE-10 – gemeinsame Lieferung (01.01.2027):** [Quests im laufenden Spiel](concepts/quest-ablauf.md):
Ereignisse und automatische Starts, verzögerte Folgen mit Wiederholung nach Ablehnung, Gespräche, Tagebuch,
Entscheidungen (Spieler, extern, Reihenfolge, Zufall, Nutzen, Modul), parallele Zweige, Teilquests, Quest-Fakten, Spielstände mit
Migration in Player und Spielprobe. Beispiel `examples/ferry_market`, [Tutorial 49](tutorials/49-quest-gespraeche.md).
Offen daraus: Referenzspiel (QE-16), Browser, Pi-5-Messung.

**QE-11 bis QE-14 – Graph-Editor, Formulare, Testlauf, Warnungen (01.01.2027):** [Quest-Editor](concepts/quest-editor.md),
[Tutorial 50](tutorials/50-quest-graph.md). **QE-12 vollständig (02.01.2027):** globale Regeln,
Vorlagen und Übersicht der Zusammenhänge, [Tutorial 57](tutorials/57-quest-uebersicht.md).

**QE-15 – Quests im SDK (01.01.2027):** `examples/greenhouse` mit dem Modul `examples/package_consumer/greenhouse.cpp`, gebaut nur gegen
das installierte Paket: eigenes Ereignis, Entscheidung, Wert, Aktion und Ziel; Spielstand und Wiederholung mit gleicher Prüfsumme
auf allen CI-Plattformen. [Tutorial 51](tutorials/51-quest-modul.md). Offen: Browser (W2–W4).

**Definition of Done für jeden PR:** dokumentierte API und aussagekräftige
Bezeichner, Konzept/Nachweis in `docs/traceability.md` und bei neuen APIs
`concepts/spiel-schnittstellen.md`, Unit-/Integrationstests, vorhandener
Layering-Guard und CTest auf Linux x64/ARM64, Windows, macOS; sichtbare
Editor-Funktionen mit echten Screenshots und Tutorial. Pi 5 mit
Tick-/RAM-Budget messen; browserfähiger C++17-Kern ohne native GL-/Datei-/
Thread-/Prozesspflicht, Web-Abnahme an W2/W3/W4 koppeln. Schutzrechts-/
Lizenzprüfung gemäß AGENTS.md vor prüfpflichtiger Implementierung. Nur
registrierte, vertrauenswürdige Host-Erweiterungen; keine konkrete
Spielhandlung, Spieledaten oder neue Laufzeitabhängigkeit im Kern.

<a id="cin"></a>

## CIN-01–CIN-16 – Cinematic, Intro und Cutscene-System (01.01.2027)

**Ziel:** ein allgemeiner Sequencer mit professioneller Regie- und
Timeline-Bearbeitung für Start-/Endsequenzen, Echtzeit-Zwischenszenen,
Kamerafahrten, Rückblenden, Quest-/Dialog-Inszenierung, Levelübergänge
und optionale vorgerenderte Filme. Spielinhalte, Storyboard, Logo,
Musik, Figuren und Stil bleiben im jeweiligen Spielrepository.

**Ist-Stand / Architektur:** [CIN-01 Soll–Ist, Architektur und Abnahme](concepts/cinematics.md).
CIN konkretisiert GEN-2, GEN-A4 und CAM-2 sowie GP-1/2, ANI-2–10,
AUD-1–9, ED-3/4/12–18, VFX-1–5 und TIER-1–8.
Bestehende Kamera-Rigs, Modell-/Animationsmarker, VFX-Zeitachsen,
EffectPool, AudioEngine/MusicStream, PrepareLevel/Travel, NativeModule-
Schnittstellen, QuestHost/Action-/Event-/Dialog-Verträge und
Draft/CommandStack werden wiederverwendet. FuhGLCore/FuhGlGraphics
bleiben Eigentümer der Plattform-/Grafik-/Animationsgrundlagen.
Keine zweite Runtime für Quests, kein zweiter Asset-Katalog, Mixer,
Renderer oder Editor.

**Status (02.01.2027):** CIN-01 bis CIN-16 umgesetzt, [Stand je Paket](concepts/cinematics.md#stand). Offen bleiben Prüfungen, die echte Geräte oder Menschen brauchen:
Raspberry Pi 5, echte Grafikkarte, echter Controller, Hörprobe; dazu der Browser (kein Web-Player) und die vollständige Patentrecherche vor einem kommerziellen Release.

| Paket | Umfang / Abhängigkeit | Verbindliche Abnahme |
| --- | --- | --- |
| CIN-01 · Bestandsanalyse und Architektur (M3–M10) | Soll–Ist mit Revisionen, Master-Prompt-Ziele, Verantwortlichkeiten, bestehende Patterns, offene ADRs und Referenzworkflow; Verknüpfung zu QE, VFX, ANI, CAM, Web und SDK. Noch kein Code. | Statisch belegte Bestandsanalyse, Konzept, Roadmap und Nachweisübersicht; ADR vor CIN-02 zur Abnahme, offene Plattform-/Rechts-/Qualitätsfragen benennen. |
| CIN-02 · Versioniertes Cinematic-Asset (M3/M7) | Nach CIN-01/ADR: optionale Sequenz-/Track-/Shot-/Clip-/Cue-/Keyframe-IDs, Dauer/Clock, Typen, Revision, Asset-/Actor-Bindings, Limits, Validierung und Roundtrip; Manifest, AssetDatabase und Export erweitern, kein Skriptzwang. Frühe Draft-/MCP-Metadaten. | Gültige Sequenz speichern/laden, unbekannte Versionen, doppelte IDs, falsche Typen, Zeitüberschneidungen, fehlende Assets und Budgetüberlauf abweisen; Altprojekte identisch, fehlende Medien klare Diagnose. |
| CIN-03 · Timeline-Runtime und Lifecycle (M1/M5/M7) | Nach CIN-02: GL-freier deterministischer Sequencer, State-Pattern, stabile Cue-Ordnung, begrenzte Schritte, Pause/Resume/Step/Seek/Stop, Tick-/Präsentationszeit und isolierte Vorschau; gemeinsame Host-Schnittstelle und Pre-/Post-Ownership vorbereiten. | Gleiches Cue-Protokoll bei verschiedenen Frameraten, gleichzeitigen Cues, großen Zeitsprüngen, Pause/Abbruch; Preview löst keine echten Actions aus; kein Auto-Start durch Asset-Laden. |
| CIN-04 · Filmische Kameraführung (M4/M7, CAM-1/2) | Nach CIN-03: zeitgesteuerte Shot-/Kamera-Tracks, Keyframes/Easing, Blickziel, FOV, fachgerecht geprüfte Pfade, optional Kollisionsstrategie; bestehende Kamera-Rigs, stabile Entity-/Socket-Bindings, Kamerabesitz und Komfort. | Reproduzierbare Kamerafahrt, kontrollierte Schnitte, Zielbewegung/fehlendes Ziel, Release bei Skip/Fehler/Travel; alte Spielkameras unverändert. |
| CIN-05 · Schnitt, Blenden und Host-Übergänge (M1/M7/M10) | Nach CIN-03/04: Shots, Crossfade/Fade, Szenenübergang innerhalb desselben Fensters/Players, optional Intro-/Menü-/Gameplay-/Abspann-Lifecycle mit PrepareLevel und Ladefortschritt. | Ohne zweites Fenster von Sequenz zu Menü/Spiel, flüssige Übergabe der Kamera/Controls, fehlendes optionales Asset und Abbruch mit Fallback; keine übrig gebliebenen Zustände. |
| CIN-06 · Actor-, Objekt- und Clip-Regie (M7, ANI) | Nach CIN-03; auf vorhandenen Clip-/Mesh-/Socket-/Marker-Verträgen aufbauen, mehrere Actors, Transform-/Animationsspuren, Blending und weitere ANI-Features nur nach verfügbarer geprüfter Implementierung; visuelle Pose von Gameplay trennen. | Zwei Figuren/Objekte koordiniert, Marker einmalig auch bei übersprungenen Frames, fehlender Actor/Clip diagnostiziert, Pause/Seek und Rückgabe ohne versteckte Physik-/Gameplay-Mutation. |
| CIN-07 · Licht, Wetter und VFX-Automation (M7, VFX) | Nach CIN-03/06-Bindings: Effektclip-ID, Start/Stop, Anker/Sockel, Intensität und Licht-/Wetterautomation über vorhandene APIs; bestehende Layer-/Kurven-/Marker- und Budgetlogik. | Mehrphasige Regieszene mit Lichtwechsel, Effekt und animiertem Anker; Budget/Low-Fallback, keine Effektlecks nach Skip/Travel; Gameplay-Trace bei VFX aus unverändert. |
| CIN-08 · Filmisches Post-Processing (M7, Upstream) | Nach CIN-04 und bestätigten FuhGlGraphics/FuhGLCore-Fähigkeiten: zeitgesteuerte bestehende Focus-/Exposure-/Tonemap-/Farb-/Bloom-Parameter; Tiefenschärfe und weitere Verfahren nur nach Upstream-/Schutzrechts-/Tierprüfung, keine Shader-Kopie. | Vergleichsbilder Standard/High, definierter Rückfall bei nicht verfügbarer Funktion, Reduced-Motion-/Blitz-Komfort; Frame-/VRAM-Messwerte und keine Gameplay-Abhängigkeit. |
| CIN-09 · Audio- und Sprach-Zeitachse (M4/M7, AUD) | Nach CIN-03: bestehender Mixer, MusicStream und räumliche Quellen; Cues, Fades, Ducking, Stille, Sprache, Listener, Audio-/Präsentations-Clock und Drift-Diagnose, keine neue Mixer-Instanz. | Synchronisierte Bewegungs-/Audio-Cues mit Testsignal, Audio aus/fehlendes Gerät, Pause, Resume, Skip und keine alten Stimmen nach Ende; gemessene Drift, Dropouts und Speicher. |
| CIN-10 · Medienwiedergabe und Asset-Streaming (M7/M10, W2–W4) | Nach CIN-02/03/05/09: optionaler plattformneutraler Medien-Adapter für Film/Bild/Motion-Comic, Streaming, Clock, Format-/Größenprüfung, asynchrone Vorbereitung und Fallback; Codec-/Patent-/Lizenzprüfung vor Backend-Auswahl. | Lokales Medium mit synchroner Audio-/Bild-Zeit, beschädigte/fehlende/unbekannte Datei und fehlender Codec sicher behandeln, bounded decode/upload, kein externer Player/Netzwang; gleiche Finish-/Skip-Semantik. |
| CIN-11 · Texte, Logos und Untertitel (M7/M8, ED-13) | Nach CIN-03/05, mit bestehender HUD-/Lokalisierungs-/Dialog-API: Title-Reveal, Bild-/Texteinblendung, Sprecher, Untertitel, safe area, responsive Aspect-Ratio/HiDPI; nur Projektassets. | Zwei Sprachen, lesbare stumme Wiedergabe, 16:9/21:9/4:3 und kleine Fenster, Kontrast/Skalierung/fehlende optionale Ressource; eigene Assets in unabhängigem Projekt. |
| CIN-12 · Skip, Eingabe, Komfort und Präferenzen (M4/M7/M9) | Nach CIN-03/05; Skip-/Pause- und saubere Input-Kontexte für Tastatur, Maus, Controller, später Browser/Touch; Profiloption wiederholter Starts, Replay im Menü, bestehende Grafik-/Audiowünsche und Komfort. Die Verträge bereits ab CIN-03, vollständige Hosts hier. | Eingabe-Smokes, First-/Repeat-Start, explizite Skip/Replay-Option, kein Eingabe-Durchrutschen zum Spiel, Reduced Motion, Untertitel/Audio aus, Skip/Fehler führt sicher zum Ziel statt Freeze. |
| CIN-13 · Quest-/Dialog-/Event-Integration (M5/M8/M9, QE-05–10) | Nach CIN-03/12 und QE: Start/Await/Finish/Skip/Failed über vertrauenswürdige Actions/Events, interaktive Choice-Punkte, notwendige Gameplay-Cues über vorhandenen Ledger/Owner, explizite Fehler-/Abbruchpfade; Save-/Restore-Grenze gemeinsam mit QE-10. | Intro/Quest-Szene startet/endet deterministisch und führt zu Choice/Folgen; Skip spielt keine dekorativen Cues nach, erforderliche Folgen genau einmal, keine implizite Entscheidung; Retest nach Travel, Save/Load, Retry und fehlendem Target. |
| CIN-14 · Visueller Cinematic-Editor (M3/M7, W3) | Nach CIN-02–13 (kleine Authoring-Slices bereits ab CIN-02): integrierte Mehrspur-Timeline, Shots, Snap/Zoom, Keyframe-/Kurveninspector, Play/Pause/Step/Seek, Vorschau, Diagnose, Einsteiger-Vorlagen/Expertenmodus, GUI und MCP mit denselben validierten Commands. | Neutrale Szene mit Kamera, Actor, Licht, VFX, Audio, Untertitel, Events ohne C++ erstellen; Undo/Redo, Save/Reopen, Vorschau/Player-Parität, unveränderte Projektdateien beim Preview-Abbruch, echte Editor-Bilder und Tutorial. |
| CIN-15 · Ressourcen, Portabilität und Export (M2/M7/M10, W2–W4) | Nach CIN-03–14, Budgets und Portabilität ab Beginn: Cache/Streaming/Upload, skalierbare Qualität, CPU/GPU/RAM/VRAM/Audio-/Load-Diagnostik, unabhängiger SDK-Consumer, native CI, Pi 5 und Browser-Adapter; Cook/Export schließt referenzierte Assets und Lizenzinventar ein. | Reproduzierbare Benchmark-Szenen mit p95/p99-Framezeit, Speicher, Dropouts/Drift und Ladezeit; native Linux x64/ARM64/macOS/Windows, Pi-5-Smoke, Browser nach W-Stufen, fehlendes Feature/Fallback und exportierter Player ohne Editor. |
| CIN-16 · Referenzproduktion und Qualitätsabnahme (M8/M10) | Nach CIN-02–15: neutrales SDK-Beispiel sowie FuhTowerDefense/Call of the Vogt als Spielintro und Echtzeit-Quest-/Dialog-Szene; existierenden Motion-Comic als Übergang erhalten, inkrementell adaptieren. Storyboard, Assets, Musik, Logo und Regie bleiben im Spiel. | Erster/wiederholter Start, Skip, Dialog-/Konsequenz-Pfade, Grafik-/Audio-/Performance-/Rechteprüfung, keine Regression von Kampagne/Endlosmodus; echte Screenshots/Videos, Hör-/Sichttest, Tutorial und dokumentierte Hardware-/Browser-Grenzen. |

**Lieferstrategie:** Kleine PRs, zuerst ADR und CIN-02/03-Kern plus
frühe isolierte Authoring-/Runtime-Probe, danach funktionale vertikale
Slices. CIN-04–12 können nach ihren Abhängigkeiten parallel zu
bestehenden ANI-/CAM-/AUD-/VFX-Arbeiten wachsen; CIN-13 nutzt die
vorhandenen QE-Verträge, CIN-14 vervollständigt den schrittweise
mitgelieferten Editor. CIN-15 härtet ab, CIN-16 produziert die
Referenzabnahmen. Bestehende QE-, VFX-, Web- und
Stabilitätsprioritäten bleiben gültig; keine ungeprüfte Upstream-
Technik vorziehen. Kein spezifischer Spielinhalt in FuhGameEngine.

**Definition of Done für jeden CIN-PR:** bestehende Patterns und Layering,
klare/dokumentierte APIs und Variablennamen, Konzept/Nachweis in
traceability.md, bei neuen APIs auch Schnittstellen für Spiele,
Unit-/Integrationstests (GL-freier Kern), GUI-/MCP-Smokes mit echten
Bildern und Tutorial für neue bedienbare Funktionen. CI auf Linux
x64/ARM64, macOS, Windows; Browser abhängig von W2/W3/W4, Pi 5 als
Tier-L-Abnahme. Ressourcen- und Accessibility-Regression,
keine Behauptung ungeprüfter Grafikqualität/FPS. Schutzrechts-
und Lizenzprüfung gemäß AGENTS.md vor neuen prüfpflichtigen
Verfahren, Codecs oder Abhängigkeiten; keine kommerzielle Freigabe
allein durch technische Tests.
