# Grafik ein- und ausschalten

Der Spieler schaltet Teile des Bildes selbst an und aus: im Startbildschirm oder in der Pause (Esc) unter **Grafik**. Die Wirkung ist sofort hinter
dem Menü zu sehen. Die Wahl steht in `graphics.cfg` neben den Spielständen, getrennt für beide Varianten des Bildes. Ein Spiel muss dafür nichts tun.

| Bild „standard“ (`--quality standard`, ab OpenGL 3.1, Raspberry Pi 5) | Name |
| --- | --- |
| Schatten von Sonne und Mond um den Blickpunkt | `shadows` |
| Bodenstruktur: Gras statt einer Farbe | `ground` |
| Relief: Fugen, Ziegel und Pflastersteine in der Nähe wirken plastisch (Normal Map und ein Parallax-Schritt) | `relief` |
| Himmel mit Verlauf, Sonne und Wolken | `sky` |
| Dunst in der Ferne und in Senken | `haze` |
| Licht und Farbe: Himmelslicht von oben, warmes Licht vom Boden, Kontrast, Sättigung | `light` |
| Partikel statt einfacher Modelle bei [Einschlägen](effect-definition.md#effekte-für-einschläge) | `particles` |
| Menge der Partikel: 100, 60 oder 30 % ([Budget](effekt-budget.md)) | `effects` |
| Kantenglättung mit vier Proben je Pixel, ab Werk aus | `smoothing` |
| Automatisch anpassen | `automatic` |

| Bild „high“ (`--quality high`, ab OpenGL 3.3) | Name |
| --- | --- |
| Schatten der Sonne, samt feinen Kontaktschatten | `shadows` |
| Schatten der nächsten Lampen | `lampshadows` |
| Umgebungsschatten in Ecken und Fugen | `occlusion` |
| [Indirektes Licht](#indirektes-licht-voxel-gi), nur auf fähigen Karten | `bounce` |
| Lichtschein um helle Stellen | `glow` |
| Sonnenstrahlen und Linsenreflexe | `rays` |
| Dunst und Stimmung ([`mood`](levels.md#landschaft-pflanzen-wind-tiere-epoche)) | `mood` |
| Konturen des Comic-Looks | `outlines` |
| Kantenglättung | `smoothing` |
| Grasbüschel | `grass` |
| Partikel statt einfacher Modelle bei [Einschlägen](effect-definition.md#effekte-für-einschläge) | `particles` |
| Menge der Partikel: 100, 60 oder 30 % ([Budget](effekt-budget.md)) | `effects` |
| Automatisch anpassen | `automatic` |

**Automatisch anpassen** spart, wenn Bilder zu lange brauchen (`tools/player/fluency.hpp`). „high“ geht über seine [Sparstufen](../entwickler.md). „standard“
zeichnet die Schatten erst seltener und gröber, lässt sie dann samt Relief weg, zuletzt die Wolken; die Grenze liegt bei etwa 28 Bildern je Sekunde. Wer es ausschaltet,
bekommt genau, was er gewählt hat.

**Auflösung** (`resolution`, beide Bilder): `auto`, `150`, `125`, `100`, `85`, `75`, `65` oder `50` Prozent des Fensters; das Menü nennt dazu die Pixel. Menü und
Anzeigen bleiben immer scharf. Mit einem festen Wert zeichnet auch die Sparautomatik nicht gröber. Auf `auto` begrenzt der Player die Pixel selbst,
geht aber nie unter 0,92 Millionen (etwa 1280 x 720), damit Figuren auf einem Retina-Bildschirm erkennbar bleiben.

**Ruhiges Bild:** Das Spiel rechnet 60 Schritte je Sekunde, Bilder kommen in einem anderen Takt. Kamera und Figuren werden deshalb zwischen den
letzten beiden Schritten gezeichnet (`StrategyCamera::between`), sonst zittert alles. Die Kantenglättung von „high“ kennt den Weg jeder Figur
(`MeshEntry::moves` in FuhGlGraphics); ohne ihn verwischt sie Laufende und lässt den Boden hindurchscheinen. Der Held zeigt immer sein volles Detail.

**Dungeons:** Boden, Wände und Schutt liegen in Kacheln von 8 m (`runtime::tiledMesh`). So zeichnet jede Lampe nur ihre Umgebung in ihre
Schattenkarte statt sechsmal den ganzen Dungeon. Böden und Schutt werfen keinen Schatten, die Schattenkarten der Sonne entfallen unter Tage.
Gemessen: Gruft 0,64 statt 3,7 Millionen Dreiecke je Bild für Lampenschatten, Drachenhöhle 0,45 statt 4,5 Millionen, bei gleichem Bild.

**Schatten von außerhalb:** Ein Haus neben dem Bild kommt in die Schattenkarte, sobald sein Schatten ins Bild reicht (`scene::ShadowReach`).
Seine Reichweite folgt dem Sonnenstand, höchstens 120 m.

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

## Kantenglättung

| Bild | Verfahren | Kosten |
| --- | --- | --- |
| „high“ | `smoothing`: zeitliche Glättung (TAA), ab Werk an | gering |
| „standard“ | `smoothing`: vier Proben je Pixel (MSAA), ab Werk aus | in Software etwa das Doppelte (245 gegen 497 ms je Bild). Auf dem Raspberry Pi 5 noch nicht gemessen |
| beide | `resolution=125` oder `150`: mehr Pixel zeichnen als zeigen (Superabtastung, das klassische FSAA) | das 1,6- bis 2,3-Fache an Pixeln, nur für starke Karten |

## Indirektes Licht (Voxel-GI)

Wände und Boden werfen Licht zurück: Mauern im Schatten einer Fackel bekommen warmes Licht statt eines gleichmäßigen Grautons. Der Player nutzt dafür
`Effect::VoxelGi` aus FuhGlGraphics: ein Gitter von 128³ Zellen um den Blickpunkt, 40 bis 160 m breit je nach Kameraabstand.

| Gerät | Indirektes Licht |
| --- | --- |
| Bild „high“, OpenGL 4.3, mehr als 30 Texturen je Shader (`HighQuality::bouncePossible`) | an |
| dasselbe ohne Grafikkarte, der Prozessor zeichnet (`HighQuality::drawnBySoftware`) | aus, im Menü einschaltbar |
| Raspberry Pi 5 (OpenGL 3.1), macOS (höchstens 4.1), Einfache Grafik | kein Schalter, keine Kosten |

- **Automatisch anpassen** schaltet es bei der ersten Sparstufe ab, noch bevor das Bild gröber wird.
- Alle drei Bilder werden die Häuser neu ins Gitter gezeichnet, das Licht folgt in jedem Bild.
- Die Stärke ist sechsmal so hoch wie in der Natur: Alter Stein und Erde werfen nur 13 bis 15 % zurück, das sähe niemand.
- Gemessen nur in Software (480 x 270): Gruft 165 gegen 431 ms je Bild, Adorf 1370 gegen 1907 ms. **Auf einer echten Grafikkarte steht die Messung aus.**
- **Schutzrechte:** Verfahren und Abgrenzung stehen in FuhGlGraphics (`docs/rendering/algorithm-baselines.md`). Die Prüfung für die kommerzielle Auslieferung ist offen.

## Vollbild

**Vollbild** steht im Player auf der Seite „Grafik“, **F11** schaltet überall um. Der Player merkt sich die Wahl (`fullscreen` in `graphics.cfg`, für beide Varianten
des Bildes) und startet beim nächsten Mal so. Die Bildschirmauflösung ändert sich nie, die Bildgröße regelt weiter „Auflösung“. Geht es auf einem System nicht, etwa unter X11 ohne
Fenstermanager, sagt das Menü es. Grundlage: `fuhgl::Window::setFullscreen` (FuhGLCore). Ausprobiert unter X11, Windows und macOS sind nur übersetzt.
