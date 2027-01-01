# Relative Maussteuerung (FPS-01B)

Der Player nutzt `Window::setPointerLocked` und relative Deltas aus
FuhGLCore, ohne die Kamera-Mathematik zu ändern.

- In der Ego-Kamera (Startmodus `eyes` oder C bis „eyes“) startet ein
  bewusster Linksklick auf die freie Spielwelt die Maus-Fixierung. Der
  Cursor verschwindet und die Kamera dreht sich ohne Bildschirmrand.
- Escape öffnet wie zuvor das Pausenmenü. Die Fixierung endet auch beim
  Kamerawechsel, Fokusverlust, Spielende, Levelwechsel, Dialog/Inventar,
  Zwischenszene oder Wechsel zum Gamepad. Sie wird nie automatisch
  zurückgeholt. Ein neuer Linksklick beginnt sie wieder.
- Die erste absolute Mausposition nach Freigabe ist nur eine neue
  Ausgangsposition; gehaltene Bewegungs- und Interaktionseingaben werden
  beim Freigeben zurückgesetzt.
- Hinter-/Draufsicht, Strategieansicht und Headless-Smokes verwenden
  weiterhin die bisherige Eingabe. EGL/Wayland/Browser lehnen die
  Fixierung ab und behalten ihren absoluten Mauszeiger.
- Es sind logische relative Deltas, keine garantierten rohen Hardwarewerte.
  X11/Win32 zentrieren je Event-Poll, Cocoa liefert native Deltas.
  Details: [FuhGLCore PR #87](https://github.com/FuhMhanShu/FuhGLCore/pull/87).

## Native Primäraktion

Ein Spielmodul kann eine Entity mit `runtime::PointerCommands{true}`
anlegen. Nach bereits erfolgreicher Fixierung meldet die Engine einen
weiteren Linksklick als `runtime::Command{"pointer.primary"}` im nächsten
Fixed-Tick. Der erste Fang-Klick, Freigabe und Wiederholungsereignisse
lösen nichts aus; bei Fokusverlust werden wartende Aktionen verworfen.
Mehrere Klicks zwischen zwei Ticks sind eine Aktion. Andere Ansichten
und nicht optierende Module bleiben unverändert. Das Modul entscheidet
selbst, welche Aktion es ausführt, und entfernt die Command-Entity.

`--pick pointer:primary` ist der gezielte Headless-Test im Augenmodus,
nur für optierende Module, ohne Fenster-Fixierung. Auf Systemen ohne
Mausfang bleibt die bisherige Tastaturbedienung verfügbar. Die echte
Hardwareeingabe bleibt eine separate Abnahme.

## Test und Herkunft

`player_mouse_look_test` prüft alle Kombinationen der Freigabepolitik und
die Übergänge einschließlich Neuberechnung der absoluten Ausgangsposition.
Core prüft die inaktive API und den echten X11-Capture unter Xvfb; die
Windows/macOS/ARM/Web-CI des Core-PRs ist grün. Der Engine-Pakettest prüft
den neuen Pin. Manuelle Mausbewegung auf echter Windows-/macOS-Hardware
bleibt eine separate Abnahme.

Routineänderung per vorhandener OS-Eingabe und Kamera-API, keine neue
Grafik-/Physiktechnik, keine neuen externen Inhalte oder Abhängigkeiten.
Kommerzielle Rechteprüfung der Gesamtversion bleibt separat.
