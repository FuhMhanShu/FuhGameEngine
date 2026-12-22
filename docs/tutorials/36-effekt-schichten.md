# 36. Eigene Effektschichten bauen

Öffne einen Effekt im Reiter **Effekte**, zum Beispiel eine Funkenvorlage aus
[Tutorial 35](35-effekt-vorlagen.md). Klicke **Schichten verwalten**.

- Gib einer neuen Schicht eine eigene Kennung oder verwende den Vorschlag.
  Drücke **+ Partikel** für fliegende Teilchen oder **+ Licht** für eine Lichtquelle.
- Wähle eine Schicht aus und verschiebe sie mit **Nach oben** oder **Nach unten**.
- **Schicht entfernen** löscht die Schicht im Entwurf. Mit **Effekt zurück**
  und **Effekt wiederholen** kannst du jeden Schritt rückgängig machen.
- Mit **Zurück zu Effekten** gelangst du zu den Reglern der gewählten Schicht.
  Speichere den Effekt ausdrücklich mit **Effekt speichern**.

Du kannst bis zu 64 Schichten in beliebiger Reihenfolge kombinieren, auch ganz
ohne Schichten beginnen. Kennungen sind innerhalb eines Rezepts eindeutig
(Kleinbuchstaben, Zahlen, Bindestrich, Unterstrich, Punkt; maximal 128 Zeichen).
Neue Partikel- und Lichtschichten gelten zunächst über die volle Effektdauer.
Die Reihenfolge beschreibt das Rezept; sie erzwingt keine neue Render-Sortierung.
Probiere den ungespeicherten Entwurf direkt in der [Live-Vorschau](37-effekt-vorschau.md) aus. Weitere Renderarten folgen.

## Für Profis und KI

Die gleichen validierten Konsole-/MCP-Befehle gelten beim geöffneten Rezept:

```text
effect_add_layer {"id":"extra-sparks","kind":"particles"}
effect_move_layer {"layer":"extra-sparks","index":0}
effect_remove_layer {"layer":"extra-sparks"}
effect_undo
effect_save
```

Der Index ist die gewünschte endgültige, nullbasierte Position. Ein Move
auf die aktuelle Position verändert die Historie nicht. Alle Befehle
validieren den vollständigen Entwurf; Level/Manifest werden nicht geschrieben.
Speichern aktualisiert nur das Rezept. Starte die Play-Sitzung neu, um den
gespeicherten Effekt zu sehen.

Die automatisierte Abnahme bearbeitet eine Projektkopie im Editor und prüft
den gespeicherten Schichtaufbau sowie echte Player-Pixel. Die folgenden Originalbilder stammen aus dem erfolgreichen Ubuntu-Editor- und Player-Smoke.

## So sieht es aus

**Schichten verwalten:** Die neue Partikelschicht `extra-sparks` steht an erster Stelle.

![Neue Schicht in der Schichtliste](../images/tutorial/vfx-structure-editor.png)

**Erneut geöffnet:** Die neue Schicht ist gespeichert und ihre Werte lassen sich bearbeiten.

![Gespeicherte Schicht im Effekt-Inspektor](../images/tutorial/vfx-structure-reopen.png)

**Im Player:** Der zusätzliche Partikelemitter verändert den Effekt auf dem linken Podest.

![Erweiterter Effekt im Player](../images/tutorial/vfx-structure-player.png)
