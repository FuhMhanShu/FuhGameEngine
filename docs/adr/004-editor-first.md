# ADR 004 – Universelle Engine und früher FuhGameEditor

**Status:** Angenommen als Entwicklungsrichtung, 10.12.2026.
**Bezug:** P9, P11, P12, E-8, E-13, ED-1–ED-18, GP-11–GP-13, GEN-R6–GEN-R9.

## Ausgangslage

Die bisherige Planung priorisierte eine offene Seed-Welt und verschob
den Spiel-Editor nach M5; visuelles Scripting war ausgeschlossen.
Der Maintainer möchte eine allgemeine Spieleentwicklungsumgebung, auch
für ein eigenständiges isometrisches Action-RPG.

## Entscheidung

FuhGameEditor wird ab M3 entwickelt, mit einem kleinen durchgängigen
Projekt-/Asset-/Level-/Prefab-/Play-Workflow. Der bestehende FuhGlGraphics-Editor
liefert UI, Szene, Gizmos, Commands und Assets; kein Fork, kein zweiter
Szenengraph. FuhGameEditor ergänzt Gameplay-Schemas, Projektmanagement und
Fach-Editoren. Der Player hängt nicht vom Editor ab.
Handgebaute, generierte und hybride Levels sind gleichrangig.
Die visuelle Logik folgt in M5 als typisierte, Headless-taugliche Runtime.
Genre-Bausteine bleiben optional; der Kern legt keine Spielregeln fest.

## Folgen und Prüfung

Die Roadmap verlängert sich bis M10; bestehende Anforderungs-IDs bleiben
erhalten. Ab M3 gehören für konfigurierbare Systeme Schema, Validierung
und Editor-Bedienung zum Lieferumfang. Eine Seed-Welt und ein originales
Dungeon-Action-RPG prüfen unterschiedlichste Funktionen. Andere Genres
erhalten kleine eigene Abnahmeszenen. Die bestehenden Lizenz- und
Hardwarevorgaben ändern sich nicht; Pi 4 bleibt offen. Der Editor selbst
ist noch nicht implementiert.
