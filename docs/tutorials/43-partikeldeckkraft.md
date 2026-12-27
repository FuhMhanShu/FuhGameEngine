# 43 – Partikel sanft ein- und ausblenden

**Ziel:** Lass einzelne Funken bei ihrer Geburt langsam sichtbar werden
und vor ihrem Lebensende ausblenden. Die Bewegungen, Anzahl, Größe und
Lebensdauer der Funken ändern sich dabei nicht.

## 1. Deckkraft über das Alter

1. Öffne im Effekte-Reiter ein Rezept mit einer Partikelschicht, zum
   Beispiel Funken aus [Tutorial 35](35-effekt-vorlagen.md).
2. Wähle die Partikelschicht und **Deckkraftkurve**.
3. Drücke **Ein/Ausblenden**: Ein Partikel beginnt unsichtbar, erreicht
   in der Mitte seiner Lebensdauer die volle Deckkraft und blendet zum
   Ende wieder aus.
4. Starte die Vorschau, pausiere und springe auf 1 Sekunde. Mit
   **Konstant** entfernst du nur diese Kurve. Vergleiche am gleichen
   Zeitpunkt und hole den Verlauf mit **Effekt zurück** wieder.

## 2. Den Verlauf frei gestalten

Die horizontale Achse zeigt das Alter (Geburt 0, Lebensende 1), nicht
die Schichtzeit. Die vertikale Achse zeigt relative Deckkraft:
0 macht ein Partikel unsichtbar, 1 erhält seine ursprüngliche Deckkraft.
Die vorhandene Lebensdauer-Ausblendung und die Mischart gelten weiterhin.

Wähle einen Punkt und gib seine Werte ein. Übernimm sie ausdrücklich.
Füge bei Bedarf einen inneren Punkt ein oder entferne ihn. Zwei bis
16 Punkte sind erlaubt; die Endpunktzeiten 0 und 1 sind fest. Zeiten
müssen auch als Shader-Float strikt aufsteigen. Zu dichte Punkte werden
abgewiesen, nicht automatisch verschoben.

## 3. Speichern und verwenden

Mit **Effekt speichern** wird das Rezept geschrieben. Die Leveldatei,
das Manifest und andere Rezepte bleiben unverändert. Der Player nutzt
dieselbe Renderbridge und Graphics-Runtime. Die Kurve ändert nie
Spielregeln oder Kollisionen.

Für Experten über Konsole/MCP:

```text
effect_patch_layer {"layer":"sparks","changes":{"alphaOverLife":[[0,0],[0.5,1],[0.75,0.125],[1,0]]}}
effect_save {}
```

`alphaOverLife` fehlt bei neutraler Deckkraft oder kann explizit mit
`[]` entfernt werden. Die [Emissionskurve](41-emissionskurven.md)
steuert Geburten entlang der Schichtzeit, die
[Größenkurve](42-partikelgroesse.md) steuert die Größe über das individuelle
Alter. Alle drei lassen sich unabhängig kombinieren.

## 4. Bildnachweis

Die Originalaufnahmen stammen aus dem erfolgreichen
[PR-CI-Lauf 52034664864](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52034664864).
Die beiden Vorschauen zeigen dieselbe Zeit (1 s), dieselbe Partikelphase und
dieselbe Bühne, einmal mit konstantem Faktor 1 und einmal mit der bearbeiteten
Deckkraftkurve. Die Kurve macht Partikel im Verlauf dunkler, ohne Licht,
Größe oder Geburtenrate zu ändern. Der Smoke prüft die tatsächlichen
Viewport-Pixel sowie Undo/Redo, Dateischutz, Speichern und Wiederöffnen.

![Konstante Deckkraft bei 1 s](../images/tutorial/vfx-alpha-ui-full.png)

![Ein- und Ausblenden bei 1 s mit frei bearbeitetem Verlauf](../images/tutorial/vfx-alpha-ui-fade.png)

Der Player nutzt das gespeicherte Rezept mit derselben Kurve und
zeigt daneben weiterhin den unabhängigen blauen Effekt.

![Player mit gespeicherter Deckkraftkurve](../images/tutorial/vfx-alpha-ui-player.png)

Keine neue Raspberry-Pi- oder Performance-Messung.

**Weiter:** [Partikelfarbe über die Lebenszeit](44-partikelfarbe.md) · **Zurück:** [Alle Tutorials](../README.md)
