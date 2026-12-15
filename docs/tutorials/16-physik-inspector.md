# 16 – Physik eines Objekts ändern

Du kannst bestimmen, wie schwer ein bewegliches Ding ist, wie stark es
hüpft und wie gut es rutscht. Du musst dafür keinen neuen Baustein bauen.
Das funktioniert in beliebig aufgebauten Levels, zum Beispiel für Kugelbahnen,
Puzzle-Mechaniken und Kisten in einem Abenteuer.

## Einen Körper einstellen

1. Zieh im Reiter **Spiel** eine Kiste in die 3D-Ansicht. Du kannst sie auch
   höher platzieren, damit sie beim Spielen fällt. Stelle eine zweite Kiste
   aus demselben Baustein daneben.
2. Wähle die erste Kiste links in der Szene oder direkt in der Ansicht.
   Öffne den Reiter **Physik**. Wähle unter „Körper im Objekt“ den Körper,
   den du ändern möchtest (bei einfachen Kisten heißt er `base`).
3. Setze zum Beispiel **Masse (kg)** auf 4,125, **Abprallen** auf 0,125
   und **Reibung** auf 0,875. Punkt oder Komma sind erlaubt. Die zweite
   Kiste behält ihre bisherigen Werte.
4. Drücke **Physik übernehmen**. Jetzt gelten die eigenen Werte für diesen
   Körper. Mit **Spielen** testest du das Level; **Stopp** kehrt zum Editor
   zurück. Speichere erst, wenn dir das Ergebnis gefällt.
5. Möchtest du wieder die Werte des ursprünglichen Bausteins? Drücke
   **Bausteinwerte zurück**. **Rückgängig** holt deine eigenen Werte zurück.

![Physik-Eigenschaften einer ausgewählten Kiste](../images/editor-physics-inspector.png)

![Derselbe Inspector in einem schmalen Fenster](../images/editor-physics-inspector-small.png)

![Physik-Inspector beim Spielen (schreibgeschützt)](../images/editor-physics-inspector-play.png)

Die Bilder zeigen echte Editor-Framebuffer aus dem Linux-EGL-Smoke.

## Was bedeuten die Werte?

| Einstellung | Bedeutung | Erlaubt |
| --- | --- | --- |
| Masse | Wie schwer der Körper ist; beeinflusst Kräfte und Zusammenstöße | 0,05–1000 kg |
| Abprallen | 0: wenig Hüpfen, 1: maximal elastisch; die Kontaktpartner wirken mit | 0–1 |
| Reibung | 0: leichtes Gleiten, 1: viel Reibung; die Kontaktpartner wirken mit | 0–1 |
| Schutz vor Durchrutschen | Bullet-Kollisionsschutz für schnelle Körper; im Lightweight-Build gelten die bisherigen adaptiven Substeps | An/Aus |

Eine feste Halterung bleibt fest. Objekte ohne Physikkörper zeigen keine
bearbeitbaren Materialfelder. Formen und Maße findest du separat über **Kollisionsform bearbeiten** (Tutorial 17).
Während des Spiels sind die Felder gesperrt: stoppe das Spiel zum Ändern.

## Die gleichen Einstellungen per Konsole oder KI

Für Designer mit mehreren Bodies pro Prefab oder eigenen Procedural-/Hybrid-Leveln:

```text
body_inspect {"id":"crate-1"}
body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":4.125,"bounce":0.125,"friction":0.875,"ccd":false}}
body_set_properties {"id":"crate-1","entity":"base","properties":null}
command_undo
project_save
```

Ersetze `crate-1` und `base` durch deine tatsächlichen IDs. Der erste Befehl
liefert die Entity-IDs und die effektiven Eigenschaften, auch für mehrere
Körper. Nutze beliebige gültige Werte und Levelstrukturen; es gibt keinen
festen Tutorial-Pfad. Derselbe Befehl funktioniert in MCP, und
`command_batch` fasst mehrere Änderungen zu einem Undo-Schritt zusammen.
Die Vorlage bleibt unverändert. Eine während Play per MCP vorgenommene
Dokumentänderung gilt erst beim nächsten Start; `game_state` zeigt die
Eigenschaften des aktuell laufenden Solvers. Mit `project_save` speicherst du
nur das Level und gegebenenfalls zuvor registrierte Assets.

[Alle Tutorials](../README.md) · [Technische Referenz](../concepts/physics-engine.md#p41--zentraler-physik-inspector)

**Weiter:** [Tutorial 17 – Kollisionsformen bearbeiten](17-kollisionsformen.md).

Seit [P4.3](18-kontaktmaterialien.md) gibt es zusätzlich **Material bearbeiten** für unabhängige Kontaktwerte. Vollständiges Übernehmen/Reset auf der Physik-Seite ersetzt/entfernt eine separate Kontaktüberschreibung.
