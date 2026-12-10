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
