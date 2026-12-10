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
