# Vorbereitete Gangübergänge für Figuren

Ab `FUHGAME_HERO_LOCOMOTION` kann ein Modul `Hero::locomotion` setzen.
Der Standard ist leer und verhält sich genau wie zuvor. Player und Editor
verwenden gemeinsam `advanceHeroLocomotion` (fester Spieltick) und `heroVisual`.

## Modellvertrag

- `bridges`: Namen normaler, bereits geladener Modelle. Jedes startet in
  der ersten Ruhepose und endet an einer festen, gleichmäßig verteilten Phase
  des Gangclips (0, 1/N, 2/N, …). Die beiden Endbilder müssen vorhanden sein.
- `stride`: Ganglänge in Metern; identisch mit der des Gangmodells.
- `seconds`: Dauer der vollständigen Brücke. Sie muss positiv und endlich sein.
- Alle Modelle und ihre Haltepunkte müssen zusammengehören. Ersetzt ein Modul
  einen Gang oder eine Ruhepose, muss es auch passende Brücken bereitstellen.

Beim Anlaufen spielt der Host die erste Brücke vorwärts; beim Anhalten die
Brücke zur nächstgelegenen festen Gangphase rückwärts. Bei umgekehrtem Befehl
innerhalb der Brücke wechselt nur die Abspielrichtung. Gang- und Ruhephase
beginnen nach Abschluss am jeweiligen Endbild. Der Wechsel vom laufenden Clip
zum nächsten festen Ganganker kann einen kleinen Posesprung enthalten.
Bei fehlenden oder ungültigen Einstellungen bleibt die alte Clipwahl aktiv.
Angriff und Tod haben Vorrang; Schaden, Wegsuche, Geschwindigkeit, Position
und Trefferzeitpunkte hängen nicht vom Darstellungszustand ab.

Dies ist eine Zustandsauswahl bereits vorhandener Einzelbilder, keine
Laufzeit-Meshinterpolation, kein Blend-Tree und kein IK. Pro Figur bleibt
derselbe Renderpfad mit denselben Zeichenaufrufen bestehen. Die zusätzlichen
Clips benötigen Speicher und einmalige Modellaufbereitung. Der Horde werden
keine neuen Daten und keine zusätzlichen Darstellungszustände zugewiesen.

## Tests und Herkunft

`tests/hero_test.cpp` prüft Anlauf, Stopp, Richtungsumkehr innerhalb der Brücke,
exakte Zielphase, Angriff/Tod, Reset und Legacy-Fallback. Der Test läuft ohne GL.
Routineerweiterung der bestehenden Clipwahl mit festen, vom Modul gelieferten
Modell-IDs; kein neues Animations-/Renderingverfahren, keine neue Abhängigkeit.
Keine kommerzielle Freigabe.
