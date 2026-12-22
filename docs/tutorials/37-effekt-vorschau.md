# 37. Effekte live ausprobieren

Du musst ein Spiel nicht starten, um deine Funken oder dein Feuer zu sehen.

1. Öffne im Reiter **Effekte** ein vorhandenes Rezept oder erstelle eine
   [Feuer-/Funkenvorlage](35-effekt-vorlagen.md).
2. Klicke **Vorschau starten**. In der Mitte siehst du eine neutrale 3D-Bühne.
   Drehen, Verschieben und Zoomen funktionieren wie in der Level-Ansicht.
3. Ändere zum Beispiel die Farbe auf Grün oder die Partikelrate.
   Die Vorschau zeigt sofort den validierten, ungespeicherten Entwurf.
4. **Vorschau Pause** hält den Effekt an, **Vorschau Weiter** lässt ihn weiterlaufen.
   Erneut **Vorschau starten** beginnt bei null. **Vorschau Stopp** führt zur
   Level-Ansicht zurück; der Entwurf bleibt erhalten.
5. Passt der Effekt, klicke **Effekt speichern**. Der Player lädt das Rezept
   in seiner nächsten Play-Sitzung. Mit **Effekt zurück** oder **Effekt
   wiederholen** änderst du nur die Rezept-Historie.

Eine Änderung beginnt die Vorschau wieder bei null, auch wenn sie pausiert
ist. Dann kannst du weiterlaufen lassen oder gezielt feste Schritte ausführen.
Ein einmaliger Effekt bleibt nach Ablauf als leere Bühne sichtbar. Die Bühne
ist kein Level: Es werden keine Spielfigur, Auslöser, Physik oder Gameplay-Regeln
gestartet und keine Dateien geschrieben. Beim Verlassen des Effekte-Reiters
oder Start des Spiels wird die Vorschau beendet. Unterstützt sind die
vorhandenen Partikel- und Lichtschichten; zusätzliche Darstellungsarten,
Sound und Kurven folgen. Die [Zeitachse](38-effekt-zeitachse.md) erlaubt eigene Start- und Endzeiten; mit [Scrubbing](39-effekt-scrubbing.md) springst du zu einer konkreten Vorschauzeit.

## Für Profis und KI

Die gleichen validierten Konsole-/MCP-Befehle gelten für alle Projekte:

```text
effect_open {"asset":"embers"}
effect_preview_start
effect_preview_pause {"paused":true}
effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65]}}
effect_preview_step {"ticks":45}
effect_preview_state
effect_preview_stop
```

Der Schritt-Befehl nimmt 1–600 ganze Ticks à 1/60 Sekunde an, nur bei
pausiertem, aktivem Effekt. Der Status meldet Bühne, Aktivität,
Pause, Zeit im aktuellen Zyklus und aktive Schichten. Die Beispielkennung
`embers` stammt aus `examples/vfx_demo`; verwende die Kennungen deines Projekts.

Die automatisierte Abnahme vergleicht tatsächliche 3D-Pixel zweier
ungespeicherter Entwürfe, betätigt die GUI-Schaltflächen, prüft unveränderte
Level-/Manifest-/Rezeptdateien und rendert das später gespeicherte Rezept
im Player. Die folgenden Originalbilder stammen aus dem erfolgreichen Ubuntu-Editor- und
Player-Smoke ([CI-Lauf 50969472833](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/50969472833)),
am Code-Stand `fd925bba478a841808c6c1f33394cc55970a4804`.

![Ursprünglicher orangefarbener Effekt auf der neutralen 3D-Bühne](../images/tutorial/vfx-preview-original.png)

![Ungespeicherter grüner Entwurf mit grünem Licht auf derselben 3D-Bühne](../images/tutorial/vfx-preview-draft.png)

![Gespeicherter grüner Effekt im Player links, unveränderter blauer Effekt rechts](../images/tutorial/vfx-preview-player.png)
