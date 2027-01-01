# Tutorial 51: Eigene Ereignisse, Aktionen und Entscheidungen für Quests

Für C++-Entwickler. Dein Spielmodul bringt den Quests neue Bausteine bei, die Engine bleibt unverändert.
Das fertige Beispiel ist ein Gewächshaus ohne Figur und ohne Gespräche:
[greenhouse.cpp](../../examples/package_consumer/greenhouse.cpp) mit dem Projekt
[examples/greenhouse](../../examples/greenhouse/project.json).

## Was ein Modul beisteuern kann

| Baustein | Feld in `NativeModule` | Im Beispiel |
| --- | --- | --- |
| Ereignis melden | `questEvents`, dazu `runtime::QuestEventRequest` | ein Beet ist trocken, es regnet |
| Entscheiden | `questStrategies` | pumpen, solange der Tank reicht |
| Wert lesen | `worldQueries` | Liter im Tank |
| Etwas tun | `actions` | gießen |
| Auf etwas warten | `questNodes`, `questObjectiveReaders` | das Beet ist wieder feucht |
| Spielstand | `state.save`, `state.load` | Tank und Beete |

Alle Namen beginnen mit der ID des Moduls, hier `native.greenhouse`.

## Ablauf der Quest

1. `native.greenhouse.dry` startet die Quest für das trockene Beet.
2. Die Strategie wählt: pumpen oder auf Regen warten.
3. Die Aktion gießt. Zwei Sekunden später kommt die Rechnung.
4. Die Quest endet, wenn das Beet feucht ist.

Soll eine Quest öfter starten, gehört `"once": false` zum Auslöser. Mit `maxActive` laufen mehrere gleichzeitig.

## Ausprobieren

```sh
cmake --install build --prefix build/sdk
cmake -S examples/package_consumer -B build/consumer -DCMAKE_PREFIX_PATH="$PWD/build/sdk"
cmake --build build/consumer
ctest --test-dir build/consumer -R greenhouse --output-on-failure
```

## Worauf du achten musst

- **Befehle aufräumen:** Dein Modul entfernt ein `runtime::Command` selbst, sonst wirkt es in jedem Tick.
- **Ablehnen statt halb tun:** Gibt eine Aktion `Rejected` zurück, darf sie nichts verändert haben.
- **Kein Zufall und keine Uhrzeit** in Entscheidungen, sonst läuft ein geladener Spielstand anders weiter.
- **Modul fehlt:** Startet jemand das Projekt ohne dein Modul, nennt die Engine dessen Namen und startet nicht.

Weiter: [Quests im laufenden Spiel](../concepts/quest-ablauf.md), [Spielmodule](../concepts/native-modules.md).
