# Tutorial 27: Dein Spiel weitergeben

Dein Spiel ist fertig, und Freunde sollen es spielen – ohne Editor und ohne den Quellcode.
Der Editor packt dafür alles Nötige in **einen Ordner**. Fachwort: *Export*.

![Der Knopf „Weitergeben“ und die Meldung danach](../images/tutorial/weitergeben.png)

## So geht's

1. Öffne dein Projekt im Editor.
2. Klick oben auf **Weitergeben**.
3. Der Editor speichert, falls nötig, und legt neben deinem Projektordner einen neuen Ordner
   an: aus `meinspiel` wird `meinspiel-spiel` (gibt es den schon, dann `meinspiel-spiel-2` …).
4. Unten bei **Meldungen** steht, wo der Ordner liegt.

Gib den **ganzen Ordner** weiter, zum Beispiel als ZIP-Datei.

## Was im Ordner liegt

| Datei / Ordner | Wofür |
| --- | --- |
| `start.sh` | Startet das Spiel unter Linux und macOS |
| `start.bat` | Startet das Spiel unter Windows |
| `fuhgame_player` | Das Spielprogramm |
| `game/` | Dein Spiel: `project.json`, alle Level, `game.json` und alle Bausteine und Klänge aus dem Projekt |
| `LIESMICH.txt` | Steuerung, wo Spielstände liegen, und wer mitgewirkt hat |
| `licenses/` | Die Lizenztexte der Engine und der Bibliotheken |

Nur die Dateien, die dein Projekt wirklich benutzt, kommen mit. Notizen oder alte Dateien im
Projektordner bleiben draußen. Zu Höhenkarten kommen ihre Begleitdatei (`<name>.json`) und
Hinweisdateien aus demselben Ordner (`README`, `LICENSE`, `CREDITS`, …) mit.

Wer den Ordner bekommt, startet `start.sh` oder `start.bat` – oder einfach `fuhgame_player`
direkt: Ohne Angabe nimmt der Player den Ordner `game/` neben sich. Das Spiel beginnt mit dem
Startbild ([Tutorial 3](03-spielen.md#ohne-editor-spielen)): dein Spielname, die Knöpfe und
die Zeile „Powered by FuhGameEngine by FuhMhanShu“.

## Wichtig

- Der Spielordner braucht dasselbe Betriebssystem wie dein Editor: Exportierst du unter Linux,
  läuft er unter Linux. Für Windows exportierst du mit dem Editor unter Windows.
- Der Rechner braucht OpenGL 3.1 oder neuer.
- `licenses/` und der Abschnitt „Mitwirkende und Lizenzen“ in `LIESMICH.txt` müssen dabei
  bleiben. Darin steht „Powered by FuhGameEngine by FuhMhanShu“ mit dem Link zur Engine.
- Verschenken darfst du dein Spiel. Willst du damit Geld verdienen, brauchst du vorher eine
  kostenpflichtige Lizenz: [Wer darf was?](../../LICENSING.md)

## Für Profis

Derselbe Export als Befehl (Konsole oder KI-Helfer):

```text
project_export {"folder":"/home/ich/spiele/nachtwache"}
```

- `folder` muss ein **vollständiger Pfad** sein, neu oder leer, und **außerhalb** des
  Projektordners liegen.
- Gibt es ungespeicherte Änderungen, lehnt der Befehl ab: erst `project_save`.
- Die Antwort nennt den Ordner, die kopierten Spieldateien (`gameFiles`) und die Größe (`bytes`).
- Schlägt etwas fehl (zum Beispiel eine fehlende Datei), entfernt der Editor den halb
  geschriebenen Ordner wieder. Am Ende lädt er die Kopie zur Probe.

**Weiter:** [Tutorial 28: Mehrere Level, Gegenstände und Leben](28-mehrere-level.md) ·
**Zurück:** [Alle Tutorials](../README.md)
