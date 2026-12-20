# Tutorial 1: Den Editor kennenlernen

In diesem Tutorial schaust du dich im Editor um. Du musst noch nichts bauen.

## Editor starten

Öffne ein Terminal im Ordner `FuhGameEngine` und tippe:

```sh
./build/fuhgame_editor
```

Zuerst kommt die **Startseite**. Ein **Projekt** ist ein Ordner, in dem alles für dein Spiel liegt.

![Die Startseite](../images/tutorial/start.png)

- **Links** legst du ein neues Spiel an: Name eintippen, „Leer“ oder „Dungeon“ wählen,
  **Anlegen und öffnen** drücken. Mehr dazu in [Tutorial 9](09-eigenes-projekt.md).
- **Rechts** öffnest du ein vorhandenes Projekt. Für dieses Tutorial nimm **Editor Workshop**
  und drück **Öffnen**.

Du kannst ein Projekt auch direkt öffnen: `./build/fuhgame_editor examples/editor_demo`.

## Was ist wo?

![Der Editor mit nummerierten Bereichen](../images/tutorial/editor-ueberblick.png)

| Nr. | Bereich | Wofür |
| --- | --- | --- |
| 1 | **Knöpfe oben** | Spielen, Pause, Rückgängig, Wiederholen, Speichern, Hilfe |
| 2 | **Szene** | Liste aller Dinge in deinem Level. Klick eins an, um es auszuwählen. |
| 3 | **Bausteine** | Vorlagen, die du in die Welt ziehen kannst |
| 4 | **3D-Ansicht** | So sieht dein Level aus |
| 5 | **Reiter** | Rechts stehen die Reiter **Objekt**, **Welt**, **Räume**, **Dinge**, **Spiel**, **Physik** und **Orte** untereinander. Klick auf einen Namen, dann klappt er auf. |
| 6 | **Meldungen** | Hier sagt dir der Editor, was passiert ist |

Unter dem Titel steht, wie dein Projekt und dein Level heißen und ob alles **gespeichert**
ist.

## Schau dich in der Welt um

- Halte die linke oder rechte Maustaste auf der **3D-Ansicht** fest und zieh:
  Du drehst deinen Blick.
- Halte zusätzlich **Umschalt** (oder die mittlere Maustaste) zum Verschieben.
- Drehe am Mausrad oder drück **+** und **−**, um näher oder weiter weg zu schauen.
- Wähle links ein Objekt und drück **Objekt zeigen**. Jetzt siehst du es ganz nah!
- Mit **Übersicht** findest du immer zur ursprünglichen Ansicht zurück.

![Ein ausgewähltes Objekt aus der Nähe](../images/editor-camera-focus.png)

Du änderst dabei nur deinen Blick, nicht das Spiel. Ein Klick ohne Ziehen
wählt wie bisher einen Raum im Dungeon aus.

## Die sieben Reiter

- **Objekt:** Hier änderst du das Ding, das du gerade ausgewählt hast.
- **Welt:** Hier lässt du einen Dungeon bauen.
- **Räume:** Hier gestaltest du die Räume eines Dungeons.
- **Dinge:** Hier holst du Möbel, Türen, Werkzeug, Kisten und Lampen aus einer Epoche.
- **Spiel:** Hier holst du Bälle und Kisten, die fallen und rollen, und Auslöser, die etwas melden.
- **Physik:** Hier legst du fest, wie schwer ein Ball oder eine Kiste ist, wie stark sie hüpft und wie gut sie gleitet. [Tutorial 16](16-physik-inspector.md).
- **Orte:** Hier holst du einen echten Ort aus der Landkarte in dein Level. [Tutorial 8](08-echte-orte.md).

Die Reiter liegen wie Schubladen übereinander. Der offene Reiter ist türkis und hat ein
Dreieck, das nach unten zeigt. Sein Inhalt füllt den Platz bis zum nächsten Namen. Ist das
Fenster zu niedrig, kannst du im Inhalt mit dem Mausrad scrollen.

## Kleine Hilfen

- Fahr mit der Maus über einen Knopf und warte kurz: Dann erscheint ein **Tipp**.
- Der Knopf **Hilfe** zeigt eine kurze Anleitung. **Schließen** (oder die Taste Esc) macht sie
  wieder zu.

![Die Hilfe im Editor](../images/editor-camera-help.png)

- Graue Knöpfe gehen gerade nicht. **Rückgängig** ist zum Beispiel grau, solange du noch nichts
  geändert hast.

## Tastenkürzel

| Tasten | Was passiert |
| --- | --- |
| Strg + Z | Rückgängig |
| Strg + Y | Wiederholen |
| Strg + S | Speichern |
| Entf | Ausgewähltes Objekt löschen |
| Esc | Hilfe schließen |

**Weiter:** [Tutorial 2: Dein erstes Level](02-erstes-level.md)
