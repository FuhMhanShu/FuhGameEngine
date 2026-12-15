# 12 – Auf beweglichen Plattformen mitfahren

Du kannst einen Aufzug, eine drehbare Bühne, eine Fähre, ein Förderpodest
oder andere dynamische Mechaniken in deinem eigenen Spiel nutzen.
Die Engine erkennt, worauf die Spielerfigur wirklich steht. Es gibt keine
besondere Plattform-Klasse und keinen vorgezeichneten Levelweg.

## Einen ersten Aufzug testen

1. Starte in einem Level mit freier, ebener Fläche. Erstelle eine breite,
   dünne bewegliche Kiste, deren Oberseite nur etwa 20 cm über dem Boden ist.
   Die Figur kann auf diese Höhe steigen. Stelle daneben eine feste
   Halterung, damit die Figur nicht dagegen läuft.
2. Öffne **Spiel → Verbindungen**, verbinde Halterung und Kiste mit einem
   **Schieber**, etwa entlang Y. Wähle geeignete Weggrenzen.
3. Unter **Spiel → Ziele** wähle das Gelenk und setze als Anfangsziel 0,
   ausreichend Kraft und ein Tempo deiner Wahl. Speichere das Level.
4. Drücke **Spielen**, laufe auf die Kiste und ändere unter **Ziele** das
   Live-Ziel. Die Figur fährt mit. Teste auch die Rückfahrt.
5. Springe von der Plattform oder laufe seitlich herunter. Die Figur ist
   nicht festgebunden. Mit **Stopp** kehrst du zur gespeicherten Szene zurück.

![Figur hat die Plattform betreten](../images/editor-platform-board.png)

![Figur wird vom nativen Physikkörper nach oben getragen](../images/editor-platform-ride.png)

Diese Aufnahmen stammen aus dem echten Editor-EGL-Framebuffer. Die
Plattform bewegt sich durch den Bullet-Solver; keine Grafik-Animation
ersetzt ihre Physik.

## Freie Mechaniken für professionelle Leveldesigner

- **Horizontal:** Eine bewegliche Brücke entlang X oder Z trägt die Figur
  genauso wie ein Aufzug. Positionen und Weggrenzen können frei eingestellt
  werden. Der Lift oben ist nur ein Beispiel.
- **Rotation:** Ein Drehgelenk um Y trägt die Figur auf einer Drehscheibe auch
  abseits der Achse. Die Figur bleibt aufrecht. Kippende Oberflächen können
  neben der Figur abfallen; zu steile Flächen gelten nicht als Standfläche.
- **Sensoren:** Platziere eine beliebige Zone dort, wo sie auf die reale
  Figur reagieren soll, beispielsweise an einer erhöhten Station. Regeln
  aus Tutorial 11 können auch mehrere Mechaniken kombinieren.
- **Sicherheit:** Teste die gesamte Bewegung mit ausreichender Kopffreiheit.
  Wände blockieren die Figur, statt dass sie durch sie hindurchgetragen wird.
  Ein unauflösbarer Quetschkontakt stoppt den Testlauf. Die Figur ist
  kinematisch, fügt der Plattform keine eigene Masse hinzu und erbt beim
  Absprung noch keinen horizontalen Startimpuls.

## Reproduzierbares Beispiel per Konsole oder MCP

In einer Kopie von `examples/editor_demo` ohne bereits verwendete IDs
kannst du die Aufnahme mit diesen Befehlen nachstellen. Alle Zahlen sind
Beispielwerte in Metern, m/s und Newton; passe sie an deine Szene an.

```text
body_create {"id":"rail","shape":"box","stationary":true,"size":[0.5,2.4,0.5],"translation":[-2.8,0,-1.8]}
body_create {"id":"deck","shape":"box","size":[2.4,0.2,2.2],"bounce":0,"translation":[0,0,-1.8]}
joint_create {"id":"lift","a":"rail-1","b":"deck-1","kind":"slider","axis":"y","travelMeters":[0,2],"servo":{"target":0,"maxSpeed":1.5,"maxEffort":100}}
trigger_create {"id":"arrival","size":[2,0.3,2],"who":"player","once":false,"translation":[0,3.8,-1.8]}
project_save
game_play
game_step {"ticks":21,"move":[0,-1]}
game_joint_servo {"id":"lift","servo":{"target":2,"maxSpeed":1.5,"maxEffort":100}}
game_step {"ticks":150}
game_state
game_joint_servo {"id":"lift","servo":{"target":0,"maxSpeed":1.5,"maxEffort":100}}
game_step {"ticks":1,"jump":true}
game_step {"ticks":190}
game_stop
```

Der Zustand zeigt `supportPlacement: "deck-1"` nach dem Betreten
und am oberen Ziel. Der gemessene Y-Unterschied der Spielerfigur
entspricht dem `displacementMeters` des Gelenks. Die Zone meldet den
Eintritt nach der tatsächlichen Mitfahrt. Beim Sprung ist die Auflage null.
Live-Ziel, Figur und Sensorzustand werden beim Stoppen verworfen.

Native Mitfahrt benötigt Bullet. Ein Leichtbau-Build ohne Bullet behält
den bisherigen Controller und lädt keine Level-Gelenke.

[Zurück zu den Zielen](11-mechaniken-und-ziele.md) ·
[Technische Beschreibung](../concepts/physics-engine.md#p37--mitfahren-auf-dynamischen-körpern) ·
[Zur Tutorial-Übersicht](../README.md)
