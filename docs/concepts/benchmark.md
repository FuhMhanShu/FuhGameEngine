# Benchmark in mehreren Grafikstufen

Ein Lauf misst dieselbe Szene in mehreren Stufen, vom Raspberry Pi bis zum starken PC, und sagt, welche Stufe flüssig läuft. Dabei geht das Spiel
weiter (ein Schritt je Bild) und die Strategiekamera dreht sich einmal herum. Gezeichnet wird ohne Fenster, die Grafikkarte wird nach jedem Bild
abgewartet. So zählt weder VSync noch ein halbfertiges Bild.

```sh
fuhgame_player PROJEKT --benchmark-stages all --size 1280x720 --report bericht.json
fuhgame_player PROJEKT --benchmark-stages minimal,standard --benchmark 300   # nur zwei Stufen, 300 Bilder je Stufe (sonst 120)
```

`--level` und `--pick` stellen die Szene ein, etwa mit laufender Welle, in jeder Stufe gleich. Ein Spiel mit eigenem Host (`host::runPlayer`) kann das ohne weiteren Code.

| Stufe | Renderer | Einstellung | Gedacht für |
| --- | --- | --- | --- |
| `minimal` | standard | drei Detailstufen für Gebäude und Pflanzen, Bild mit 75 % Kantenlänge, alle [Grafikschalter](grafik.md) aus | Raspberry Pi 5, sehr alte PCs |
| `standard` | standard | volle Größe; unter OpenGL 3.3 drei Detailstufen | Raspberry Pi 5, WebGL 2 |
| `low` | high | Sparstufe 3 | alte Laptops |
| `medium` | high | Sparstufe 2 | Laptops mit eingebauter Grafik |
| `high` | high | Sparstufe 1 | Mittelklasse |
| `ultra` | high | nichts gespart | starke Grafikkarten |

In den Stufen mit dem Renderer `high` gilt die Bildpunktgrenze von 2,3 Millionen wie im Spiel; `--megapixels 0` misst ohne sie.

`high` braucht OpenGL 3.3. Fehlt es, steht die Stufe mit dem Grund im Bericht, und die übrigen laufen trotzdem.

## Bericht

Die Tabelle zeigt je Stufe Median, 95- und 99-%-Wert, langsamstes Bild, den Anteil des Spielablaufs, die Zeit bis zum ersten Bild und den größten Speicherbedarf des Programms bis dahin (unter Windows leer). „fluent“ heißt: 95 % der Bilder schaffen 30 Bilder
je Sekunde. Mit `--report` kommt eine JSON-Datei dazu: Gerät (`machine` mit Platine, Prozessor, Grafikkarte, Treiber), alle Stufen und
`heaviestFluentStage`. Namen von Nutzern oder Rechnern stehen nicht darin.

## Raspberry Pi 5

Auf dem Pi bauen (siehe [Entwickler-Seite](../entwickler.md)), dann ohne Fenster:

```sh
FUHGL_BACKEND=surfaceless fuhgame_player PROJEKT --benchmark-stages all --size 1280x720 --report pi5.json
```

V3D bietet OpenGL 3.1, dort laufen `minimal` und `standard`. Für einen ehrlichen Dauerwert `--benchmark 1800` nehmen, dann wird der Pi warm.

## Browser

Im Browser gibt es die Engine noch nicht (Schritt W2 der [Roadmap](../roadmap.md)). Der Bericht ist vorbereitet (`platform: "browser"`), und `minimal`
und `standard` sind dafür vorgesehen; geprüft ist das noch nicht. Messwerte aus dem Browser gibt es erst mit dem Web-Player.

## Grenzen

- Ohne Grafikkarte (CI, llvmpipe) stimmen nur die Verhältnisse der Stufen, nicht die Bilder je Sekunde.
- Alle Stufen laufen in einem Prozess: Die erste lädt am längsten, und der Speicher wird nur größer. Für genaue Werte jede Stufe einzeln starten.
- Unterschiede zwischen zwei Läufen von einigen Prozent sind normal.
