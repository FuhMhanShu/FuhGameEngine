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
keine Audio-/Partikel-Ereignisse aus. Diese folgen mit der Instanz-/Emitter-
Laufzeit einschließlich Pooling und Levelwechsel-Bindung.

## Nachweise und Grenzen

- Unit-Test `project_effect_definition`: JSON-Roundtrip, Fehlerfälle,
  Projekt-Assets und Kategorie, Dateireferenzen, Speichern/Laden, Start/Stop,
  Loop und exklusive Fenstergrenzen, ungültige Deltas.
- Integrationstest `project_export`: registrierte VFX-Datei wird mit dem
  Projekt kopiert; unverändertes Rezept aus Export laden; kaputte Datei
  ablehnen und unvollständiges Exportverzeichnis aufräumen.
- Nächste Schritte: mehrere Effektinstanzen, Emitter-/Licht-Adapter zu
  FuhGlGraphics, dann visuelle Vorschau und Editierbefehle mit Undo/MCP.
  Trails, Meshes, Decals und Sound sind deklarierbare Schichten, aber noch
  nicht durch diese Laufzeit gerendert oder abgespielt.
- Noch keine visuelle Änderung; daher gibt es bewusst keinen vermeintlichen
  Screenshot eines fertigen Effekt-Editors. Echte Bilder gehören zur
  ersten tatsächlich gerenderten Vorschau (VFX-B).
