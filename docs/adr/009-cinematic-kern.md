# ADR 009 – Kern für Zwischenszenen

**Status:** Vorgeschlagen am 01.01.2027, gilt mit dem Merge dieses PRs.
**Bezug:** [CIN-Konzept](../concepts/cinematics.md), [Roadmap CIN-01–16](../roadmap.md#cin), [ADR 008](008-quest-graph-core.md).

## Entscheidungen

| Thema | Entscheidung | Warum, und was verworfen wurde |
| --- | --- | --- |
| Datei | Eigenes Asset `.cinematic.json`, Formatversion 1, im Manifest wie jedes andere | Strenge Prüfung wie bei Effekten und Quests. Kein Teil des Quest-Graphen: Eine Szene ist eine Zeitachse, kein Ablauf mit Verzweigungen |
| Zeit | Ganze Millisekunden in der Datei, ganze Nanosekunden in der Uhr | Gleiche Ereignisse bei jeder Bildrate. Bildnummern hängen an einer Bildrate, Kommazahlen laufen auseinander |
| Spuren | Vier feste Listen: `shots`, `fades`, `captions`, `cues` | Klein und lesbar. Neue Spuren (Figuren, Effekte, Licht) kommen als weitere Listen dazu |
| Reihenfolge | Nach Zeit, bei Gleichstand nach Stelle in der Datei. Höchstens 64 Ereignisse je Schritt, der Rest folgt im nächsten | Auch ein langer Hänger verliert nichts und bleibt begrenzt |
| Welt | `holdWorld`: Die Szene hält das Spiel an, oder es läuft weiter | Das Spiel entscheidet je Szene |
| Kamera | Nur für die Anzeige, über der Spielkamera gemischt | Die Spielkamera wird nie verändert, also muss am Ende nichts zurückgesetzt werden |
| Überspringen | Erster Druck zeigt den Hinweis, zweiter überspringt. Ereignisse mit `required` kommen dann noch, Klänge nicht | Kein Überspringen aus Versehen, keine verlorene Folge |
| Ende | Genau ein `CinematicEnded` je Wunsch, auch bei Fehlern | Ein Spiel kann sich darauf verlassen |
| Speichern | Während einer Szene gesperrt | Bis zur gemeinsamen Lösung mit Quests (CIN-13) |
| Schichten | `project/` Datei, `runtime/` Ablauf ohne Grafik, `HudRenderer` zeichnet | Alles bis auf das Zeichnen ist ohne Fenster testbar |

## Folgen

- Videos brauchen eine eigene Entscheidung samt Patent- und Lizenzprüfung (CIN-10).
- Schutzrechte: nicht prüfpflichtig. Werte zwischen Schlüsselbildern zu überblenden, Blenden und Untertitel sind Grundverfahren; eigener Code, keine fremden Bestandteile.

## Ergänzung vom 02.01.2027

| Thema | Entscheidung | Warum, und was verworfen wurde |
| --- | --- | --- |
| Speichern | Erlaubt. Der Spielstand hält Szene, Zeit, gesendete Ereignisse und was die Regeln noch nicht gehört haben | Alles andere folgt aus der Zeit. Die Sperre aus der ersten Fassung entfällt |
| Entscheidung | Die Uhr hält an, Überspringen auch | Keine stille Vorauswahl |
| Filme | Kleine Schnittstelle `MediaReader`, eingebaut nur PNG, JPEG und Bildfolgen; Ton über die vorhandenen Klänge | Kein Videocodec in der Engine, also keine Codec-Lizenz und keine neue Abhängigkeit. Ein Spiel kann einen anmelden |
| Stimme und Bild | Das Bild folgt der Stimme, höchstens 5 % | Ein Sprung in der Sprache fällt mehr auf als eine etwas schnellere Kamera |
| Esc | Öffnet das Pausemenü statt zu überspringen | Sonst lässt sich eine Szene weder anhalten noch speichern |
