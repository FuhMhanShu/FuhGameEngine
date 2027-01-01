# Tutorial 53: Viele Effekte, trotzdem flüssig

Du stellst ein, wie viele Partikel ein Spiel zeigt, und misst den Unterschied. Programmieren musst du nicht.

## 1. Im Spiel umstellen

```sh
fuhgame_player examples/vfx_demo
```

**Esc → Einstellungen → Grafik → Menge der Partikel**: 100, 60 oder 30 %.
Unter **Lesen und sehen** schaltest du **Helle Blitze** aus, dann flackert auch das Licht der Effekte nicht mehr.

![Oben alle Partikel, unten 30 Prozent](../images/effekt-budget.png)

## 2. Nur für einen Start

```sh
fuhgame_player examples/vfx_demo --graphics effects=30 --comfort flashes=off
```

## 3. Messen

```sh
python3 tools/vfx_stress.py build/fuhgame_player
python3 tools/vfx_stress.py build/fuhgame_player mein_spiel --effects 64 --quality high
```

Das Werkzeug stellt die Effekte deines Projekts in Reihen auf und druckt eine Tabelle. Kleinere Zahlen sind besser; unter 16,7 ms läuft es mit 60 Bildern je Sekunde.

## 4. Sparsame Effekte bauen

| Tipp | Warum |
| --- | --- |
| Licht nur an wichtige Effekte | jedes Licht kostet an jedem Bildpunkt |
| wenige große statt vieler kleiner Partikel | gleicher Eindruck, weniger Arbeit |
| zwei Schichten statt fünf | jede Schicht braucht einen Platz |

Alles Weitere: [Effekt-Budget](../concepts/effekt-budget.md).
