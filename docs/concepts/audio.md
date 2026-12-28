# Klänge und Musik

Ein Projekt bringt seine Klänge als Dateien mit und beschreibt sie in einem Dokument, meist `audio.json`. Die Engine schaut dem Level zu und
spielt den Klang, dessen Name zum Geschehen passt. Meist braucht ein Spiel dafür keinen Code. In der Engine liegt kein Klang eines Spiels.

`project.json` nennt das Dokument: `"audio": "audio.json"`. Ohne diesen Eintrag bleibt es bei Wetter, Wasser, `audio.source` und zwei erzeugten Tönen.

```json
{
  "version": 1,
  "buses": {"music": 0.6, "effects": 0.9},
  "menuMusic": "title",
  "music": {"title": {"file": "assets/audio/title.ogg", "gain": 0.8, "fade": 3}},
  "sounds": {
    "death": {"files": ["assets/audio/fall-1.ogg", "assets/audio/fall-2.ogg"], "gain": 0.6},
    "death.robot": {"files": ["assets/audio/scrap.wav"], "far": 120}
  }
}
```

Gelesen wird streng: Unbekannte Felder, fehlende Dateien und Werte außerhalb der Grenzen sind Fehler. Der Export nimmt alle genannten Dateien mit.

## Namen

Gesucht wird erst der ganze Name, dann ohne das letzte Stück hinter `.` oder `-`: `death.robot-red` → `death.robot` → `death`. So reicht ein
allgemeiner Klang, und einzelne Figuren bekommen eigene. Ein Klang mit leerer Liste `files` bleibt absichtlich stumm.

| Name | Wann | Ort |
| --- | --- | --- |
| `shot.<Modell>` | Geschoss fliegt los (`projectile`), bei Sofort-Treffern der `Attacker` | Abschuss |
| `hit.<Modell>` | `impact` eines Geschosses, einer Explosion, eines Körpers | Einschlag |
| `built.<Modell>` | `Attacker` entsteht oder wird ausgebaut | Platzierung |
| `struck.<Modell>`, `broken.<Modell>` | `Obstacle` verliert Leben, fällt; Modell des `Attacker` oder `Prop` dort | Platzierung |
| `hurt.<Modell>`, `death.<Modell>`, `strike.<Modell>` | NPC verletzt, besiegt, schlägt auf ein Hindernis ein | NPC |
| `voice.<Modell>` | ab und zu ein anwesender NPC, alle `every` Sekunden; auch umhergehende [Kulisse](levels.md#landschaft-pflanzen-wind-tiere-epoche), die genau diesen Klang hat | wer spricht |
| `greet.<Modell>` | umhergehende Kulisse grüßt den Helden, der ihr bis auf 4 m nahe kommt, höchstens alle 25 Sekunden | wer grüßt |
| `roll.<Modell>` | Schleife, solange ein `Body` rollt oder ein `Swing` kreist | folgt ihm |
| `hero.step`, `hero.strike`, `hero.hurt`, `hero.death` | `runtime::Hero` | Held |
| `ui.click`, `ui.denied` | Menü und Knöpfe der Anzeige | überall |
| `game.won`, `game.lost` | Ende des Spiels, dazu `wonMusic` / `lostMusic` | überall |

**Stimmen hängen von der Nähe ab:** Es sprechen nur Figuren innerhalb von `far`, reihum eine der vier nächsten. Sind mehrere in Hörweite, folgen die
Rufe dichter aufeinander, bis viermal so oft: Neben einer Horde ist es nie still, aus der Ferne hört man nur ab und zu jemanden.
Kulisse mit `day` geht abends heim und schweigt dann.

Beim ersten Schritt eines Levels wird nur hingeschaut: Was schon steht, macht kein Geräusch.

## Felder eines Klangs

| Feld | Bedeutung | Standard |
| --- | --- | --- |
| `files` | bis 16 Varianten (`.ogg`, `.wav` oder ein [Rezept](audio-erzeugen.md) `.sound.json`), zufällig gewählt | Pflicht |
| `gain`, `gainSpread` | Lautstärke; bis zu diesem Anteil leiser | 1, 0.1 |
| `pitch`, `pitchSpread` | Tonhöhe; bis zu diesem Anteil höher oder tiefer | 1, 0.05 |
| `cooldown` | Sekunden, bis derselbe Klang wieder spielt | 0.05 |
| `near`, `far` | Meter: volle Lautstärke bis `near`, stumm ab `far` | 14, 90 |
| `every` | nur `voice`: Sekunden zwischen zwei Rufen, wenn einer in Hörweite ist | aus |
| `bus` | `effects`, `voice`, `ambient`, `music` | `effects` |

## Aus einem Spielmodul

`<fuhgame/runtime/game_sounds.hpp>`: Für alles, was nur das Spiel weiß, legt ein Modul eine Entity an.

```cpp
registry.emplace<runtime::PlaySound>(registry.create(), runtime::PlaySound{"chest.open", "chest-1", {}}); // die Engine räumt sie weg
registry.emplace<runtime::Music>(mine, runtime::Music{"night"}); // gehört dem Modul; track ändern blendet über, leer = Stille
```

Beispiele aus anderen Spielen: ein Rennspiel wechselt `Music` in der letzten Runde, ein Aufbauspiel meldet mit `PlaySound` ein volles Lager.

## Ausgabe

- **Gehört wird** zwischen dem Blickpunkt der Strategiekamera und ihr selbst: Heranzoomen macht lauter. Links und rechts folgen der Blickrichtung. Ohne Strategiekamera hört die Figur.
- **Musik** als OGG wird beim Spielen dekodiert (`audio::MusicStream`), sie belegt nur die Größe ihrer Datei. Musik als WAV oder Rezept und alle Klänge liegen ganz im Speicher.
- **Klänge** hält die Engine mit 16 Bit je Abtastwert (`audio::StoredSound`): Eine Minute Mono mit 44,1 kHz braucht 5,3 MB, Stereo das Doppelte. Bezogen wird auf den lautesten Wert des Klangs, darum bleiben auch leise Klänge sauber. `AudioEngine::soundBytes()` nennt die Summe.
- **In Dungeons** bekommen Geräusche und Stimmen etwas Hall.
- **Lautstärke:** Das Menü zeigt „Musik“ und „Klänge“ (links/rechts oder Klick). Die Wahl steht in `sound.cfg` neben den Spielständen.
- **Höchstens 48 Stimmen**, die leisesten weichen. Zu laute Spitzen werden gebogen statt abgeschnitten.
- Der Mixer läuft im Audio-Thread, eine kurze Sperre schützt gemeinsame Daten. Bei laufendem Gerät Pegel nur mit `AudioEngine::setBus` ändern.

Gemessen im Container (ein x86-Kern): 48 Stimmen und Musik brauchen rund 2 % eines Kerns.

## Prüfen

`--audio DATEI.wav` nimmt ohne Fenster auf, was zu hören wäre. Bei `--once`, `--ticks` und `--pick` nennt die Zeile `Cues:` jeden gestarteten
Klang mit Anzahl, `Track:` die Musik. `Sounds: … output miniaudio` heißt: Ein echtes Gerät läuft.

Tests: `runtime_game_sounds` (Dokument, Namen, Beobachtung, Überblenden, Ausgabe über den Audio-Thread), `audio_system`.

## Grenzen

Ändern lässt sich das Dokument im Editor-Reiter „Klänge“ und mit den `audio_*`-Befehlen ([Klänge und Musik erzeugen](audio-erzeugen.md)). Klangdateien des Dokuments werden erst beim nächsten Start neu
gelesen. Kein Doppler, kein Surround.
