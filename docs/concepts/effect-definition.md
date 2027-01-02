# Visuelle Effekt-Assets (VFX-A bis C.5.3)

**Partikel und Licht werden in der gemeinsamen Forward-Laufzeit dargestellt; der grafische Baukasten und die Live-Vorschau sind verfügbar.**
Ein Effekt ist ein genreunabhängiges Rezept, das die Play-Ansicht und die
Spiel-Laufzeit gemeinsam verwenden. Schaden, Treffer, Heilung und
Kollision sind weiterhin ausschließlich Aufgaben der Spielregeln.

Im Projektmanifest wird eine Datei mit der Endung `.vfx.json` unter einer
stabilen Asset-ID registriert. Sie erscheint beim Kategorisieren als
`effekte` (eine explizite Kategorie kann dies überschreiben). Beispiel:

```json
{"id":"arcane-impact","path":"assets/effects/arcane-impact.vfx.json"}
```

Der folgende eigene Entwurf kombiniert eine Aufladung, eine Spur, Licht
und Funken beim Einschlag. Die Partikel- und Lichtfenster werden bereits
gerendert; ein Trail ohne optionale Ribbon-Daten bleibt deklarativ. Mit `ribbon` wird ein statischer lokaler Pfad sichtbar.

```json
{
  "formatVersion": 1,
  "name": "Arkaner Einschlag",
  "duration": 3,
  "layers": [
    {"id":"charge","kind":"particles","start":0,"end":0.8,
     "color":[0.4,0.2,1,1],"intensity":2},
    {"id":"trail","kind":"trail","start":0.8,"end":1.5,
     "ribbon":{"points":[[0,0,0],[0,1,1],[0,1,2]],"width":0.15,"blend":"additive"}},
    {"id":"flash","kind":"light","start":1.5,"end":1.75,"intensity":5},
    {"id":"sparks","kind":"particles","start":1.5,"end":3,"size":2}
  ]
}
```

## Format v1

| Feld | Bedeutung |
| --- | --- |
| `name` | Sichtbarer UTF-8-Name, 1–256 Bytes |
| `duration` | Dauer in Sekunden, 0,001–600 |
| `loop` | Optional (Standard false), wiederholt die gesamte Zeitachse |
| `layers` | Bis zu 64 geordnete Schichten; leere Liste zum Authoring erlaubt |
| `id` je Schicht | Persistente eindeutige ID (ASCII-Kleinbuchstaben/Ziffern/-_.) |
| `kind` | `particles`, `light`, `mesh`, `trail`, `decal`, `sound`, `shake`, `fire`, `haze` |
| `start`, `end` | Halb-offenes Zeitfenster: 0 ≤ start < end ≤ duration |
| `asset` | Manifest-ID, für Mesh, Decal und Sound verpflichtend, für Partikel und Trail optional, für Licht, Kamera-Ruck, Feuer und Flimmern nicht erlaubt |
| `intensity` / `size` | Gemeinsame Parameter, Standard 1, Bereich 0–100 bzw. 0,001–1000 |
| `color` | Linear RGBA (vier Werte 0–1), Standard Weiß |
| `emitter` | Optionales Objekt mit Partikelparametern (nur `particles`); siehe unten |
| `intensityCurve` | Optionale normierte Intensitätskurve (nur `light`); siehe C.3.1 |
| `emissionCurve` | Optionale normierte Geburtenratenkurve (nur `particles`); siehe C.3.3 |
| `sizeOverLife` | Optionale normierte Größenkurve über das individuelle Partikelalter (nur `particles`); siehe C.3.5 |
| `alphaOverLife` | Optionale normierte Deckkraftkurve über das individuelle Partikelalter (nur `particles`); siehe C.3.6 |
| `colorOverLife` | Optionale normierte RGB-Faktoren über das individuelle Partikelalter (nur `particles`); siehe C.3.7 |

### Partikelspezifische Parameter (VFX-A.4)

Alle Felder in `emitter` sind optional. Ein Rezept ohne dieses Objekt
behält unverändert die bisherigen Werte und sein Aussehen. Die Physik
dieser Partikel ist rein visuell; sie ist keine Gameplay-Kollision.

| Feld | Standard | Bedeutung / Bereich |
| --- | --- | --- |
| `spawnBox` | [0,0,0] | Halbe XYZ-Ausdehnung, je 0–100; null ergibt einen Punkt |
| `direction` | [0,1,0] | Emissionsrichtung, je -1–1; nicht null, wird normalisiert |
| `rate` | 80 | Partikel pro Sekunde, 0–1000; mit `intensity` multipliziert und auf 1000 begrenzt |
| `speed` | 2 | Starttempo, 0–100 Einheiten/s |
| `spread` | 0,4 | Zufällige Richtungs-/Tempoabweichung, 0–10 |
| `lifetime` | 2 | Nominelle Lebensdauer, 0,01–20 s (zufällig 0,5–1,5-fach) |
| `grow` | 0,25 | Größenwachstum, 0–2 Einheiten/s |
| `gravity` | -0,5 | Vertikale Beschleunigung, -100–100 |
| `wind` | [0,0,0] | XYZ-Beschleunigung, je -100–100 |
| `drag` | 0,5 | Bewegungsdämpfung, 0–20/s |
| `blend` | additive | `additive` (Leuchten) oder `alpha` (z. B. Rauch) |
| `flame` | false | Animierte Flammenform |
| `temperature` | 0 | 0 = Farbe aus Rezept, sonst 1000–12000 Kelvin für thermische Färbung |
| `streak` | 0 | Bewegungsstreifen, 0–0,25 s; nicht zusammen mit `flame` |
| `volume` | 0 | Größer 0: kleine, beleuchtete Wolken dieser Dichte (3 dünn … 9 dick) statt flacher Scheiben; mit `alpha` mischen, nicht mit `flame`, `streak`, `temperature` |
| `heat` | 0 | Nur mit `volume`: glüht zu Beginn (1 = fast weiß) und kühlt zu Rauch ab |

### Effekte für Einschläge

Heißt ein Effekt wie der `impact` eines Angriffs, einer Druckwelle oder eines Körpers, spielt der Player ihn dort ab, ohne Code im Spiel:

```json
{"id": "barrel-blast", "path": "effects/barrel-blast.vfx.json"}
```

- Der Effekt **ersetzt** das gleichnamige Modell. Mit `ModelMesh::besideEffect` erscheinen beide, etwa ein Blitz aus Dreiecken mit Funken.
  Ohne Effekt, bei ausgeschaltetem Schalter „Partikel“ ([Grafik](grafik.md)) oder zu vielen auf einmal erscheint nur das Modell.
- `ModelMesh::shine` lässt ein solches Modell auch nachts leuchten.
- **Ein Stoß statt eines Stroms:** hohe `rate` und eine `emissionCurve`, die nach etwa 0,1 s auf 0 fällt. Das Zeitfenster der Schicht muss die
  Lebensdauer der Partikel mit umfassen, denn an seinem Ende verschwinden sie.
- **Explosion:** eine Schicht mit `volume` 7 und `heat` 1,15 wird vom Feuerball zu Rauch, dazu Funken mit `streak` und ein kurzes Licht. Licht und
  Belichtung der Wolken kommen aus Tageszeit und Bild.
- Im Bild „high“ laufen Partikel durch den eigenen Durchgang des Deferred-Renderers, also mit Lichtschein und Kantenglättung.

### Spuren hinter Geschossen

Heißt ein Effekt wie das `projectile` eines Angriffs, folgt er jedem dieser Geschosse. Seine Teilchen bleiben in der Luft zurück und bilden
die Spur; nach dem Einschlag glimmt er 0,3 s nach. Das Fenster der Schichten sollte länger sein als der Flug, etwa 20 s. Wird es eng, fallen
Spuren zuerst weg: Jede Partikelschicht braucht einen von 64 Plätzen (Bild „standard“: 32), Einschläge haben Vorrang.

Die Engine überträgt diese Werte direkt auf den vorhandenen Partikelrenderer
von FuhGlGraphics, sowohl GPU als auch CPU. Die Partikel- und Systembudgets
bleiben unverändert. Bei Alpha-Mischung sortiert die Engine die Systeme nach
Abstand zur Kamera (entfernt zuerst). Das ist eine Näherung nach Emitterposition,
keine Sortierung einzelner Partikel; überlappende Rauchwolken können daher
Sortierartefakte zeigen. Die Texturanbindung bleibt ein separater Schritt.

Version, unbekannte oder doppelte JSON-Felder, ungültige IDs, nicht endliche
Zahlen, fehlende Referenzen sowie Sound-/Grafik-Verwechslungen werden abgelehnt.
Verschachtelte VFX-Rezepte sind noch nicht unterstützt. Die Datei ist auf
1 MiB begrenzt. Der normale Quellen-Loader prüft noch keine visuellen Dateitypen;
der optionale AssetDatabase-Adapter prüft die passenden Importtypen (siehe unten).
Die Dokumentprüfung dekodiert keine Texturen, Meshes oder Sounds. Die Speicherfunktion nutzt den vorhandenen Projektpfad- und
atomaren Dokument-Schreibmechanismus. Die Manifest-Datei wird nicht verändert.

## API und Zeitsteuerung

`fuhgame::project::decodeEffectDefinition` und `encodeEffectDefinition`
verwenden die vorhandene JSON-Bibliothek, ohne GL-Kontext. Fehler bewahren das
vorherige Ergebnis. `loadEffectDefinition` und `saveEffectDefinition` lösen nur
registrierte Asset-IDs auf. `validateEffectAssets` prüft die Rezepte und ihre
Dateireferenzen beim Laden des vollständigen Spielprojekts (auch beim
Probe-Laden des Exports).

`runtime::EffectPlayback` besitzt nach einem erfolgreichen Start einen
Snapshot des Rezepts. `advance(deltaSeconds)` bewegt die Uhr, mit Loop bzw.
automatischem Ende, und `layerActive(index)` zeigt das aktuelle Zeitfenster.
Ungültige Deltas werden abgelehnt, `stop()` deaktiviert jede Schicht; kein
Grafikkontext und keine Allokation pro Tick. Die Uhr ist noch kein
Ereignis-Scheduler: kurze Schichten, die zwischen zwei Updates liegen, lösen
keine Audio-/Partikel-Ereignisse aus. Für parallele Instanzen und Übergangsereignisse ist stattdessen der
`runtime::EffectPool` vorgesehen (VFX-A.2).

### Instanzen und Übergänge (VFX-A.2)

`EffectPool` kompiliert registrierte Rezepte in sortierte Start-/Stop-Grenzen.
Bis zu 128 logische Instanzen teilen unveränderliche Rezept-Snapshots; ein
kleineres Instanzbudget ist konfigurierbar. Slot und Generation bilden das
Handle: alte Handles können nach Stop und Levelwechsel keine neue Instanz
verändern. Ein voller Pool lehnt neue Spawns ab, ohne laufende Effekte zu
verdrängen. Start, Stop, Move und Tick benötigen im Erfolgsfall keine
temporären Heap-Allokationen im Pool. Der Pool verwaltet keine GPU-Puffer.

Die synchronen `EffectEventSink`-Ereignisse melden jede überquerte Grenze
(auch sehr kurze Schichten). Bei gleicher Zeit kommt Stop vor Start, danach
gilt die Schichtenreihenfolge; Instanzen werden in Slot-Reihenfolge bearbeitet.
Bei Sprüngen von mehr als acht Schleifendauern werden Zwischenzyklen
zusammengefasst: alte aktive Schichten schließen, nur die am Ziel aktiven
Schichten neu starten. `EffectAdvanceStats` meldet solche Sprünge.
Der Sink darf nicht reentrant arbeiten oder geliehene Rezeptzeiger behalten.

`PlaySession` lädt registrierte VFX-Rezepte zu Beginn, bietet
`startEffect`, `stopEffect`, `moveEffect` und einen lesenden Zugriff
über `effects()`. Die Effektzeit folgt dem festen Simulationstick
(Pause friert ein, Einzelschritt läuft weiter). Levelwechsel-Anforderung,
Stop und erfolgreiches Laden eines Spielstands leeren den Pool; Effekte
sind rein temporär und werden nicht gespeichert.

`effectEmitterConfig` und `effectPointLight` übertragen Position,
Farbe, Intensität und Größe in die vorhandenen Typen von FuhGlGraphics
und FuhGLCore. Partikelrate und Größe sowie Lichtradius werden begrenzt.
`appendEffectLights` lässt vorhandenen Szenenlichtern Vorrang und
beachtet das Core-Lichtbudget.

### Tatsächliche Forward-Ausgabe (VFX-A.3)

VFX-A.3 führte die Forward-Ausgabe ein; seit VFX-A.6 verwendet
FuhGameEngine den geprüften FuhGlGraphics-Commit
`48dee31b77bc34082457dcd2bfa11c8365ff3c4e` mit Core
`2e5f0abca8b50aff558afb4ef417cc9a4621ba1b` (seit 23.12.2026 Core `70badba`, danach `8601ab0` für `render::sculpt`, siehe
`CMakeLists.txt`). Die
`runtime::EffectParticleRenderer`-Implementierung des Sinks wird ausschließlich
von GL-Hosts installiert. Nach jedem erfolgreichen Pool-Tick besucht sie die
aktiven Partikelschichten in stabiler Slot-/Schichtenreihenfolge und nutzt das
vorhandene `ParticleSystem` (GPU-Compute ab GL 4.3, ansonsten CPU-Simulation
und instanzierte Billboards). Der Headless-Pool bleibt unabhängig vom Kontext.
Die Position wird pro Simulationstick übernommen; bereits emittierte Partikel
bleiben im Weltraum. Ein neuer Zeitabschnitt simuliert erst ab seinem Start;
bei Stop, Loop-Grenze oder Levelwechsel endet die zugehörige Partikelwolke
sofort. Es werden keine geliehenen Schichtzeiger aufbewahrt.

Der Adapter besitzt maximal 16 gleichzeitige Systeme zu je 4096 Partikeln.
Weitere Partikelschichten warten auf einen freien Platz und ihre logische
Zeit sowie Lichtschichten laufen unabhängig weiter. Fehlende Instancing-
Funktionen oder fehlgeschlagene Ressourcen werden protokolliert, nicht in
jedem Tick neu angelegt und blockieren das Spiel nicht. Die Ressourcen werden
beim Ende der Schicht sofort vom Zeichnen und Simulieren getrennt; seit A.6
bleibt ihre begrenzte GL-Ressource im Pool. Große Präsentationssprünge werden auf 0,1 s
begrenzt; normale Runtime-Ticks verwenden 1/60 s.

Der Renderer erhält vor der opaken Szene pro Frame die aktiven Punktlichter
(keine Akkumulation in der Lichtliste, vorhandene Lichter zuerst, maximal 64).
Nach dem opaken Pass zeichnet `drawForwardParticles` direkt in dessen
Farb-/Tiefen-Framebuffer, mit Tiefentest und ohne Tiefenschreiben; danach
folgt das HUD. Pause friert die Effektzeit ein, der Einzelschritt simuliert
weiter. Editor und Standalone-Player besitzen eigene Sinks und lösen
Ressourcen vor der Zerstörung des GL-Kontexts.

Im Editor können Konsole und MCP ein registriertes Rezept in einer laufenden
oder pausierten Play-Sitzung starten, verschieben und stoppen. Der Player
kann beim ersten Start optional beliebige Rezepte mit expliziter XYZ-Position
auslösen. Dies ist noch keine automatische Spielregel-/Animationsbindung und
schreibt weder Level noch Spielstand. Siehe das [Tutorial](../tutorials/29-effekte-ausprobieren.md).

### Importierte Assets (VFX-A.5)

`project::loadImportedEffectCatalog` verwendet die vorhandene Graphics-
`AssetDatabase`, keine zweite Datenbank. Die stabile Manifest-ID bleibt im
Rezept; der Adapter löst sie über den Projektpfad zum eindeutigen
Graphics-AssetRecord und seinen abgeleiteten Bytes auf. Partikel/Trail/Decal
akzeptieren importierte Texturen (PNG/JPG), Meshes glTF/GLB und Sound die
registrierten Sounddateien. Ein Licht hat keine Dateireferenz.

Ein vorhandener Cache muss bereits mit `scan()` und `importChanged()`
aktualisiert worden sein. Katalog-Laden löst **keinen Import** aus. Es prüft
reguläre Dateien innerhalb des Projekts, stabile IDs, Importfehler, die
Dateigröße und den Quell-Content-Hash der gepinnten Graphics-Version (auch
bei unveränderter Dateigröße), die vom Importer gemeldeten Quelldateien
sowie die abgeleiteten Dateien. Das Rezept selbst muss bytegenau mit seiner
Quelle übereinstimmen. Maximal 64 MiB pro referenzierter Datei und 128 MiB
Quell- bzw. abgeleitete Daten insgesamt pro Ladevorgang; Rezepte maximal 1 MiB.
Der Hash ist ein Aktualitätsindikator, keine kryptografische Integritätsprüfung;
der lokale Cache muss vertrauenswürdig sein. Eine beliebig manipulierte
Derived-Datei wird nicht als authentifiziert betrachtet. Sound-Adapter müssen ihr Format beim späteren Dekodieren zusätzlich validieren; Meshes und Textur-Packs werden bereits beim Katalogaufbau geprüft.
Keine gleichzeitigen Änderungen während des Ladevorgangs.

`EffectPool::loadImportedCatalog` veröffentlicht den Katalog erst nach
vollständigem Erfolg; alle Instanzen teilen einen unveränderlichen Snapshot.
`EffectLayerView::importedAsset` ist ein geliehener Zeiger auf die importierten
Daten oder null, nur während des Callbacks gültig. Datenbank und Cache-Dateien
können nach dem Ladevorgang geschlossen werden. Der bestehende Quellenmodus
und Export bleiben unverändert. Player und Editor akzeptieren explizit
`--effect-cache`, der eine bereits bestehende `cache/assetdb.json` und
`cache/derived` erwartet und bei Fehlern nicht still auf andere Daten ausweicht.
Keine fehlenden Cache-Verzeichnisse oder Sidecars werden erzeugt.

Die vorhandenen Billboards zeigen weiterhin die Rezeptfarbe: importierte
Partikel-Texturbilder werden im expliziten Cache-Modus dargestellt (C.6.4c);
Meshes werden im Forward- und Deferred-Pfad dargestellt (C.6.3b/c). Der Import-Cache ist seit A.7 nur noch ein Prüfmodus, siehe
[Dateien eines Effekts](#dateien-eines-effekts-vfx-a7). Siehe
[Tutorial 31](../tutorials/31-effekt-assets.md).

### Geprüfte CPU-Textur-Snapshots (VFX-C.6.4a)

Partikel-, Trail- und Decal-Schichten können bereits importierte Texturen
referenzieren. Katalog und ungespeicherte Rezeptvorschau prüfen den bestehenden
Graphics-FGGT-Pack mit `textureHeaderFromDerived`. Die RGBA8-Pixel bleiben
unverändert im gemeinsam genutzten Byte-Snapshot; lediglich Breite und Höhe
werden gespeichert. Maximal 2048 × 2048 Pixel und 16 MiB Pixeldaten plus
16 Byte Header je importierter Textur, innerhalb des vorhandenen
128-MiB-Katalogbudgets. Fehler lassen den vorherigen gültigen Katalog
unverändert. Kein GPU-Upload, keine neue Bilddekodierung und kein Import
während des Ladens; sichtbare Texturen und Materialien folgen separat.

### Importierte Partikel-Sprites (VFX-C.6.4c)

Eine Partikelschicht mit Textur-ID erhält bei Opt-in eine unveränderliche
Alias-Lease auf den geprüften Katalog-Snapshot. `EffectParticleRenderer`
lädt aus dessen RGBA8-Pack mit dem vorhandenen Core-Texture-Wrapper;
der Graphics-Billboard-Shader übernimmt Farbe und Alpha in Forward und
Deferred. Kein erneutes Lesen des AssetDatabase-Caches, kein zweiter
Renderer. Identische Snapshot-Identität wird innerhalb des Renderers
geteilt, nicht über GL-Kontexte hinweg. Höchstens 16 Texturen und 32 MiB
tatsächliche RGBA8-Nutzdaten ohne Mipmaps. Der Upload restauriert PBO,
Unpack-Parameter und Texturbinding; Stop/Reset/Clear lösen die geborgte
Textur vor Freigabe der letzten Lease. Überlast oder Uploadfehler bewirken
untexturierte Partikel bis zum nächsten Schichtstart.

### Importierte Ribbon-Texturen (VFX-C.6.4e)

Auch eine statische Trail-Schicht mit Pfad und Textur-ID erhält die immutable
RGBA8-Lease. Der vorhandene Graphics-Ribbon-Shader (#250) nutzt normierte
Pfadlänge und Breite als UVs. Die kontextgebundene Sprite-Tabelle wird mit
Partikeln geteilt (insgesamt 16 Texturen/32 MiB), maximal 64 aktive
Ribbon-Lease-Slots. Der Start/Stop-Übergang hält bzw. löst die Lease;
ein fehlender Snapshot, Ressourcenlimit oder Uploadfehler bleibt für das
Fenster untexturiert. Draw-Beschreibungen halten keine dauerhaften GL-Zeiger:
sie leihen die Textur nur bis zum nächsten Pool-Wechsel. Keine neue
Geometrie, Trail-Historie, Kollision oder zweite Renderpipeline.
Decal-Texturen, Materialien und Atlas/Flipbook folgen separat.

Die GL-freie Decal-Vorstufe C.7.2a benutzt bereits die vorhandene
`fuhglgraphics::render::Decal`-Box von G8. Der gemeinsame EffectPool
liefert nur aktive Decal-Schichten mit einer unveränderlichen, geprüften
Cache-Textur-Lease. `size` ist die volle Seitenlänge des Würfels,
`color` die RGB-Tönung, und Alpha mal `intensity` (auf 0..1 gekappt)
die Deckkraft. Die Box bewegt sich mit dem Effektursprung.
Die ersten 16 gültigen Boxen in stabiler Slot-/Schichtreihenfolge bilden
das Frame-Budget; Positionen außerhalb ±1e6, fehlende Texturen und
Deckkraft null entfallen. Material-ID 0 bleibt durch die vorhandene
G8-Maske ausgeschlossen. Die Box hält keine GL-Textur und darf erst
nach erfolgreicher Auflösung ihrer Lease gezeichnet werden.
C.7.2b1 ergänzt dafür den kontextgebundenen opt-in-Adapter im
EffectParticleRenderer: 16 Fenster-Identitäten, derselbe RGBA8-Cache
(16 Bilder/32 MiB insgesamt), eine Ladeprobe beim Start je Fenster.
Stop und Deaktivierung lösen Leases. Ohne gültige GPU-Textur entfällt
die Box, statt eine untexturierte Marke zu erzeugen. Die geliehenen
G8-Deskriptoren gelten nur bis zur nächsten Poolmutation, Deaktivierung
oder clear(). C.7.2b2 verbindet die Deskriptoren synchron mit dem vorhandenen
High-/G8-Pass, ohne die Material-IDs im Frame zu verändern. Der Partikel-
Grafikschalter aktiviert den Adapter vor Schichtstart und deaktiviert ihn
bei Bedarf; keine Wiederholung alter Fenster. Vorschau und Forward bleiben
unverändert, ebenso die Spielphysik. C.7.3a erweitert die vorhandene
Asset-Auswahl um Decal-Schichten. Nur registrierte kompatible Bild-IDs
sind auswählbar; die Pflichtreferenz kann nicht entfernt werden. Der
gemeinsame Rezept-Patch und Undo/Redo bleiben zuständig. C.7.3b erweitert
`effect_add_layer` um `kind: "decal"` mit verpflichtender registrierter
Bild-ID `asset`. Der Starter umfasst die volle Dauer, Größe 1, und wird
als ein validierter Undo-Schritt im Entwurf angelegt. Andere Starter
bleiben referenzfrei; der gemeinsame Quelltypfilter gilt vor der Anlage.

### Statische CPU-Mesh-Snapshots (VFX-C.6.2)

Ein Mesh-Layer kann im expliziten Cache-Modus ein registriertes glTF/GLB-Asset
referenzieren. Der bestehende Graphics-Decoder `unpackMeshDataList` (PR #248)
dekodiert dessen abgeleitete Geometrie genau einmal pro Manifest-ID.
Die Engine verlangt nichtleere Dreiecke mit endlichen Attributen und lokalen
Positionen innerhalb ±10000. Der Pack ist auf 2 MiB begrenzt; maximal 64
Primitive, 65536 Vertices und 196608 Indizes pro Asset, zusätzlich maximal
16 MiB dekodierte Vertex-/Index-Nutzdaten im gesamten Katalog. Die ursprünglichen
Byte-Budgets bleiben bestehen; die Nutzdaten-Grenze ist keine Messung des
gesamten Heap-Verbrauchs. Fehler lassen den bisher geladenen Katalog
unverändert, auch bei mehreren Rezepten mit derselben Referenz.

Der ursprüngliche Snapshot enthielt ausschließlich statische Geometrie.
Seit C.6.6b enthält er optional auch geprüfte CPU-Materialdaten (siehe unten),
aber weiterhin keine GL-Objekte, Kollision, Skinning oder Animation. Quellenmodus und bestehende Partikel-Ausgabe bleiben unverändert.
C.6.3b nutzt die vorhandene Forward-Pipeline und ein eigenes GPU-Budget.
Routine-Adapter auf bestehendem Format und Decoder, keine neue technische
Methode; keine externen Assets, keine neuen Abhängigkeiten.

C.6.3a nutzt dieselbe lesende Referenzauflösung in `EffectPreview`, wenn
`--effect-cache` aktiv ist. Nur die referenzierten Assets des Entwurfs werden
benötigt, kein importiertes Entwurfsdokument. Die private Rezeptregistrierung
teilt unveränderliche Daten; Seek und Regleränderungen bei unveränderten
Referenzen verwenden dieselbe Momentaufnahme. Neuer Start oder geänderte
Referenzen prüfen den Cache erneut. Keine GPU-Objekte, kein Schreibzugriff.

### Wiederverwendbare Partikelsysteme (VFX-A.6)

Der Renderer besitzt 16 feste Slots mit je 4096 Partikelplätzen (höchstens
65536 insgesamt, einschließlich ruhender Systeme). Stop und Loop trennen
den Handle sofort ab; inaktive Systeme werden weder simuliert noch gezeichnet.
Beim nächsten Bedarf wird ein vorhandenes ruhendes System bevorzugt.
`ParticleSystem::reset(cfg)` leert seine GPU-Slots/Counter, CPU-Partikel,
Upload-Staging, Zufallszustand, Akkumulator und Zeit, behält aber Programme,
Puffer und VAOs desselben GL-Kontexts. Ein fehlgeschlagener Reset verwirft das
System; die betreffende Schicht bleibt ohne Ausgabe, bis sie endet.
Fehlgeschlagene Systeme werden nicht jeden Tick erneut angelegt.

`readyCount` zählt aktive Systeme, `allocatedCount` aktive und ruhende,
`idleCount` ruhende Systeme; `createdCount` und `reusedCount` zählen
erfolgreiche Neuerstellungen bzw. Resets seit Einrichtung oder `clear()`.
Beim Kontextabbau gibt `clear()` alle Ressourcen frei. Im Player endet der
Pool mit dem Level; der Editor kann ihn innerhalb desselben Fensters über
mehrere Play-Sitzungen nutzen. Kein globaler GL-Cache, keine gemeinsame
Ressource zwischen GL-Kontexten, keine Änderung an Rezepten, logischen
Instanzen oder Gameplay. Gleichzeitige Systeme besitzen weiterhin eigene
Programme/Buffer; der Cache vermeidet die Neuerstellung bei zeitlicher
Wiederverwendung, keine Performancezahl ohne Messung.

[Tutorial 32](../tutorials/32-effekt-pool.md) zeigt den Diagnosemodus.

### Rezeptentwurf im Editor (VFX-B.1)

`editor::EffectDraft` ist ein rezeptbezogenes Dokument mit begrenzter
Snapshot-Historie (je 32 Undo-/Redo-Stände). Konsole, MCP und spätere
GUI-Regler verwenden `Session::call`, nicht eigene Dateioperationen.
`effect_open` lädt ein registriertes Asset, `effect_inspect` gibt die
Definition und Historienzustand zurück. `effect_patch_layer` ändert
Eigenschaften anhand stabiler Schicht-ID und mischt optionale Emitterfelder;
`effect_replace` ersetzt das vollständige versionierte Rezept. Beide prüfen
das vorhandene strikte Format und Referenzen lesend vor dem Commit im RAM.

Neue nichtleere Asset-Zuweisungen per `effect_patch_layer` verwenden
zusätzlich denselben Quelltypfilter wie der Importkatalog
(`isImportedEffectReferenceCompatible`). Dadurch kann ein Partikel oder
Trail nicht versehentlich ein GLB, ein Mesh keine Textur referenzieren.
Unveränderte Alt-Referenzen bleiben editierbar, und der vollständige
Expertenersatz bleibt unverändert. Der Filter klassifiziert registrierte
Dateiendungen; Existenz, Importfrische, tatsächliche Packs und Budgets sind
weiterhin Aufgaben der vorhandenen Referenz- und Katalogprüfung. Optionales
`asset: null` entfernt eine Referenz; bei Pflichtreferenzen lehnt die
Rezeptvalidierung das Entfernen ab. Die grafische Asset-Seite nutzt ausschließlich
registrierte Manifest-IDs, gefiltert mit derselben Funktion; sie sendet den
Rezept-Patch erst bei Übernehmen oder Entfernen. Die Auswahl ist nur UI-Zustand,
keine zweite Historie und keine Cache-Aktualisierung.

`effect_undo` und `effect_redo` betreffen nur den Rezeptentwurf, nicht
Level- oder Manifest-Historie. `effect_save` prüft die Dateibytes seit Öffnen
bzw. letztem Speichern sowie Manifest-Zuordnung und Abhängigkeiten, bevor der
vorhandene atomare Dokumentwriter speichert. Externe Änderungen werden
abgelehnt; dies ist keine Dateisperre gegen gleichzeitig laufende Prozesse.
`effect_close` benötigt explizites `discard=true` bei ungespeicherten
Änderungen. Projektwechsel, Export und normales `project_save` verweigern
ungespeicherte Rezeptentwürfe; speichere oder verwirf zuerst das Rezept.
Ein laufendes Spiel bleibt isoliert; für B.1 startet man nach dem Speichern
eine neue Play-Sitzung, die das gespeicherte Rezept mit derselben Runtime lädt.
B.2.1 stellt vorhandene Rezepte außerdem im Reiter **Effekte** dar und bietet
Stärke, Größe, Partikelrate und drei Farbvorgaben für Partikel und Licht.
Zahlen werden erst mit „Werte übernehmen“ zum validierten Patch; Farbvorgaben
ändern RGB direkt und behalten Alpha. Werte für deklarative Schichttypen sind
deaktiviert. GUI und MCP haben dieselbe Rezept-Historie; es gibt keine zweite
Rezeptdatei oder zweite Rendering-Laufzeit. B.2.2 erlaubt eigene neue Rezepte
mit den Vorlagen Feuer und Funken. `effect_create` verlangt ein gespeichertes,
gestopptes Projekt, eine eindeutige stabile Kennung und einen Anzeigenamen.
Die vollständige Datei wird ohne Überschreiben publiziert; Manifest-Registrierung
ist ein normaler Undo-Schritt. Erst `project_save` speichert die Registrierung.
Undo entfernt die Registrierung, nie die Rezeptdatei; Redo registriert dieselbe
Datei wieder. Die GUI führt diese gemeinsamen Befehle nacheinander aus. Ein
externer Manifest-Konflikt verhindert das Speichern. Das normale Level bleibt
bei einer reinen Registrierung byteidentisch. B.2.3 ergänzt `effect_add_layer` (Partikel oder Licht über die gesamte bisherige
Effektdauer), `effect_remove_layer` und `effect_move_layer` (finaler nullbasierter
Index). Sie arbeiten auf einer Kopie des Entwurfs und gehen durch dieselbe
vollständige Rezept-/Referenzvalidierung und begrenzte Historie. Kein Dateischreiben
bis Save; No-op-Moves lassen Redo unberührt. Die Liste ist Rezeptreihenfolge,
keine neue GPU-Sortierregel. Weitere Schichtarten mit Asset-Referenzen bleiben
über `effect_replace` konfigurierbar; ihre Darstellung folgt.
B.3 nutzt `editor::EffectPreview`: ein isolierter `EffectPool` mit einem
Slot und einem unveränderlichen Snapshot des geöffneten Rezeptentwurfs.
Das Editor-Fenster leiht der Vorschau exakt denselben kontextgebundenen
`EffectParticleRenderer` wie seiner Play-Sitzung. Beide Präsentationsläufe
sind gegenseitig ausgeschlossen. Die neutrale Bühne nutzt den bestehenden
Forward-Renderer nebst Licht-Bridge, verändert weder Level noch Kamera des
Levels und führt kein Gameplay aus. Ein eigener Orbit-Blick bleibt erhalten.
1/60 s feste Ticks entsprechen dem Player; maximal acht pro Echtzeit-Frame
verhindern unbeschränkte Aufholarbeit. Pausierte Vorschauen bleiben eingefroren;
manuelle Schritte sind auf 1–600 Ticks begrenzt. Nach einer gültigen Änderung
oder Undo/Redo startet der neue Snapshot ab null mit erhaltener Pause; ungültige
oder wirkungslose Änderungen unterbrechen ihn nicht. Ein abgelaufener
Einmal-Effekt bleibt auf der Bühne, bis er neu gestartet oder gestoppt wird.
Schließen, Projekt-/Levelwechsel, Play-Start und Fensterabbau stoppen die
Vorschau; die GUI beendet sie zusätzlich beim Verlassen des Effekte-Reiters.
Speichern verändert die Vorschau nicht. Importierte Meshes sind im Cache-Modus
sichtbar, ebenso Partikel-Sprites; Klänge siehe [Klang-Schichten](#klang-schichten-vfx-c9). [Tutorial 37](../tutorials/37-effekt-vorschau.md).

Siehe [Tutorial 33](../tutorials/33-effekt-bearbeiten.md) und [Tutorial 34](../tutorials/34-effekt-inspektor.md) und [Tutorial 35](../tutorials/35-effekt-vorlagen.md).

### Sichtbare statische Mesh-Schichten im Forward-Pfad (VFX-C.6.3b)

`EffectMeshDraws` ergänzt die normale DrawItem-Liste direkt vor dem Zeichnen.
Es verwendet vorhandene Core-Meshes und Preset-Materialien, keine neuen
Shader oder Renderpasses. Der explizite Cache-Modus ist weiterhin erforderlich.
Aktuelle Instanzposition, Zeitfenster, gleichmäßige Größe, RGB und Stärke
bestimmen das Objekt; Alpha 0 blendet die ganze Schicht aus, sonst ist sie
opak. RGB wird mit den vorhandenen Vertexfarben kombiniert, Stärke wirkt
als RGB-Emissivfaktor (maximal 16). Keine importierten Materialien, Transparenz,
Animation, Kollision oder Gameplay-Änderung.

Der kontextgebundene Adapter hält bis zu 16 Asset-Snapshots, 128 Primitive
und 8 MiB Vertex-/Index-Nutzdaten zusätzlich zum CPU-Katalog; maximal 128
Primitive können pro Frame gezeichnet werden. Stabile, aktive Ressourcen
werden geteilt; nicht mehr verwendete werden vor dem nächsten Draw freigegeben.
Überzählige Schichten werden ohne Simulationsänderung ausgelassen. Ein
fehlgeschlagener Core-Upload wird bis zum nächsten Aktivieren nicht wiederholt;
Treiber-Overhead ist nicht mitgemessen. Die aliasierende Snapshot-Lease bleibt
auch bei Rezeptwechsel gültig; DrawItem-Zeiger gelten ausschließlich für
den aktuellen Frame. Der Standard-Player respektiert den Particles-Schalter.
Der High-Player verwendet denselben Adapter (C.6.3c), nach dem
Scene-Batching: parallele Frame-Metadaten bleiben ausgerichtet, ohne
Schattenwurf, Skin, SSS, Gelände-Tint oder persistente Bewegungsidentität
für Effektobjekte. Dadurch bleibt die Bewegungs-Historie der regulären
Szene erhalten; schnelle bewegte Effektmeshes haben keine eigenen
TAA-Bewegungsvektoren. Beide Player-Pfade beachten den Particles-Schalter.
Routine-Anbindung an
bestehende DrawItem-/Mesh-/Material-APIs; keine neue technische Methode,
keine externen Inhalte oder neuen Abhängigkeiten.

## Nachweise und Grenzen

- Unit-Test `project_effect_definition`: JSON-Roundtrip, Fehlerfälle,
  Projekt-Assets und Kategorie, Dateireferenzen, Speichern/Laden, Start/Stop,
  Loop und exklusive Fenstergrenzen, ungültige Deltas.
- Integrationstest `project_export`: registrierte VFX-Datei wird mit dem
  Projekt kopiert; unverändertes Rezept aus Export laden; kaputte Datei
  ablehnen und unvollständiges Exportverzeichnis aufräumen.
- Unit-Test `runtime_effect_pool`: parallele Läufe, Ereignisreihenfolge,
  kurze Fenster, erschöpftes Budget, alte Handles, Loop-Grenzen und
  große Deltas, Rezept-Snapshots, atomarer Katalogwechsel und
  Emitter-/Lichtparameter ohne Grafikkontext.
- Integrationstest `gameplay_world`: Pause und Einzelschritt, echter
  Castle-Quest-Levelwechsel, alte Handles, Stop und Spielstand-Cleanup.
- Unit-Test `runtime_effect_commands`: Start, Move, Stop, ungültige Argumente,
  Pause/Einzelschritt, alte Handles, unveränderte Leveldatei und Historie.
- Kontexttest `runtime_effect_render`: echte Farb-/Tiefen-Readbacks für
  dynamische Beleuchtung und Partikel, unveränderte Tiefe, Loop, Stop,
  Generation, Systembudget, kein GL-Fehler (GL 4.5 / 3.3 / 3.1).
- Zwei echte Framebuffer-Aufnahmen von Player und Editor im Tutorial.
- Grenzen: Flammen, Alpha-Rauch und Bewegungsstreifen verwenden vorhandene
  FuhGlGraphics-Billboards. Partikel-Sprites, statische Ribbons, statische Meshes
  und bewegte Spuren sind bereits angebunden. Trail-/Decal-Texturen,
  importierte Mesh-Materialien, Decals und Klang-Schichten stehen in eigenen Abschnitten.
  Es gibt noch keinen Browser- oder Pi-5-Hardwaretest der Engine-Integration.


### C.1 – Zeitfenster visuell bearbeiten

Die Zeitfenster sind weiterhin v1-Daten und werden von der bestehenden
EffectPool-Runtime verarbeitet. Der Editor zeigt maximal vier benachbarte
Schichten als Balken (die komplette Liste lässt sich durchscrollen);
die helle Linie zeigt die aktuelle Vorschauzeit.
`effect_set_timeline {"duration":10,"loop":false}` ändert beide globalen
Eigenschaften atomar. Eine Änderung der Dauer skaliert oder kürzt keine
Schicht; ein überstehendes Fenster führt zur Ablehnung. Vor einer Verkürzung
die Endzeiten mit `effect_patch_layer` anpassen. Start und Ende sind Sekunden,
`0 <= start < end <= duration`, Ende exklusiv. Gültige Änderungen werden
wie andere Rezeptänderungen in der Historie gespeichert und starten die
offene Vorschau neu (Pause bleibt erhalten). No-ops erhalten das Redo.
Die GUI benutzt die gleichen Befehle; kein Dateischreiben bis `effect_save`.
Kurven und das individuelle Ausklingen von Schichten
sind nicht Gegenstand dieses Inkrements. [Tutorial 38](../tutorials/38-effekt-zeitachse.md).

### C.2 – Zeitposition in der ungespeicherten Vorschau

`effect_preview_seek {"seconds":3}` setzt die isolierte Vorschau aus ihrem
validierten Snapshot zurück. Die bestehende EffectPool-Runtime und ihr
kontextgebundener Partikel-Sink spielen mit festen 1/60-s-Ticks ab. Die
Vorschau bleibt pausiert; pro Renderframe werden höchstens 60 Replay-Ticks
ausgeführt. Headless-MCP kann mit `effect_preview_step` höchstens 600 Ticks
je Aufruf bis zum Ziel fortsetzen (kein Überschießen). `effect_preview_state`
meldet `seeking`, `seekTarget`, `seekRemainingTicks` und die aktuelle Zeit.
Zeitangaben werden auf den vorherigen Tick gerundet; das exakte One-shot-Ende
beendet alle Schichten, ein Loop-Ende bleibt vor dem nächsten Zyklus.
Neue Sprünge, gültige Rezeptänderungen, Neustart und Stopp ersetzen bzw.
beenden das laufende Replay. Keine Datei-, Gameplay- oder Historiemutation;
lange Effekte benötigen mehrere Frames. Siehe [Tutorial 39](../tutorials/39-effekt-scrubbing.md).


### Lichtintensitätskurven (C.3.1)

Eine Lichtschicht darf optional `"intensityCurve":[[0,0],[0.5,1],[1,0]]`
enthalten. 2 bis 16 Paare aus normiertem Fortschritt und Faktor (beide 0..1),
streng steigender Fortschritt mit Endpunkten 0 und 1. Das fehlende Feld oder
`[]` bedeutet konstante Stärke und wird beim Speichern weggelassen.
Zwischen den Stützpunkten interpoliert der gemeinsame Lichtadapter linear:
`intensity * color[3] * factor`. Der Fortschritt bezieht sich auf das
Schichtfenster, nicht die Gesamtdauer; das Ende bleibt exklusiv.
Es entstehen weder neue Instanzen noch zusätzliche Lichter, und der Wert
hängt nur von der aktuellen Zykluszeit ab (Loop und Replay).
Bearbeitung über `effect_patch_layer`, Undo/Redo und explizites Save;
keine neue Runtime. Die grafische Lichtkurvenseite zeigt denselben
validierten Entwurf, inklusive impliziter konstanter Stärke ohne zusätzliches
JSON-Feld. Die Auswahl im Diagramm wird über Punkt-Navigation gesteuert;
die normierten Punktwerte werden explizit übernommen. Einfügen interpoliert
zwischen benachbarten Punkten, Entfernen ist nur für innere Punkte erlaubt.
Puls und Konstant setzen eine Vorlage bzw. entfernen die Kurve. Jeder
erfolgreiche Patch nutzt dieselbe Rezept-Historie und aktualisiert wie andere
Entwurfsänderungen die Vorschau. Die Darstellung der Kurve im UI ist keine
zweite Abspiel-Runtime.
Siehe [Tutorial 40](../tutorials/40-lichtkurven.md).

### Partikel-Emissionskurven (C.3.3)

`"emissionCurve":[[0,0],[0.25,0],[0.5,1],[1,1]]` ist ein optionaler
Parameter einer Partikelschicht. Die Schlüssel haben dieselbe Validierung
und lineare Interpolation wie Lichtkurven. Ein fehlendes Feld bzw. `[]`
bedeutet Faktor 1, und wird nicht gespeichert. Die beiden Kurvenfelder sind
nicht austauschbar; selbst eine leere Kurve auf der falschen Schicht wird
abgewiesen.

Der gemeinsame Renderadapter multipliziert die bereits auf 0..1000
Partikel/s gekappte Standard- oder konfigurierte Geburtenrate mit dem
Kurvenfaktor. Die vorhandene Graphics-Schnittstelle `setEmitter` aktualisiert
die Rate im bestehenden Partikelsystem bei jedem aktiven Simulationsschritt.
Sie setzt weder den Seed noch die vorhandenen Partikel zurück. Somit stoppt
Faktor null nur neue Geburten, nicht die Bewegung oder die Lebensdauer bereits
lebender Partikel. Das Schichtende und Systembudgets bleiben unverändert.
Loop und Scrubbing verwenden die bestehende Runtime; weder ein neuer
Renderer noch ein neuer Graphics-Pin ist erforderlich.

Die Kurve ist über `effect_patch_layer`, Undo/Redo und explizites Save
bearbeitbar. C.3.4 nutzt dieselbe grafische Kurvenseite wie für Licht.
Der gemeinsame Adapter bestimmt das erlaubte JSON-Feld aus dem
Schichttyp; er erzeugt ausschließlich einen Patch für diese Kurve.
Partikelschichten zeigen den Ratenfaktor sowie die Vorlage **Ansteigen**
(anfangs null, ab der Mitte volle Rate) statt **Lichtpuls**. **Konstant**
entfernt die Kurve. Punktwahl und präzise Punktwerte, interpolierte
Einfügung, Entfernen innerer Punkte, Historie und Scrubbing funktionieren
genauso wie für Licht. Öffnen und unveränderte Eingaben erzeugen keinen
neuen Rezeptzustand. Bursts und weitere Partikeleigenschaften folgen
separat.
Siehe [Tutorial 41](../tutorials/41-emissionskurven.md).

### Partikelgröße über individuelles Alter (C.3.5)

`"sizeOverLife":[[0,1],[0.5,0.5],[1,0]]` ist eine optionale Partikelschicht-
Kurve. Sie verwendet denselben begrenzten, normierten Stützpunktaufbau wie
Licht und Emission. Beide Koordinaten liegen in 0..1; Zeitpunkte sind
streng steigend mit festen Endpunkten 0/1 und höchstens 16 Punkten.
Ein fehlendes Feld bzw. `[]` ergibt Faktor 1, und wird nicht gespeichert.
Auf anderen Schichttypen wird auch ein leeres Feld abgewiesen.
Da die tatsächlichen Shader mit Float-Werten interpolieren, müssen die
Zeitpunkte auch nach Umwandlung zu Float streng aufsteigen; Intervallbreiten
unterhalb der kleinsten normalen Float-Zahl sind nicht erlaubt.

Im Unterschied zum Licht-/Emissionsverlauf zählt hier nicht die Zeit im
Schichtfenster, sondern das Alter **jedes** Partikels relativ zu seiner
eigenen Lebensdauer. Die gemeinsame Renderbridge überträgt maximal 16
Punkte in die bestehende Graphics-Schnittstelle `ParticleLifetimeCurve`.
GPU-/CPU-Partikelsysteme nutzen dieselbe Billboard-Kurve für Forward und
Deferred; der Faktor skaliert die aktuelle Größe inklusive Wachstum.
Null macht einen Partikel unsichtbar, löscht ihn jedoch nicht. Bei
Geschwindigkeitsstreifen ändert sich die Breite, nicht die Belichtungslänge.
Geburtenrate und Simulation bleiben unverändert.

Der grafische Einstieg **Größenkurve** verwendet dieselben Punktregler wie
die Emissionsseite, jedoch mit Alter/Größe, Vorlage **Schrumpfen** und
eigenem Konstant-Patch. Es gibt keinen globalen Zeitzeiger im Altersgraphen.
Vorschau, Player, Undo/Redo und explizites Speichern bleiben auf demselben
validierten Rezeptpfad. Deckkraft über das Alter folgt in C.3.6; RGB-Farbe und Bursts folgen separat.
Siehe [Tutorial 42](../tutorials/42-partikelgroesse.md).

### Partikeldeckkraft über individuelles Alter (C.3.6)

`"alphaOverLife":[[0,0],[0.5,1],[1,0]]` nutzt dieselben normierten
Stützpunkte und dieselbe Float-Prüfung wie `sizeOverLife`. Fehlend oder
`[]` bedeutet den neutralen Faktor 1; nur Partikelschichten erlauben das
Feld. Die gemeinsame Renderbridge überträgt beide Alterskurven getrennt
und ersetzt den Graphics-Emitter-Deskriptor nur, wenn beide gültig sind.

Die vorhandene Graphics-Schnittstelle `EmitterConfig::alphaOverLife`
multipliziert die gespeicherte Geburts-Deckkraft im gemeinsamen
Billboard-Vertex-Shader für CPU/GPU, Forward/Deferred. Der Faktor 0
blendet das Billboard aus, löscht aber kein Partikel. Farbe, aktuelle
Größe, Emissionsrate, Lebensdauer, Bewegung und die vorhandenen
schattierungsabhängigen Ausblendungen ändern sich nicht. Es werden
keine neuen Partikelpuffer angelegt.

Die grafische **Deckkraftkurve** bietet die Vorlage **Ein/Ausblenden**
sowie **Konstant** und die präzisen Punktregler, Undo/Redo und explizites
Speichern wie bisher. Die Altersachse ist für beide Alterskurven korrekt
beschriftet; eine globale Zeitpositionslinie wäre irreführend.
Siehe [Tutorial 43](../tutorials/43-partikeldeckkraft.md).

### Partikelfarbe über individuelles Alter (C.3.7)

`"colorOverLife":[[0,1,1,1],[0.5,0,1,1],[1,0,1,1]]` enthält
zwei bis 16 gemeinsame Zeitpunkte mit drei linearen RGB-Faktoren.
Alle Werte sind endlich und normiert (0 bis 1); Zeitpunkte beginnen bei
0, enden bei 1 und steigen auch nach Float-Konvertierung strikt mit
normalen Intervallbreiten. Fehlend bzw. `[]` bedeutet Weiß (neutral);
das Feld ist ausschließlich für Partikelschichten gültig.

Die Renderbridge übergibt die begrenzte Graphics-`ParticleColorCurve`
zusammen mit Größen-/Deckkraftkurve atomar. Der vorhandene Billboardshader
multipliziert RGB nach dem bisherigen Shading und vor dem Blending. Die
Geburtsfarbe, Alpha, Partikelbewegung, Rate und Größe bleiben unverändert.
Schwarz ist im Alpha-Mischmodus nicht zwingend unsichtbar und kann den
Hintergrund abdunkeln. Eine Deckkraftkurve steuert das Ausblenden.

Die gemeinsame grafische Kurvenseite zeigt jeweils den gewählten Kanal
Rot/Grün/Blau mit Textbeschriftung. Die Zeit eines Punktes gilt für alle
Kanäle; Einfügen interpoliert alle drei. Kanalwechsel schreibt keinen
Entwurf; Übernehmen, Historie, Vorschau und Save verwenden dieselben
validierten Befehle. Siehe [Tutorial 44](../tutorials/44-partikelfarbe.md).

### Einmalige Partikelgeburten (C.4.1)

Ein optionales Feld `"bursts":[[0.5,160],[2,160]]` einer Partikelschicht
enthält maximal 16 Paare aus relativen Sekunden ab Schichtstart und
ganzzahliger Anzahl 1..4096. Die Zeiten sind endlich, strikt steigend und
liegen im halboffenen Schichtfenster `[0,end-start)`. Fehlend/leer bedeutet
keine Bursts; selbst eine leere Liste ist auf anderen Schichttypen ungültig.
Eine Fensterverkürzung, die Bursts außerhalb ließe, wird abgewiesen.
Burst-Anzahlen werden nicht mit Intensität oder Emissionskurve skaliert.

Der logische Pool übermittelt bei der einmaligen Präsentationsaktualisierung
das tatsächliche vorherige und aktuelle Zeitintervall des letzten Zyklus.
Die Bridge wählt die darin überschrittenen Bursts (linke Grenze exklusiv,
rechte inklusiv). Ein Burst bei Zeit null wird erst beim ersten positiven
aktiven Tick ausgelöst. Start/Stop, Loop, Pause und Replay nutzen die
vorhandenen Übergänge; ein Nulltick löst keine Geburt aus. Nach jeder
Präsentationsaktualisierung ist das Intervall verbraucht.

Die bestehende Begrenzung auf 0,1 s Präsentations-Catch-up gilt auch für
Bursts: übersprungene Zyklen, bereits beendete Schichten und ältere
Geburten werden nicht nachgeholt. Wenn kein Render-Slot verfügbar ist,
geht die Geburtenanforderung verloren. Die Summe pro System und Tick
ist auf 4096 begrenzt; Graphics kombiniert sie über
`ParticleSystem::update(dt,burstCount)` mit der bisherigen kontinuierlichen
Rate und verwirft/recycelt bei vollem Puffer nach der bestehenden Policy.
Keine zusätzlichen Puffer, keine neue Runtime, keine Gameplay-Auswirkung.
C.4.2 ergänzt eine native Liste für die gewählte Partikelschicht, mit
Sekunden-/Anzahlfeldern, Einfügen in Zeitreihenfolge, Ändern und Entfernen.
Die GUI sendet ausschließlich den bestehenden validierten Rezept-Patch,
bewahrt unveränderte genaue Zahlen und nutzt Historie, Vorschau und Save.
Die normale Rate bleibt unabhängig.
Siehe [Tutorial 45](../tutorials/45-spawn-bursts.md).


### Statische Ribbon-Pfade (VFX-C.5.3)

Optionales `ribbon` nur auf `trail`: 2–128 lokale XYZ-Punkte, Komponenten
−1000..1000, mindestens zwei unterschiedliche Float-Positionen, volle Breite
0,001..10 (Standard 0,1), Blend `alpha` (Standard) oder `additive`.
Die gemeinsame Schichtgröße multipliziert die Breite, nicht die Koordinaten;
RGBA und auf 0..1 begrenztes Alpha × Intensität bestimmen Farbe/Deckkraft.
Jeder Frame liest die aktuelle Position des aktiven Effekts aus dem Pool.
Bis zu 64 Pfade werden in Slot-/Schichtreihenfolge gezeichnet; außerhalb der
Graphics-Weltgrenze (±1e6) liegende Pfade werden ausgelassen. Kein
Verlaufsspeicher, keine Texturen oder automatische Transparenzsortierung.
Ein Trail ohne Ribbon bleibt für alte Dokumente gültig und unsichtbar.
Der Editor bietet dieselbe Beschreibung als Seite **Pfadpunkte** an (C.5.4).
Die Liste folgt der Rezeptreihenfolge; Einfügen bedeutet nach dem aktuell
gewählten Punkt, nicht räumliches Sortieren. XYZ, Breite und Mischung sind
gewöhnliche Rezept-Patches mit gemeinsamer Validierung und Historie. Mindestens
zwei Punkte bleiben beim Entfernen erhalten; „Pfad leeren“ entfernt explizit
das optionale Feld. „Strahl anlegen“ initialisiert eine leere Trail-Schicht.
C.5.4b ergänzt eine Referenz-freie Trail-Vorlage mit demselben Zweipunkt-Pfad
über `effect_add_layer` und „+ Strahl“; die Anlage nutzt unverändert die
Rezeptvalidierung und ist ein einzelner Undo-Schritt ohne Dateischreibvorgang.
Eine unveränderte Anzeige materialisiert keine Felder und rundet keine Werte.
Keine neue GPU-Methode oder externe Abhängigkeit.
Siehe [Tutorial 46](../tutorials/46-ribbon-pfade.md).


### Dateien eines Effekts (VFX-A.7)

Spiel, Spielprobe und Vorschau lesen Bilder (PNG, JPG) und Modelle (GLB, glTF) direkt aus dem Projekt. Kein Cache, keine Umwandlung, es wird nichts
geschrieben. Zum Mitmachen: [Tutorial 56](../tutorials/56-effekt-dateien.md).

- **Laden:** `EffectPool::loadCatalog`, für einen Entwurf `loadSourceEffectAssets`. Grenzen wie beim Import-Cache: Bild 2048 × 2048, Modell 2 MB gepackt, 64 MB je Datei.
- **Kaputte oder zu große Datei:** Nur sie fehlt, das Spiel läuft weiter. Der Player nennt sie auf der Fehlerausgabe, der Editor unter `notes`. Partikel und Bänder erscheinen dann ohne Bild, Meshes und Decals gar nicht.
- **Holen:** Datei in das Editor-Fenster ziehen, oder `effect_asset_import {"path": …}` für eine Datei, die schon im Projekt liegt. Die Eintragung in `project.json` wird sofort gespeichert, auch wenn ein Effekt-Entwurf offen ist.
- **Neu laden:** `effect_preview_start` liest alle Dateien neu.
- **Prüfmodus:** `--effect-cache` liest wie bisher den Import-Cache und verlangt, dass alles stimmt. `--no-effect-assets` zeigt nur die Rezepte, für Bildvergleiche.
- Ein `.gltf` darf nur Dateien im Projekt nennen.

### Klang-Schichten (VFX-C.9)

```json
{"id":"clang","kind":"sound","start":0,"end":0.9,"asset":"clang","intensity":0.8,"size":3,"sound":{"pitch":1.1,"loop":true}}
```

| Feld | Bedeutung |
| --- | --- |
| `asset` | Klang aus dem Manifest: OGG, WAV oder `.sound.json` |
| `intensity` | Lautstärke, 1 wie aufgenommen, höchstens 4 |
| `size` | bis zu dieser Entfernung in Metern bleibt er gleich laut |
| `sound.pitch` | Tonhöhe und Tempo, 0,5 bis 2 |
| `sound.loop` | wiederholen, bis die Schicht endet |

- Der Klang beginnt mit der Schicht, folgt dem Effekt und klingt mit ihrem Ende in 0,06 s aus.
- Ein wiederholter Klang läuft in einem Effekt mit `loop` ohne Lücke weiter, wenn die Schicht die ganze Dauer füllt.
- Höchstens 32 Effektklänge gleichzeitig, weitere bleiben stumm. Lautstärke regelt der Spieler wie bei allen Klängen.
- Die Dateien werden beim Start des Levels dekodiert, nicht mitten im Spiel, und bei einer Änderung im laufenden Spiel neu geladen.
- Ohne Ausgabegerät und ohne Grafik läuft das Spiel gleich. Das [Effekt-Budget](effekt-budget.md) ändert keinen Klang.
- Wände dämpfen Effektklänge nicht, anders als [Klangquellen](physics-engine.md#klang-aus-der-welt-audiosource).

**Für Programmierer:** `runtime::EffectSounds` sitzt zwischen `EffectPool` und der Grafik (`setNext`) und spielt über `PlayAudio::play`.
Der Player und `PlaySession` tun das schon; `project::effectSoundAssets` nennt die Klänge für `WorldAudioSetup::sounds`.

**Herkunft und Schutzrechte:** nicht prüfpflichtig. Abspielen vorhandener Klänge zu einem Zeitfenster und Lesen bekannter Dateiformate mit den
vorhandenen Dekodern, eigener Code, keine neue Abhängigkeit, kein neues Renderverfahren.

### Kamera-Ruck (VFX-C.11)

Die Kamera zuckt kurz, wenn die Schicht beginnt: bei einer Explosion, einem Hammerschlag oder einer zufallenden Tür.

```json
{"id":"boom","kind":"shake","start":0.1,"end":0.3,"intensity":0.5,"size":10}
```

| Feld | Bedeutung |
| --- | --- |
| `intensity` | Stärke, 0 bis 1 |
| `size` | bis zu dieser Entfernung in Metern voll, ab der doppelten gar nicht mehr |

- Im Editor: **Effekte → Schichten verwalten → + Kamera-Ruck**. Die Vorschau zeigt ihn, beim Springen auf der Zeitachse nicht.
- Ein Ruck dauert 0,18 s, danach ist mindestens 0,36 s Ruhe. Mehrere zugleich zählen nicht zusammen, der stärkste gilt.
- Entfernung ab der Spielfigur, in der Strategieansicht ab der Bildmitte. In Zwischenszenen und Menüs ruckt nichts.
- Der Spieler schaltet ihn unter Lesen und Sehen mit „Kamerareaktionen“ ab. Nur das Bild bewegt sich, nie Spiel oder Steuerung.

**Für Programmierer:** `runtime::EffectShake` sitzt vor den Klängen in der Kette der Effekt-Empfänger (`setNext`) und gibt an `CameraReaction`
weiter. Der Player tut das schon.

**Herkunft und Schutzrechte:** nicht prüfpflichtig. Die vorhandene Kamera-Reaktion bekommt einen weiteren Auslöser, kein neues Verfahren.

### Räumliches Feuer und flimmernde Luft (VFX-C.12)

```json
{"id":"flames","kind":"fire","start":0,"end":12,"intensity":1,"size":1.4}
{"id":"air","kind":"haze","start":0,"end":12,"intensity":1,"size":3}
```

| Schicht | `size` | `intensity` | Hohe Grafikstufe | Standard und Editor |
| --- | --- | --- | --- | --- |
| `fire` | Höhe der Flamme in Metern | Helligkeit, 0 bis 10 | räumliche Flamme mit heißer Luft darüber | Flamme aus Partikeln |
| `haze` | Höhe der heißen Luft in Metern | Stärke des Flimmerns, 0 bis 10 | flimmernde Luft | nichts |

- Im Editor: **Effekte → Schichten verwalten → + Feuer** oder **+ Hitzeflimmern**.
- Beispiele: `bonfire` und `hot-air` in `examples/vfx_demo`, zu sehen mit `fuhgame_player examples/vfx_demo --quality high --effect bonfire 0 0 -5`.
- Feuer leuchtet selbst, beleuchtet aber nichts. Dafür kommt eine Licht-Schicht dazu, für Rauch eine Partikel-Schicht.
- Das Flimmern ist stärker als in Wirklichkeit, sonst sähe man es aus der Spielkamera nicht.
- **Grenzen:** Farbe und Kurven gibt es nicht. Je Bild erscheinen die vier nächsten Quellen. Wird das Bild zu langsam, fällt zuerst das
  Flimmern weg. Der Schalter „Partikel“ in den Grafikeinstellungen schaltet beides ab.

**Für Programmierer:** `runtime::gatherEffectFires` macht aus laufenden Schichten `render::FireSource`, der Player gibt sie an den Renderer
weiter. Ohne diesen Renderer zeichnet `EffectParticleRenderer` die Ersatzflamme (`setFireStandIn`).

**Herkunft und Schutzrechte (Vorprüfung vom 02.01.2027):** Flamme und Flimmern stammen aus FuhGlGraphics (`shaders/fx/fire.frag`,
`shaders/fx/haze.frag`, Stand `3582e34`), eigener Code ohne neue Abhängigkeit. Verfahren: Abtasten entlang des Sehstrahls mit Rauschen und
Schwarzkörperfarbe, Versatz des fertigen Bilds über das Gefälle des Brechungsindex. Bekannt ist das unter anderem aus Nguyen, Fedkiw und
Jensen (2002), NVIDIA „Perlin Fire“ (2007) und „Visual Simulation of Heat Shimmering and Mirage“ (Zhao u. a.).
Gesucht wurde auf Englisch und Deutsch nach Feuer, Flammen, Hitzeflimmern, Brechung und Ray Marching in Google Patents, USPTO-Volltexten und
Justia. **Ergebnis: keine konkrete Kollision erkennbar, vorläufig.** Offen: direkte Suche in DPMAregister und Espacenet, Rechtsstand je
Zielmarkt. Vor einem kommerziellen Release nachholen. Das ist keine rechtliche Freigabe.

### Bewegte Spuren (VFX-C.8)

Ein Band, das einem bewegten Effekt folgt: hinter Pfeil, Schwert oder Hammer. Zum Mitmachen: [Tutorial 54](../tutorials/54-bewegte-spuren.md).

```json
{"id":"arc","kind":"trail","start":0,"end":0.3,"color":[1,0.72,0.38,0.7],
 "ribbon":{"seconds":0.14,"width":0.16,"blend":"additive"}}
```

| Feld | Bedeutung |
| --- | --- |
| `seconds` | wie viel vom letzten Weg man sieht, 0,05 bis 5 s. Entweder `seconds` oder `points` |
| `width`, `blend` | wie beim festen Band |

Zum Ende wird das Band schmaler und durchsichtig, zwischen den Orten läuft es als glatte Kurve (Catmull-Rom). Steht der Effekt still, verschwindet es. Springt er mehr als 8 m auf einmal, beginnt es neu.
Endet die Schicht, ist das Band sofort weg: Lass sie so lange laufen wie `seconds`, wenn es ausklingen soll.
Höchstens 64 Bänder mit je 48 Punkten; `--graphics particles=off` schaltet sie aus. Textur und „Hoch“ gehen wie beim festen Band.

**Für Programmierer:** `runtime::EffectTrails` merkt sich die Wege, `EffectParticleRenderer::ribbonPaths(pool)` liefert alle Bänder.
Bewegt wird der Effekt wie bisher: `EffectPool::move`, ein [Marker](animation-marker.md) mit `follow` oder ein Effekt, der wie ein Geschoss heißt.

**Herkunft und Schutzrechte:** eigener Code auf dem vorhandenen Ribbon-Shader, keine neue Abhängigkeit. Verfahren: Liste der letzten Orte eines
Effekts, Breite und Deckkraft nach Alter. Vorprüfung am 01.01.2027 mit Websuche und Google Patents (Suchwörter „locus object trail moving weapon
polygon past positions transparency“, „ribbon trail history points fade“): Das Grundverfahren ist seit mindestens 2000 veröffentlicht, keine konkrete
Kollision erkennbar. DPMAregister, Espacenet und Rechtsstände je Land sind **nicht** geprüft; vorläufig, keine rechtliche Freigabe.


### Geprüfte CPU-Mesh-Materialien (VFX-C.6.6b)

Der gemeinsame Importkatalog und die ungespeicherte Cache-Vorschau nutzen
`readGltfExtras` aus Graphics #251. Ein reiner FGGM-Pack bleibt gültig.
Bei einem vorhandenen FGGX-Trailer müssen die Längen genau an die Geometrie
anschließen; ungültige Trailer, Bild-/Materialindizes oder nicht genau zur
Primitivanzahl passende Zuordnungen lassen den bisherigen Katalog unverändert.
Je Mesh gelten weiterhin 2 MiB gepackte Daten, maximal 64 Materialien,
32 Bilder (maximal 1024 × 1024 je Bild) und 256 Byte Materialname.
Farb-/Emissiv-, Rauheits-, Metall- und Alpha-Cutoff-Faktoren liegen in [0,1],
Normalenfaktor in [0,16]; alle sind endlich. Alpha-Modus 0–2 wird gespeichert.
Ein separates Katalogbudget von 8 MiB zählt dekodierte Pixel, Namen und
Arrayelemente, nicht den gesamten Heap. RGBA8-Daten und Materialzuordnungen
werden verschoben, nicht erneut dekodiert. Animationsclips werden nicht
übernommen.

### Sichtbare opake Mesh-Materialfaktoren (VFX-C.6.6c)

`EffectMeshDraws` erzeugt bis zu 128 frame-lokale Material-Presets (eins
pro DrawItem). Die Primitivzuordnung aus dem unveränderlichen Snapshot
wählt opake glTF-Faktoren: Albedo = Schicht-RGB × Base-RGB; Emissive =
Intensität × (Albedo + Schicht-RGB × importiertes Emissive), je Kanal
auf 16 begrenzt. Metall- und Rauheitsfaktor nutzt das bestehende Material.
Legacy, fehlende/inkonsistente Zuordnungen und nicht-endliche Faktoren
erhalten die alte opake Schichtdarstellung. Keine
Texturbindung, Alpha-/Cull-Änderung oder zusätzliche GPU-Ressource.
Forward und Deferred verwenden dieselben Presets, Geometrie-Budgets und
Snapshot-Leases. Gameplay und Asset-Dateien bleiben unverändert.
Routineadapter des bestehenden Formats, kein neues Renderverfahren.


### Opake Mesh-Base-Color-Texturen (VFX-C.6.6d)

Der vorhandene Mesh-Adapter bindet das Base-Color-Bild an
`Material::albedoTexture` im vorhandenen Material-Preset. Nur gültige
opake Primitivzuordnungen werden berücksichtigt. Der unveränderliche
Snapshot liefert die geprüften RGBA8-Pixel ohne weitere CPU-Kopie.
Der Upload verwendet den gemeinsamen Unpack-Zustandswächter von
Partikeln/Ribbons, lineare Filterung und Repeat ohne Mipmaps, gemäß
dem vorhandenen Materialpfad. Je Kontext sind maximal 32 Bilder und
8 MiB RGBA8 resident; je Asset- und Bildindex höchstens ein Upload-Versuch
pro Residency. Beim letzten aktiven Verweis wird beim nächsten
`append` aufgeräumt. Fehler und Budgetüberschreitung lassen Faktoren
und Geometrie unverändert. Keine zusätzlichen Shader oder Renderpässe;
Normalmaps, die übrigen Bilder und die Alpha-Modi folgen in den nächsten
Abschnitten, Mipmaps gibt es nicht. Gameplay und Asset-Dateien bleiben unverändert.


### Opake Mesh-Normalmaps (VFX-C.6.6e)

Der gleiche Adapter verwendet `Material::normalMap` aus dem vorhandenen
Material-Preset. Nur Normalmaps eines gültigen opaken Primitives mit
glTF-Normalstärke 1 sind angebunden, weil die aktuelle Material-API
keine Stärke anbietet. Bei fehlenden, degenerierten oder extremen UVs
bleibt die Karte ebenfalls aus; die UV-Prüfung erfolgt einmal pro Residency.
High/Deferred wertet die Karte aus; ForwardLook
nutzt sie bei aktiviertem Relief. Der einfache Forward-Pfad bleibt bei
der bisherigen Darstellung. Es gibt keine zusätzlichen Shader.

Base-Color und Normalmaps teilen sich dasselbe kontextgebundene Budget
(32 RGBA8-Bilder/8 MiB): identische gepackte Bildindizes teilen den Upload,
Base-Color hat innerhalb eines Assets Vorrang. Pro Bild und Residency
gibt es höchstens einen Upload-Versuch, auch bei Fehler oder Budgetgrenze.
Fehlende, unzulässige oder nicht unterstützte Karten lassen Geometrie und
andere Materialfaktoren unverändert. Keine Änderung an Gameplay, Mesh-
Topologie oder Asset-Dateien. Routineadapter des vorhandenen GPU-Material-
Pfads, kein neues Renderverfahren.

### Übrige Mesh-Karten und Ausschnitt (VFX-C.10)

Ein Modell im Effekt nutzt jetzt alle Bilder seines glTF-Materials:

| Bild im Modell | Wirkung | Hohe Grafikstufe | Standard und Editor |
| --- | --- | --- | --- |
| Verdeckung, Rauheit, Metall | matte und blanke Stellen, dunkle Fugen | je Bildpunkt | Mittelwert des Bilds |
| Leuchten | nur diese Stellen leuchten | je Bildpunkt | Mittelwert des Bilds |
| Alpha im Farbbild | Löcher, Blätter, gezackte Ränder | Ausschnitt | Ausschnitt |

- **Leuchten:** Ohne Leuchtbild glüht wie bisher das ganze Modell mit der Intensität. Mit Leuchtbild zählen nur noch Bild ×
  Leuchtfarbe des Modells × Schichtfarbe × Intensität. Steht die Leuchtfarbe im Modell auf Schwarz, leuchtet nichts.
- **Ausschnitt:** Der glTF-Modus `MASK` nutzt seine eigene Grenze. `BLEND` wird bei halber Deckkraft hart ausgeschnitten, halb
  durchsichtige Flächen gibt es bei Modellen nicht. Dafür sind Sprites, Bänder und Decals da.
- **Grenzen:** Die Karten teilen sich das Budget der anderen Mesh-Bilder (32 Bilder, 8 MiB) und kommen zuletzt dran. Reicht es
  nicht, gilt der Mittelwert. Verdeckung und Metall/Rauheit belegen zusammen ein Bild. In der Standardstufe werden diese Karten
  nicht hochgeladen, sie kosten dort also keinen Grafikspeicher.

Prüfbedarf: Materialkarten und Alpha-Test nach dem offenen glTF-2.0-Format sind bekannte Standardverfahren, umgesetzt mit eigenem Code
in FuhGLCore #88 und FuhGlGraphics #253, ohne neue Abhängigkeit. Technische Einschätzung, keine rechtliche Freigabe.
