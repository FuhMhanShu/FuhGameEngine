# Referenzprojekte und Genre-Abnahme

**Geplant:** kleine, eigenständige Originalprojekte als Nachweis der Engine-API,
nicht als Einschränkung auf ein Genre.

## A – begehbare Seed-Welt

Die vorhandene `fuhgame_hello_world`- und `fuhgame_walk_world`-Demo sind die
technische Basis. M2 prüft Terrain, statische Kollision, Streaming, Bewegung,
Kamera und eine Figur. Später können optional Wetter, Tiere, NPCs und
Gameplay-Simulation aktiviert werden. Diese Demo prüft besonders ARM und
Datenbudgets, nicht den kompletten Editor.

## B – isometrisches Dungeon-Action-RPG

Ein kleines originales Hack-and-Slay-Spiel prüft den vollständigen
Authoring-Workflow. Die Darstellung, Figuren, Namen, Texte, Level und Regeln
sind eigenständig. Es verwendet die Engine-Module, keine Änderung am Kern.

| Etappe | Spielbares Ergebnis |
| --- | --- |
| M3 | Projekt, manuell platzierte Raumteile, reproduzierbarer Dungeon aus Raum-/Portaldaten, Spawn, Startlevel, Play/Stop |
| M4 | Iso-Kamera, Eingabeaktionen, Spielerbewegung, Kollision, Trigger/Tür |
| M5 | Visuelle Logik für Schalter, Tür, Trap und Timer, Headless-Graph-Test |
| M6 | Klick auf Boden erzeugt Pfad, Hindernisse/Portale, NPC-Patrouille und Verfolgung |
| M7 | Idle/Walk/Attack-Graph, Treffer-Marker, Partikel/Sound, HUD und Minimap |
| M8 | Fähigkeiten mit Cooldown/Kosten, Gegnergruppen, Kampf, Loot, Inventar/Ausrüstung, XP und eigener Bossraum |
| M9 | Spielstand inklusive Dungeon-Seed/Version, Overrides, Fortschritt, Inventar; Koop optional |
| M10 | Spiel aus Editor exportieren, ohne Editor starten, Tier-L/M-Benchmark |

Besondere technische Anforderungen: Dungeon-Grundriss und Raum-Verbindungen
deterministisch erzeugen, Kollision und Navmesh aus derselben Geometrie ableiten,
Spawn-/Exit-Punkte validieren, reproduzierbare Beute mit separatem RNG-Stream,
UI-Datenbindung und Dateneditor statt C++-Neubau für jede Fähigkeit. Ein Autor
soll handgebaute Räume, modulare Generator-Räume und besondere Räume kombinieren.

## C – VFX-Werkstatt

`examples/vfx_demo` ist ein kleines originales Testprojekt mit sechs frei
platzierbaren Rezepten (warme Glut, kalter magischer Funkenstrom, Lagerfeuer
mit Rauch, Regenschauer, räumliches Feuer und heiße Luft).
Die [Anleitung](tutorials/29-effekte-ausprobieren.md) zeigt die temporäre
Auslösung in Player und Editor sowie reale Framebuffer-Bilder.
[Tutorial 30](tutorials/30-feuer-rauch-regen.md) zeigt zusätzliche Emitterparameter.
Keine Genre- oder Levelpfad-Vorgabe für eigene Effekte.

## D – Eigenständiges Tower-Defense-Spiel (TD-01–TD-08)

Ein separates Originalspiel erprobt die externe SDK-Schnittstelle, freie
strategische Kamera, Wege, Laufzeitobjekte, Angriffssysteme, Bauplatzierung,
interaktive UI, Effekte und größere Entity-Gruppen. TD-01A liefert dafür einen
eigenständig verlinkten Headless-Host-Nachweis; das eigentliche Spiel und seine
konkreten Regeln bleiben bewusst außerhalb dieses Engine-Repositories.
[Roadmap und Abnahmepakete](roadmap.md).

## E – Narrative Workflows (QE-16, geplant)

[Call of the Vogt](https://github.com/FuhMhanShu/FuhTowerDefense) ist das
Vogtland-Action-RPG mit Tower Defense unter dem Repository-Namen
FuhTowerDefense. Es liefert zwei Szenarien: Kampagnen-Nebenquest mit
verzweigter Dialogentscheidung und dauerhafter Folge über Levelwechsel;
Endlos-/TD-Modus mit Wellenentscheidung ohne Dialogpflicht. Weil beide
Szenarien dasselbe Spiel sind, kommt ein unabhängiges neutrales
SDK-Beispiel (z. B. Werkstatt/Transport) mit anderen Events und Actions
hinzu. Nur dieses getrennte Beispiel belegt zusätzlich, dass die API
nicht an dieses Genre oder seine Module gebunden ist.

Die bestehenden Story-, Reise-, Wellen- und Save-Tests bleiben
Regressionskriterien. Keine Spielregeln/-texte/-assets in die Engine;
ein gemeinsamer Graph-Kern, dieselben Schemas und dieselbe
Save-/Event-Semantik. Details und Abnahmen:
[QE-Konzept](concepts/quest-system.md#4-referenzabnahme-tatsächlich-vorhandenes-spiel)
und [QE-Roadmap](roadmap.md#qe).

## Weitere Genre-Proben

| Probe | Prüfung |
| --- | --- |
| Shooter | Kamera, Zieleingabe, Waffen/Zielabfragen, Treffer, Effekte |
| Adventure | Interaktionen, Dialoggraph, Inventar, Rätsel-/Questzustand, Sequencer |
| Aufbaustrategie | Objektauswahl, Befehle, Bauplatzierung, Ressourcen/Ticks, Massen-Entities |
| Plattformspiel (optionale Erweiterung) | Kamera-Rig, Sprung-/Bewegungscontroller, Trigger und handgebaute Levels |

Für jedes Genre bleiben Module opt-in. Die vollständige Abnahme M10 verlangt
reproduzierbare Runs der vier ursprünglichen Zielgenres, auf Tier M und L
soweit die Hardware verfügbar ist. Pi 5 ist derzeit der reale ARM-Prüfstand;
Pi 4 ist optional (sehr niedrige Priorität) und kein Abnahmepunkt.

Siehe [M3–M10 Roadmap](roadmap.md) und [Genre-Anforderungen](requirements.md#615-genre-bausteine).
