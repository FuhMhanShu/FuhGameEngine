# 39. Zu einer Effektphase springen

Du willst nur die Funken am Anfang oder den Lichtblitz später sehen?

1. Öffne dein Effekt-Rezept, gehe auf **Zeitachse**.
2. Klicke **Vorschau starten**.
3. Trage unter **Zeit in s** zum Beispiel 0.75 ein und klicke **Springen (s)**.
   Die Vorschau spielt vom Beginn bis dorthin und bleibt dann stehen.
4. Springe zu 3 Sekunden, dann wieder zurück zu 0.75. Du siehst dieselbe
   Funkenphase erneut. Die helle Linie zeigt die aktuelle Zeit.
5. Mit **Vorschau Weiter** lässt du sie weiterlaufen; **Vorschau Stopp**
   beendet die Vorschau. Du musst nichts speichern, um Zeiten auszuprobieren.

Bei längeren Effekten verteilt der Editor die Simulation auf mehrere
Frames; der Status zeigt die aktuelle Zeit und das Ziel. Du kannst einen
neuen Sprung anfordern oder jederzeit stoppen. Die Zeit muss zwischen 0
und der Rezeptdauer liegen; die Vorschau arbeitet in 1/60-s-Schritten und
rundet auf den vorherigen Tick. Am Ende eines einmaligen Effekts sind seine
Schichten beendet; bei Wiederholung bleibt der Endsprung im ersten Zyklus.

## Für Profis und KI

```text
effect_open {"asset":"embers"}
effect_preview_start
effect_preview_seek {"seconds":0.75}
effect_preview_step {"ticks":600}
effect_preview_state
effect_preview_seek {"seconds":3}
effect_preview_step {"ticks":600}
effect_preview_state
```

Headless-Aufrufe nutzen `effect_preview_step` wiederholt, solange `seeking`
wahr ist. Die Schritte bleiben auf das Ziel begrenzt und überschießen nicht.
Der Player nutzt dasselbe Rezept und denselben Takt. Ein Sprung speichert
keine Daten und verändert weder das Spiel noch die Undo-Historie.

## Echte Vorschauaufnahmen

Die folgenden Originalaufnahmen stammen aus dem erfolgreichen [PR-CI-Lauf
51002826221](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/51002826221).
Die automatisierte Abnahme vergleicht echte Vorschaupixel zwischen Phasen
und nach einem Rücksprung; das erste und dritte PNG sind byteidentisch.

![Funkenphase bei 0,75 Sekunden](../images/tutorial/vfx-seek-sparks.png)

![Lichtphase bei 3 Sekunden](../images/tutorial/vfx-seek-light.png)

![Rücksprung zu 0,75 Sekunden](../images/tutorial/vfx-seek-back.png)
