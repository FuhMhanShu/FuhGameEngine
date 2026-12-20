# 23 – Zwei weitere Physik-Beispiele: Scharniere und Dominos

Nach dem [Physik-Parcours](22-physik-parcours.md) gibt es zwei kleine Welten,
die jeweils nur eine Sache zeigen. Beide passen zu jedem Genre.

```bash
./build/fuhgame_editor examples/physics_hinges
./build/fuhgame_editor examples/physics_domino
```

## 1. Scharniere (`physics_hinges`)

| Station | Was passiert? | Womit gebaut? |
| --- | --- | --- |
| **Pendel** | Der Ball von der Rampe stößt das Pendel an. Es schwingt hin und her. | Feste Säule, schwerer Arm, Verbindung **Scharnier** um Z mit Grenze 80° |
| **Wippe** | Ein fallender Ball kippt die Wippe bis zur Grenze (20°). Danach rollt er weg. | Feste Säule, Brett, Verbindung **Scharnier** um Z mit Grenze 20° |

Das Pendel summt leise. Der Ton kommt von der Komponente `audio.source` am
Pendel und folgt ihm. Geh hinter die Säule oder eine Wand: dann klingt er
gedämpft ([Physik-Konzept](../concepts/physics-engine.md#klang-aus-der-welt-audiosource)).

Das Scharnier sitzt jeweils oben an der Säule (Pivot-Versatz). So hängt das
Pendel nach unten und die Wippe liegt oben auf.

## 2. Dominos (`physics_domino`)

Ein Ball rollt die Rampe hinunter und stößt den ersten Stein an. Alle
14 Steine fallen nacheinander um. Der letzte fällt in die Zielzone und zeigt
„Alle Dominosteine sind gefallen!“.

## 3. Selbst verändern

- **Pendel schwerer:** `pendulum-1` wählen, im Reiter **Physik** die Masse
  erhöhen. Es schwingt dann weniger weit.
- **Wippe weiter kippen:** Reiter **Spiel → Verbindungen**, `seesaw-hinge`,
  Grenze auf 35° stellen.
- **Dominos weiter auseinander:** Steine mit **Verschieben** auseinanderziehen
  (deutlich weiter als 0,5 m). Irgendwann bricht die Kette ab.
- Danach **Physik prüfen** klicken ([Tutorial 21](21-physik-pruefen.md)).

## Für Profis und KI

```text
body_create {"id":"pendulum","shape":"box","size":[0.25,1.6,0.6],"mass":2,"translation":[4.2,0.4,-6]}
joint_create {"id":"pendulum-hinge","a":"pendulum-post","b":"pendulum-1","kind":"hinge","axis":"z","limitDegrees":80,"pivotOffset":[0,1.8,0]}
joint_create {"id":"seesaw-hinge","a":"seesaw-post","b":"seesaw-1","kind":"hinge","axis":"z","limitDegrees":20,"pivotOffset":[0,1.1,0]}
```

Der Test `editor_session` spielt beide Welten ohne Fenster: Pendel- und
Wippenwinkel, 14 gefallene Steine und genau eine Ziel-Meldung.

[Physik-Konzept](../concepts/physics-engine.md#p47--integrationstests-und-beispielwelt-erste-lieferung) ·
[Befehlsreferenz](10-befehle.md)
