# Abhängigkeiten und Attribution

| Bibliothek | Gepinnte Revision | Lizenz |
| --- | --- | --- |
| FuhGlGraphics | 3582e34931be942a9a5654fa630e921840695650 | [PolyForm Noncommercial 1.0.0](licenses/FuhGlGraphics.txt) |
| FuhGLCore | a7428f9b7cf1cc8dcf412f45c2d5363f4de193c7 | [PolyForm Noncommercial 1.0.0](licenses/FuhGLCore.txt) |
| [Bullet Physics (3.25, native CPU-Module, Maintainer-Fork)](https://github.com/FuhMhanShu/bullet3) | 2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5 | [zlib](licenses/Bullet.txt), zusätzliche Dateihinweise unten |
| [miniaudio](https://github.com/mackron/miniaudio) (Audio-Backend, vendored single-header) | 0.11.26, `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` | Public Domain / MIT-0, siehe [third_party/miniaudio/LICENSE.miniaudio.txt](third_party/miniaudio/LICENSE.miniaudio.txt) |
| [stb_vorbis](https://github.com/nothings/stb) (OGG-Vorbis-Dekoder, vendored single-header) | 1.25, `21866938dc8288aec83f31bb02e655a0d3847cd7` | Public Domain / MIT, siehe [third_party/stb/LICENSE.stb_vorbis.txt](third_party/stb/LICENSE.stb_vorbis.txt) |

Powered by FuhGlGraphics by FuhMhanShu · [Projekt](https://github.com/FuhMhanShu/FuhGlGraphics)

Graphics-Pin: [PR #252](https://github.com/FuhMhanShu/FuhGlGraphics/pull/252)
verwendet den bestehenden feedbackfreien G8-Decal-Quellkopiepfad auf allen Deferred-Profilen.
Die FGGX-Längen- und Indexprüfungen aus #251 bleiben erhalten. Lizenzdatei und Build-Abhängigkeiten
sind gegenüber dem vorherigen Graphics-Pin unverändert. Keine neue Bibliothek,
keine kommerzielle Rechtefreigabe.

Aktueller Materialkarten-Pin: [Graphics #253](https://github.com/FuhMhanShu/FuhGlGraphics/pull/253) und
[Core #88](https://github.com/FuhMhanShu/FuhGLCore/pull/88), entsprechend den CMake-Standardwerten.
Die Lizenzdateien im Verzeichnis `licenses/` stimmen bytegenau mit `LICENSE` der beiden genannten
Revisionen überein (einschließlich Required Notices). Keine Änderung am ausgeführten Build und keine
kommerzielle Freigabe. Die CI prüft die Konsistenz der drei festgepinnten Git-Revisionen in dieser
Tabelle über `python3 tools/check_dependency_pins.py`.

## Bullet Physics

Quelle: [FuhMhanShu/bullet3](https://github.com/FuhMhanShu/bullet3), Fork des
[Bullet Physics SDK](https://github.com/bulletphysics/bullet3). Der Commit-Pin
bleibt identisch zur zuvor geprüften Upstream-Revision.

Standardmäßig werden nur die CPU-Module LinearMath, BulletCollision und
BulletDynamics gebaut. Keine Beispiele, Extras, Python-Bindings oder OpenCL.
Die Bullet-Dateien bleiben unverändert und behalten ihre ursprüngliche Lizenz;
kein Wechsel auf die Engine-Lizenz. Der SDK-Installer liefert auch die
Original-Lizenz und Autorenliste des tatsächlich verwendeten Checkouts.
Die erlaubten alternativen Lizenzen werden für GImpact (zlib) und ODE (BSD)
gewählt. Weitere sichtbare Hinweise der eingebundenen Module:

- [Original-Dateihinweise](licenses/Bullet-source-notices.txt), darunter MIT/QR-SVD
- [Discregrid MIT](licenses/Bullet-Discregrid-MIT.txt), [Quelle](https://github.com/InteractiveComputerGraphics/Discregrid/blob/ddf20dc0480874bf02e0bdc6ded76c1f101b17fb/LICENSE)
- [libccd BSD](licenses/Bullet-libccd-BSD.txt), [Quelle](https://github.com/danfis/libccd/blob/7931e764a19ef6b21b443376c699bbc9c6d4fba8/BSD-LICENSE)
- [Open Dynamics Engine BSD](licenses/Bullet-ODE-BSD.txt), [Quelle](https://github.com/odedevs/ode/blob/dfb68c622743be9029adb0b82ef8e595785854b3/LICENSE-BSD)

Ein vollständiger GitHub-Fork muss auch alle abweichenden Lizenztexte in
Extras und Beispielen unverändert bewahren; diese werden von der Engine
nicht gebaut oder in das SDK übernommen. Bei einer anderen Revision müssen
die Lizenzhinweise erneut geprüft werden.

## Basis-Mensch (MakeHuman-Daten)

`assets/human/base_human.glb` ist aus Daten von [MakeHuman](https://github.com/makehumancommunity/makehuman) erzeugt,
Revision `a8bc2d54ff0ac92e78ff71431b1023eda42bf482`, Lizenz CC0-1.0
([Text](licenses/MakeHuman-assets-CC0.txt), geprüft am 02.01.2027 an `LICENSE.md`, Abschnitt C, und an den Dateiköpfen).
Verwendet: Basis-Mesh, Körper- und Mimik-Targets, Skelett, Gewichte, Augenmodell `low-poly` und Textur `brown_eye.png`.
Kein Programmcode von MakeHuman (AGPL) wurde übernommen; das Umrechnen macht das eigene Skript `tools/human_base/bake.py`.
CC0 verzichtet nicht auf Marken- und Patentrechte (Abschnitt 4a des Lizenztextes). Kleidung und Haare aus dem
Community-Archiv haben eigene Lizenzen und sind nicht enthalten.

## Geodaten

`geo_import` lädt Daten zur Laufzeit; das Projekt muss sie bei Veröffentlichung nennen:

- Kartendaten © OpenStreetMap contributors, [ODbL](https://www.openstreetmap.org/copyright) (Overpass API)
- Höhendaten: Terrain Tiles (AWS Open Data, Mapzen/Tilezen), [Attribution](https://github.com/tilezen/joerd/blob/master/docs/attribution.md)

`examples/geo_demo/assets/geo/` ist ein kleiner Ausschnitt der Plauen-Beispieldaten aus FuhGlGraphics und
unterliegt denselben Angaben.

## miniaudio

Quelle: [mackron/miniaudio](https://github.com/mackron/miniaudio), vendored
als Single-Header unter `third_party/miniaudio/miniaudio.h` (siehe
`third_party/miniaudio/README.md` zum Nachladen). Lizenz: Public Domain /
MIT-0, siehe `third_party/miniaudio/LICENSE.miniaudio.txt`. miniaudio wird
hinter `fuhgame::audio::Device` als konkretes Ausgabe-Backend verwendet
(ADR 005); ohne Header fällt die Engine auf `NullDevice` und ihren eigenen
WAV/PCM-Dekoder zurück.

## stb_vorbis

Quelle: [nothings/stb](https://github.com/nothings/stb), vendored als
Single-Header unter `third_party/stb/stb_vorbis.c` (siehe
`third_party/stb/README.md` zum Nachladen). Lizenz: Public Domain / MIT,
siehe `third_party/stb/LICENSE.stb_vorbis.txt`. stb_vorbis dekodiert OGG
Vorbis ohne externe Abhängigkeiten (AUD-2); ohne Header ist nur WAV
verfügbar.

Diese Angaben beziehen sich auf die standardmäßig gepinnten Quellen. Bei eigenen Checkouts sind die dort enthaltenen Lizenztexte maßgeblich.
