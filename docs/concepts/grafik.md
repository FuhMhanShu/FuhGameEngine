# Grafik ein- und ausschalten

Der Spieler schaltet Teile des Bildes selbst an und aus: im Startbildschirm oder in der Pause (Esc) unter **Grafik**. Die Wirkung ist sofort hinter
dem Menü zu sehen. Die Wahl steht in `graphics.cfg` neben den Spielständen, getrennt für beide Varianten des Bildes. Ein Spiel muss dafür nichts tun.

| Bild „standard“ (`--quality standard`, ab OpenGL 3.1, Raspberry Pi 5) | Name |
| --- | --- |
| Schatten von Sonne und Mond um den Blickpunkt | `shadows` |
| Bodenstruktur: Gras statt einer Farbe | `ground` |
| Himmel mit Verlauf, Sonne und Wolken | `sky` |
| Dunst in der Ferne und in Senken | `haze` |
| Licht und Farbe: Himmelslicht von oben, warmes Licht vom Boden, Kontrast, Sättigung | `light` |
| Partikel statt einfacher Modelle bei [Einschlägen](effect-definition.md#effekte-für-einschläge) | `particles` |
| Automatisch anpassen | `automatic` |

| Bild „high“ (`--quality high`, ab OpenGL 3.3) | Name |
| --- | --- |
| Schatten der Sonne, samt feinen Kontaktschatten | `shadows` |
| Schatten der nächsten Lampen | `lampshadows` |
| Umgebungsschatten in Ecken und Fugen | `occlusion` |
| Lichtschein um helle Stellen | `glow` |
| Sonnenstrahlen und Linsenreflexe | `rays` |
| Dunst und Stimmung ([`mood`](levels.md#landschaft-pflanzen-wind-tiere-epoche)) | `mood` |
| Konturen des Comic-Looks | `outlines` |
| Kantenglättung | `smoothing` |
| Grasbüschel | `grass` |
| Partikel statt einfacher Modelle bei [Einschlägen](effect-definition.md#effekte-für-einschläge) | `particles` |
| Automatisch anpassen | `automatic` |

**Automatisch anpassen** spart, wenn Bilder zu lange brauchen (`tools/player/fluency.hpp`). „high“ geht über seine [Sparstufen](../entwickler.md). „standard“
zeichnet die Schatten erst seltener und gröber, lässt sie dann weg, zuletzt die Wolken; die Grenze liegt bei etwa 28 Bildern je Sekunde. Wer es ausschaltet,
bekommt genau, was er gewählt hat.

**Einfache Grafik (schneller)** steht auf der Seite „Grafik“, wenn das Spiel mit „high“ startet: an = „standard“, dieselbe Darstellung wie auf dem Raspberry Pi,
in Adorf rund ein Fünftel der Rechenzeit. Gilt ab dem nächsten Ort, dem nächsten Laden oder Start (`simple` in `graphics.cfg`, `runtime::simpleGraphics`).

## Für Entwickler

- **Befehlszeile:** `--graphics shadows=off,haze=off` oder `--graphics all=off` gilt für diesen Start. Bei `--screenshot`, `--benchmark` und `--pick` zählt
  `graphics.cfg` nicht. `--menu graphics` zeigt die Seite für ein Bild.
- **Kosten messen:** `--benchmark 300 --graphics shadows=off` gegen `--benchmark 300`. Die Stufe `minimal` von `--benchmark-stages` misst das schlichte Bild
  (`all=off`), `standard` alles.
- **Neuer Schalter:** Zeile in `runtime::graphicsOptions()` (`src/runtime/graphics_options.cpp`), Wirkung in `host::StandardLook::setOptions` oder
  `host::HighQuality::applyOptions`. Menü, Datei und Befehlszeile folgen von selbst.
- **So entsteht „standard“:** `fuhgl::render::ForwardLook` rechnet Himmel, Dunst und Farben beim Zeichnen jeder Fläche, ohne zusätzliche Durchgänge.
  Die Schattenkarte (1024, ab OpenGL 3.3 2048) enthält nur, was nahe am Blickpunkt steht, ohne Gelände; auf dem Pi entsteht sie jedes zweite Bild neu.

Gemessen im Container (Software-Grafik als OpenGL 3.1, 960x540, Median): schlicht 55 ms, alles ohne Schatten 60 ms, alles 84 ms. Das sind nur
Verhältnisse; Werte vom Raspberry Pi 5 fehlen noch.
