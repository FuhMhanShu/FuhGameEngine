# Tutorial 31: Effekt-Assets und der Importcache

**Für eigene Bilder, Modelle und Klänge brauchst du diese Seite nicht mehr:** Nimm [Tutorial 56](56-effekt-dateien.md).
Hier geht es um den Import-Cache, heute ein Prüfmodus für Entwickler. Vergleichsbilder „ohne Textur“ entstehen mit `--no-effect-assets`.

Für normale Spiele ändert sich nichts. Öffne deine VFX-Werkstatt wie in
Tutorial 30: `Spielen` lädt die `.vfx.json`-Rezepte aus deinem Projekt. Du
brauchst keinen Importcache. Der Export enthält weiterhin die Quelldateien.

## Für Entwickler: vorbereitete Assets testen

Die Engine kann jetzt zusätzlich den vorhandenen FuhGlGraphics-Importcache
lesen. Das ist zunächst ein bewusst gewählter Diagnosemodus. Er zeigt, dass
Editor und Player dieselben stabilen Asset-Referenzen verwenden, ohne beim
Spielen den Projektordner zu verändern.

Nach dem Build (vom Repository aus) erzeuge eine **neue Testkopie** der
Werkstatt. Das Testprogramm legt nur in dieser Kopie einen realen
AssetDatabase-Index und die abgeleiteten Daten an:

```sh
./build/effect_assets_test --prepare-demo examples/vfx_demo build/vfx-import-demo
./build/fuhgame_player build/vfx-import-demo --effect-cache --effect embers -1.6 0.55 -5 --effect magic 1.6 0.55 -5
```

![Echte Player-Vorschau mit dem vorhandenen Importcache](../images/tutorial/vfx-import-player.png)

Starte den Editor mit demselben Cache:

```sh
./build/fuhgame_editor build/vfx-import-demo --effect-cache
```

Klicke **Spielen**, starte die Effekte wie in Tutorial 29 und pausiere.

![Echte Editor-Vorschau mit dem vorhandenen Importcache](../images/tutorial/vfx-import-editor.png)

Die Testkopie enthält ein kleines importiertes Textur-Asset, das beide
Rezepte referenzieren. Die Anzeige verwendet noch die normalen
Partikelbillboards; diese älteren Aufnahmen entstanden vor der Sprite-Anbindung.
Bei einem fehlenden oder veralteten Cache wird der Diagnosemodus mit einem
verständlichen Fehler abgebrochen, statt heimlich andere Daten zu laden.
Ändere das Originalrezept und aktualisiere den Cache mit der vorhandenen
Graphics-Importpipeline, bevor du den Diagnosemodus erneut startest.

## Was passiert im Code?

Die Manifest-IDs bleiben gleich. Ein Aufruf von
`runtime::EffectPool::loadImportedCatalog` löst sie über die bereits
importierte `AssetDatabase` auf, prüft die Quellen und macht pro Projekt
einen begrenzten, unveränderlichen Snapshot. Zwei Effekte können dieselben
importierten Bytes teilen. Kein GL-Upload, keine Audio-Wiedergabe und kein
Schreiben an Projektdateien geschieht beim Laden.

## Mesh-Geometrie prüfen (C.6.2)

Ein Mesh-Layer mit registriertem glTF/GLB-Asset erhält im Cache-Modus bereits
eine gemeinsam genutzte, geprüfte CPU-Geometrie. Ein kaputter oder zu großer
Pack führt zu einem verständlichen Ladefehler. Der bisherige Katalog bleibt
erhalten. Die Unit-Tests `project_effect_mesh_assets` und
`project_effect_assets` prüfen dies ohne neue Grafikdarstellung. Der zweite
Test importiert dafür ein selbst erzeugtes Dreieck in eine wegwerfbare
Projektkopie. Mesh-Rendering folgt gesondert; die Bilder oben zeigen weiterhin
nur die vorhandene VFX-Ausgabe.

## Importcache in der Entwurfsvorschau (C.6.3a)

Starte den Editor mit `--effect-cache`, öffne das registrierte Rezept und
starte die Vorschau. Die referenzierten importierten Assets werden jetzt
auch für den ungespeicherten Entwurf geprüft. Ein neuer Vorschau-Start
liest den Cache neu. Beim Springen und beim Ändern reiner Reglerwerte bleibt
der geprüfte Snapshot erhalten; geänderte Referenzen werden erneut geprüft.
Ein fehlender oder defekter Cache verhindert den Start, ohne die Rezeptdatei
zu ändern. Ohne Opt-in bleibt der normale Vorschaupfad unverändert.
## Statische Mesh-Schichten sehen (C.6.3b)

Die Forward-Pipeline zeigt jetzt ein vorbereitetes Mesh im Zeitfenster der
Schicht. Für einen isolierten Test mit einem selbst erzeugten glTF-Dreieck:

```sh
./build/effect_assets_test --prepare-mesh-demo examples/vfx_demo build/vfx-mesh-demo
./build/fuhgame_editor build/vfx-mesh-demo --effect-cache
./build/fuhgame_player build/vfx-mesh-demo --effect-cache --quality standard --effect embers -1.6 0.55 -5
```

Öffne im Effekte-Reiter das Rezept `embers`, starte die Vorschau und springe
auf 1 Sekunde. Die Schicht ist zwischen 0,5 und 2 Sekunden sichtbar. Größe
und Farbe wirken auf das statische Mesh, Stärke auf seine Leuchtfarbe
(maximal Faktor 16). Alpha 0 verbirgt die Schicht, sonst ist sie opak.
Ohne Cache-Modus bleibt diese Schicht unsichtbar. Dasselbe Mesh kann mehrfach
aktiv sein und teilt die hochgeladene Geometrie. Importierte
Materialien/Texturen, Transparenz, Animation und Kollision folgen separat.
Die automatischen Framebuffer-Tests vergleichen die drei Ansichten mit/ohne
Cache. Im [PR-Testlauf 52460143348](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52460143348)
waren alle vier Plattformen erfolgreich. Die sechs Originalaufnahmen aus
dem CI-Artefakt stimmen pixelgenau mit ihren PPM-Framebuffern überein;
mit und ohne Cache unterscheiden sich die Ansichten sichtbar.

![Mesh im Rezept-Zeitfenster](../images/tutorial/vfx-mesh-preview.png)

![Mesh im Editor-Spielmodus](../images/tutorial/vfx-mesh-play.png)

![Mesh im Standard-Player](../images/tutorial/vfx-mesh-standard.png)

Routine-Anbindung an die vorhandene Mesh-, Material- und Forward-Pipeline,
keine neue technische Methode, keine externen Inhalte/Abhängigkeiten.

## Dasselbe Mesh in High sehen (C.6.3c)

```sh
./build/fuhgame_player build/vfx-mesh-demo --effect-cache --quality high --effect embers -1.6 0.55 -5
```

Der High-Player verwendet dieselbe begrenzte Geometrie im bestehenden
Deferred-Pfad, einschließlich der vorhandenen Beleuchtung und Nachbearbeitung.
Die Effektmeshes werfen keine Schatten und besitzen keine eigenen
TAA-Bewegungsvektoren. Der Particles-Schalter blendet sie wie im
Standard-Player aus; Rezept und Gameplay bleiben unverändert.

Der automatische High-Framebuffer-Vergleich prüft den Cache-Modus mit
und ohne Mesh, schließt den Standard-Fallback aus und prüft die
unveränderten Projekt-/Cache-Dateien. Routine-Anbindung an die vorhandene
DrawItem-/FrameData-Schnittstelle, keine neue technische Methode,
keine externen Inhalte oder neuen Abhängigkeiten.

Im [PR-Testlauf 52477350465](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52477350465)
waren alle vier Plattformen erfolgreich. Die Originalaufnahme des High-Players
(960 × 540 Pixel) stimmt pixelgenau mit dem PPM-Framebuffer überein.
Mit und ohne Cache unterscheiden sich 43.878 RGB-Kanalwerte.

![Importiertes Mesh im High-Player](../images/tutorial/vfx-mesh-high.png)

## Textur-Snapshots prüfen (C.6.4a)

Beim expliziten Cache-Modus werden bereits importierte Texturen für
Partikel, Trails und Decals als RGBA8-Packs geprüft. Erlaubt sind bis zu
2048 × 2048 Pixel je Textur, innerhalb des bestehenden Katalogbudgets.
Mehrere Schichten mit derselben Asset-ID nutzen dieselben unveränderten
Bytes. Ein defekter Pack wird mit Fehlermeldung abgelehnt; der zuletzt
gültige Katalog bleibt erhalten. Der normale Quellenmodus bleibt unverändert.

Diese Stufe bereitet den späteren GPU-Upload vor. Die bisherigen
Framebuffer zeigen weiterhin untexturierte Effekte; keine neue visuelle
Funktion und daher keine neue Beispielaufnahme. Der Test verwendet
selbst erzeugte RGBA8-Werte und den bestehenden Graphics-Pack-Validator,
keine neue technische Methode, keine externen Inhalte oder Abhängigkeiten.

## Partikel-Sprites verwenden (C.6.4c)

Für eine Partikelschicht die stabile ID einer registrierten, bereits
importierten Textur als `asset` angeben. Mit `--effect-cache` moduliert
deren RGBA8-Bild die Farbe und Deckkraft der vorhandenen Billboards.
Dies funktioniert auf der Rezeptbühne, in Editor-Play und im Standard-
und High-Player. Ohne Cache bleibt die bisherige untexturierte Darstellung
erhalten.

Je Renderer sind 16 verschiedene aktive Textur-Snapshots und 32 MiB
RGBA8-Pixel ohne Mipmaps erlaubt. Gleichzeitige Schichten teilen dieselbe
Textur; bei Stop wird die Auswahl vor Freigabe der letzten Referenz
gelöscht. Fehlende GPU-Kapazität oder ein fehlgeschlagener Upload führen
zum untexturierten Rückfall. Kein erneuter Import, kein Dateischreiben,
keine Änderung der Partikelsimulation. Atlas/Flipbook, übrige Schichten
und der grafische Import-Workflow sind nicht Teil dieser Stufe.

Der Adapter nutzt den vorhandenen Graphics-Sprite-Shader (#249) und den
bestehenden Core-Texture-Upload mit denselben RGBA8-/Filterparametern;
keine neue technische Methode, keine externen Testinhalte. Lizenzinventar:
[THIRD_PARTY](../../THIRD_PARTY.md).

Im [PR-Testlauf 52592122233](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52592122233)
waren alle vier Plattformen erfolgreich. Acht Originalaufnahmen mit und ohne
Cache stimmen pixelgenau mit ihren PPM-Framebuffern überein. Bei identischen
Rezepten und Ticks ändern sich im 3D-Ausschnitt der Rezeptvorschau 55.759
RGB-Kanalwerte, in der Play-Ansicht 21.635 sowie im Standard-Player 26.445
und im High-Player 28.348 (jeweils das ganze Player-Bild).
Der Test prüft auch den ausbleibenden High-Fallback und unveränderte
Projekt-/Cache-Dateien. Hier sind die unveränderten CI-Aufnahmen mit Cache:

![Importiertes Partikel-Sprite auf der Rezeptbühne](../images/tutorial/vfx-sprite-preview.png)

![Importierte Partikel-Sprites im Editor-Spielmodus](../images/tutorial/vfx-sprite-play.png)

![Importiertes Partikel-Sprite im Standard-Player](../images/tutorial/vfx-sprite-standard.png)

![Importiertes Partikel-Sprite im High-Player](../images/tutorial/vfx-sprite-high.png)

[Technisches Rezeptformat und Grenzen](../concepts/effect-definition.md#importierte-assets-vfx-a5)


## Importierte Ribbon-Texturen (C.6.4e)

Für einen statischen Strahl dieselbe registrierte Textur-ID im Feld `asset`
der Trail-Schicht angeben. Der Pfad bleibt editierbar wie in
[Tutorial 46](46-ribbon-pfade.md). Mit `--effect-cache` moduliert der
bestehende Ribbon-Shader Farbe und Deckkraft entlang der Pfadlänge und
quer zur Breite. Ohne Cache oder bei erschöpftem Budget bleibt der Strahl
untexturiert. Partikel und Ribbons teilen je Renderkontext die 16
Texturen/32 MiB; beim Ende eines Schichtfensters wird die Lease freigegeben.
Es entstehen weder neue Quelldateien noch eine Trail-Historie.

Die Integration verwendet den vorhandenen Graphics-Ribbon-Shader (#250)
und genau denselben RGBA8-Upload wie Partikel-Sprites. Es handelt sich
um einen Routineadapter ohne neues Renderingverfahren; die Graphics-Pin-
Änderung ist im Lizenzinventar dokumentiert.

Im [PR-Testlauf 52698819296](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52698819296)
waren die maßgeblichen Prüfungen erfolgreich (Linux x64/ARM und Windows).
Der Test importiert das vollständig geschriebene Rezept vor dem Rendern
und prüft den vollständigen Read-only-Katalog. Acht Originalaufnahmen
mit und ohne Cache stimmen pixelgenau mit ihren PPM-Framebuffern überein.
Bei identischen Rezepten und Ticks ändern sich im 3D-Ausschnitt der
Rezeptvorschau 20.151 RGB-Kanalwerte, in der Play-Ansicht 3.865 sowie im
Standard-Player 10.308 und im High-Player 10.348 (ganzes Player-Bild).
Die Tests prüfen auch unveränderte Projekt-/Cache-Dateien und den
ausbleibenden High-Fallback. Die importierte Testtextur besteht aus
einem orangefarbenen RGBA8-Pixel; hier sind die Originalaufnahmen mit Cache:

![Importierte Ribbon-Textur in der Rezeptvorschau](../images/tutorial/vfx-ribbon-texture-preview.png)

![Importierte Ribbon-Textur im Editor-Spielmodus](../images/tutorial/vfx-ribbon-texture-play.png)

![Importierte Ribbon-Textur im Standard-Player](../images/tutorial/vfx-ribbon-texture-standard.png)

![Importierte Ribbon-Textur im High-Player](../images/tutorial/vfx-ribbon-texture-high.png)

## Typisierte Asset-Zuweisung (C.6.5a)

Mit dem bereits geöffneten Rezept und einer Partikelschicht `sparks`
kannst du eine registrierte Textur-ID zuweisen:

```json
{"layer":"sparks","changes":{"asset":"spark"}}
```

Diesen Parameter an `effect_patch_layer` übergeben. Er verwendet denselben
Quelltypfilter wie der Importkatalog. Eine GLB-ID für eine Partikelschicht
oder ein beliebiges JSON-Dokument wird abgelehnt, ohne andere Änderungen
im selben Patch zu übernehmen. `asset: null` entfernt eine optionale
Referenz; Undo/Redo und explizites Speichern bleiben wie bisher.

Die Prüfung bedeutet noch keinen erfolgreichen Import: Dateityp,
Quellpfad, Cache-Frische und begrenzte dekodierte Daten werden weiterhin
durch die bestehende Asset-Pipeline geprüft. Die Renderpfade ändern sich hier nicht.

### Ein Asset grafisch auswählen

1. Öffne unter **Effekte** das Rezept und wähle eine Partikel-, Trail- oder
   Mesh-Schicht. Klicke **Asset wählen**.
2. Die Liste zeigt nur registrierte IDs des passenden Quelltyps: Texturen
   für Partikel und Ribbons, glTF/GLB für Meshes. Der aktuelle Wert steht
   über der Liste. Wähle eine ID und klicke **Asset übernehmen**.
3. **Ohne Asset** entfernt eine optionale Textur, nicht die Datei. Bei Meshes
   ist die Referenz Pflicht. **Effekt zurück** und **Effekt wiederholen**
   arbeiten wie bei allen anderen Rezeptänderungen.
4. Speichere ausdrücklich mit **Effekt speichern**. Der Importcache wird
   nicht aktualisiert; für die Darstellung muss er passend vorbereitet sein.
   Die Rezeptdatei bleibt bis zum Speichern unverändert; Quellen und Cache bleiben lesend.

Diese Seite ist eine Routine-Erweiterung des vorhandenen Rezepteditors und
Quelltypfilters; keine neue Render- oder Importmethode, keine neuen
Abhängigkeiten oder externen Inhalte.

Die folgenden Originalaufnahmen stammen aus dem
[PR-Testlauf 52726681524](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52726681524).
Die sieben Aufnahmen sind pixelgleich mit ihren PPM-Framebuffern.
Der Test wählt die registrierte Textur `spark` für den Strahl, entfernt sie,
prüft Rückgängig/Wiederholen, speichert und öffnet das Rezept erneut.
Nach erneuter Zuweisung und Wiederöffnung stimmt die Vorschau exakt mit
der ersten Aufnahme überein. Standard- und High-Player zeigen dieselben
Pixel wie die oben dokumentierten Ribbon-Textur-Aufnahmen. Der Test
prüft auch die Datei-Isolation und dass High nicht auf Standard zurückfällt.

![Asset-Auswahl mit registrierter Textur spark in der Rezeptvorschau](../images/tutorial/vfx-asset-chooser.png)

![Asset-Auswahl nach Entfernen der optionalen Referenz und Speichern](../images/tutorial/vfx-asset-cleared-save.png)


## Mesh-Materialdaten prüfen (C.6.6b)

Registriere und importiere ein glTF-/GLB-Mesh wie oben. Der Cache-Katalog
prüft jetzt auch vorhandene Materialfaktoren, eingebettete RGBA8-Bilder
und die Materialnummer je Primitive. Fehlerhafte Trailer ersetzen keinen
gültigen Snapshot; ältere reine Geometrie-Packs bleiben verwendbar.
Die Grenze von 2 MiB pro Mesh-Pack bleibt bestehen; zusätzlich gelten
64 Materialien, 32 Bilder bis 1024 × 1024 und ein gemeinsames dekodiertes
Materialbudget von 8 MiB. Details stehen im
[Effekt-Konzept](../concepts/effect-definition.md#geprüfte-cpu-mesh-materialien-vfx-c66b).
## Opake Mesh-Materialien sehen (C.6.6c)

Starte die Vorschau oder den Player mit `--effect-cache`. Ein importiertes
Mesh mit opakem glTF-Material übernimmt nun dessen RGB-Basisfarbe, Emissiv-,
Metall- und Rauheitsfaktoren je Primitive. Die Schichtfarbe bleibt ein
Farbfilter, die Intensität steuert weiterhin das Leuchten; die Summe aus
Basis- und importiertem Leuchten wird je Kanal bei 16 begrenzt.

Ein Material ohne Zuordnung oder mit Mask-/Blend-Modus nutzt die bisherige
opake Schichtfarbe. Base-Color-Bilder werden im folgenden Abschnitt
angebunden; Alpha-Masken, Normalmaps, weitere Materialmodi und Animationen
sind weiterhin offen. Ältere
Geometrie-Packs behalten ihre bisherige Darstellung. Keine Änderung an
Rezept, Manifest, Cache oder Gameplay.

Die folgenden Originalaufnahmen stammen aus dem
[PR-Testlauf 52819720843](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52819720843)
zu [PR #262](https://github.com/FuhMhanShu/FuhGameEngine/pull/262).
Alle vier PNGs sind pixelgleich mit ihren jeweiligen PPM-Framebuffern.
Das selbst erzeugte Testmesh nutzt eine violette Basisfarbe, Metallfaktor
0,2, Rauheit 0,8 und ein zusätzliches Emissiv. Die türkise Schichtfarbe
filtert die Basisfarbe. Der Smoke vergleicht die Darstellung mit der
bisherigen Geometrie ohne Materialien und mit deaktiviertem Cache.
Er prüft die Datei-Isolation und dass High nicht auf Standard zurückfällt.

![Importiertes Mesh-Material in der Editor-Vorschau](../images/tutorial/vfx-mesh-material-preview.png)

![Importiertes Mesh-Material im Editor-Spielmodus](../images/tutorial/vfx-mesh-material-play.png)

![Importiertes Mesh-Material im Standard-Player](../images/tutorial/vfx-mesh-material-standard.png)

![Importiertes Mesh-Material im High-Player](../images/tutorial/vfx-mesh-material-high.png)


## Base-Color-Bilder opaker Meshes (C.6.6d)

Ein opakes glTF-/GLB-Material kann zusätzlich sein importiertes
Base-Color-Bild anzeigen. Dazu die Datei wie zuvor als Mesh registrieren,
den Cache importieren und die Vorschau bzw. den Player mit
`--effect-cache` starten. Eingebettete Bilder verwenden dieselbe
Material-Pipeline; die Schichtfarbe, Leucht- und PBR-Faktoren bleiben
wirksam. Es werden nur die benötigten Base-Color-Bilder geladen, maximal
32 Bilder und 8 MiB RGBA8 je Mesh-Adapter (linear, Repeat, ohne Mipmaps).
Fehlende/zu große Bilder und Uploadfehler lassen das Mesh mit seinen
Materialfaktoren sichtbar. Weitere Materialbilder, Mask-/Blend-Modi und
Animationen sind noch nicht angebunden. Es wird keine neue Datei geschrieben.

Die folgenden Originalaufnahmen stammen aus dem
[PR-Testlauf 52866890944](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52866890944)
zu [PR #268](https://github.com/FuhMhanShu/FuhGameEngine/pull/268).
Alle vier PNGs sind pixelgleich mit ihren jeweiligen PPM-Framebuffern.
Das selbst erzeugte Testmesh verwendet zusätzlich ein eingebettetes
2 × 2 Pixel großes Base-Color-Bild. Gegenüber den Materialfaktoren allein
ist die Dreiecksfläche deutlich blau gefärbt. Der Smoke vergleicht dieselbe
Geometrie, dasselbe Rezept und dieselbe Kamera mit den Materialfaktoren
allein sowie ohne Cache; er prüft auch die Datei-Isolation und den
High-Renderer ohne Standard-Rückfall.

![Importiertes Base-Color-Bild in der Editor-Vorschau](../images/tutorial/vfx-mesh-texture-preview.png)

![Importiertes Base-Color-Bild im Editor-Spielmodus](../images/tutorial/vfx-mesh-texture-play.png)

![Importiertes Base-Color-Bild im Standard-Player](../images/tutorial/vfx-mesh-texture-standard.png)

![Importiertes Base-Color-Bild im High-Player](../images/tutorial/vfx-mesh-texture-high.png)


## Normalmaps opaker Meshes (C.6.6e)

Importiere ein glTF-/GLB-Mesh mit eingebettetem Normalbild und UVs wie oben
und starte die Vorschau oder den Player mit `--effect-cache`.
Die Normalmap beeinflusst die Beleuchtung, nicht die Geometrie oder
Kollision. Der vorhandene High-/Deferred-Renderer und ForwardLook mit
aktiviertem Relief können sie verwenden; ohne diese Fähigkeit bleibt das
Mesh wie zuvor sichtbar. Verwende die glTF-Standardstärke 1: andere Stärken
werden bis zur passenden Material-API nicht gebunden. Dreiecke brauchen
gültige, nicht degenerierte UV-Koordinaten; sonst bleibt die Karte aus.

Base-Color-Bilder und Normalmaps teilen sich dieselbe Grenze von 32 Bildern
und 8 MiB RGBA8. Das gleiche gepackte Bild wird nur einmal hochgeladen.
Bei fehlender oder fehlerhafter Karte bleibt die ursprüngliche Darstellung
mit den übrigen Materialfaktoren erhalten. Kein Schreiben an Projekt oder Cache.

Die folgenden Originalaufnahmen stammen aus dem
[PR-Testlauf 52898374563](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/52898374563)
zu [PR #272](https://github.com/FuhMhanShu/FuhGameEngine/pull/272).
Das Testmesh nutzt eine eingebettete 2 × 2 Pixel große Normalmap mit Stärke 1.
Alle vier Aufnahmen (Editor-Vorschau, Play, Standard und High) wurden
pixelgleich zu ihren jeweiligen PPM-Framebuffern geprüft. Vorschau und
Editor-Play sind in dieser Konfiguration pixelgleich zur Darstellung mit
Materialfaktoren allein; Standard und High zeigen eine geänderte Beleuchtung.
Der Smoke prüft außerdem die Sichtbarkeit gegenüber deaktiviertem Cache,
unveränderte Projektdateien und den High-Renderer ohne Standard-Rückfall.

![Importierte Normalmap im Standard-Player](../images/tutorial/vfx-mesh-normal-standard.png)

![Importierte Normalmap im High-Player](../images/tutorial/vfx-mesh-normal-high.png)


### Decal-Schichten im High-Player

Eine Decal-Schicht benötigt eine registrierte Bild-ID (`asset`).
Öffne unter **Effekte** ein Rezept, dann **Schichten verwalten**. Gib
eine freie Kennung ein, wähle unter **Decal: registriertes Bild wählen**
eine kompatible Bild-ID und klicke **+ Decal**. Die neue Schicht umfasst
die volle Rezeptdauer bei Größe 1. Die Anlage ist ein Undo-Schritt;
Rezept erst mit **Effekt speichern** auf die Platte schreiben.
Per MCP entspricht dies `effect_add_layer` mit `{"id":"mark","kind":"decal","asset":"spark"}`.

Die Originalbilder des Editor-Smokes zeigen den neuen Entwurf mit `new-mark` und
die gespeicherte Bild-ID `mark-blue` nach erneutem Öffnen.

![Neue Decal-Schicht mit gewählter Bild-ID](../images/tutorial/vfx-decal-create-draft.png)

![Neu geöffnete Decal-Schicht mit gespeicherter Bild-ID](../images/tutorial/vfx-decal-create-reopened.png)

Öffne eine bestehende Decal-Schicht unter **Effekte**, wähle **Asset wählen**,
markiere die gewünschte registrierte Bild-ID und klicke **Asset übernehmen**.
**Ohne Asset** ist hier deaktiviert: Eine Decal-Schicht braucht eine Textur.
Undo/Redo und explizites Speichern funktionieren wie bei anderen Schichten.
Die Auswahl importiert keine Dateien und aktualisiert keinen Cache;
nach einer gespeicherten Rezeptänderung den Import wie zuvor aktualisieren.
Editor Forward zeigt die Marke nicht; die Darstellung prüfst du im High-Player.

Die folgenden Originalbilder des Editor-Smokes zeigen die Auswahl von
`spark` und nach Speichern und erneutem Öffnen die zugewiesene Bild-ID
`mark-blue`. Die Forward-Vorschau zeigt dabei keine Decal-Projektion.

![Bild-ID für eine Decal-Schicht auswählen](../images/tutorial/vfx-decal-chooser.png)

![Gespeicherte Decal-Bild-ID nach erneutem Öffnen](../images/tutorial/vfx-decal-chooser-reopened.png)

Mit dem vorhandenen Rezeptfeld `size` bestimmst du die volle Seitenlänge
der Projektionsbox, mit RGB die Tönung und mit Alpha mal `intensity`
die Deckkraft (höchstens 1). Die Box folgt dem Effektursprung während
ihres Zeitfensters. Im Cache-Modus stehen im gemeinsamen Runtime-Adapter
höchstens 16 gültige Boxen je Frame mit geteilter, unveränderlicher
Textur-Lease bereit. Ohne Cache-Textur, bei Deckkraft null oder außerhalb
der Weltgrenze wird keine Box erzeugt.

Der opt-in-Kontextadapter kann die Boxen jetzt mit echten GPU-Texturen
aus demselben 16-Bilder-/32-MiB-Cache wie Partikel und Ribbons verbinden.
Fehlende oder überzählige Texturen ergeben keine Marke; beim nächsten
Schichtfenster kann die Textur neu ausgeliehen werden.
Im High-Player mit `--effect-cache` werden die Marken durch den bestehenden
G8-Deferred-Pass sichtbar, wenn eine empfangende Oberfläche mit einer
Material-ID ungleich 0 die Box schneidet. Der Grafikschalter für Partikel
(`--graphics particles=off`) schaltet auch Decals aus und gibt ihre Leases
frei. Beim Wiedereinschalten werden erst neue Schichtfenster ausgeliehen.
Standard-Player und Editor Forward überspringen die Marken ohne Upload;
die Spielphysik bleibt unverändert.

Der folgende echte High-Framebuffer-Smoke verwendet zwei Testflächen:
links Material-ID 1, rechts Material-ID 0. Ohne Marke sind beide gleich.
Bei aktiver Marke ändern sich ausschließlich Pixel der linken Fläche;
Stop und Grafikschalter stellen den Ausgangszustand wieder her.

![High-Testflächen ohne Decal](../images/tutorial/vfx-decal-high-off.png)

![High-Testflächen mit Decal auf dem linken Empfänger](../images/tutorial/vfx-decal-high.png)

Ein zusätzlicher Player-Smoke lädt die registrierte Bild-ID im Cache-Modus
und prüft eine gebundene Box in High, keine Box in Standard oder bei
abgeschaltetem Grafikschalter sowie unveränderte Projektdateien. In der
Player-Testszene bleiben die Pixel unverändert; die gezielte High-Testszene
oben belegt die sichtbare Projektion auf einen geeigneten Empfänger.
