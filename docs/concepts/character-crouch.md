# Ducken: Kollisionsgrundlage (FPS-01D.1)

Ein Controller kann pro Tick aus dem stehenden Basiscontroller eine niedrigere
und langsamere Kopie ableiten (`forCrouch(true)`). Standard:
65 % Stehhöhe, 55 % Gehgeschwindigkeit. Radius und Fußpunkt ändern sich
nicht; die Höhe unterschreitet nie den Kapseldurchmesser. Die Stufenhöhe
wird auf höchstens die halbe aktuelle Körperhöhe begrenzt.

`PlayObjects::canOccupyPlayer` fragt die tatsächliche, gewünschte Körperform
am unveränderten Fußpunkt ab. Je nach Build nutzt sie die bestehende
CPU-Kollisionsprüfung oder den synchronisierten nativen Solver und seine
vorhandene strikte Kapsel-Overlap-Abfrage. Die eigene Spielerform ist wie
bei der Bewegung ausgeschlossen. Nicht geladene Bereiche oder Fehler der
nativen Spiegelung geben keine Freigabe. Die Abfrage bewegt die Figur nicht.

Der Aufrufer wechselt die Körperform erst nach positiver Abfrage; unter
einer zu niedrigen Decke bleibt die kleine Form aktiv. Der vorhandene
`tickPlayer` verwendet dieselbe Form für Bewegung, native dynamische
Spielerform, Schieben und Trigger. Keine zweite Physikimplementierung.

## Abnahme und Grenzen

`physics_character_controller` prüft die Maße, Geschwindigkeiten, Kopf-
Freiheit, Durchgang sowie die Rückkehr zur stehenden Kapsel; der gemeinsame
Runtime-Pfad erzeugt dabei die passende Spielerform. In Builds mit nativer
Physik wird deren existierende Overlap-Abfrage genutzt.

Dies ist noch **keine fertige Ducken-Steuerung**. Die Auswahl der aktuellen
Haltung, Taste, Kamera, Spielstandskompatibilität, Teleport und Editor-
Eingabe werden getrennt angebunden. Ein Spiel darf nie im niedrigen Zustand
speichern, wenn sein Ladepfad die Haltung nicht wiederherstellt.

Routineänderung: Parameterwahl plus bestehende Kollisionsabfragen. Keine
neue Physiktechnik, neuen Abhängigkeiten oder fremden Spielinhalte.

Sprint-Grundlage: [PR #302](https://github.com/FuhMhanShu/FuhGameEngine/pull/302) ist gemerged; die CI dieses PRs prüft jetzt auch die relative Maussteuerung aus PR #300 im gemeinsamen Hauptzweig.
