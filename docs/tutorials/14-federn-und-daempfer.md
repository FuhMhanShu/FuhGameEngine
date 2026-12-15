# 14 – Federn und Dämpfer konfigurieren

Federn können eine elastische Aufhängung, eine Stoßdämpfermechanik,
bewegliche Rätsel, mechanische Fallen oder federnde Plattformen tragen.
Es gibt keine Pflichtstrecke oder feste Levelanordnung. Wähle die
Körper, die Richtung und die physikalischen Werte deiner Mechanik.

## Eine federnde Aufhängung bauen

1. Platziere eine feste Halterung und eine dynamische Kiste mit Platz
   zum Auslenken, beispielsweise nebeneinander in der Höhe.
2. Öffne **Spiel → Verbindungen**. Wähle beide Körper,
   **Feder / Dämpfer** und eine Achse, beispielsweise Y.
3. Wähle den Verbindungspunkt; er kann wie bei den anderen Gelenken frei
   versetzt werden. Stelle **k** (Federsteifigkeit in N/m), **c**
   (Dämpfung in N·s/m) und **Ruhe** (Ruhelage in m) ein.
   Probier für eine Kiste mit 1 kg k=30, c=8 und Ruhe=−0,5.
4. Drücke **Verbinden**. Du kannst die Werte der ausgewählten Feder
   mit **Feder ändern** anpassen. Speichere und starte das Spiel.
   Die Kiste sinkt physikalisch ab, schwingt und kommt zur Ruhe.
5. Drücke Stopp. Die authored Ausgangspose und Werte bleiben erhalten.

![Eingegebene SI-Federwerte im tatsächlichen Editor](../images/editor-spring-edit.png)

![Physikalisch abgesenktes Gewicht nach 180 Ticks](../images/editor-spring-play.png)

Die Bilder stammen aus dem echten Editor-EGL-Framebuffer. Die
Cyan-Markierung ist eine Editor-Hilfe, keine Kollisionsgeometrie.

## Frei konfigurieren

- k erhöht die Rückstellkraft pro Meter. c reduziert die
  Geschwindigkeit; c=0 lässt die Feder ungedämpft. k=0 ergibt einen
  reinen Dämpfer ohne bevorzugte Ruhelage. Mindestens ein Wert muss
  positiv sein; beide sind auf 0–100.000 beschränkt.
- Ruhe bezeichnet eine relative Verschiebung von der aufgebauten
  Ausgangspose (nicht die Weltkoordinate). Werte in ±1000 m.
- Die Weggrenzen sind optional und können per Konsole/MCP gesetzt
  werden. Der GUI-Standard ist ein freier Weg.
- Eine axiale Feder erlaubt Bewegung in ihrer Richtung und sperrt
  die anderen Translationen und relativen Drehungen. Mehrere
  unabhängige Verbindungen lassen sich zu Mechaniken kombinieren
  (im Level je Körperpaar eine Verbindung).
  Das SDK erlaubt einen beliebig ausgerichteten Gelenkrahmen; der
  aktuelle Level-Inspector unterstützt die Weltachsen X/Y/Z.
- Wähle plausible Massen und Werte. Bullet begrenzt effektive k/c bei
  numerisch zu steifen Einstellungen abhängig von Masse und Physiktick.
  Die gespeicherten Werte bleiben gleich. Eine genaue Schwingungsdauer
  ist bei extremen Werten, Kollisionen und langen Ticks nicht garantiert.

## Beispiel per Konsole oder MCP

In einer Kopie von `examples/editor_demo` mit freien IDs:

```text
body_create {"id":"holder","shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-2.5,3.8,1]}
body_create {"id":"weight","shape":"box","mass":1,"size":[0.8,0.8,0.8],"bounce":0,"translation":[-0.8,3.8,1]}
joint_create {"id":"shock","a":"holder-1","b":"weight-1","kind":"spring","axis":"y","spring":{"stiffnessNewtonsPerMeter":40,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":-0.3}}
joint_set_spring {"id":"shock","spring":{"stiffnessNewtonsPerMeter":30,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":-0.5}}
project_save
game_play
game_step {"ticks":180}
game_state
game_stop
```

Die erwartete statische Auslenkung bei diesem Beispiel liegt ungefähr
bei −0,5 − 9,81/30 = −0,827 m. Der Zustand meldet den echten Weg
`displacementMeters` und `linearSpeedMetersPerSecond` nahe null
nach dem Ausschwingen. Optional kannst du bei `joint_create` etwa
`"travelMeters":[-2,1]` ergänzen. Der Bereich muss Start und Ruhelage
enthalten. Für andere Massen und Mechaniken diese Zahlen bewusst ändern.

**Grenzen:** P3.9 stellt passive lineare, geführte Federn bereit, keine
Rotationsfedern, keine Motoren oder Servos in derselben Verbindung.
`joint_set_spring` ändert authored Werte, nicht den laufenden Snapshot;
erst ein erneuter Spielstart übernimmt die Änderung. Gespeichert wird
nur ausdrücklich. Bullet ist für die native Simulation erforderlich.

[Technische Beschreibung](../concepts/physics-engine.md#p39--federn-und-dämpfer) ·
[Zur Tutorial-Übersicht](../README.md)
