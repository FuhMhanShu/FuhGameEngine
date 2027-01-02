# Tutorial 58: Eine Zwischenszene im Editor bauen

Du baust eine kleine Szene mit Kamera, Figur und Text, nur mit der Maus.

![Der Reiter Szenen mit der Zeitachse](../images/tutorial/scene-editor.png)

## 1. Ansehen

```sh
fuhgame_editor examples/cutscene_demo
```

1. Rechts den Reiter **Szenen** öffnen, `story` wählen, **Szene öffnen**.
2. **Abspielen** oder Leertaste drücken.
3. In die Zeitachse klicken: Der gelbe Strich springt dorthin.

| In der Zeitachse | Wirkung |
| --- | --- |
| Balken ziehen | verschiebt ihn, er rastet an Nachbarn und am gelben Strich ein |
| Rand eines Balkens ziehen | macht ihn kürzer oder länger |
| Raute ziehen | verschiebt einen Schlüssel oder ein Ereignis |
| Mausrad | vergrößert die Zeit; links über den Namen blättert es |
| Pfeiltasten, Entf | ein Bild weiter oder zurück, Ausgewähltes entfernen |

## 2. Selbst bauen

![Eine neue Szene mit Gespräch und Figur](../images/tutorial/scene-editor-new.png)

1. **Szene schließen**, unten einen Namen eintippen, zum Beispiel `ankunft`, und **Szene anlegen**.
2. In der Liste **Länge (ms)** anklicken, `12000` eintippen, **Setzen**.
3. In die Zeitachse bei 6 Sekunden klicken. Oben **Vorlage: Gespräch** wählen, **Neu hier**. Kamera und Text sind da.
4. Den Text anklicken und unten ändern.
5. **Figuren** wählen, **Neu hier**. Dann zwei Sekunden später klicken und **+ Schlüssel**: Bis dorthin läuft die Figur, sobald du den Ort änderst.
6. **Szene Save**.

**Kamera einstellen:** Einen Schlüssel der Kamera anklicken, **Kamera: Szene** drücken (jetzt „frei“), mit der Maus umsehen, **Blick übernehmen**.

Orange umrandet heißt: Da stimmt etwas nicht. Die Liste unten nennt den Grund, ein Doppelklick führt hin.

**Szene Undo** nimmt die letzte Änderung an der Szene zurück. Gespeichert wird nur mit **Szene Save**.

## 3. Im Spiel

Wie die Szene startet, steht in [Tutorial 55](55-zwischenszenen.md#3-starten-lassen). Zum Anschauen ohne Regel:

```sh
fuhgame_player examples/cutscene_demo --once --ticks 1 --pick scene:ankunft:420 --screenshot bild.ppm
```

**Was der Editor nicht zeigt:** Himmel, Tiefenschärfe und Glanz sind nur im Player zu sehen, Musik nur dort zu hören. Ereignisse werden beim Abspielen genannt, aber nicht ausgelöst.

Mit einer KI: dieselben [Befehle](../concepts/cinematics.md#befehle-im-editor) über MCP.
