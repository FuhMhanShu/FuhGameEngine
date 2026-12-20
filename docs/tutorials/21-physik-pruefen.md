# 21 – Physik prüfen, bevor du spielst

Manchmal springt beim Spielstart plötzlich eine Kiste weg oder ein kleiner
Stein fällt durch den Boden. Oft liegt das am Aufbau des Levels. Die Seite
**Physik prüfen** sucht solche Fehler, ohne dass du das Spiel startest, und
erklärt sie in einfachen Worten. Dein Level wird dabei nicht verändert.

## 1. Prüfen

1. Klicke im Reiter **Physik** auf **Physik prüfen**.
2. Oben steht, wie viele Hinweise gefunden wurden. Grün heißt: alles in
   Ordnung.
3. Klicke einen Hinweis in der Liste an. Darunter steht, was los ist und was
   du tun kannst.

![Zwei Hinweise: ein kleiner Körper ohne Schutz und zwei Körper, die ineinander stecken](../images/editor-physics-check.png)

## 2. Was die Hinweise bedeuten

| Hinweis | Bedeutung | Was du tun kannst |
| --- | --- | --- |
| **Ineinander** | Zwei Körper beginnen ineinander und springen beim Start auseinander. | Schiebe einen der beiden ein Stück weg. |
| **Ungleich schwer** | Zwei verbundene Körper unterscheiden sich um mehr als das 100-Fache an Masse. Das wackelt. | Gleiche die Massen an oder hänge den leichten Körper an eine Halterung. |
| **Rutscht durch** | Ein kleiner Körper (unter 20 cm) hat keinen Schutz vor Durchrutschen. Wenn er schnell ist, kann er durch dünne Wände fallen. | Klicke **Schutz einschalten**. |

Feste Halterungen dürfen sich gegenseitig berühren, und verbundene Körper
dürfen ineinander stecken; das wird nicht gemeldet. Gedrehte Körper werden
vorsichtig mit einer umschließenden Box geprüft; wenn sie sich nur
berühren, kann trotzdem ein Hinweis erscheinen.

## 3. Objekte zeigen und beheben

- **Zeigen: …** wählt das Objekt aus und dreht die 3D-Ansicht dorthin.
  Bei zwei Objekten gibt es zwei Knöpfe.
- **Schutz einschalten** gibt es beim Hinweis **Rutscht durch**. Es ist wie
  jede Änderung mit **Rückgängig** umkehrbar. Danach wird sofort neu geprüft.
- Nach eigenen Änderungen klickst du **Jetzt prüfen**.

![Nach „Schutz einschalten“ bleibt ein Hinweis; „Zeigen“ hat den Ball ausgewählt](../images/editor-physics-check-fixed.png)

Die Seite passt sich kleinen Fenstern an:

![Physik prüfen in einem kleinen Fenster (800 × 480)](../images/editor-physics-check-small.png)

## Für Profis und KI

Dieselbe Prüfung gibt es als Befehl `physics_check`. Mit `physics_fix` behebst du
einen Hinweis mit einem Befehl (`code` und `placement` aus dem Hinweis); das lässt
sich mit `command_undo` zurücknehmen. Mit `game_body_push`
kannst du im laufenden Spiel einen Körper anstoßen:

```text
physics_check
game_play
game_body_push {"placement":"ball-1","velocity":[6,0,0]}
game_step {"ticks":30}
game_stop
```

[Physik-Konzept](../concepts/physics-engine.md#p46--ki-steuerung-und-bedienung-erste-lieferung) ·
[Befehlsreferenz](10-befehle.md)
