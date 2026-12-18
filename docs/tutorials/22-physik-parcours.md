# 22 – Der Physik-Parcours zum Ausprobieren

Im Beispiel **Physik-Parcours** arbeiten mehrere Physikbausteine zusammen:
eine schräge Rampe, ein Auslöser, eine Tür mit Motor und eine Gummimatte.
Es passt zu jedem Spielgenre und eignet sich zum Abschauen und Verändern.

```bash
./build/fuhgame_editor examples/physics_demo
```

![Der Parcours im Player: Rampe mit Ball, links die Tür](../images/physics-demo-player.png)

## 1. Die drei Stationen

| Station | Was passiert? | Womit gebaut? |
| --- | --- | --- |
| **Rampe** | Der Ball rollt die schräge Planke hinunter. Im Ziel erscheint „Ball im Ziel!“. | Feste Halterung, im Reiter **Objekt** um 15° gedreht; Ball; Auslöser für „Dinge“ |
| **Motortür** | Die Tür dreht sich von selbst auf, bis sie 90° offen ist. | Feste Säule, beweglicher Türflügel, Verbindung **Scharnier** mit Grenze und Motor |
| **Gummimatte** | Der Ball springt immer wieder hoch. | Feste Matte mit dem Material **gummi**, Ball mit viel Abprallen |

Drück **Spielen** und schau zu. Mit **Physik → Physik-Debug** siehst du die
Kollisionsformen; die gedrehte Rampe ist auch als Kollisionsform gedreht.

![Parcours im Editor mit Kollisionsformen](../images/physics-demo-editor.png)

## 2. Selbst verändern

- **Rampe steiler:** Wähle `ramp-1` und ändere im Reiter **Objekt** die
  Drehung Z, z. B. auf −25. Der Ball wird schneller.
- **Tür langsamer:** Reiter **Spiel → Verbindungen**, `door-hinge`
  auswählen und den Motor ändern.
- **Weniger Sprung:** Wähle `bouncer-1`, im Reiter **Physik** Abprallen
  auf 0,3 stellen.
- Danach **Physik prüfen** klicken. Wenn etwas ineinander steckt, siehst du
  einen Hinweis ([Tutorial 21](21-physik-pruefen.md)).

Das Level ändert sich beim Spielen nicht; erst **Speichern** schreibt deine
Änderungen.

## Für Profis und KI

So wurde der Parcours gebaut (Auszug):

```text
body_create {"id":"ramp","shape":"box","stationary":true,"size":[4,0.3,1.5],"translation":[0,1,-6]}
level_set_transform {"id":"ramp-1","translation":[0,1,-6],"rotation-degrees":[0,0,-15],"scale":[1,1,1]}
body_create {"id":"rollball","shape":"ball","size":[0.5,0.5,0.5],"translation":[-1.5,2.2,-6]}
trigger_create {"id":"goal","size":[2,2,2.5],"once":true,"who":"things","message":"Ball im Ziel!","translation":[4,0,-6]}
joint_create {"id":"door-hinge","a":"post-1","b":"door-1","kind":"hinge","axis":"y","limitDegrees":90,"pivotOffset":[-0.225,0,0],"motor":{"speedDegreesPerSecond":45,"maxTorque":200}}
material_set_preset {"id":"gummi","material":{"friction":0.9,"bounce":1}}
```

Der Test `editor_session` spielt den Parcours ohne Fenster und prüft genau
diese drei Stationen.

[Physik-Konzept](../concepts/physics-engine.md#p47--integrationstests-und-beispielwelt-erste-lieferung) ·
[Befehlsreferenz](10-befehle.md)
