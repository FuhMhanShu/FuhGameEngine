# ADR 005 – Audio-Backend

**Status und Datum:** Angenommen, 2026-12-13.
**Bezug:** E-3, AUD-1..AUD-9.

## Ausgangslage

FuhGlGraphics und FuhGLCore liefern kein Audio. Die Engine braucht Ton auf
Windows, Linux und macOS, muss headless testbar bleiben (CI ohne Soundkarte)
und soll so ressourcenschonend wie möglich sein (P8). Die Anforderungen
AUD-1 bis AUD-9 verlangen Ausgabe-Backend, Mixer mit Bussen, 3D-Audio,
Voice-Management und geringe Latenz.

## Entscheidung

Wirbetten **miniaudio** (Public Domain / MIT-0, einzelne Header-Datei) als
implementierung hinter einem eigenen abstrakten Interface `audio::Device`
ein. Das Interface liegt in `include/fuhgame/audio/device.hpp` und ist die
einzige Stelle, die vom konkreten Backend abhängt. Eine `NullDevice`
implementierung erlaubt headless-Tests ohne Audio-Hardware.

Die Wahl von miniaudio gegenüber eigenen Plattform-Backends (WASAPI/ALSA/
CoreAudio) oder OpenAL Soft folgt der Empfehlung E-3: eine battle-getestete,
minimale Bibliothek spart Plattformcode und bleibt hinter `audio::Device`
austauschbar. miniaudio ist public domain, hat keine weiteren Abhängigkeiten
und unterstützt WAV, OGG Vorbis und Opus (AUD-2).

## Folgen und Prüfung

- `audio::Device` kapselt Kontext, Ausgabe-Stream und Latenz. Wechsel des
  Wiedergabegeräts zur Laufzeit wird von miniaudio übernommen (AUD-1).
- `audio::Mixer` realisiert Busse (Master, Musik, Effekte, Sprache,
  Umgebung) mit Lautstärke und Stummschaltung (AUD-3).
- `audio::Sound` lädt WAV/OGG, `audio::SoundInstance` spielt 2D oder 3D
  (AUD-4, AUD-6). Voice-Management begrenzt gleichzeitige Stimmen auf 48.
- `audio::SoundGenerator` erzeugt prozedurale Klänge (Rauschen, Töne,
  Musik-Pattern, Umweltgeräusche) ohne Asset-Dateien – nützlich für Tests,
  Prototypen und als Fallback.
- Headless-Tests nutzen `NullDevice` und prüfen Mixer-Logik, Voice-Culling
  und Generator-Determinismus ohne Audio-Hardware.
- miniaudio wird als vendored Header unter `third_party/miniaudio/` abgelegt
  und in `THIRD_PARTY.md` mit Lizenz genannt.

## Nachtrag, 25.12.2026

`miniaudio.h` und `stb_vorbis.c` fehlten bis dahin im Repo; der Code dafür war nie übersetzt, und das Gerät war nicht mit dem Mixer verbunden.
Auf jedem Rechner lief deshalb die stumme `NullDevice`. Beide Dateien liegen jetzt bei, und `runtime_game_sounds` prüft die Ausgabe bis in den
Audio-Thread (ohne Soundkarte über das stumme Gerät von miniaudio). Welche Klänge wann spielen, steht in [Klänge und Musik](../concepts/audio.md).
