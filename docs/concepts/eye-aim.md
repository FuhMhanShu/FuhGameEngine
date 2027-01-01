# Blickabfrage für native Spielmodule (FPS-02B)

Ein Modul kann eine Entity mit `runtime::EyeAim{range}` anlegen. Der
Desktop-Player schreibt vor dem nativen Fixed-Step die aktuelle
`EyeAimSample`: Ursprung und normierte Blickrichtung des Augenmodus,
Entfernung und Punkt des ersten Treffers, optional die stabile NPC-ID.
Das Modul entscheidet selbst, ob es einen Treffer beispielsweise über
`runtime::Strike` auswertet. Die Engine enthält keine Spielgeräte,
Werte, Gegnerdesigns oder Schadensregeln.

- Bereich: mehr als 0 bis 200 m; 0 deaktiviert die Abfrage. Ungültige
  Eingangswerte ergeben eine ungültige Probe.
- Derselbe `PlayObjects::raycast` wie beim Kamerakollisionspfad begrenzt
  den Strahl an Wänden, Gelände und Körpern; die Player-Kapsel bleibt außen
  vor. Native und Legacy-Backend verwenden ihre bisherigen Formen.
- Lebende, nicht besiegte NPCs liefern ihre konservative AABB aus
  Standpunkt, Durchmesser und Höhe. Das vorhandene
  `fuhglgraphics::scene::rayIntersectAabb` liefert die Eintrittsentfernung.
  Der nächste Treffer gewinnt, Geometrie vor NPC bei Gleichstand;
  gleiche NPC-Treffer sind nach ID stabil. Keine Körperteil-/Mesh-Treffer.
- Kein Treffer: `valid=true`, leere ID, `world=false`, Punkt am Reichweitenende.
  Keine aktive Abfrage oder anderer Kameramodus: `valid=false`.
- Die erste Probe steht ab dem auf die Anlage der Entity folgenden Tick
  bereit. Der Modul-Readout kann die Werte für automatisierte Tests ausgeben.
  Nicht serialisieren oder über Ticks/Levelwechsel hinweg als Treffer verwenden.
- Aktuell Desktop-Player einschließlich `--pick`/Headless-Smoketest.
  Der Editor-PlaySession ohne Augenrig liefert keine Probe. Eingabe-
  Dispatch und visuelle Trefferrückmeldung sind getrennte Schritte.

## Nachweis und Herkunft

`runtime_eye_aim` prüft die reine CPU-Abfrage: normierte Richtung, Reichweite,
Verdeckung und Vordergrundtreffer, stabile Tie-Breaks, Fehlschuss, Pitch,
ungültige Werte. Die tatsächliche NPC- und Kollisionsintegration wird
mit einem Spiel-Player-Smoke zusätzlich geprüft. Wiederverwendung
vorhandener Engine-/Grafikabfragen; kein neues Raycast-Verfahren,
keine fremden Assets oder Abhängigkeiten. Kommerzielle Freigabe offen.
