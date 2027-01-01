# Quest-Editor: Graph, Formulare, Testlauf (QE-11 bis QE-14)

Zum Mitmachen: [Tutorial 50](../tutorials/50-quest-graph.md). Was die Knoten tun: [Quests im laufenden Spiel](quest-ablauf.md).

Oberfläche und MCP benutzen dieselben Befehle. Es gibt keinen Weg, der nur mit der Maus geht.

## Bausteine

| Datei | Aufgabe |
| --- | --- |
| `editor/quest_authoring.hpp` | geführte Änderungen, Formulare, Anordnung, Warnungen; ohne Fenster |
| `editor/quest_simulator.hpp` | Quest ohne Spiel ausführen, zurückspulen, alle Wege suchen |
| `tools/editor/quest_graph_view.hpp` | zeichnet den Graphen, meldet Klicks |
| `tools/editor/quest_graph_panel.hpp` | Formular und Testlauf |

## Ändern: `quest_batch`

Diese Operationen halten den Graphen vollständig:

| Operation | Wirkung |
| --- | --- |
| `node_insert {edge, kind}` | Knoten in eine Verbindung setzen; alle Ausgänge führen zum alten Ziel |
| `node_delete {id}` | Knoten entfernen und die Lücke schließen |
| `connect {edge, target}` | Verbindung umhängen |
| `field_set {node, path, value}` | ein Feld des Formulars setzen |
| `entry_add`, `entry_remove {node, path}` | Antwort, Platzhalter, Ereignisfeld … |
| `node_configure {node}` | ganzen Knoten ersetzen; die Verbindungen folgen seinen Ausgängen |
| `layout_set {places}` | Plätze im Bild; `{}` ordnet automatisch |

Ein Batch ist ein Undo-Schritt und wird ganz angenommen oder ganz abgelehnt.
`quest_form {node}` nennt die Felder mit Pfad, Art und Auswahl. Der Startknoten trägt auch Werte, Variablen, Ereignisse und automatische Starts der Quest.

**Spielmodule brauchen keinen Editor-Code:** Formulare für Aktionen, Ereignisse und Strategien entstehen aus den Schemas, die das Modul anmeldet.

Die Plätze stehen als `layout` im Quest-Dokument. Sie ändern weder Fingerprint noch Spielstände.

## Testen: `quest_sim`

`quest_sim {"do": …}` mit `open`, `start`, `step`, `decide`, `objective`, `event`, `fact`, `outcome`, `break`, `rewind`, `seed`, `reset`, `explore`, `show`, `close`.

- Läuft auf derselben `QuestRuntime` wie das Spiel, auch mit ungespeichertem Entwurf und den übrigen Quests des Projekts.
- Fakten kommen aus einer Tabelle, Aktionen werden nur aufgezeichnet. Mit `outcome` stellst du Ablehnung oder Fehler nach.
- Gleicher Seed und gleiche Eingaben ergeben denselben Ablauf. Darauf beruht `rewind`.
- `show` nennt unter `events` fertige Ereignisse, auf die gerade gewartet wird, auch die eines Spielmoduls.
- `explore` beginnt mit den über `fact` gesetzten Werten. Für `unvisited` lässt es zusätzlich alle Aktionen ablehnen und scheitern.
- `explore` sucht begrenzt: `complete: false` heißt, dass nicht alles geprüft wurde.

`game_quests` zeigt und steuert die Quests des **laufenden** Spiels.

## Warnungen: `quest_validate`

Fehler verhindern die Änderung. Warnungen nicht, sie stehen getrennt in `warnings`:
unbenutzte Werte, kein Weg zum Ende, alle Ausgänge zum selben Ziel, nur eine Antwort, fehlende Frist bei externen Entscheidungen,
Bedingung ohne Spielwert, fehlender Platzhalter, fehlender Textschlüssel je Sprache, Quest ohne Erfolg.

## Grenzen

- Globale Regeln (automatische Starts) stehen im Formular des Startknotens, ohne eigenen Baukasten. Keine Vorlagen-Sammlung und keine Übersicht, welche Quest welche andere auslöst.
- Neue Textschlüssel legst du in `texts/` an, nicht im Editor. Nach einer Änderung dort die Quest neu öffnen.
- Der Testlauf kennt keine Spielwelt: Ob ein Ort erreichbar ist, zeigt nur das Spiel.
- Nicht im Browser.

## Herkunft und Schutzrechte

Nicht prüfpflichtig: Knotengraph mit Schichtenanordnung, Formulare aus Schemas und begrenzte Zustandssuche sind Standardverfahren der
Programmierung, eigenständig geschrieben, ohne neue Abhängigkeit und ohne Rendering-, Animations- oder Codec-Verfahren.
