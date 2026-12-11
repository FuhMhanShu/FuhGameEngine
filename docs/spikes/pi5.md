# Pi-5-Hardwareprüfung (PI-1, ergänzend)

Der Pi 5 ist ein eigener ARM64-Prüfstand. Er ersetzt weder die ausstehende
[Pi-4-Hardwareprüfung](pi4.md) noch die Leistungsabnahme für Tier L.

## Erster Lauf: 10. Dezember 2026

| Merkmal | Ergebnis |
| --- | --- |
| Hardware | Raspberry Pi 5 Model B Rev 1.0 |
| Architektur | aarch64 |
| C++-Compiler | GNU 12.2.0 |
| FuhGlGraphics | `71a8d1ab74674a517ed52d729b1c3dd19f5de713` |
| FuhGLCore | `2dea2539a518769685e093e6f28e35844b8e7ff4` |
| Konfiguration | Release, EGL, zwei parallele Build-Jobs |
| Kompilierung | erfolgreich |
| Unit-Tests | 7.289.662 Prüfungen, ein Fehler, 306,19 s |
| Weltgenerator-Benchmark | nicht ausgeführt |
| Hardware-Rendering | nicht ausgeführt |

Der einzige Fehler betraf einen MCP-Asset-Import-Test: Eine inhaltsveränderte
Datei behielt ihre Größe; bei einer Änderung innerhalb desselben Zeitstempel-Takts
kann die Größen-/Zeitstempel-Prüfung der Asset-Datenbank die Änderung nicht
erkennen. Das ist die plausible Ursache des fehlgeschlagenen Tests.
Der korrigierte Test erzeugt unterschiedliche Änderungszeitstempel entsprechend
`test_asset_database.cpp`, ohne den Import-Algorithmus oder seine
Performance-Charakteristik zu ändern. Die Korrektur und der neue V3D-Test
liegen in [FuhGlGraphics PR #147](https://github.com/FuhMhanShu/FuhGlGraphics/pull/147).
Der lokale vollständige Unit-Testlauf mit der Korrektur war erfolgreich.

RAM, OS-/Kernel-Version und Mesa-Version sind aus diesem Lauf nicht belegt.

Quelle: [FuhGlGraphics Hardware-CI, erster Lauf](https://github.com/FuhMhanShu/FuhGlGraphics/actions/runs/48473695694).

## Erfolgreicher Wiederholungslauf: 10. Dezember 2026

| Merkmal | Ergebnis |
| --- | --- |
| FuhGlGraphics | `1dbb79596c4810925df214c2fbaff048cad6584e` |
| FuhGLCore | `2dea2539a518769685e093e6f28e35844b8e7ff4` |
| Release-Build und Unit-Tests | erfolgreich, 304,62 s Testlauf |
| Weltgenerator, Seed 42, drei Läufe | 1.091,0 ms Median (CI-Grenze 15.000 ms) |
| Welt-Hash | `0cdbce1e12218a45`, identisch zur CI-Referenz |
| Backend | EGL surfaceless, ohne Displayserver |
| OpenGL | 3.1 Core Profile (3.3 nicht verfügbar) |
| GLSL | 1.40 |
| GPU | Broadcom V3D 7.1.7.0 (kein Software-Renderer) |
| Mesa | 24.2.8-1~bpo12+rpt5 |
| RGBA8-Dreieck | 64 × 64 Pixel, erfolgreicher GPU-Readback |

### Weltgenerierung nach Stufe

| Stufe | Median |
| --- | ---: |
| Terrain | 48,1 ms |
| Hydrologie | 8,2 ms |
| Klima | 13,4 ms |
| Siedlungen | 452,6 ms |
| Vegetation | 511,4 ms |
| Leben | 57,3 ms |
| Gesamt (Median der Gesamtläufe) | 1.091,0 ms |

Die Geräteabfrage meldet Float-Renderziele, Instancing, Sampler-Objekte sowie
S3TC-, ETC2- und ASTC-Texturkompression. Die maximale 2D-Texturgröße beträgt
4.096 × 4.096 Pixel, maximal vier MSAA-Samples und acht Farbanhänge.
Diese Angaben sind gemeldete Fähigkeiten, keine Einzel-Funktionstests; insbesondere
RGBA16F, Timer und vollständiger Szenenrenderer sind noch nicht praktisch geprüft.

Quelle: [FuhGlGraphics Hardware-CI, erfolgreicher Lauf](https://github.com/FuhMhanShu/FuhGlGraphics/actions/runs/48479959729).

### Bedeutung für die Engine

- Die CPU-Bibliothek und ein minimaler Desktop-GL-Renderpfad funktionieren auf dem Pi 5.
- Der aktuell installierte Treiber benötigt einen GL-3.1-/GLSL-1.40-kompatiblen Pfad.
  Ein erfolgreicher RGBA8-Readback weist noch nicht die Kompatibilität der vollständigen
  Engine-Demo oder des DeferredRenderers nach.
- Die Pi-4-Messung, die vollständigen Renderprüfungen und die Abnahme von Tier L bleiben offen.
  Eine endgültige plattformübergreifende Entscheidung E-11 wird damit nicht vorweggenommen.

## Engine-Weltdemo auf der echten GPU: 10. Dezember 2026

| Merkmal | Ergebnis |
| --- | --- |
| FuhGlGraphics | `1487859b8b91b91fa04458761f3c9246fb343e73` |
| FuhGLCore | `2dea2539a518769685e093e6f28e35844b8e7ff4` |
| FuhGameEngine (gepinnte Demo) | `73d965b88ef5b9921a1818dfcbfbba4d914b07de` |
| FuhGlGraphics Unit-Tests | 100 %, 302,01 s |
| Weltgenerator, Seed 42, drei Läufe | 1.081,4 ms Median; Hash `0cdbce1e12218a45` |
| GPU-Sonde | Broadcom V3D 7.1.7.0, OpenGL 3.1, GLSL 1.40, RGBA8-Readback erfolgreich |
| Downstream-SDK | FuhGlGraphics und FuhGLCore installiert; Engine dagegen gebaut |
| Engine-Smoke | `fuhgame_hello_world --seed 42 --once`, EGL surfaceless, 960 × 540 |
| Terrain-Tiefenpuffer | erfolgreich, GL 3.3 nicht verfügbar, Rückfall auf GL 3.1 |

Der Workflow prüft zuerst mit `--require-v3d` die echte GPU, installiert danach
das getestete SDK und baut die unveränderlich gepinnte GameEngine-Revision.
Die Engine erzeugt die Welt und verwendet ihren regulären ForwardRenderer;
der Test verifiziert, dass Terrain tatsächlich Tiefenwerte schreibt. Dies
bestätigt den Forward-Renderpfad auf dem Pi 5, ist jedoch kein FPS-Benchmark
und keine Prüfung des vollständigen DeferredRenderers.

Die neue M2-Demo `fuhgame_walk_world` ist separat in der gehosteten Ubuntu-CI
mit erzwungenem GL 3.1/GLSL 1.40 und mit Spieler-Depth-Readback geprüft.
Der echte Pi-Lauf des Character Controllers wurde später nachgewiesen (siehe unten).

Quelle: [FuhGlGraphics Hardware-CI mit Engine-Demo](https://github.com/FuhMhanShu/FuhGlGraphics/actions/runs/48589689348).

## Gestreamte Welt und prozeduraler Avatar: 11. Dezember 2026

| Merkmal | Ergebnis |
| --- | --- |
| FuhGlGraphics | `ae23ce287847e884f30283780e2218f7207178e0` |
| FuhGameEngine | `774028c323ab2765f4955c88a63b89f3a7160d88` |
| Hardware | Raspberry Pi 5 Model B Rev 1.0, ARM64 |
| GPU | Broadcom V3D 7.1.7.0, OpenGL 3.1 Core, Mesa 24.2.8-1~bpo12+rpt5 |
| Grafik-Unit-Tests | 2/2 CTest-Tests, 312,66 s |
| Engine-Unit-Tests | 10/10 einschließlich `gameplay_procedural_avatar` |
| Weltgenerator, Seed 42 | Median 1.086,5 ms, Hash `0cdbce1e12218a45` |
| Terrain- und Character-Readback | bestanden |
| `--streamed --once` und `--streamed --human --once` | bestanden |

Der gepinnte Engine-Merge-Commit wurde gegen das auf dem Gerät gebaute Grafik-SDK
geprüft. V3D-Probe und RGBA8-Readback bestätigen echte Hardware. Beide neuen
Walk-World-Smokes prüften den Spieler-Tiefenpuffer. Die funktionale M2-Prüfung
auf Pi 5 ist damit belegt; nachhaltige FPS-, Speicher- und Auslastungsmessungen
sowie Tier L/Pi 4 bleiben offen.

Quellen: [Hardware-CI](https://github.com/FuhMhanShu/FuhGlGraphics/actions/runs/48716113263),
[Main-CI (sechs Jobs)](https://github.com/FuhMhanShu/FuhGlGraphics/actions/runs/48716113249).
