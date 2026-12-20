# Tutorial 24: Spielregeln – Punkte, Zeit, gewinnen und verlieren

Bis jetzt kannst du herumlaufen, aber dein Level hat kein Ziel. Mit **Spielregeln** wird es ein
richtiges Spiel. Jede Regel ist ein Satz nach dem Muster **„Wenn ... dann ...“**:

- *Wenn* du in eine Zone läufst, *dann* bekommst du einen Punkt und die Münze verschwindet.
- *Wenn* du 3 Punkte hast, *dann* hast du gewonnen.
- *Wenn* die Zeit um ist, *dann* hast du verloren.

Du brauchst dafür kein Programmieren. Probier es zuerst am fertigen Beispiel **Schatzsuche** aus.

![Die Schatzsuche im Player](../images/tutorial/schatzsuche.png)

## Das Beispiel „Schatzsuche“ spielen

```sh
./build/fuhgame_player examples/treasure_hunt
```

Finde die drei Laternen, dann lauf zur Truhe. Du hast 90 Sekunden. Oben links stehen deine
**Werte** (Laternen, Zeit), unten erscheinen **Meldungen**. Am Ende steht groß „Schatz gefunden!“
oder „Die Zeit ist um!“. **R** startet das Spiel neu.

## Die Regeln ansehen

1. Öffne `examples/treasure_hunt` im Editor.
2. Klick rechts auf den Reiter **Spiel**, dann unten auf **Spielregeln**.
3. Oben steht die Liste aller Regeln als Sätze. Klick eine an: Darunter steht sie ganz.
4. Ganz unten stehen die **Werte** und **Timer** des Levels.

![Die Seite Spielregeln](../images/tutorial/spielregeln.png)

## Eine eigene Regel aus einer Vorlage

Die Vorlagen bauen die Regel und alles, was sie braucht, in einem Schritt.
**Rückgängig** nimmt alles wieder weg.

| Vorlage | Was sie macht | Vorher auswählen |
| --- | --- | --- |
| **Einsammeln** | Zone gibt +1 Punkt und verschwindet | eine Auslöser-Zone |
| **Ziel** | In der Zone hast du gewonnen | eine Auslöser-Zone |
| **Falle** | In der Zone hast du verloren | eine Auslöser-Zone |
| **Punkte-Ziel** | Ab *Zahl* Punkten hast du gewonnen | – |
| **Countdown** | Nach *Zahl* Sekunden hast du verloren | – |
| **Begrüßung** | Beim Start erscheint *Text* | – |
| **Gefangen** | Berührt dich die Figur, hast du verloren ([Tutorial 26](26-figuren.md)) | eine Figur |

So baust du eine Münzjagd:

1. Stell im Reiter **Spiel** drei **Auslöser-Zonen** hin ([Tutorial 7](07-baelle-und-ausloeser.md)).
2. Klick die erste Zone in der Szene an. Öffne **Spielregeln**, wähl **Einsammeln** und klick
   **Hinzufügen**. Mach das für jede Zone.
3. Wähl **Punkte-Ziel**, schreib bei **Zahl** eine 3 und bei **Text** „Alle Münzen!“. **Hinzufügen**.
4. Wer es spannend mag: **Countdown** mit Zahl 60.
5. Drück oben **Spielen**.

![Gewonnen](../images/tutorial/gewonnen.png)

Ist das Spiel vorbei, bleibt deine Figur stehen. **R** (im Editor und im Player) startet neu.
**Stopp** beendet das Spiel; dein Level bleibt dabei unverändert.

## Was Regeln alles können

Eine Regel hat einen **Auslöser** (*wenn*), optional **Bedingungen** (*und*) und eine oder
mehrere **Aktionen** (*dann*).

| Wenn ... | Bedeutung |
| --- | --- |
| das Spiel startet | einmal am Anfang |
| jemand eine Zone betritt / verlässt | eine Auslöser-Zone |
| eine Figur den Spieler berührt | siehe [Tutorial 26](26-figuren.md) |
| ein Timer abläuft | z. B. der Countdown |
| sich ein Wert ändert | z. B. die Punkte |

| Dann ... | Bedeutung |
| --- | --- |
| Wert setzen / dazuzählen | z. B. Punkte + 1 |
| Meldung | Text unten im Bild |
| Timer starten / stoppen | Zeit läuft los oder hält an |
| gewonnen / verloren | das Spiel ist vorbei, mit Text |
| verstecken / zeigen | ein Objekt verschwindet oder kommt wieder (mit seiner Zone und Figur) |
| hinbeamen | die Spielfigur springt zu einem Objekt |
| Ziel für ein Gelenk | eine Tür oder Klappe fährt an eine Stelle ([Tutorial 11](11-mechaniken-und-ziele.md)) |

Eine Regel mit **„nur einmal“** läuft höchstens ein Mal pro Spiel.

Ganz frei geht es mit Befehlen ([Tutorial 10](10-befehle.md)), zum Beispiel:

```text
logic_set_variable {"variable":{"id":"coins","label":"Münzen","hud":true,"min":0}}
logic_set_rule {"rule":{"id":"coin1","when":{"event":"zone_enter","source":"coin-1"},"then":[{"do":"add","target":"coins","value":1},{"do":"hide","target":"coin-1"}]}}
logic_set_timer {"timer":{"id":"clock","seconds":60,"autostart":true,"hud":true,"label":"Zeit"}}
logic_get
```

## Gut zu wissen

- Löschst du ein Objekt, verschwinden auch die Regeln, die nur dafür da waren. **Rückgängig**
  holt beides zurück.
- Ein verstecktes Objekt ist unsichtbar und seine Zone löst nicht mehr aus. Bälle und Kisten,
  die versteckt sind, stoßen aber noch an.
- Regeln verweisen auf Objekte, die du selbst hingestellt hast (nicht auf Dinge, die ein
  Dungeon-Generator verteilt).

**Weiter:** [Tutorial 25: Spielstände speichern](25-spielstaende.md) ·
**Zurück:** [Alle Tutorials](../README.md)
