# Pi-4-Hardwareprüfung (PI-1)

**Status:** Optional, **sehr niedrige Priorität** (18.12.2026), eventuell gestrichen. Der Pi 5 ist die ARM-Referenz ([Bericht](pi5.md)). Für den Pi 4 liegen keine Hardwaremessungen vor.

Auf einem Pi 4 mit Raspberry Pi OS 64 Bit Modell, RAM, OS, Kernel, Mesa-Version und die getesteten Git-Revisionen dokumentieren. Mit Release-Einstellungen die Unit-Tests ausführen. Den Weltgenerator für Seed 42 dreimal messen und Median sowie Hash mit dem CI-Referenzlauf vergleichen.

Anschließend den tatsächlich erhaltenen GL-Kontext und die Fähigkeiten über FuhGLCore protokollieren (GL-/GLSL-Version, Renderer, RGBA16F-Renderziel, Instancing, Sampler, Timer und Texturkompression). Für Triangle, Showcase und Shadows jeweils Backend, Auflösung und Ergebnis festhalten. Auf dieser Grundlage E-11 entscheiden. Pi-5-Messungen werden getrennt geführt.
