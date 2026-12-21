# Tutorial 32: Effekte mehrfach starten

Öffne die VFX-Werkstatt aus [Tutorial 29](29-effekte-ausprobieren.md).
Starte im Editor **Spielen** und löse Funken und Magie aus. Stoppe beide
Effekte und starte sie erneut. Die alten Teilchen verschwinden sofort. Die
neuen Effekte starten ohne Reste, obwohl die Engine ihre vorbereiteten
Grafikressourcen wiederverwendet.

Die Rezepte bleiben unverändert. Auch die Logik des Spiels läuft unabhängig
davon, ob ein Partikelsystem verfügbar ist.

## Für Entwickler: Wiederverwendung prüfen

```sh
./build/fuhgame_player examples/vfx_demo --effect-replay --effect embers -1.6 0.55 -5 --effect magic 1.6 0.55 -5 --screenshot build/vfx-reuse-player.ppm
```

Der einmalige Diagnosemodus startet die beiden Effekte, simuliert sie eine
Sekunde, stoppt sie und startet sie erneut vor der üblichen Player-Vorschau.
Die Diagnose erwartet zwei erstellte und zwei wiederverwendete Systeme; die
Spielsimulation wird nicht doppelt vorgerückt.

`effect_render_smoke` prüft die tatsächlichen Framebuffer vor und nach Reset,
identisches Replay an einer Loop-Grenze, das gemeinsame Budget und Freigabe.
Der CI-Editor-Smoke prüft zusätzlich echte Player- und Editor-Bilder nach
Stop und Neustart. Die folgenden Originalbilder stammen aus dem erfolgreichen
[CI-Lauf 50864149942](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/50864149942)
mit realen Framebuffer-Readbacks nach der Wiederverwendung.

![Player: Funken und Magie nach erneuter Verwendung der Partikelsysteme](../images/tutorial/vfx-reuse-player.png)

![Editor: pausierte Play-Vorschau nach Stop und Neustart der Effekte](../images/tutorial/vfx-reuse-editor.png)

Maximal 16 Systeme zu je 4096 Partikelplätzen bleiben pro Renderer
reserviert. Weitere Schichten warten; sie ändern keine Spielregeln.
Der Cache ist an den aktuellen Grafikkontext gebunden und wird beim
Kontextabbau freigegeben. Messwerte und Qualitätsprofile folgen in VFX-E.

[Technik und Grenzen](../concepts/effect-definition.md#wiederverwendbare-partikelsysteme-vfx-a6)
