# Tutorial 7: Bälle, Kisten und Auslöser

Bis jetzt steht in deinem Level alles still. Jetzt kommt Bewegung hinein:

- Ein **Ball** fällt herunter, hüpft und rollt weg, wenn du dagegen läufst.
- Eine **Kiste** fällt auch herunter. Du kannst sie schieben. Kisten lassen sich sogar stapeln.
- Eine **schwere Kiste** bewegt sich nur ganz langsam.
- Ein **Auslöser** ist eine unsichtbare Zone. Läufst du hinein, zeigt der Editor eine Meldung,
  zum Beispiel „Geschafft!“.

![Der Reiter Spiel](../images/tutorial/spiel-bausteine.png)

## Einen Ball hinstellen

1. Klick rechts auf den Reiter **Spiel**.
2. Zieh **Ball** aus der Liste in die **3D-Ansicht**, so wie einen Baustein
   ([Tutorial 2](02-erstes-level.md)). Beim Ziehen siehst du den Ball schon in der Luft.
3. Lass die Maustaste los.

Der Ball hängt jetzt in der Luft. Eine gestrichelte Linie zeigt, wo er landen wird.
Drück **Spielen**: Der Ball fällt herunter und hüpft.

Oder: Klick einen Baustein in der Liste an und drück **In die Mitte stellen**.

## Einstellungen

Stell das zuerst ein und zieh den Baustein danach in die Welt.

| Einstellung | Was sie macht |
| --- | --- |
| **Größe** | Wie groß Ball oder Kiste sind (in Metern). Bei einer Zone: wie breit sie ist. |
| **Starthöhe** | Wie hoch über dem Boden der Ball oder die Kiste am Anfang hängt. 0 m heißt: steht auf dem Boden. |
| **Sprungkraft** | Wie stark der Ball oder die Kiste vom Boden abprallt. 0 % prallt gar nicht ab. |

## Ein Auslöser

1. Schreib in das Feld unter **Nur für Auslöser** eine Meldung, zum Beispiel „Du hast den Schatz
   gefunden!“.
2. **Nur einmal** an: Die Meldung kommt nur beim ersten Mal. Aus: jedes Mal, wenn jemand hineinkommt.
3. Wähl aus, wer die Zone auslöst:
   - **nur Spieler**: nur deine Figur
   - **nur Dinge**: nur ein Ball oder eine Kiste (zum Beispiel ein Ball, der in ein Tor rollt)
   - **alle**: beide
4. Zieh **Auslöser-Zone** in die 3D-Ansicht.

Im Editor siehst du die Zone als grünen Rahmen. Beim Spielen ist sie unsichtbar. Hat sie schon
ausgelöst und kommt nur einmal, wird der Rahmen grau.

![Der Auslöser hat ausgelöst](../images/tutorial/ausloeser.png)

## Spielen

- Lauf gegen einen Ball: Er rollt weg. Ein leichter Ball rollt weit, eine schwere Kiste kaum.
- Lauf in die Zone: Unten bei **Meldungen** steht deine Meldung.
- **Stopp** setzt alles zurück. Beim nächsten **Spielen** hängen Ball und Kisten wieder oben.
- Im Player (dem fertigen Spiel) steht die Meldung unten im Bild.
- Punkte zählen, gewinnen oder verlieren: Das machen Spielregeln ([Tutorial 24](24-spielregeln.md)).

## Kleine Ideen

- Stapel drei Kisten übereinander: Stell sie mit verschiedener **Starthöhe** an dieselbe Stelle.
- Bau ein Tor: Eine Zone mit **nur Dinge** und der Meldung „Tor!“. Dann schieß den Ball hinein.
- Stell eine Zone vor die Schatzkammer deines Dungeons ([Tutorial 5](05-raeume-gestalten.md)).

Gut zu wissen: Jeder neue Baustein wird sofort als kleine Datei im Projektordner gespeichert
(`prefabs/game/`). Gleiche Bausteine teilen sich eine Datei. Dein Level musst du trotzdem mit
**Speichern** sichern.

**Mechaniken kombinieren:** [Tutorial 11: Bewegliche Mechaniken und automatische Ziele](11-mechaniken-und-ziele.md)

**Weiter:** [Tutorial 8: Echte Orte](08-echte-orte.md)
