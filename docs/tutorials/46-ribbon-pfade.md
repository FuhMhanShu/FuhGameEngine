# 46 – Statische Pfade und Strahlen

Ein Strahl braucht zwei Punkte; drei oder mehr beschreiben einen gebogenen
Pfad. Alle Punkte liegen relativ zum Effektursprung. Dieselbe Rezeptdatei
funktioniert im Editor, in der Live-Vorschau und im Standard-/High-Player.

1. Registriertes Rezept mit `effect_open` auswählen.
2. Mit `effect_replace` einen Entwurf mit einer Trail-Schicht anlegen, z. B.:

```json
{"definition":{"formatVersion":1,"name":"Energiespur","duration":3,
 "layers":[{"id":"beam","kind":"trail","start":0.5,"end":2,
 "color":[0.1,1,1,1],"ribbon":{"points":[[-1,0.6,0],[0,1.6,0],[1,0.6,0]],
 "width":0.35,"blend":"alpha"}}]}}
```

3. Mit `effect_preview_start`, Pause und Zeitachse bei 0,25 s und 1 s
   vergleichen. Nur im halboffenen Schichtfenster ist der Pfad aktiv.
4. Über `effect_patch_layer` mit `changes.ribbon` die vollständige
   Pfadbeschreibung ersetzen, mit `null` entfernen. Undo/Redo und explizites
   Speichern funktionieren wie bei anderen Schichten.

Maximal 128 Punkte je Pfad, 64 Pfade je Frame. Breite und Farbe sind
Weltmaß bzw. RGBA; `size` skaliert die Breite, `intensity` die Deckkraft.
`additive` eignet sich für einen leuchtenden Strahl, `alpha` für eine
durchscheinende Spur. Der Renderer verdeckt den Pfad hinter opaker Geometrie;
High verwendet den bestehenden HDR-Transparentpass vor Bloom.

Der Pfad bewegt sich mit dem Effektursprung, speichert aber keine zurückgelegte
Strecke. Automatische Trail-Historie, Texturen und
Transparenzsortierung folgen separat. Die Beispielwerte sind frei änderbar.
Legacy-Trail-Schichten ohne `ribbon` bleiben gültig und unsichtbar.

Die CI-Smokes prüfen Vorschau, deterministischen Zeitsprung, History,
gespeicherten Standard-/High-Player und unveränderte Level-/Manifestdateien.
Die folgenden Originalaufnahmen stammen aus dem erfolgreichen
[CI-Lauf zu PR #208](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52320982527).
Die PNGs stimmen pixelgenau mit den zugehörigen PPM-Framebuffern überein.
Bei 1 s erscheint der Pfad in der Vorschau; ein erneuter Zeitsprung auf
denselben Zeitpunkt liefert denselben Viewport. Beide Player-Qualitäten
zeigen das gespeicherte Rezept.

![Türkisfarbener Pfad in der Editor-Vorschau](../images/tutorial/vfx-ribbon-peak.png)

![Gespeicherter Pfad im Standard-Player](../images/tutorial/vfx-ribbon-standard.png)

![Gespeicherter Pfad im High-Player](../images/tutorial/vfx-ribbon-high.png)


## Pfadpunkte grafisch bearbeiten (C.5.4)

Öffne ein Rezept im Effekte-Reiter, wähle **Schichten verwalten**, gib eine
freie Kennung ein und drücke **+ Strahl**. Eine sichtbare Trail-Schicht mit
zwei lokalen Punkten und einer Breite von 0,2 entsteht im Entwurf über die
gesamte Rezeptzeit. Alternativ: `effect_add_layer {"id":"beam","kind":"trail"}`.
Die Anlage ist ein Undo-Schritt und schreibt keine Datei. Wähle die Schicht
im Effekte-Reiter und öffne **Pfadpunkte**.
Eine Trail-Schicht ohne Ribbon kannst du mit „Strahl anlegen“ initialisieren.
Die Liste zeigt die Punkte in ihrer tatsächlichen Reihenfolge; X und Z sind
lokale Abstände, Y ist die Höhe relativ zum Effektursprung.

- Punkt auswählen, XYZ ändern, „Punkt übernehmen“ drücken. Nur der ausgewählte Punkt ändert sich.
- „Punkt einfügen“ fügt die eingegebenen Werte **nach** dem ausgewählten Punkt ein.
- „Punkt entfernen“ lässt mindestens zwei Punkte stehen. „Pfad leeren“ entfernt das Ribbon ganz.
- Breite (0,001 bis 10) übernehmen; „Durchscheinend“ bzw. „Leuchtend“ wählen.
- Vorschau starten, pausieren und zu einer Zeit im Schichtfenster springen.
- Mit „Effekt zurück“/„Effekt wiederholen“ prüfen und erst danach speichern.

Der GUI-Smoke prüft die gleichen Rezeptdaten und Framebuffer wie der MCP-Smoke.
Die folgenden Originalaufnahmen stammen aus dem
[CI-Lauf zu PR #216](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52353142240).
Die PNGs sind pixelgleich mit den jeweiligen PPM-Framebuffern.
Der GUI-Viewport bei 0,25 s und 1 s sowie beide Player-Bilder stimmen
pixelgenau mit den entsprechenden MCP-Aufnahmen überein.

![Grafische Pfadpunktliste mit sichtbarem Strahl](../images/tutorial/vfx-ribbon-ui-peak.png)

![Grafisch bearbeiteter Strahl im Standard-Player](../images/tutorial/vfx-ribbon-ui-standard.png)

![Grafisch bearbeiteter Strahl im High-Player](../images/tutorial/vfx-ribbon-ui-high.png)

Technischer Nachweis: reine GUI-/Test-/Dokumentationsänderung an der bestehenden
Ribbon-Methode, keine neue technische Methode, keine externen Assets oder
Abhängigkeiten. Keine rechtliche Freigabe.

## Strahl-Schicht direkt anlegen (C.5.4b)

Der weiße Starter-Strahl lässt sich ohne Rezept-JSON neben vorhandenen
Partikel- und Lichtschichten anlegen. Der
[CI-Lauf zu PR #222](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52394714562)
prüft Anlage, Undo/Redo, Speichern und Wiederöffnen. Die neue Schicht
enthält zwei lokale Punkte, Breite 0,2 und Alpha-Mischung; die vorhandenen
Partikel-/Lichtschichten und Level-/Manifestdateien bleiben unverändert.
Die folgenden unveränderten PNGs sind pixelgleich mit den PPM-Framebuffern.
Der Strahl ist in der Vorschau sowie in beiden Player-Qualitäten sichtbar.

![Neu angelegter Strahl mit zwei Pfadpunkten in der Vorschau](../images/tutorial/vfx-ribbon-create-editor.png)

![Neu angelegter Strahl im Standard-Player](../images/tutorial/vfx-ribbon-create-standard.png)

![Neu angelegter Strahl im High-Player](../images/tutorial/vfx-ribbon-create-high.png)
