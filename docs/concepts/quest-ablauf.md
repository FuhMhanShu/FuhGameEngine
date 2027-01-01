# Quests im laufenden Spiel: Ereignisse, Folgen, Gespräche, Entscheidungen (QE-05C.2 bis QE-10)

Diese Seite beschreibt, was ein [Questgraph](quest-graph.md) über Ziele, Wartezeiten
und Bedingungen hinaus kann. Alles läuft im selben Interpreter, ohne zweite
Regel- oder Speicherdatenbank, und verhält sich im Player, im Editor und in Tests gleich.
Zum Mitmachen: [Tutorial 49](../tutorials/49-quest-gespraeche.md), fertiges Beispiel:
`examples/ferry_market` (nur Dokumente, kein C++).

## Knotenarten

Die Einstellungen stehen im Feld `config` des Knotens. Unbekannte Felder werden abgelehnt.

| Kind | Zweck | Ausgänge | `config` |
| --- | --- | --- | --- |
| `assign` | lokale Variable setzen oder erhöhen | `next`, `error` | `local`, `value`, optional `add` |
| `wait-time` | Spielzeit abwarten | `next` | `seconds` |
| `wait-event` | auf ein Ereignis warten | `event`, mit Frist auch `timeout` | `event`, optional `where`, `store`, `timeoutTicks` |
| `emit-event` | eigenes Ereignis melden | `next`, `error` | `event`, `payload` |
| `schedule` | Folge für später vormerken | `next`, `error` | `name`, `ticks` oder `seconds`, `action` oder `emit`, optional `bindings`, `condition`, `cancelWithQuest`, `retryTicks` mit `retries` |
| `unschedule` | vorgemerkte Folgen dieses Namens streichen | `next` | `name` |
| `line` | jemand spricht | `next` | `text`, optional `speaker`, `voice`, `animation`, `arguments`, `ticks` |
| `choice` | eine Entscheidung | je Option einer, `timeout`, `none` | `strategy`, `options`, optional `speaker`, `text`, `arguments`, `timeoutTicks`, `fallback` |
| `journal` | Ziel oder Tagebucheintrag ändern | `next` | `entry`, `state` (`active`, `done`, `failed`, `hidden`), optional `title`, `text`, `arguments` |
| `fork` | mehrere Zweige gleichzeitig | je Zweig einer | `branches` |
| `join` | Zweige wieder zusammenführen | `next` | `fork`, optional `count` |
| `subquest` | andere Quest starten | `success`, `failure`, `error` | `quest`, optional `bindings`, `detached` |

`timeout` gibt es nur mit `timeoutTicks` und ohne `fallback`, `none` nur, wenn jede Option gesperrt sein kann.
Der Validator verlangt genau diese Anschlüsse.

## Werte einsetzen

Wo ein Wert gebraucht wird, steht seine Herkunft:

```json
{"literal": 3}   {"parameter": "price"}   {"local": "visits"}   {"event": "level"}   {"fact": { ... }}
```

`event` gibt es nur beim automatischen Start. Typen werden beim Laden geprüft, ganze Zahlen passen auch auf
`number`. Ein Fakt, der gerade nicht lesbar ist, ist nicht 0 oder falsch: Der Knoten nimmt `error`.
Action-Knoten setzen so einzelne Argumente ein: neben `action` steht `"bindings": {"value": {"parameter": "price"}}`.

## Ereignisse

Ein Ereignis hat eine ID, eine Version und typisierte Felder. Die Vorsilbe sagt, wer es meldet:

- `engine.`: `zone.entered`, `zone.left`, `zone.used`, `npc.touched` (`level`, `placement`), `item.used` (`level`, `item`),
  `level.entered` (`level`, `from`), `quest.finished` (`quest`, `outcome`, `instance`).
- `native.<modul>.`: Ein Spielmodul nennt seine Ereignisse in `NativeModule::questEvents` und meldet sie mit
  einer eigenen Entity `runtime::QuestEventRequest`.
- `project.`: Eine Quest meldet sie mit `emit-event`. Jeder Graph, der eines benutzt, beschreibt es unter `events`;
  zwei verschiedene Beschreibungen desselben Ereignisses sind ein Ladefehler.

Jedes Ereignis erreicht alle, die warten, in fester Reihenfolge nach Quest-ID. Was ein Ereignis auslöst und
selbst wieder meldet, kommt erst im nächsten Tick an. Zwei Quests, die sich endlos gegenseitig wecken, kosten
so einen kleinen festen Betrag je Tick und blockieren nichts. Grenzen: 1024 wartende Ereignisse, 256 je Tick.
Ereignisse, auf die keine Quest hört, werden geprüft und verworfen.

## Automatisch starten (globale Regeln)

Eine globale Regel ist ein Graph mit `triggers`. Er startet ohne Programmcode, wenn etwas passiert oder wahr wird:

```json
"triggers": [{"id": "arrival", "event": {"id": "engine.level.entered", "version": 1},
              "where": {"level": {"literal": "market"}}, "once": true}]
```

Mit `condition` statt `event` startet er beim Wechsel auf wahr, nicht in jedem Tick. Beides zusammen heißt: bei diesem
Ereignis, aber nur wenn die Bedingung gilt. `bindings` füllt Parameter, auch aus Feldern des Ereignisses.
`once` (Standard), `cooldownTicks` und `maxActive` begrenzen die Wiederholung.
Abhängigkeiten zwischen Quests brauchen keine Sonderform: Die Fakten `quest` / `active`, `started`, `completed`, `failed`,
`cancelled` (Bereich `game`, Subjekt = Quest-ID) lassen sich in jeder [Bedingung](conditions.md) lesen.

## Verzögerte Folgen

`schedule` löst seine Werte sofort auf und legt den Auftrag beim Lauf ab, nicht bei der Quest. Er überlebt deshalb
Questende und Levelwechsel, außer mit `cancelWithQuest`. Ist er fällig, wird zuerst `condition` geprüft: falsch heißt
gestrichen, noch nicht lesbar (zum Beispiel: das Level ist nicht geladen) heißt warten. Wiederholt wird nur nach einer
Ablehnung, denn sie garantiert, dass nichts passiert ist. Ein unklares Ergebnis wird nie wiederholt. So zahlt keine Belohnung doppelt.
Höchstens 256 Aufträge gleichzeitig.

## Gespräche und Tagebuch

`line` und `choice` erzeugen ein **Angebot** (`QuestRuntime::offers()`): Sprecher, Text, Platzhalter, Stimme, Animation,
Optionen mit „gerade wählbar“. Der Kern kennt keine Anzeige. Im Player zeichnet die Engine es als Dialogfeld über den Karten
([HudDialog](../../include/fuhgame/hud/game_hud.hpp)), bedient mit Maus, Ziffern und Enter; `J` öffnet das Tagebuch. Zeichnet das Spielmodul eine eigene Anzeige, gehört `J` dem Modul; das Tagebuch öffnet dann ein Knopf mit der ID `quest.journal`.
Ein eigener Bildschirm liest `runtime::QuestView` und antwortet mit `runtime::QuestDecisionRequest`.
Das Spiel läuft weiter; wer anhalten will, tut das selbst.

- Texte sind Schlüssel aus `texts/` oder Klartext. `{name}` kommt aus `arguments`; auch dort darf ein Textschlüssel stehen.
- Der Sprecher `ferryman` heißt wie der Text `speaker.ferryman` und hat das HUD-Bild gleichen Namens, wenn das Modul eines liefert.
- Eine fehlende Stimme lässt den Untertitel stehen. `animation` reicht die Engine nur durch.
- Eine Antwort nennt Quest, Knoten und Aktivierung. Veraltete oder doppelte Antworten werden abgelehnt, und die Bedingung
  der Option wird im Moment der Entscheidung noch einmal geprüft.

## Wer entscheidet

| `strategy` | Entscheidung |
| --- | --- |
| `player` | der Spieler über das Angebot |
| `external` | ein Dienst außerhalb, zum Beispiel eine KI, über dieselbe Schnittstelle; nur angebotene IDs zählen, `timeoutTicks` verhindert Stillstand |
| `first` | die erste wählbare Option (feste Regeln in Reihenfolge) |
| `weighted` | Zufall nach `weight` |
| `utility` | die Option mit dem höchsten `utility`-Wert |
| `native.<modul>.<name>` | eine Funktion des Spielmoduls (`NativeModule::questStrategies`) |

Der Zufall hat einen Startwert je Lauf (`seed`) und steht im Spielstand: gleicher Startwert und gleiche Eingaben ergeben denselben
Ablauf auf jeder Plattform. Keine Strategie braucht Netz oder KI.

## Parallel und verschachtelt

`fork` startet Zweige derselben Quest, die sich ihre Variablen teilen. Jeder Zweig endet im zugehörigen `join`; der wartet auf
alle oder auf `count` Zweige und beendet den Rest. Zweige dürfen sich wieder teilen. Verbindungen, die in einen Zweig hinein- oder
am `join` vorbeiführen, lehnt der Validator ab. Erreicht ein Zweig `complete`, `fail` oder `cancel`, endet die ganze Quest.

Ein `subquest` wartet auf die andere Quest und endet mit ihr gemeinsam: Wird die äußere abgebrochen, wird es auch die innere.
Mit `detached` läuft sie allein weiter; `success` heißt dann „gestartet“. Quests, die sich selbst enthalten, sind ein Ladefehler.

## Reihenfolge in einem Tick

1. Antworten und Zielmeldungen, 2. Ereignisse (erst wartende Quests, dann Starts), 3. Starts durch Bedingungen, 4. fällige Folgen,
5. reihum je ein Schritt pro Quest, höchstens 256 Schritte zusammen. Was nicht fertig wird, geht im nächsten Tick weiter.

Quests laufen nach den Regeln und den Spielmodulen. Was ihre Aktionen vom Host wünschen (Effekt, Klang, Teleport, Gelenk,
Levelwechsel), führt er noch im selben Tick aus. Bei Pause, Spielende und angefordertem Levelwechsel stehen Quests still; gemeldete
Ereignisse warten.

## Speichern, Laden, neue Fassungen

Der Spielstand enthält unter `narrative` alle laufenden Quests mit ihren Zweigen, wartende Ereignisse, vorgemerkte Folgen,
Tagebuch, Verlauf, Zufall und narrative Fakten. Player und Editor-Spielprobe nutzen dasselbe Format; Spiele mit Modulen speichern auch
in der Spielprobe, wenn jedes Modul ein `NativeState` hat.

- **Alter Spielstand ohne Quests:** startet ohne laufende Quests.
- **Quest wurde geändert:** Steht sie auf einem Knoten, den es noch gibt, geht sie weiter; neue Variablen bekommen ihren Startwert.
  Sonst wird sie abgebrochen. Jeder Fall steht im Bericht (`PlaySession::questLoadReport()`, Ausgabe des Players).
- **Beschädigt:** wird ganz abgelehnt, der laufende Stand bleibt unverändert.
- Ausgeführte Aktionen stehen nicht erneut an, weil zwischen zwei Ticks nie eine halb fertig ist.

## Grenzen

128 Quests gleichzeitig (die älteste beendete macht Platz), 64 Zweige je Quest, 512 Tagebucheinträge, 16 Optionen, 8 Starts je Graph.
Ein Klang wird bei jeder Aktion neu geladen; für häufige Klänge ist `audio.json` besser. Browser und Pi 5 sind nicht gemessen.

## Herkunft und Schutzrechte

Nicht prüfpflichtig: Zustandsautomat, Warteschlange, gewichtete Auswahl, strukturierte Nebenläufigkeit und Zeitplaner sind
Standardverfahren der Programmierung, eigenständig geschrieben, ohne neue Abhängigkeit und ohne Rendering-, Animations- oder Codec-Verfahren.
Der Zufallsgenerator folgt der gemeinfreien SplitMix64-Formel (Sebastiano Vigna, CC0), selbst geschrieben in `quest_runtime.cpp`.
