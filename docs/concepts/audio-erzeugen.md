# Klänge und Musik erzeugen

Aus einem kurzen Rezept rechnet die Engine einen Klang oder ein Musikstück: ohne Aufnahmen, ohne fremde Lizenzen, mit gleichem Ergebnis bei jedem
Lauf. Das Rezept ist eine Textdatei `….sound.json` und darf überall stehen, wo auch `.ogg` und `.wav` gehen, also in [`audio.json`](audio.md)
und als Sound-Asset. Gedacht ist es für KI-Helfer über [MCP](../tutorials/10-befehle.md) und für den Editor-Reiter „Klänge“.

## Ablauf für eine KI

1. `audio_get` zeigt, was das Spiel schon hat und welche Namen die Engine kennt.
2. `audio_generate` ohne `file` probiert ein Rezept und liefert Messwerte. Gespeichert wird nichts.
3. Passt es, dasselbe mit `file` und `sound` (oder `music`): Datei schreiben und in `audio.json` eintragen.
4. `audio_play` spielt es dem Menschen am Rechner vor. Sein Ohr entscheidet, Messwerte ersetzen es nicht.

| Befehl | Zweck |
| --- | --- |
| `audio_get` | Klänge, Musik, Mischung, Instrumente, ungenutzte Dateien |
| `audio_generate` | `recipe`, dazu `file`, `sound` oder `music`, `bake` (schreibt zusätzlich eine `.wav` und nutzt sie: schnellerer Spielstart, größere Datei) |
| `audio_set`, `audio_delete` | Eintrag ändern oder entfernen; `kind` ist `sound`, `music` oder `mix`. Sofort gespeichert, ohne Rückgängig |
| `audio_analyze` | Datei oder Klang messen |
| `audio_play`, `audio_stop` | anhören, beenden |

Die Messwerte: `loudnessDb` (lauteste 0,4 s), `brightnessHz` (Trommel etwa 100, Stimme 500, Metall 4000), `bands`, `course` (Verlauf in zehn Teilen),
`silentStart`, `silentEnd`, `seam` (Sprung an der Schleifennaht) und `notes` mit Hinweisen im Klartext, etwa „cut off while still loud“.

## Klang: `"type": "synth"`

```json
{"type": "synth", "seconds": 3, "reverb": {"wet": 0.3, "seconds": 1.5},
 "layers": [{"wave": "metal", "frequency": 160, "decay": 1.2},
            {"wave": "drum", "frequency": 55, "decay": 0.3},
            {"wave": "noise", "lowpass": [[0, 5000], [0.5, 300]], "decay": 0.2, "gain": 0.4}]}
```

Oben: `seconds` bis 30, `seed`, `loop`, `peak`, `reverb` (`wet`, `seconds`, `damp` in Hertz). Dazu 1 bis 32 Schichten:

| Feld | Bedeutung |
| --- | --- |
| `wave` | `sine`, `triangle`, `saw`, `square`, `noise`, `pluck` (Saite), `bell`, `metal`, `wood`, `drum`, `voice` (Kehle), `grains` (Steinchen, Splitter) |
| `at`, `seconds`, `gain`, `pan` | Beginn, Länge, Stärke, links −1 bis rechts 1 |
| `frequency`, `envelope`, `lowpass`, `highpass` | Zahl oder Verlauf aus `[Sekunde, Wert]` |
| `attack`, `decay`, `release` | Anstieg, Ausklang (0 = hält), Ende, in Sekunden |
| `vibrato`, `tremolo` | `[Hertz, Tiefe]` |
| `harmonics` | Stärke der Teiltöne, nur `sine` |
| `voices`, `detune` | bis 8 verstimmte Stimmen |
| `drive` | Verzerrung |
| `repeat`, `every`, `vary` | Wiederholungen, Abstand, wie sehr sich jede unterscheidet |
| `vowels`, `rough`, `breath` | nur `voice`: Vokale nacheinander, Rauheit, Luft |
| `count` | nur `grains`: Anzahl |

## Musik: `"type": "music"`

Immer eine Schleife, höchstens 180 Sekunden. Was am Ende ausklingt, klingt am Anfang weiter.

```json
{"type": "music", "bpm": 100, "beats": 16, "tracks": [
  {"instrument": "lute", "notes": "d3:0.5 a3:0.5 d4:1", "repeat": 8},
  {"instrument": "choir", "notes": "d4+a4:8 c4+g4:8", "gain": 0.4, "reverb": 0.6},
  {"instrument": "drum", "notes": "x:2", "repeat": 8}]}
```

Eine Note ist Name, Oktave und Länge in Schlägen: `d4:1`, `bb3:0.5`, `f#4`. `+` klingt zusammen, `r` ist Pause, `x` die eigene Höhe einer Trommel.
Instrumente: `lute`, `harp`, `bass`, `flute`, `strings`, `bow` (kurze Striche), `choir`, `horn`, `organ`, `lead`, `bell`, `drum`, `snare`, `shaker`, `tick`.
Je Spur auch `at` (Einsatz in Schlägen), `transpose` (Halbtöne), `gain`, `pan`, `reverb`, `lowpass`.

## Editor

Der Reiter **Klänge** zeigt alles aus `audio.json`. **Anhören** spielt den gewählten Klang, bei mehreren Dateien reihum. Die Regler ändern Lautstärke,
Tonhöhe, Hörweite und Pause. **Erzeugen** rechnet aus einer Vorlage (Knall, Holz, Glocke, Musik …) bei jedem Klick eine neue Fassung; ein vorhandener Name
bekommt damit eine weitere Variante. OGG- und WAV-Dateien lassen sich importieren oder in das Fenster ziehen. Der Spieltest spielt dieselben Klänge
wie das Spiel.

![Reiter „Klänge“ im Editor](../images/editor-klaenge.png)

## Aus C++

`<fuhgame/audio/synth.hpp>`: `parseSynth`, `parseMusic`, `renderSynth`, `renderMusic`, `measureSound`; `runtime::generateSound` nimmt jedes Rezept.

## Grenzen

Rezepte klingen nach Synthesizer. Für echte Stimmen, Tiere und gespielte Instrumente sind Aufnahmen besser. Lange Musikrezepte rechnet jeder
Spielstart neu, deshalb `bake`. Ein OGG schreibt die Engine nicht.

Test: `editor_audio_tools` (Tonhöhe, Wiederholbarkeit, Filter, Schleifen, Instrumente, falsche Rezepte, alle Befehle, Import, Spieltest).
