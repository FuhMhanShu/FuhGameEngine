# Visuelle Effekt-Assets (VFX-A.1)

**Erste Lieferung, noch kein Effekt-Editor und keine gerenderten Effekte.**
Ein Effekt ist ein genreunabhängiges Rezept, das eine Vorschau und eine
Spiel-Laufzeit später gemeinsam verwenden. Schaden, Treffer, Heilung und
Kollision sind weiterhin ausschließlich Aufgaben der Spielregeln.

Im Projektmanifest wird eine Datei mit der Endung `.vfx.json` unter einer
stabilen Asset-ID registriert. Sie erscheint beim Kategorisieren als
`effekte` (eine explizite Kategorie kann dies überschreiben). Beispiel:

```json
{"id":"arcane-impact","path":"assets/effects/arcane-impact.vfx.json"}
```

Der folgende eigene Entwurf kombiniert eine Aufladung, eine Spur, Licht
und Funken beim Einschlag. Dies sind **Zeitfenster**, noch keine gerenderte
Feuer- oder Zauberanimation.

```json
{
  "formatVersion": 1,
  "name": "Arkaner Einschlag",
  "duration": 3,
  "layers": [
    {"id":"charge","kind":"particles","start":0,"end":0.8,
     "color":[0.4,0.2,1,1],"intensity":2},
    {"id":"trail","kind":"trail","start":0.8,"end":1.5},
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
| `kind` | `particles`, `light`, `mesh`, `trail`, `decal`, `sound` |
| `start`, `end` | Halb-offenes Zeitfenster: 0 ≤ start < end ≤ duration |
| `asset` | Manifest-ID, für Mesh, Decal und Sound verpflichtend, für Partikel und Trail optional, für Licht nicht erlaubt |
| `intensity` / `size` | Gemeinsame Parameter, Standard 1, Bereich 0–100 bzw. 0,001–1000 |
| `color` | Linear RGBA (vier Werte 0–1), Standard Weiß |

Version, unbekannte oder doppelte JSON-Felder, ungültige IDs, nicht endliche
Zahlen, fehlende Referenzen sowie Sound-/Grafik-Verwechslungen werden abgelehnt.
Verschachtelte VFX-Rezepte sind noch nicht unterstützt. Die Datei ist auf
1 MiB begrenzt. Der visuelle Dateityp wird erst durch künftige Renderer-Adapter
spezifischer geprüft; die Dokumentprüfung dekodiert keine Texturen, Meshes
oder Sounds. Die Speicherfunktion nutzt den vorhandenen Projektpfad- und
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
beachtet das Core-Lichtbudget. Diese Konvertierung ist noch kein
Renderer: GPU-/CPU-ParticleSystem-Instanzen, AssetDatabase-Texturen,
Audio-Stimmen, Flammenparameter und die Frame-Integration folgen. Der
vorhandene Forward-Player benötigt dafür einen kompatiblen Partikelpfad;
der bisherige Graphics-Partikelpass ist an den Deferred-Renderer gebunden.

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
- Nächste Schritte: tatsächlicher Emitter-/Licht- und AssetDatabase-Anschluss,
  dann visuelle Vorschau und Editierbefehle mit Undo/MCP.
  Trails, Meshes, Decals und Sound sind deklarierbare Schichten, aber noch
  nicht durch diese Laufzeit gerendert oder abgespielt.
- Noch keine visuelle Änderung; daher gibt es bewusst keinen vermeintlichen
  Screenshot eines fertigen Effekt-Editors. Echte Bilder gehören zur
  ersten tatsächlich gerenderten Vorschau (VFX-B).
