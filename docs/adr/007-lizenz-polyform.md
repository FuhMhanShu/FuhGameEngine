# 007 – Lizenz: PolyForm Noncommercial 1.0.0

**Status und Datum:** Angenommen, 23. Dezember 2026.
**Bezug:** LIC-1, ersetzt [ADR 0001](0001-lizenz.md).

## Ausgangslage

Privatleute und Bildungseinrichtungen sollen die Projekte kostenlos nutzen, kommerzielle Nutzer sollen zahlen. Bisher war
FuhGLCore unter MIT frei verkäuflich, Engine und FuhGlGraphics hatten eine selbst geschriebene Lizenz.

## Entscheidung

FuhGLCore, FuhGlGraphics, FuhGameEngine und FuhTowerDefense verwenden einheitlich den unveränderten Text der
[PolyForm Noncommercial License 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0). Sie ist ein fertiger
Standardtext für Software und nennt private Nutzung und Bildungseinrichtungen ausdrücklich.

Geprüfte Alternativen: Creative Commons BY-NC (für Software nicht empfohlen), PolyForm Small Business (kleine Firmen
wären kostenlos), GPL/AGPL (erlauben kommerzielle Nutzung ohne Bezahlung).

## Folgen und Prüfung

- Auch gemeinnützige Organisationen, öffentliche Forschung und Behörden nutzen kostenlos.
- Kommerzielle Nutzung braucht eine schriftliche Vereinbarung ([LICENSING](../../LICENSING.md)).
- Frühere Stände behalten ihre damalige Lizenz.
- Die Pins von FuhGlGraphics und FuhGLCore zeigen auf die ersten Commits mit der neuen Lizenz; `licenses/` enthält deren Text.
- Exportierte Spiele nennen die Lizenz in `LIESMICH.txt` (Test `project_export`).
