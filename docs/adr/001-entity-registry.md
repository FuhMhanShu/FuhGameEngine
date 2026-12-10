# ADR 001 – Gameplay-ECS mit Szenen-Anbindung

**Status:** Angenommen, 10. Dezember 2026.
**Bezug:** E-1, RT-7, SYS-1 bis SYS-3.

## Entscheidung

Gameplay-Komponenten leben in typisierten Sparse Sets. Die Registry erzeugt
lokale Handles aus Index und Generation; ein erschöpfter Generationszähler
legt den Slot still, anstatt alte Handles wieder gültig zu machen. Dichte
Komponentenspeicher unterstützen auch verschiebbare, besitzende Komponenten.
Abfragen starten im kleinsten beteiligten Speicher. Strukturänderungen während
einer Abfrage werden abgelehnt; Systeme können sie zwischen Abfragen durchführen.

Der `SystemSchedule` führt Fixed-, Variable- und Render-Sync-Systeme seriell,
explizit geordnet aus. Komponenten-Zugriffsdeklarationen sind Metadaten für das
spätere Debug-Overlay und die Planung von Jobs, keine parallele Ausführung.

Die Hierarchie und der kanonische lokale Transform bleiben ausschließlich im
FuhGlGraphics-`scene::Node`. `SceneBinding` ist ein schwacher Lebensdauer-Handle;
der Node trägt nur einen Marker, keine Gameplay-Daten. Die Adapter-Synchronisation
am Struktur-/Frame-Rand entfernt auch verschachtelte Nodes und deren Entities.
Ein abgetrennter, extern besessener Teilbaum bleibt im Besitz seines Aufrufers;
seine Bindings werden ungültig. Aus vorherigen und aktuellen TRS-Samples kann
Gamecode direkt in den Node interpolieren, ohne einen zweiten Baum aufzubauen.

## Prüfung und Grenzen

`entity_registry`, `entity_scene_binding` und `entity_system_schedule` laufen
GL-frei in der Unit-CI. Die 100.000-Entity-Abfrage misst drei Komponenten und
prüft das Ergebnis; Timing auf gemeinsam genutzten Runnern ist informativ.
Registry und Szenenadapter werden vom Gameplay-/Szenen-Thread benutzt. Stabile
Handles sind keine Generalisierung auf Assets oder Audio und die spätere
Parallelisierung benötigt einen separaten Job-Scheduler.
