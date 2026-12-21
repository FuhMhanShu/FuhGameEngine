# 34. Effekte ohne Befehle bearbeiten

Öffne das Beispielprojekt `examples/vfx_demo` im FuhGame Editor.
Es enthält bereits Glut/Funken (`embers`), Magie und weitere Rezepte.
Du kannst die gleiche Bedienung mit jedem registrierten Effektrezept in
deinem eigenen Projekt verwenden.

1. Öffne rechts den Reiter **Effekte**. Wähle **embers** und klicke **Effekt öffnen**.
2. Wähle die Partikelschicht **sparks**. Stelle die Größe auf `1.75` und die
   Partikelrate auf `150`. Dezimalzahlen verwenden einen Punkt.
   Klicke **Werte übernehmen**. Stärke und Rate wirken gemeinsam.
3. Klicke **Grün**. Die Farbe ändert sich, die Transparenz bleibt erhalten.
   Mit **Effekt zurück** und **Effekt wiederholen** kannst du experimentieren.
4. Wähle die Lichtschicht **glow** und klicke ebenfalls **Grün**.
   Lichter haben keine Partikelrate.
5. Mit **Effekt speichern** schreibst du das Rezept. Ein Stern am Namen zeigt
   einen ungespeicherten Entwurf an. Der normale Speicherknopf ist für
   Level/Projekt; er ersetzt das explizite Speichern des Effekts nicht.
   **Entwurf verwerfen** lässt die bisherige Datei unverändert.

Die Farbtasten übernehmen ihre Änderung sofort in den Entwurf; bestätige
numerische Eingaben zuerst mit **Werte übernehmen**. Ungültige Werte
werden abgelehnt. Wechsel zu einem anderen Rezept ohne Speichern oder
bewusstes Verwerfen wird ebenfalls abgelehnt. Klicke **Effekt schließen**,
um ein gespeichertes Rezept zu schließen.

## Im Spiel sehen

Die Play-Sitzung lädt das gespeicherte Rezept beim Start. Falls sie bereits
läuft, beende sie und starte neu. Im Player kannst du dieses Beispiel so
ausprobieren (Pfad zum gebauten Player anpassen):

```sh
fuhgame_player examples/vfx_demo --effect embers -1.6 0.55 -5 --effect magic 1.6 0.55 -5
```

Der Player und der Editor verwenden dieselbe Rendering-Laufzeit. Die
Änderungen betreffen ausschließlich das gewählte Effekt-Asset, nicht
Spielregeln oder Level-Dateien. Der grafische Inspektor bearbeitet in
diesem Schritt bestehende Partikel- und Lichtschichten. Vorlagen, neue
Schichten und die sofortige Vorschau des ungespeicherten Entwurfs folgen.
Für weitere Parameter oder frei kombinierte Schichten gibt es bereits
die validierten Befehle aus [Tutorial 33](33-effekt-bearbeiten.md).

Die automatisierte Abnahme in `tools/editor/smoke.py` verwendet echte
GUI-Maus-/Tastatureingaben auf einer Kopie des Projekts, prüft Ablehnung,
Verwerfen, Undo/Redo und Speichern/Neuladen und vergleicht den gerenderten
Player-Framebuffer mit dem unveränderten Rezept. Die Bildnachweise werden
aus dem tatsächlichen CI-Framebuffer-Artefakt ergänzt, nicht simuliert.
