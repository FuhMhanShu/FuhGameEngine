# 15 – Brechbare Verbindungen einsetzen

Mit Bruchgrenzen kannst du zerstörbare Brücken, Lastaufhängungen,
Physikrätsel, Sollbruchstellen und andere Mechaniken bauen. Jede
Verbindung entscheidet unabhängig anhand ihrer tatsächlichen
Solver-Reaktionslast, nicht anhand eines bestimmten Levelpfads.

## Zwei unterschiedlich belastbare Verbindungen

1. Stelle eine feste Halterung und zwei dynamische Kisten in einiger Höhe
   auf. Erzeuge zwei feste Verbindungen, je eine zu der Halterung.
2. Unter **Spiel → Verbindungen → Bruchgrenzen** wähle die erste
   Verbindung. Gib bei **Kraft (N)** beispielsweise 5 und
   **Moment (Nm)** 0 ein. Drücke **Grenzen setzen**.
3. Wähle die andere Verbindung und setze für sie eine deutlich
   höhere Kraftgrenze, etwa 1000 N. Speichere das Level.
4. Spiele das Level. Ein frei hängender 1-kg-Körper braucht etwa
   9,81 N Haltekraft und bricht die schwache Verbindung.
   Die stärkere hält. Der Inspector zeigt die Bruchlast, eine
   Meldung erscheint. Die gelöste Kiste kann fallen und kollidieren.
5. Drücke Stopp und spiele erneut: beide Verbindungen starten wieder
   intakt. Das Spielen schreibt keine Änderungen ins Level.

![Eingegebene Bruchgrenze der schwachen Verbindung](../images/editor-break-edit.png)

![Die schwache Verbindung ist gebrochen, die starke hält](../images/editor-break-play.png)

Die Bilder stammen aus dem echten Editor-EGL-Framebuffer. Die
Verbindung wird durch den nativen Physik-Solver gelöst.

## Grenzwerte sinnvoll wählen

- Die Kraftgrenze misst die resultierende Reaktionskraft der
  Verbindung in N, nicht einfach die auf den Körper wirkende
  Eingabekraft. Neben Schwerkraft können Stöße und Antriebe eine
  Reaktion erzeugen.
- Die Momentgrenze misst das größere Reaktionsmoment um einen
  der zwei Körpermassenschwerpunkte in N·m. Auch ein Krafthebel
  durch einen versetzten Verbindungspunkt kann dazu beitragen.
- Setze eine oder beide Grenzen zwischen 0,01 und 100.000.000.
  Null im GUI bedeutet für das jeweilige Feld aus. Bei beiden
  aus bleibt die Verbindung unzerbrechlich. Bei zwei Grenzen
  genügt das Erreichen einer Grenze.
- Der Bruch erfolgt **nach** dem gelösten Physiktick. Es gibt
  keine Materialermüdung, kein Kraftlimit für den Bruchtick und
  keine Subtick-Bruchzeit. Bei Stößen hängt die gemessene
  durchschnittliche Last vom festen Zeitschritt ab.
- Die Einstellungen sind unabhängig von der Gelenkart (auch
  Scharniere, Schieber, Kugelgelenke, Federn und deren unterstützte
  Antriebe können brechen). Die anderen Verbindungen bleiben aktiv,
  solange ihre eigenen Grenzen nicht erreicht werden.

## Reproduzierbares Beispiel per Konsole/MCP

In einer Kopie von `examples/editor_demo` mit freien IDs:

```text
body_create {"id":"holder","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-1.5,3.2,1]}
body_create {"id":"weakbox","shape":"box","mass":1,"size":[0.7,0.7,0.7],"bounce":0,"translation":[0.2,3.2,1]}
body_create {"id":"strongbox","shape":"box","mass":2,"size":[0.7,0.7,0.7],"bounce":0,"translation":[-3,3.2,1]}
joint_create {"id":"weak","a":"holder-1","b":"weakbox-1","kind":"fixed"}
joint_create {"id":"strong","a":"holder-1","b":"strongbox-1","kind":"fixed","breakLimits":{"forceNewtons":1000}}
joint_set_break {"id":"weak","breakLimits":{"forceNewtons":5}}
project_save
game_play
game_step {"ticks":45}
game_state
game_stop
```

Der Spielzustand zeigt bei `weak` `active:false`, `broken:true`
und seine tatsächliche Bruchlast. `strong` bleibt aktiv.
`jointBreakEvents` enthält genau ein Ereignis mit ID, Endpunkten,
Tick, Kraft, Moment und Grenzflags; die Liste bleibt bis zum
Spielstopp verfügbar. Ein weiterer `game_step` erzeugt nicht
erneut dasselbe Bruchereignis.

`joint_set_break {"id":"weak","breakLimits":null}` deaktiviert
die authored Grenzen, Undo/Redo funktioniert. Die laufende
Simulation bleibt davon getrennt. Es wird nur ausdrücklich
gespeichert. Native Simulation benötigt Bullet.

[Technische Beschreibung](../concepts/physics-engine.md#p310--brechbare-verbindungen) ·
[Zur Tutorial-Übersicht](../README.md)
