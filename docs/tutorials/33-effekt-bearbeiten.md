# Tutorial 33: Effekte bearbeiten und speichern

Öffne die VFX-Werkstatt in einer **Testkopie** deines Projekts. Wir verwandeln
die orangefarbenen Funken aus Tutorial 29 in grüne Funken. Die grafischen
Regler folgen in den nächsten Teilabschnitten; heute nutzen wir die Konsole
des Editors (dieselben Befehle stehen einer KI über MCP zur Verfügung).

```text
effect_open {"asset":"embers"}
effect_patch_layer {"layer":"sparks","changes":{"color":[0.12,1,0.12,0.65],"size":1.75,"emitter":{"rate":150}}}
effect_undo
effect_redo
effect_patch_layer {"layer":"glow","changes":{"color":[0.1,1,0.2,1]}}
effect_save
effect_close {"discard":false}
```

Starte jetzt **Spielen**, löse Funken und Magie aus und pausiere die Vorschau
wie in [Tutorial 29](29-effekte-ausprobieren.md). Im Player kannst du dieselbe
gespeicherte Version starten:

```sh
./build/fuhgame_player PFAD_ZUR_TESTKOPIE --effect embers -1.6 0.55 -5 --effect magic 1.6 0.55 -5
```

Die folgenden Originalbilder stammen aus dem erfolgreichen [CI-Lauf 50876500423](https://github.com/FuhMhanShu/FuhGameEngine/actions/runs/50876500423). Sie zeigen die neu gespeicherten grünen Funken links und den unveränderten blauen Effekt rechts — im echten Editor und Player.

![Editor: grüne Funken in der pausierten Vorschau nach dem Speichern des bearbeiteten Rezepts](../images/tutorial/vfx-author-editor.png)

![Player: dasselbe gespeicherte Rezept mit grünen Funken und grünem Licht](../images/tutorial/vfx-author-player.png)

**Merke:** Änderungen bleiben bis `effect_save` im Entwurf. Ein ungespeicherter
Entwurf wird nicht heimlich verworfen. `effect_inspect` zeigt alle Felder und
ob Rückgängig oder Wiederholen möglich ist. `effect_close {"discard":true}`
verwirft bewusst Änderungen. Bei einer extern geänderten Datei wird das
Speichern verweigert. Profis können mit `effect_replace` ein komplettes
versioniertes Rezept bearbeiten; dieselbe strikte Validierung gilt auch bei
MCP. Ein bereits laufendes Spiel ändert sich nicht; stoppe und starte es erneut.
Die Live-Vorschau ungespeicherter Entwürfe und visuelle Regler folgen.

[Technik und Grenzen](../concepts/effect-definition.md#rezeptentwurf-im-editor-vfx-b1)
