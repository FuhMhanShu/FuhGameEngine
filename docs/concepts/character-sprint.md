# Sprinten (FPS-01C)

Die kinematische Figur behält ihre vorhandene Form, Kollisionsprüfung, Schwerkraft,
Sprunghöhe und festen Simulationsschritte. Sprinten wählt lediglich eine andere
horizontale Laufgeschwindigkeit für den aktuellen Tick.

- `physics::CharacterSettings::sprintMultiplier` ist standardmäßig 1,5, zulässig
  1 bis 3 (endlich). Der Basiscontroller bleibt unverändert.
- `CharacterController::forSprint(bool)` liefert eine Controller-Kopie für genau
  diesen Tick; immer vom Basiscontroller ableiten, nicht erneut von einer Kopie.
- `runtime::PlayInput::sprint` ist ein gehaltenes, kein einmaliges Signal.
  Default `false`. `PlaySession::step` verwendet dieselbe Kopie für Bewegung,
  Schieben und bewegte Auflagen; Größe und Interaktionsreichweiten bleiben gleich.
- Im Player: Shift links/rechts halten in der Ego-Kamera. Andere Kameramodi und
  die bisherigen Headless-Smokes laufen unverändert. Pause, Zwischenszenen und
  Freigabe der relativen Mauseingabe löschen die Sprint-Tastenzustände.
- Diagonale Geschwindigkeit wird wie bisher normiert. Kein Ausdauerwert,
  keine besondere Animation, kein Sprint-Zustand im Savegame. Ducken kommt
  getrennt, weil dazu die tatsächliche Kollisionsform und Kopf-Freiheit
  geprüft werden müssen.

## Abnahme

`physics_character_controller` prüft Basis-/Sprintdistanz, Diagonalen,
Loslassen, Konfigurationsgrenzen und dünne Wand. Bei verfügbarer nativer
Physik werden die gleichen Geschwindigkeits- und Kollisionsregeln getestet.
Keine neue Physikmethode oder Fremdassets: nur Auswahl des vorhandenen
Controllers mit geänderter Laufgeschwindigkeit.
