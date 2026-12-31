# Tutorial 47: Eine Quest mit Bedingungen bauen

Du baust eine Quest, die abhängig von einer Bedingung unterschiedliche
Wege nimmt. Du brauchst keine Skriptsprache und kein eigenes natives Modul.

## Vorbereitung

Öffne eine **Kopie** eines gespeicherten Spielprojekts mit Spieldefinition,
zum Beispiel `examples/castle_quest`. Beende eine eventuell laufende
Play-Sitzung. Öffne rechts den Reiter **Quests**.

## 1. Neue Quest und drei Wege

1. Gib im Feld „Neue Quest-ID“ `zugang-pruefen` ein.
2. Klicke **Quest anlegen**. Der Editor erzeugt Start und Complete
   und speichert die Asset-Registrierung.
3. Markiere in „Verbindungen“ die Verbindung vom Start zum Ende.
4. Klicke **+ Guard**. Der Editor fügt einen Guard samt drei Ausgängen ein.
   Der bestehende Zielknoten bleibt am true-Ausgang angeschlossen.

| Ausgang | Bedeutung | Standardziel |
| --- | --- | --- |
| true | Bedingung erfüllt | Bisheriges Ziel (Complete) |
| false | Bedingung nicht erfüllt | Fail |
| error | Fehler, z. B. falscher Datentyp | Cancel |

Ein fehlender Wert ist nicht automatisch falsch: Der Guard wartet dann
bis zum nächsten zulässigen Simulationstick. Fail und Cancel betreffen
die Quest, nicht das ganze Spiel.

## 2. Die erste Bedingung ändern

Markiere `guard-1` in der Knotenliste und klicke **Bedingung öffnen**.
Der Baum enthält zunächst einen Vergleich `true == true`.

- Wähle im Typfeld `integer`.
- Wähle den Operator `ge` (größer oder gleich).
- Gib links `7` und rechts `5` ein.
- Klicke **Bedingung übernehmen**.

Der Vergleich ist wahr. Mit dem linken Wert `3` würde er falsch.
Du kannst so den Ablauf ausprobieren, ohne eine Weltvariable zu benötigen.

## 3. Bedingungen kombinieren

Markiere den Vergleich oben im Baum und klicke **UND bilden**.
Der vorhandene Vergleich bleibt erhalten; ein neues Vergleichsblatt
kommt hinzu. Markiere das zweite Blatt und setze es auf
`boolean`, `eq`, links `true`, rechts `true`.
Beide Bedingungen müssen nun wahr sein.

Mit **ODER bilden** genügt eine wahre Bedingung. **NICHT** kehrt nur
wahr/falsch um. Mit **+ Kind** ergänzt du ein Blatt in UND/ODER;
**Kind entfernen** löscht ein ausgewähltes Kind, sofern mindestens
eines übrig bleibt. **Als Vergleich** und **Als Status** ersetzen
den ausgewählten Teilbaum ausdrücklich.

## 4. Tatsächlichen Spielzustand prüfen (optional)

Wenn dein Spiel eine narrative Integer-Faktadresse für Reputation
bereitstellt, kannst du statt des linken Literals diese Adresse eingeben:

```text
fact:narrative|integer|game|||||reputation
```

Der rechte Operand bleibt `5`, der Typ `integer`, der Operator `ge`.
Das Beispiel setzt eine entsprechende Faktdefinition und einen
Wert voraus; es erzeugt weder eine Variable noch ändert es deren Wert.
Wenn dein Spiel diesen Fakt nicht bereitstellt, bleibe für den ersten
Test bei den Konstanten.

Die Reihenfolge der acht Adressfelder lautet Namespace, Query, Scope-Kind,
ID, Level, Placement, Owner, Subject. Leere Felder bleiben erhalten.
Für ein **Status**-Blatt gib die Faktadresse ein und wähle den erwarteten
Status, z. B. `unknown`. Mit Statusprüfungen unterscheidest du explizit
fehlende Fakten von normaler Auswertung.

## 5. Prüfen, speichern und erneut öffnen

- **Bedingung Undo** nimmt eine Änderung zurück; **Bedingung Redo**
  stellt sie wieder her.
- **Guard prüfen** validiert die gesamte Quest.
- **Guard speichern** schreibt die Quest-Datei.
- **Zurück zu Quests** zeigt die Verbindungen wieder an. Schließe und
  öffne die Quest erneut, um die gespeicherte Struktur zu kontrollieren.

Optional für Entwickler: starte die gespeicherte Quest im Player
mit `fuhgame_player PROJECT --quest zugang-pruefen --once --ticks 60`.
Ersetze PROJECT durch deinen Projektordner. Der Diagnoseaufruf startet
eine Quest explizit und meldet Tick und Instanzzahl; ein Neustart
erzeugt eine neue Laufzeitinstanz.

## Screenshots und nächste Schritte

Der automatisierte GUI-Smoke `quest-condition-inspector` führt die
Bedienung mit Maus und Tastatur aus und erzeugt eine echte Editor-Aufnahme
im GitHub-Actions-Artefakt `editor-screenshots`. Öffne dafür den aktuellen
CI-Lauf des Pull Requests und lade das Artefakt nach erfolgreichem Lauf
herunter. Eine bereits abgenommene Repo-Screenshot-Datei liegt für diese
neue Ansicht noch nicht vor.

Native Prädikate sind im Baum sichtbar; die schema-gestützte Bearbeitung
und eine komfortablere Faktadress-Auswahl folgen in QE-04C.3.2.
Konsequenzen, die Weltzustand verändern, folgen in späteren Roadmap-Phasen.

Weiter: [Technisches Konzept](../concepts/conditions.md) ·
[Quest-Graph](../concepts/quest-graph.md) · [Tutorial-Übersicht](../README.md)
