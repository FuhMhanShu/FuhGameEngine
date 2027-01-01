# Effekt-Budget: wie viel Effekt ein Rechner zeigt

Ein schneller Rechner zeigt alles, ein Raspberry Pi weniger, und wer Blitze nicht verträgt, sieht ruhiges Licht.
Zum Mitmachen: [Tutorial 53](../tutorials/53-effekt-budget.md).

Das Budget ändert **nur das Bild**. Wie viele Effekte laufen, wann sie enden, welche Klänge sie spielen und wer getroffen wird, bleibt gleich.

![Oben alle Partikel, unten 30 Prozent](../images/effekt-budget.png)

## Was geregelt wird

| Was | Wie viel |
| --- | --- |
| Menge der Partikel | Einstellung 100, 60 oder 30 %. Das automatische Sparen nimmt je Stufe 20 % weg, ohne Compute-Shader bleibt die Hälfte |
| In der Ferne | volle Menge bis 30 m vor der Kamera, ab 90 m noch 35 % |
| Schichten gleichzeitig | „Hoch“ mit Compute-Shadern 64, sonst 32; ab Sparstufe 3 die Hälfte. Die nächsten zuerst |
| Lichter von Effekten | „Hoch“ 32, je Sparstufe halb so viele; „Einfach“ 8, ohne Compute-Shader 4. Die nächsten zuerst |
| Partikel aus | es wird auch nichts mehr gerechnet |

Ein Stoß verliert nie alle Funken, mindestens einer bleibt. Eine Schicht, die keinen Platz hatte, erscheint, sobald einer frei ist.

## Helle Blitze aus

Die Einstellung **Helle Blitze** ([Lesen und sehen](lesen-und-sehen.md)) gilt auch für Effekte:

- Licht, das kürzer als eine halbe Sekunde leuchtet, fällt weg.
- Längeres Licht leuchtet gleichmäßig mit dem Mittelwert seiner Kurve und kommt und geht sanft.

Die Partikel selbst bleiben. Das ist eine Hilfe, keine medizinische Prüfung auf Anfallssicherheit.

## Rückfälle

| Fehlt | Dann |
| --- | --- |
| Compute-Shader (Raspberry Pi, alte PCs, macOS) | der Prozessor bewegt die Partikel, kleineres Budget |
| Instanzen (sehr alte Treiber) | keine Partikel, das Spiel läuft weiter |
| Platz oder Speicher | die Schicht fehlt, der Effekt läuft in der Logik weiter |

Im Browser gibt es den Player noch nicht, dort ist nichts geprüft.

## Gemessen

`python3 tools/vfx_stress.py PLAYER` stellt 48 Effekte auf und misst jede Stufe. Hier auf zwei Prozessorkernen mit
**Software-OpenGL** (llvmpipe), 960 × 540, Bild „Einfach“, Median von 60 Bildern:

| Partikel | Vorher | Mit Budget |
| --- | --- | --- |
| aus | 110 ms | 32 ms |
| 100 % | 111 ms | 52 ms |
| 60 % | – | 51 ms |
| 30 % | – | 49 ms |

Teuer waren die vielen Lichter, nicht die Partikel. Bei „Hoch“ liegen alle Stufen zwischen 368 und 372 ms, ohne Partikel 331 ms: Dort
bestimmt in dieser Messung anderes die Zeit. **Eine echte Grafikkarte und der Raspberry Pi 5 sind noch nicht gemessen.**

## Für Programmierer

`runtime::effectBudget(EffectMachine, Kamera)` rechnet das Budget aus, `EffectParticleRenderer::setBudget` und
`appendEffectLights(pool, lights, budget)` halten es ein. Der Player macht das schon. Ohne `setBudget` gilt: alles zeigen.
Header: `fuhgame/runtime/effect_budget.hpp`.

## Herkunft und Schutzrechte

Eigene Umsetzung ohne fremden Code. Verfahren: Geburtenrate nach Abstand Kamera–Effekt, Auswahl ganzer Schichten und Lichter nach Abstand.
Vorprüfung am 01.01.2027 mit Websuche und Google Patents (Suchwörter „particle system level of detail emission rate distance“,
„reduce number of particles frame rate“): keine konkrete Kollision erkennbar. DPMAregister, Espacenet und der Rechtsstand je Land sind
**nicht** geprüft. Das ist vorläufig und keine rechtliche Freigabe; vor einem Verkauf gehört es zur gemeinsamen Prüfung.
Nicht verwendet: Blickverfolgung, Bildbereiche mit verschiedener Schärfe, Zusammenfassen von Partikeln.
