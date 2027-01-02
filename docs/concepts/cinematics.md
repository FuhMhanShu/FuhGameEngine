# Generisches Cinematic-, Intro- und Cutscene-System (CIN)

**Status:** Im Player und im Editor nutzbar (02.01.2027, [ADR 009](../adr/009-cinematic-kern.md)). Ab „Revisionsbasis“ ist die Seite die Planung aus CIN-01.

<a id="stand"></a>

## 0. Was es heute gibt

Zum Mitmachen: [Tutorial 55](../tutorials/55-zwischenszenen.md) (Datei), [Tutorial 58](../tutorials/58-szenen-editor.md) (Editor). Beispiel: `examples/cutscene_demo`.

| Paket | Stand |
| --- | --- |
| CIN-02 Datei | fertig |
| CIN-03 Ablauf | fertig |
| CIN-04 Kamera | fertig: Fahrten gerade oder als Kurve, Schnitte, Blickziele, Überblenden, Ausweichen vor Wänden |
| CIN-05 Blenden und Übergänge | fertig: Blenden, Rückgabe an die Spielkamera, weiter in ein anderes Level oder ins Startmenü |
| CIN-06 Figuren | fertig: Weg, Blick, Bewegung, weicher Wechsel zwischen Bewegungen |
| CIN-07 Licht, Wetter, Effekte | fertig |
| CIN-08 Bildlook | fertig: Helligkeit, Glanz, dunkle Ecken, Korn, Tiefenschärfe. „Standard“ zeigt nur die Helligkeit |
| CIN-09 Ton | fertig: Klänge, Musik, Stimmen, Absenken, Messung der Abweichung. Nicht mit dem Ohr geprüft |
| CIN-10 Bilder und Filme | fertig für Bilder und Bildfolgen; andere Filmformate liefert das Spiel über eine Schnittstelle |
| CIN-11 Texte und Bilder | fertig |
| CIN-12 Überspringen und Komfort | fertig; Controller nicht mit echtem Gerät geprüft, Browser offen |
| CIN-13 Quests | fertig: starten, reagieren, mitten in der Szene entscheiden und speichern |
| CIN-14 Editor | fertig: Zeitachse, Formulare, Vorlagen, Rückgängig, Vorschau, Prüfung; dieselben Befehle über MCP. Kein Kurveneditor: Übergänge wählt man aus vier Arten |
| CIN-15 Messen und Export | Messung, Export und SDK fertig; Pi 5, echte Grafikkarte und Browser offen |
| CIN-16 Referenz | neutrales Beispiel fertig (`examples/cutscene_demo`, `examples/package_consumer/cutscene.cpp`); die Szene im Spiel steht in dessen Repository |

### Die Datei

`scenes/NAME.cinematic.json`, im Manifest als Asset. Zeiten in ganzen Millisekunden ab Beginn.

| Feld | Bedeutung |
| --- | --- |
| `duration` | Länge, höchstens 30 Minuten |
| `holdWorld` | `true` (Standard): Das Spiel steht solange still |
| `skippable` | darf übersprungen werden |
| `once` | Wer die Szene schon gesehen hat, bekommt sie nicht noch einmal. Nur ihre nötigen Ereignisse kommen. Gilt für alle Spielstände; einmal je Spielstand regelt eine Variable im Spiel. Nicht zusammen mit `choices` |
| `replay` | Wer sie gesehen hat, findet sie im Pausemenü unter „Szenen“, solange alle ihre Orte im Level stehen. `name` ist der Titel, auch als Textschlüssel |
| `level`, `at` | danach geht es in diesem Level weiter, an dieser Platzierung. Braucht eine `game.json` |
| `menu` | danach kommt das Startmenü, zum Beispiel nach dem Abspann |
| `hideHero` | die Spielfigur ist nicht zu sehen, zum Beispiel weil eine Figur sie spielt |
| `bars` | schwarze Balken, Anteil der Bildhöhe je Balken, 0 bis 0,25; HUD, Heldenring und Zielmarke sind während jeder Szene aus |
| `release` | so lange gleitet die Kamera am Ende zurück zum Spiel |
| `duck` | 0 bis 1: so viel leiser wird alles andere, während eine Stimme spricht |
| `shots` | Einstellungen: `start`, `end`, `blend`, `path`, `avoid`, dazu 1 bis 32 `keys` mit `at` (ab Beginn der Einstellung), `eye`, `look`, `fov`, `ease` (`smooth`, `linear`, `in`, `out`), `blur`, `focus`. In Lücken zeigt das Spiel sein eigenes Bild |
| `fades` | Farbe über dem Bild: `from`, `to` (0 bis 1), `color` |
| `captions` | `kind` `subtitle` oder `title`, `speaker`, `text`: Textschlüssel oder Worte |
| `actors` | Figuren: `start`, `end`, `model` (Mesh des Projekts oder eines Moduls), 1 bis 32 `keys` mit `at`, `point`, `turn`, `ease`, `model`, `cycle`, `blend` |
| `effects` | Effekte: `start`, `end`, `effect` (Asset) und `point` oder `actor` |
| `lights` | Lichter nur für die Szene: `start`, `end`, `soft`, `point` oder `actor`, `color`, `intensity`, `range` |
| `sky` | Tageszeit und Wetter: `at` und mindestens eines von `light`, `rain`, `clouds`, `storm`, `fog` (0 bis 1), `hour` (0 bis 24). Ein Wert steht in allen Schlüsseln oder in keinem |
| `looks` | Bildlook: `at`, `exposure`, `glow` (1 = wie im Spiel), `vignette`, `grain` (0 bis 1) |
| `pictures` | Bilder und Filme: `start`, `end`, `soft`, `picture` (Asset), `fit`, `from`, `to`, `ease` |
| `choices` | Entscheidung zum Zeitpunkt `at`: 2 bis 6 `options` mit `text` und `event` |
| `cues` | einmal zum Zeitpunkt `at`: `kind` `event`, `sound`, `voice` oder `music`, `name`; bei Klängen und Stimmen `place`, bei Musik `fade`, bei Ereignissen `required` |

Ein Punkt (`eye`, `look`) ist eine Platzierung (`place`) oder die Spielfigur (`hero`), verschoben um `offset` Meter. `turned` dreht den Versatz mit der Platzierung.
Fehlt die Platzierung, entfällt nur diese Einstellung, und der Player nennt sie.

### Kamera

- `"path": "curve"` führt in einem Bogen durch alle Schlüssel. Nimm dazu `"ease": "linear"`, sonst hält die Kamera an jedem Schlüssel an.
- `"avoid": true` rückt die Kamera näher heran, wenn eine Wand oder ein Hügel vor dem Blickziel steht.
- `blur` macht alles weich, was nicht im Schärfepunkt liegt. Der liegt am Blickziel oder `focus` Meter vor der Kamera. Nur in „hoch“, und nicht, wenn der Player Rechenzeit sparen muss.

### Figuren

- Zwischen zwei `keys` läuft die Figur und blickt voraus. Steht sie, blickt sie nach `turn` (Grad, 0 blickt nach -Z).
- Ihre Bewegung folgt dem Weg, wenn das Modell eine Schrittlänge hat. `cycle` gibt stattdessen die Dauer einer Runde in Millisekunden vor, `"repeat": false` hält am letzten Bild an.
- Sie steht auf dem Gelände. `"ground": false` nimmt die Höhe aus den Punkten, zum Beispiel auf einer Brücke oder im Keller.
- `model` an einem Schlüssel wechselt die Bewegung, `blend` lässt sie ineinander übergehen. Das geht, wenn beide Meshes aus derselben Datei kommen (`animation` im Mesh wählt den Clip, `none` ist die Ruhehaltung). Sonst wechselt das Bild hart.
- Zwischen den Bildern eines Modells wird übergeblendet, damit Bewegungen aus der Nähe flüssig sind.
- Sie ist nur Bild: Niemand stößt an sie, niemand greift sie an.

Ein Effekt mit `actor` geht mit der Figur mit. Sein `offset` zählt dann von ihren Füßen, -Z ist vorn.

### Licht, Wetter und Bildlook

`lights`, `sky` und `looks` gelten nur für das Bild. Danach ist der Himmel des Spiels wieder da, und das Spiel erfährt nichts davon. Lichter mit `actor` gehen mit der Figur mit.
Im Dungeon wirkt `sky` nicht.

### Bilder und Filme

`fit`: `free` setzt die Mitte auf `x`, `y` und die Höhe auf `size` (Anteile des Fensters), `contain` passt das Bild ganz hinein, `cover` füllt das Fenster; `size` zoomt dann.
Von `from` nach `to` gleitet es. Mehrere große Bilder nacheinander, dazu Stimmen und Untertitel, ergeben einen Motion Comic.

Ein Film ist ein Asset `NAME.film.json` mit einer Bildfolge. Seinen Ton setzt du als `voice`, `sound` oder `music`:

```json
{"formatVersion": 1, "pictures": "dawn/###.jpg", "first": 1, "count": 40, "rate": 8}
```

- Bilder werden zwei Sekunden vorher auf einem eigenen Thread gelesen. Höchstens vier liegen bereit, zu späte fallen aus.
- Fehlt eine Datei oder ist sie beschädigt, nennt der Player sie, und die Szene läuft weiter.
- Höchstens 2048 Pixel je Seite. Der Export nimmt alle Bilder mit.
- Andere Formate meldet ein Spielmodul mit `NativeModule::media` an: Endung und ein `project::MediaReader`. Die Engine bringt keinen Videocodec mit. Lizenz und Patente eines Codecs prüft, wer ihn einbaut.

### Stimmen

Eine `voice` ist ein Klang aus `audio.json` oder ein Klang-Asset. Sie läuft auf dem Sprachkanal, verstummt mit der Szene und wartet im Menü mit. Musik, Effekte und Umgebung werden
um `duck` leiser. Laufen Stimme und Bild auseinander, folgt das Bild der Stimme, höchstens 5 % schneller oder langsamer. Nach der Szene steht die größte Abweichung in der Ausgabe.

### Entscheiden

An einer Entscheidung wartet die Szene. Pfeiltasten, Ziffern, Maus oder Controller wählen, das Ereignis der Antwort kommt wie jedes andere an. Überspringen hält an der nächsten Entscheidung an:
Niemand entscheidet für den Spieler.

### Tasten

Leertaste, Enter, E oder Klick überspringt (zweimal). **Esc** öffnet das Pausemenü, auch dort steht „Szene überspringen“. **F5** speichert mitten in der Szene, sie geht nach dem Laden dort weiter.
Eine wiederholte Szene aus dem Menü hat keine Folgen und lässt sich nicht speichern.

### Aus Regeln und Quests

Starten: Regel `cinematic` oder Questaktion `engine.host.cinematic.play`. Warten: Regel mit `cinematic_event` oder `cinematic_end`, die eine Variable setzt.

```json
{"id": "after", "when": {"event": "cinematic_end", "source": "opening"}, "then": [{"do": "set", "target": "seenOpening", "value": 1}]}
```

### Aus einem Spielmodul

```cpp
registry.emplace<runtime::PlayCinematic>(registry.create(), runtime::PlayCinematic{"opening"});
registry.each<runtime::CinematicEnded>(/* genau einmal je Szene, danach löschen */);
```

`CinematicEvent` meldet Ereignisse, `StopCinematic` bricht ab. Hält die Szene die Welt an, kommen Ereignisse erst nach ihrem Ende an. Soll währenddessen
etwas geschehen, nimm `holdWorld: false`; Tasten und Klicks erreichen das Spiel dann trotzdem nicht.

Solange eine Szene ihre eigene Kamera zeigt, blendet der Player die Wegpfeile (`runtime::RoutePreview`) am Boden aus.

Wer **Kamerareaktionen** unter „Lesen und Sehen“ ausschaltet, sieht ruhige Standbilder statt Fahrten.

### Im Editor

Der Reiter **Szenen** zeigt jede Spur auf einer Zeitachse, darüber das Bild durch die Kamera der Szene: [Tutorial 58](../tutorials/58-szenen-editor.md). Himmel, Tiefenschärfe und Glanz sind nur im Player zu sehen.
Gearbeitet wird an einem Entwurf mit eigenem Rückgängig (64 Schritte). Die Datei ändert sich erst beim Speichern, und nicht, wenn sie inzwischen jemand anders geändert hat.

### Befehle im Editor

| Befehl | Wirkung |
| --- | --- |
| `cinematic_list`, `cinematic_create` | Szenen auflisten, eine neue anlegen |
| `cinematic_open`, `cinematic_inspect`, `cinematic_close`, `cinematic_save` | Entwurf öffnen, lesen, schließen (`discard`), speichern |
| `cinematic_edit` | 1 bis 128 `operations` als ein Schritt: `set`, `add`, `remove`, `duplicate`, `move`, `template` |
| `cinematic_undo`, `cinematic_redo` | nur für die offene Szene |
| `cinematic_form` | Felder eines Dings mit Wert und Auswahl, `path` leer = die ganze Szene |
| `cinematic_check` | was nicht stimmt: fehlende Orte und Assets, Lücken, Text zu kurz zum Lesen |
| `cinematic_at` | was in einem Moment zu sehen ist, bei offener Szene der Entwurf |
| `cinematic_get`, `cinematic_set` | ganzes Dokument lesen oder ersetzen, sofort gespeichert, kein Rückgängig |

Ein Pfad nennt Spur, Name und Feld: `duration`, `shots/wide`, `shots/wide/keys/1/fov`, `sky/0/light`.

```text
cinematic_open {"asset":"opening"}
cinematic_edit {"operations":[{"op":"template","kind":"talk","at":6000,"place":"gate"},{"op":"set","path":"bars","value":0.12}]}
cinematic_save {}
```

### Prüfen

```sh
fuhgame_player examples/cutscene_demo --once --ticks 1 --pick scene:opening:420 --screenshot bild.ppm
```

`scene:ID:TICKS` zeigt die Szene nach so vielen Sechzigstelsekunden, `scene::TICKS` lässt sie weiterlaufen, `scene:skip` überspringt, `scene:choose2` wählt die zweite Antwort,
`scene:again.ID` zeigt sie wie aus dem Menü. `--audio datei.wav` nimmt den Ton mit auf.
Mit `--skip-scenes` endet jede überspringbare Szene sofort, ihre nötigen Ereignisse kommen trotzdem. Das ist für automatische Tests gedacht, die das Spiel prüfen und nicht den Film.

### Messen

```sh
fuhgame_player examples/cutscene_demo --benchmark-stages standard,high --benchmark 900 --pick "scene:skip:1,scene:skip:1,scene:story:1" --report szene.json
```

Der [Bericht](benchmark.md) nennt Median, 95- und 99-%-Wert, Ladezeit und Speicher. Eine Entscheidung hält die Szene an, also genug Bilder davor einplanen.
Zu späte Filmbilder und die Abweichung der Stimme stehen nach der Szene in der Ausgabe.

### Auf anderen Geräten

| Gerät | Stand |
| --- | --- |
| Windows, macOS, Linux (x64, ARM64) | Tests und gebauter Player in der CI |
| Raspberry Pi 5, echte Grafikkarte | nicht gemessen |
| Browser | es gibt noch keinen Web-Player |
| OpenGL 3.1 | „Standard“: ohne Tiefenschärfe, Glanz, dunkle Ecken und Korn |

### Schutzrechte

- Neu eingeschaltet ist die Tiefenschärfe von FuhGlGraphics (`deferred/dof.frag`): ein Durchgang, zwölf Nachbarpunkte auf zwei Ringen, Radius nach Abstand zum Schärfepunkt.
- Vorprüfung am 02.01.2027, Suchbegriffe „depth of field“, „circle of confusion“, „gather“, „bokeh“, „hexagonal“. Gelesen: die unabhängigen Ansprüche von US9418400B2. Sie verlangen eine Faltung ausgewählter heller
  Bereiche im Frequenzraum, die es hier nicht gibt. Die Grundidee (Nachbarpunkte sammeln, Radius nach Tiefe) ist in GPU Gems (2004) und bei Scheuermann (GDC 2004) veröffentlicht.
- Keine konkrete Kollision erkannt. Das ist keine rechtliche Freigabe. **Offen:** DPMAregister, Espacenet und der Rechtsstand weiterer Treffer vor einem kommerziellen Release.
- Alles andere sind Grundverfahren: Kurve nach Catmull und Rom (1974), Überblenden gleich gebauter Meshes, Absenken per Hüllkurve, Bildfolge aus PNG und JPEG. Eigener Code.
- Bilder und Film des Beispiels zeichnet `examples/cutscene_demo/make_media.py`.

**Revisionsbasis:** FuhGameEngine [6653298](https://github.com/FuhMhanShu/FuhGameEngine/commit/6653298fbf135ebfe34d334c84a1b7e95529b248),
Referenzspiel FuhTowerDefense / Call of the Vogt
[fba5a0f](https://github.com/FuhMhanShu/FuhTowerDefense/commit/fba5a0fa4a1c56ded11ad9b80bdb3d131a21d327).
Statische Analyse der Dokumentation und ausgewählter Implementierungen
des bestehenden Spielintros. Keine neuen Builds, Bild-, Ton- oder
Performance-Abnahmen in CIN-01.

## 1. Ziel und Abgrenzung

Ein Spiel soll das Intro, Echtzeit-Zwischenszenen, Rückblenden, Dialogregie,
Kamerafahrten, Levelübergänge und Abspann aus versionierten Assets gestalten
können, ohne für jede Produktion neue Engine- oder Player-Logik zu schreiben.
Optional kann ein vorgerenderter Film oder Motion-Comic Teil derselben
Sequenz sein. Interaktive Abschnitte verwenden vorhandene Quest- und
Dialogmechanismen. Gestalterisches Ziel sind bewusst komponierte Kameras,
Licht, Animation, Bild/Ton und Übergänge, nicht möglichst viele Effekte.
Ein High-End-Look ist ein Produktionsziel, keine ungemessene AAA-Zusage.

CIN konkretisiert die bereits vorhandenen Anforderungen GEN-2, GEN-A4 und
CAM-2 sowie GP-1/2, ANI-2–10, AUD-1–9, VFX-1–5, ED-3/4/12–18 und TIER-1–8.
Es entsteht kein zweiter Quest-/Regelinterpreter, keine zweite
Asset-Datenbank, kein zweiter Mixer und kein eigener Renderer oder Editor.
M0–M10, W0–W5, QE und VFX bleiben gültig; offene Prioritäten werden nicht
durch dieses Konzept umsortiert.

## 2. Soll–Ist

| Bereich | Bestand / Quelle | Lücke / Ziel |
| --- | --- | --- |
| Projekt und Content | Manifest, Mesh-Bibliothek, Prefabs, validierte Asset-IDs, Importcache, Cook/Export; [Projektdatei](project-manifest.md) | Opt-in Sequenz-Asset, stabile IDs/Revisionen und Abhängigkeitsprüfung; bestehende Validierung und Export wiederverwenden |
| Host und Laden | gemeinsamer SDK-Player, PlaySession, native Module, `NativeModule::loading`, `PrepareLevel`, `TravelRequest::near`, GP-2; [Schnittstellen](spiel-schnittstellen.md) | Start-/Menü-/Gameplay-Zustand und Sequenz im selben Host/Fenster; nicht blockierender Abbruch, Übergang mit vorbereitetem Ziel |
| Kamera | `CameraMode`, Level-Startkamera, `StrategyView`, Kamerareaktion und Komfortschalter; CAM-1 | zeitgebundene Shots, Blickziele, FOV, Keyframes/Easing, Überblendungen, temporäre Kamera-Ownership und Rückgabe |
| Animation | importierte GLB/glTF-Modelle, modellgebundene Bewegungen/Sockets, `ModelMesh::marks`, `MeshSettings::marks`; [Animationsmarker](animation-marker.md) | mehrere Actors/Objekte auf einer gemeinsamen Zeitachse, Clipübergänge über ANI, Marker-Reuse; Pose/Gameplay strikt getrennt, kein Nachbau eines Animators |
| Effekte / Grafik | `EffectPool`, VFX-Zeitfenster, Kurven, Bursts, Scrubbing, Licht, Trails, Effekt-Budgets; [Effekt-Assets](effect-definition.md), [Effekt-Budget](effekt-budget.md) | referenzierte Effektclips und Parameterautomation; Licht-/Wetter-/Post-Parameter über bestehende Schnittstellen, profilabhängige Rückfälle |
| Audio | `AudioEngine`, `Device`, Mixer-Busse, AudioBank, `MusicStream`, WAV/Ogg, `PlaySound`, `Music`, WorldSoundscape; [Audio](audio.md) | Cues, Sprache, Fades, Ducking, Stille und zeitlich ausgerichtete Wiedergabe im selben Mixer; Streaming und Clock-/Drift-Diagnose |
| Story / Zustand | [Quest-Runtime](quest-ablauf.md), [Actions](actions.md), Event-/Entscheidungs-/Dialogsystem, GameState/SaveGame; QE-05–10 | Sequenz aus Quest starten/abwarten, Rückmeldung und typisierte Cues, keine Konsequenzen aus Video-/Audio-Frames, eindeutige Belege bei Skip/Restore |
| Editor | EffectDraft/QuestDraft, Session, CommandStack, GUI/MCP, isolierter Playtest; [Quest-Editor](quest-editor.md) | Cinematic-Draft, Shot-/Trackliste und danach Timeline/Kurveneditor, Vorschau/Seek, Undo/Redo, Validierung und Debug |
| Plattform / UX | Grafik-/Audioeinstellungen, `controls`, Lokalisierung, Komfort, responsive HUD; Web W0–W5 | überspringbar per Keyboard/Maus/Controller, Untertitel, Reduced Motion, Profilpräferenz; Browser-Input/Audio-Autoplay und asynchrones I/O adaptieren |
| Referenzfilm | FuhTowerDefense `startup/sequence.hpp`, `startup/splash.cpp`, `startup/movie.cpp`, `tests/startup_test.cpp`; siehe unten | generische Medien-/Timeline-Steuerung und gemeinsames Fenster statt eigens aufgebauter Startup-Schleife |

FuhGLCore bleibt für Fenster, Plattform-Eingabe und GPU-Grundlagen zuständig.
FuhGlGraphics stellt Szene, Kamera-/Animations- und Renderfunktionen
bereit. Tiefenschärfe, Bloom, Farbkorrektur, Tonemapping und weitere
Post-Processing-Funktionen nur nach Prüfung des tatsächlich gepinnten
Upstream und der jeweiligen Feature-Matrix anbinden. Wo Funktionen
fehlen, wird upstream geplant und geprüft; kein Engine-Sonderrenderer.
Die zugrunde liegenden ANI-/CAM-/VFX-Arbeiten bleiben die Eigentümer
ihrer jeweiligen Verfahren.

## 3. Architekturentwurf

```mermaid
flowchart TD
    Asset[Versioniertes Sequenz-Asset] --> Validate[Manifest / Schema / Referenzprüfung]
    Validate --> Timeline[GL-freier Timeline-Kern]
    Editor[Editor Draft / GUI / MCP] --> Validate
    Timeline --> Host[Sequenz-Host / Lebenszyklus]
    Host --> Camera[Kamera / Animation / Szene]
    Host --> VFX[Vorhandener EffectPool / Licht / Grafik]
    Host --> Audio[AudioEngine / Media-Adapter]
    Host --> UI[HUD / Untertitel / Eingabe]
    Host <--> QE[QuestHost / Action- und Event-Vertrag]
    Host --> Startup[Player / PlaySession / Menü / Travel]
```

**Datei und Laufzeit:** Ein optionales Sequenz-Asset (Arbeitsname
`.cinematic.json`) enthält Formatversion, stabile Asset-/Track-/Clip-/
Cue-/Keyframe-IDs, Contentrevision, Dauer, referenzierte Assets,
Zeitpunkte, Interpolationsart und optionale Bindings. Keine Pfade oder
ausführbaren Funktionen aus beliebigen Nutzerdaten. Vor dem Laden werden
Typ/Feld, referenziertes Asset, Version, Ziel, Zeitfenster, Konflikte
und Budgets geprüft; strikter JSON-Roundtrip und Migration wie bei
QuestGraph/EffectDefinition. Konkrete Limits und Format werden in CIN-02
festgelegt und getestet. Keine implizite Sequenz durch bloßes Laden;
ein Spiel deklariert bei Bedarf eine Start-/Menü-Sequenz oder startet
sie ausdrücklich. Projekte ohne CIN bleiben unverändert.

**Patterns:** State (Preparing, Playing, Paused, AwaitingChoice,
Finishing, Skipped, Failed/Cancelled), Command für Authoring und
Gameplay-Cues, Adapter/Strategy für registrierte Tracks und
Plattform-/Medien-Backends, Observer über vorhandene typisierte
Events, RAII für Ressourcen, Kamera-/Input-/Audio-Ownership und
Abbruch. Laufzeit-, Asset-, Editor- und Renderer-Schichten bleiben
separat; keine globalen Singletons. Die konkreten State-Namen sind
Arbeitsnamen, keine bereits bereitgestellten APIs.

**Zeiten:** Plan ist ein ganzzahliger, plattformneutraler Zeitwert für
Cue-Identität, Ordnung und reproduzierbare Zustands-/Trace-Abnahme.
Optische Tracks werden zwischen Zeitpunkten interpoliert; Gameplay-
Cues gehen nur an der definierten Fixed-Tick-Grenze an vorhandene
Owner. Präsentationszeit kann während pausierter Welt weiterlaufen,
während eine Dialogentscheidung die Sequenz suspendieren kann.
Explizite Policy je Sequenz: Welt läuft weiter, pausiert oder isolierte
Regiebühne. Keine Änderung der Spielzeit durch Audio-/GPU-Framerate.
Stabile Sortierung bei zeitgleichen Cues; einmalige Cue-Identität
aus Run, Sequenzinstanz, Clip/Cue und Aktivierung. Seek im Editor
ist reine, budgetierte Vorschau, kein erneuter Gameplay-Aufruf.
Bei großen Zeitsprüngen bleibt die Cue-Verarbeitung begrenzt,
ohne notwendige Gameplay-Cues stillschweigend zu verlieren.

**Ownership:** Kamera-Rig, Input-Kontext, Audio-Mix und optionale
Szenenüberlagerungen werden beim Eintritt erworben und auf *jedem*
Endpfad freigegeben; zwischen verschachtelten Aufrufen keine
konkurrierenden Kamerabesitzer. Konflikte explizit priorisieren oder
ablehnen. Stabile Entity-/Level-/Socket-IDs über bestehende Resolver,
keine gespeicherten Registry-Indizes oder Raw Handles über Travel
hinaus. Destruktive oder persistente Änderungen gehen ausschließlich
über die zuständigen Gameplay-Owner. Replay/Preview darf echte
Spielstände, Projektdateien und Wirtschaft nicht ändern.

## 4. Cinematic-Tracks und Interaktion

| Spur | Ziel / Daten |
| --- | --- |
| Shot / Kamera | Position, Rotation, Blickziel, FOV, Haltezeit, Übergang; optional geprüfte Pfade und Kollisionsstrategie |
| Actor / Objekt | Actor-Binding, CLIP-ID, Transform, Blend, Marker, Aktivierungsfenster; rein visuelle Pose oder explizit bestätigter Gameplay-Command |
| Licht / Wetter / Post | vorhandene Profile, Intensität, Farbe, Tageszeit/Wetter, Focus/Exposure soweit verfügbar; definierte Rückfälle pro Tier |
| VFX | Asset, Zeitpunkt, Anker/Socket, Intensität und Stop/Fade im bestehenden Pool |
| Audio / Sprache | Sound-/Musik-ID, Bus, Gain, Fade, Position/Listener, Dialog-/Untertitel-Key; Streaming langer Tracks |
| Overlay / Medien | Projektlogo, Bilder, Text-Key, Untertitel, optional Video; Safe Area, Letterbox/Pillarbox, kontrollierte Übergänge |
| Ereignis / Quest | registrierte Action-/Event-IDs und typisierte Argumente, definierte Abschluss-/Fehlerausgänge, Dialog-/Choice-Suspendierung |

**Skip und Konsequenzen:** Reine Bild-/Ton-Cues werden beim Überspringen
nicht nachgespielt. Ein deklarierter Abschluss- oder Skip-Pfad erreicht
einen konsistenten Zustand über die vorhandenen Quest-/Action-Belege.
Nur explizit als erforderlich deklarierte und bisher nicht verbuchte
Gameplay-Aktionen werden an der sicheren Tick-Grenze ausgeführt;
kein pauschales Abspielen aller übersprungenen Actions. Offene
Spielerentscheidungen werden nicht eigenmächtig beantwortet:
entweder anhalten/weiter zum Choice-Punkt oder explizite durch das
Spiel definierte Abbruch-/Skip-Alternative. Fehler und Indeterminate
werden getrennt von erfolgreichem Abschluss behandelt. QE-10-Save-
Integration muss Quest-, Welt- und Sequenzbelege konsistent speichern;
bis zum gemeinsamen Vertrag kein Restore mitten in einer mutierenden
Sequenz. Abbruch, Skip, Save/Load, Travel, Wiederholung und fehlende
Assets werden getrennt getestet. Keine doppelte Belohnung.

## 5. Player, Editor, Barrierefreiheit

- Dasselbe Engine-Fenster und dieselbe Runtime für Intro, Menü,
  Spiel und PlaySession; flüssige Übergabe der Kamerasteuerung.
  Ladephase mit Fortschritt, asynchron vorbereiteten Assets,
  Timeout/Fallback und Abbruch. Keine blockierende zweite Eventloop.
- Einheitliche semantische Eingabebefehle (Skip, Pause, Resume,
  Confirm/Cancel) über vorhandene Controls und Plattform-Adapter.
  Tastatur, Maus, Controller, Browser-/Touch-Pfad; keine
  versehentliche Aktion im Gameplay beim Übergang. Skip-Hinweis
  sichtbar, fokussierbar, lokalisiert und konfigurierbar.
- Profilbezogene Option für wiederholte Starts (z. B. immer zeigen,
  nach Erstwiedergabe überspringen, immer überspringen). Gesehen-Status
  separat vom Kampagnen-Save; explizite Replay-Möglichkeit im Menü
  und keine Überspringung eines notwendigen Choice ohne gültigen Pfad.
- Untertitel mit Sprache, Sprecher, lesbarer Dauer, Kontrast
  und Skalierung; stummgeschaltetes Audio darf keine Information oder
  Progression blockieren. Bestehende Komfortschalter für Bewegung,
  Kamerawackeln, Blitze und Lautstärke beachten. 16:9, 21:9, 4:3,
  HiDPI und kleine Fenster testen; sichere Text-/Logo-Ränder.
- Frühes Authoring über bestehende Command-/Draft-Schnittstellen:
  Asset erstellen/validieren, Track/Clip/Cue bearbeiten, Zeitwerte,
  Undo/Redo, Preview und Save in kleinen Slices. Vollständige
  Mehrspur-Timeline in CIN-14: Zoom/Pan, Snap, Clip- und Keyframe-
  Auswahl, Inspector, Shot-Liste, Curves, Playback, Pause, Scrub,
  Step, Marker, Diagnose, Referenzsuche, Vorschau für Auflösung
  und Qualitätsprofil. Einsteiger-Vorlagen und Expertenoptionen.
  Dieselben validierten Operations für GUI und MCP; keine
  separaten Mutationspfade, kein implizites Speichern.

## 6. Performance, Portabilität und Nachweis

Nutzung vorhandener Asset-Leases, Cache, Streaming, LOD und VFX-
Budgets; getrennte CPU-/GPU-/Medien-/Audio-Budgets. Lange Filme und
Musik sollen gestreamt werden; keine unbeschränkte Komplettdekodierung
oder Allokation pro Frame. Vorbereitungsarbeiten kooperativ oder über
bestehende asynchrone Schnittstellen, GPU-Uploads pro Frame budgetiert.
Audio-Callback keine Dateizugriffe oder unbeschränkten Arbeiten.
Bei Video Drift/Audioverlust sichere Clock-Auswahl mit Diagnose;
Fallback Standbild/Untertitel oder reine Echtzeit-Sequenz; kein
Hängen bei Decoderfehler. Bereits vorhandene Standard-/High-Pfade
und Tier-L-Presets nutzen, optionale Effekte reduzieren/abschalten,
ohne Quest-/Story-Verlauf zu ändern.

Messbare Ziele (vorläufig gemäß NF-1/TIER): Tier L / Pi 5 mit
reduziertem Effektprofil 30 FPS, Tier M/H 60 FPS in einer fest
definierten Referenzszene; tatsächliche Budgets, p95/p99-Framezeit,
Ladezeit, CPU/GPU-Zeit und RAM/VRAM, Dropouts/Drift,
Hintergrundladen und Ressourcenzähler protokollieren.
Kein FPS-/AAA-Versprechen ohne Zielhardware- und Sicht-/Hörabnahme.
Vergleich identischer Story-/Cue-Traces und Save-Ergebnisse unter
unterschiedlichen Grafikprofilen und Frameraten; keine Pixel-
Gleichheit über unterschiedliche GPUs erzwingen.

Plattformen: Linux x64/ARM64, macOS, Windows im bestehenden CI-
Paketworkflow; GL-freie C++17-Unit-Tests für Schema, Zustände,
Interpolation, Cues, Skip, Fehler, Ressourcengrenzen. SDK-Consumer,
Player-/PlaySession-Integration, echte Editor-GUI/MCP-Smokes mit
Screenshots, Projekte auf Bytegleichheit bzw. erwartete Änderungen
prüfen. Pi-5-Messungen und manuelle Bild-/Hörabnahme ergänzen.
Browser: W2 Runtime, W3 Editor, W4 Export; WebGL 2, nicht blockierende
Mainloop, WebAudio/Autoplay nach Nutzergeste, sichere asynchrone
Asset-Zugriffe, Größen-/Speichergrenzen und Chromium-Smoke;
Firefox/Safari/ARM separat abnehmen. Keine native Codec-, GL4.3-,
Datei-, Thread- oder Prozesspflicht im portablen Kern; kein Web-
Feature als geliefert markieren, bevor es gemessen/geprüft wurde.

Schutzrechte: CIN-01 ist reine Dokumentations-/Standardmusterplanung,
keine neue technische Integration oder Medienübernahme. Vor neuen
Render-/Animations-/Kompressions-/Codec-Verfahren oder geänderter
Verteilung gezielte Prüfung gemäß AGENTS.md; Codec-Backend-,
Patent-, Lizenz-, NOTICE-/SBOM- und Exportentscheidung separat
vor Implementierung. Eigene Musik, Sprecher, Modelle, Logo und
Bildmaterial liegen in den jeweiligen Spielprojekten; Herkunft
und kommerzielle Nutzungsrechte in deren Inventar dokumentieren.
Keine ungeprüfte Übernahme des Spieldecoders oder der Spielassets.
Diese Planung ist keine FTO-/Release-Freigabe.

## 7. Referenzprojekt und Produktionsworkflow

Das bestehende [Spielintro von Call of the Vogt](https://github.com/FuhMhanShu/FuhTowerDefense/blob/fba5a0fa4a1c56ded11ad9b80bdb3d131a21d327/docs/concepts/spielintro.md)
ist ein 90-sekündiger Motion-Comic mit 13 Kameraschnitten,
eigener Tonspur, vorgerenderter Wiedergabe (1280×720, 24 fps)
und vorgeschalteten Engine-/Lizenzhinweisen. Seine Daten und Inhalte
bleiben im Spielrepository. `startup/sequence.hpp` hat einen testbaren
State-Automaten, `startup/splash.cpp` nutzt ein separates Fenster,
Batch2D und AudioDevice mit eigenem Sample-Clock, `startup/movie.cpp`
einen lokalen MPEG-Decoder. Das Film-/Audio-Laden ist dort kein
allgemeines Streaming-Backend; Keyboard-Skip, CPU-Zustandstest,
Aspect-Ratio, fehlende Ressource und vollständiges Dekodieren sind
belegt in `tests/startup_test.cpp`. Gemeinsames Fenster, native
Untertitel, Controller/Maus/Profil-Skip, detaillierte Echtzeitregie,
Hör-/Hardware-/Release-Abnahme und Browser-Anbindung bleiben
Aufgaben; das vorhandene Intro bleibt lauffähiger Übergangspfad.

CIN-16: erst eine neutrale, unabhängig gegen das SDK gebaute Szene
(z. B. Werkstatt/Transport mit Original-Engine-Demo-Inhalten),
dann zwei Referenzszenarien im Spiel:
1. Spielstart mit vorhandenen Medien, Credits, Logo und Menü-Übergang,
   erstmaliger/wiederholter Start, Skip, fehlende Medien, Audio aus.
2. Kurze Echtzeit-Szene aus der Vogtland-Kampagne mit Kamera,
   Figuren, Sound und Quest-Dialog/Entscheidung; identisches
   Konsequenzverhalten bei Skip, Travel und Save/Load; optional
   zweite TD-Szene beim Wellenstart.

Das Spiel bestimmt dramaturgisch sinnvolle Dauer, Storyboard
mit Zeitcodes, Kamera, Stil/Farbpalette, originales audiovisuelles
Material, spoilerfreie Erzählung, Title-Reveal und Stille;
die Engine stellt nur generische Möglichkeiten. Kreativer Workflow:
Konzept/Storyboard → Look und Tonplan → Blockout → Animation/FX →
Mix/Timing → Playtest/Performance → Überarbeitung → abschließende
Sicht-/Hör-/UX-/Lizenzkontrolle. Keine fest verdrahteten Namen,
Wappen, Dialoge, Figuren, Logos oder Spielwerte in der Engine.
Keine Änderung am Spielrepository im Planungs-PR.

## 8. Lieferfolge

Die verbindliche Paketliste mit je einem Abnahmekriterium steht in
der [Roadmap CIN-01–CIN-16](../roadmap.md#cin).
CIN-01 dokumentiert Ist/Soll und den Zielentwurf. Vor CIN-02:
ADR für Datenmodell, Sequenz-Clock und Cue-Ordnung, Owner-Grenzen,
Skip/Restore, Medien-/Plattformadapter, Export und Editor-Draft.
Erst danach kleine funktionsfähige PRs; GUI/MCP, Tests, Tutorial
und echte Nachweise wachsen pro Slice. Keine neue produktive
Implementierung in CIN-01.
