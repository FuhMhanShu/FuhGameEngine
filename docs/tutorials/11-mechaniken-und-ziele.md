# Tutorial 11: Bewegliche Mechaniken und automatische Ziele

Du kannst dein Level frei bauen. Die folgenden Bausteine sind Beispiele,
keine vorgeschriebene Reihenfolge für deine Spielwelt. Ein und dieselbe
Verbindung funktioniert als Tor, Falle, Drehteller, Schiebetür oder Aufzug.

## Einfach anfangen

1. Stelle eine **feste Halterung** und eine bewegliche **Kiste** auf.
2. Unter **Spiel → Verbindungen** wählst du beide. Wähle **Schieber** und
   Y für hoch/runter oder X/Z für eine seitliche Bewegung. Ein Scharnier
   erlaubt stattdessen eine Drehbewegung. Wähle den Weg und drücke **Verbinden**.
3. Gehe zurück zu **Spiel → Ziele**. Wähle die Verbindung. Drücke **Start (0)**
   oder **Ende (+)**, stelle Tempo und Kraft ein und klicke **Ziel setzen**.
   Du kannst auch eine beliebige Zahl innerhalb der Gelenkgrenzen eingeben.
4. Spiele: Die Verbindung fährt zum Ziel und versucht dort zu bleiben.
   Sie kann dabei mit anderen Körpern kollidieren oder bei zu wenig Kraft
   stehenbleiben. Sie wird nie teleportiert.

![Ziel-Inspector mit zwei frei konfigurierbaren Auslöser-Regeln](../images/editor-servo-edit.png)

## Automatisch öffnen und schließen

Platziere eine Auslöser-Zone, z. B. vor einer Tür. Wähle bei der Zone **Nur einmal**
aus und **nur Spieler** als Auslöser, damit Betreten und Verlassen wiederholt
gemeldet werden.

- Unter **Ziele** wählst du das Gelenk und die Zone.
- **Beim Betreten**: neues Ziel z. B. 2 m (Schieber) bzw. 90 Grad (Scharnier).
  Drücke **Regel hinzufügen**.
- **Beim Verlassen**: neues Ziel 0, wieder **Regel hinzufügen**.
- Teste die Regeln mit **Spielen**. Eine andere Zone am anderen Ende des Levels
  darf dasselbe Gelenk steuern, und eine Zone darf mehrere Gelenke auslösen.

![Automatische Plattform im laufenden Spiel](../images/editor-servo-play.png)

## Profi-Modus

Vorgaben sind nur Abkürzungen. Weggrenzen dürfen asymmetrisch sein, Zielwerte
beliebig innerhalb der Grenzen; Tempo und Kraft sind numerische Werte.
Die Felder verwenden m, m/s und N für Schieber oder Grad, Grad/s und Nm für
Scharniere. Wähle selbst, wer Zonen auslöst (Spieler, Dinge, alle) und ob
sie einmalig reagieren. Ein Ziel kann auch ohne Zone gesetzt werden.
Mehrere Regeln sind unabhängig; bei gleichzeitigen Ereignissen gewinnt
das zuletzt ausgewertete Ereignis in stabiler Zonenreihenfolge.

Beispiel für einen frei platzierten Schieber `lift` und einen vorhandenen
Auslöser `switch-1` (IDs stehen im Inspector und in `joint_list`):

```text
joint_set_servo {"id":"lift","servo":{"target":0,"maxSpeed":1.5,"maxEffort":100,"actions":[{"trigger":"switch-1","phase":"enter","target":2},{"trigger":"switch-1","phase":"exit","target":0}]}}
game_play
game_joint_servo {"id":"lift","servo":{"target":1,"maxSpeed":1,"maxEffort":100}}
game_step {"ticks":150}
game_stop
```

Der erste Command ändert das Dokument und lässt sich rückgängig machen.
Der zweite Servo-Command ändert nur den laufenden Spielzustand und ersetzt
dort auch die Regeln; nach Stopp gilt wieder das Dokument. Du kannst dieselbe
Schnittstelle per MCP nutzen. **Automatik aus** schaltet die Zielsteuerung aus.
Eine manuelle Geschwindigkeitssteuerung ersetzt die Automatik ebenfalls.

Die Plattform bewegt sich physikalisch, und die Figur kann auf einer
begehbaren dynamischen Auflage mitfahren (P3.7). In
[Tutorial 12](12-bewegliche-plattformen.md) testest du Zu- und Abgänge,
Kopffreiheit und Sensoren. Für komplexe Spielregeln sind später zusätzliche
Ereignis-/Scripting-Systeme vorgesehen.

[Technik und weitere Beispiele](../concepts/physics-engine.md#p36--positionsziele-und-auslöser) ·
[Zurück zur Tutorial-Übersicht](../README.md)
