# 20 – Physik sichtbar machen und Teststrahlen verwenden

Warum durchdringt ein Ball einen sichtbaren Gegenstand scheinbar? Wo
berührt eine Kiste den Boden? Mit der Debug-Ansicht kannst du die
Kollisionsformen unabhängig von der sichtbaren Grafik prüfen.
Du kannst jedes beliebige Level nutzen – die Beispiele sind optional.

## 1. Kollisionsformen anschauen

1. Öffne dein Level und klicke auf **Physik → Physik-Debug**.
2. Aktiviere **Kollisionsformen**. Türkis zeigt die Kollisionsform,
   Gelb eine approximierte Hülle. Die Liniendarstellung ist auch durch
   Objekte hindurch sichtbar.
3. Ändere die Kamera wie gewohnt. In der Spielansicht bewegen sich
   die Drahtmodelle mit den tatsächlichen Körpern.

![Kollisionsformen im Editor](../images/editor-physics-debug-colliders.png)

## 2. Kontakte und Kräfte nachvollziehen

Starte das Spiel und aktiviere **Kontaktpunkte** und **Kraftpfeile**.
Grüne Punkte/Normalen zeigen gemessene Bullet-Kontakte. Rot zeigt das
Gewicht (Masse × Erdbeschleunigung), Pink die äquivalente Normalkraft
aus Normalimpuls / Tickdauer. Die Pfeile sind bei 10 N pro Meter
auf 2 m begrenzt; sie zeigen keine vollständige Kraftbilanz. Eine
ruhende Kontaktstelle kann noch Werte aus dem Solvercache enthalten.

![Kontakte und Kräfte im Play-Modus](../images/editor-physics-debug-contacts.png)

Pausiere bei Bedarf über die Spielsteuerung bzw. per Konsole
`game_pause {"paused":true}`. Mit `game_step {"ticks":1}` kannst du
einzelne feste Ticks untersuchen. Ohne Bullet gibt es keine gemessenen
Kontaktimpulse; die Anzeige erfindet keine. Kapsel und Zylinder sind im
Lightweight-Betrieb konservative Kistenhüllen.

## 3. Einen beliebigen Teststrahl auslösen

Gib Start und Ziel als X-, Y- und Z-Werte in Weltmetern ein. Wähle,
welche Ebenen du testen willst: Boden, Fest, Körper, Spieler.
Klicke auf **Strahl testen**. Der gelbe Strahl reicht bis zum nächsten
Treffer; der restliche Abschnitt ist grau. Der weiße Pfeil zeigt
die Treffernormale. Ohne Treffer bleibt der gesamte Strahl gelb.
Der gemessene Tick steht bei der Anzeige: für einen neuen Zeitpunkt
erneut testen. Mit **Löschen** verschwindet die letzte Messung.

![Teststrahl im schmalen Editorfenster](../images/editor-physics-debug-ray.png)

Für ein Werkzeug, einen Laser, Sichtlinien oder einen herabfallenden
Gegenstand kannst du ganz andere Koordinaten und Kombinationen wählen.
Die Raycast-Diagnose baut aber selbst keine Spielmechanik und keine
Levelpfade. Sie arbeitet nur lesend in einer laufenden oder pausierten
Play-Sitzung.

## 4. Für Fortgeschrittene und Automatisierung

```text
physics_debug
physics_raycast {"start":[1.5,4,-1.5],"end":[1.5,-1,-1.5],"mask":4}
```

Die Bitmaske ist frei kombinierbar: Terrain=1, Fest=2, Dynamisch=4,
Charakter=8; ohne Maske alle vier. Start und Ziel müssen verschieden sein,
je Koordinate sind ±1.000.000 m zulässig. MCP verwendet die gleichen
Befehle und gibt genaue Trefferwerte zurück. Die Debug-Ansicht zeigt
explizite Körper und den Spieler, nicht alle Terrain-/Mesh-Dreiecke.
Bis zu 512 Collider und 256 Kontaktpunkte werden dargestellt;
vollständige Anzahlen sind verfügbar. Im Lightweight-Betrieb benutzt
der Strahl die bestehenden CPU-Hüllen statt exakter Bullet-Rundformen.
Verlasse die Diagnose über **Zurück zu Physik** oder stoppe das Spiel.
Dabei wird die Leveldatei nicht verändert.

[Physik-Konzept](../concepts/physics-engine.md#p45--physik-debug) ·
[Befehlsreferenz](10-befehle.md)
