# Tutorial 41 – Funken langsam ansteigen lassen

**Ziel:** Die Funken eines Lagerfeuers beginnen erst nach einer kurzen Pause,
nehmen dann zu und bleiben schließlich auf ihrer normalen Stärke.

## 1. Rezept öffnen

Nutze das vorhandene Beispiel `examples/vfx_demo` in einer Projektkopie.
Öffne im Effekte-Reiter das Rezept **Glut und Funken** (ID `embers`).
Die Partikelschicht heißt `sparks` und dauert im Beispiel acht Sekunden.
Du kannst genauso eine beliebige eigene Partikelschicht bearbeiten.

## 2. Die Geburtenrate ändern

Über die Editor-Konsole oder denselben MCP-Befehl:

```text
effect_open {"asset":"embers"}
effect_patch_layer {"layer":"sparks","changes":{"emissionCurve":[[0,0],[0.25,0],[0.5,1],[1,1]]}}
```

Der erste Wert jedes Punkts bedeutet die Position innerhalb des Schichtfensters
(0 = Anfang, 1 = Ende), der zweite den Anteil der normalen Geburtenrate.
Hier entstehen die ersten zwei Sekunden keine neuen Funken. Zwischen zwei
und vier Sekunden steigt die Rate linear auf 100 Prozent. Danach bleibt sie
bis zum Schichtende konstant. Bereits lebende Partikel werden bei sinkender
Rate nicht entfernt. Die Rate kann das bestehende Partikelbudget nicht erhöhen.

## 3. Abspielen, prüfen und speichern

Starte die Vorschau, pausiere und springe bei Bedarf zu 1 s und 4 s
([Tutorial 39](39-effekt-scrubbing.md)). Für eine isolierte Sicht auf die
Partikel kannst du testweise die Lichtschicht im Entwurf entfernen und dies
anschließend rückgängig machen. **Effekt zurück** und **Effekt wiederholen**
arbeiten mit derselben Rezept-Historie wie die Regler. Erst **Effekt speichern**
schreibt das Rezept; ein neu gestarteter Player liest die gespeicherte Fassung.

Für eine konstante Geburtenrate setze im Patch `"emissionCurve":[]`.
Die Kurve ist in diesem Inkrement über die gemeinsamen Expertenbefehle
bearbeitbar; die grafische Partikelkurvenseite folgt separat. Die bestehende
Lichtkurvenseite bleibt unverändert ([Tutorial 40](40-lichtkurven.md)).
2 bis 16 Punkte mit Zahlen in 0..1 sind erlaubt; die Zeitwerte müssen streng
steigen und bei 0 bzw. 1 beginnen bzw. enden.

## Bildnachweis

Die Originalaufnahmen werden nach dem ersten erfolgreichen CI-Lauf ergänzt.
Der Smoke-Test prüft die isolierten Partikelphasen, Undo/Redo, unveränderte
Dateien vor Save und die gespeicherte Kurve im Player.

**Zurück:** [Alle Tutorials](../README.md)
