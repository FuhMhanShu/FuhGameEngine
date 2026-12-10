# ADR 002 – Erste kinematische Bewegung und Kollision

**Status:** Angenommen, 10. Dezember 2026.
**Bezug:** PHY-1, PHY-2, PHY-4, PHY-6, PHY-13; M2-Grundlage (keine endgültige Rigid-Body-Entscheidung E-2).

## Entscheidung

Der erste spielbare Pfad arbeitet GL-frei auf der vorhandenen `GeneratedWorld`.
`CollisionWorld` referenziert die unveränderte Heightmap und verwendet
`heightAt` direkt; Steigung und Wassertiefe werden aus denselben Daten abgeleitet.
Außerhalb der Welt ist kein Terrain vorhanden: der Controller lässt dort keine
horizontale Bewegung zu. Die Kollision hängt nicht vom LOD der sichtbaren
Mesh-Daten ab. Physik- und Renderhöhe können bei groben Terrain-LODs abweichen.

Statische AABBs sind die erste Hindernisform. Segmentabfragen sind gegen Boxen
exakt (Slab-Test, Layer-Masken); kurze Terrainabfragen werden entlang des
Heightfields abgetastet und bis zum ersten gefundenen Übergang verfeinert.
Der Character Controller arbeitet mit Füßen, aufrechter Kapsel-Hüllbox,
Gravitation, begrenzten Subschritten, separaten Horizontalachsen, Stufen,
Bodenhaftung und Sprung/Decken-Kontakten. Die Third-Person-Kamera verkürzt bei
einem Hindernis entlang ihrer Blickstrecke den Kameraabstand. Kein zweiter
Szenengraph: `Motion` speichert nur Geschwindigkeit und Bodenkontakt, die
Position wird pro Tick direkt aus dem gebundenen Node übernommen und dorthin
geschrieben. Die bisherige Frei-Kamera-Demo bleibt unverändert.

## Tests

`physics_character_controller` prüft Terrainhöhen, Schichtfilter, Raycasts,
Wände, Treppen, Decken, Hanggrenzen, Sprünge, Weltgrenze, Kamerahindernisse und
identische Bewegung bei 30/60/144 FPS. `fuhgame_walk_world --seed 42 --once`
führt den Fixed-Step-Pfad aus, bewegt einen gebundenen Platzhalter und prüft
separat, dass Szene und Spielermesh Tiefenwerte in das EGL-Framebuffer schreiben.
Der Ubuntu-Job erzwingt GL 3.1/GLSL 1.40 über Mesa; das ist kein Pi-Hardwaretest.

## Offene Erweiterungen

- Kein exakter Kapselsweep: die konservative Hüllbox kann schmale Ecken zu früh blockieren.
- Lineare Box-Abfragen; es fehlen Broadphase, Dreiecksnetze und Chunk-Lebenszyklus.
- Keine Haus-/Brücken-Mesh-Kollision, bewegten Plattformen, Schwimmen oder Hangrutschen.
- Kein animierter Charakter, keine Kamerafeder oder Sphären-Kamerakollision.
- Keine Tier-L-Framerate-Abnahme; echte Pi-4-Messwerte bleiben offen.
