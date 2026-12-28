# Texte und Sprachen

Alles, was Spieler lesen, hat einen Schlüssel. Die Engine sucht dazu den Text in der gewählten Sprache.
Ihre eigenen Texte (Menü, Grafikseite, Speichermeldungen, Ladebild) bringt sie auf Deutsch und Englisch mit.

## Ein Spiel zweisprachig machen

Lege im Spielordner `texts/` an:

```text
texts/languages.json   {"default": "de", "names": {"de": "Deutsch", "en": "English"}}
texts/de.json          {"shop.price": "Kostet {gold} Gold", "wolves.one": "Ein Wolf", "wolves.other": "{count} Wölfe"}
texts/en.json          {"shop.price": "Costs {gold} gold", "wolves.one": "One wolf", "wolves.other": "{count} wolves"}
```

Viele Texte dürfen sich auf mehrere Dateien verteilen: `texts/en/*.json` statt oder neben `texts/en.json`. Jeder Schlüssel steht nur einmal.

Im nativen Modul:

```cpp
#include <fuhgame/runtime/texts.hpp>
using namespace fuhgame;

hud.lines.push_back(runtime::text("shop.price", {{"gold", price}}));
hud.lines.push_back(runtime::textOf("wolves", count)); // wolves.one oder wolves.other

// In Tabellen steht der Schlüssel, der Text entsteht erst beim Lesen in der Sprache, die gerade gilt.
struct Tower { const char* id; runtime::TextKey name; };
constexpr Tower towers[]{{"archer", "tower.archer"}, {"catapult", "tower.catapult"}};
std::string title = towers[0].name;
```

## Regeln

- **Fehlt ein Schlüssel** in einer Sprache, gilt der Text der Hauptsprache (`default`). Fehlt er überall, steht der Schlüssel selbst da.
  Deshalb dürfen Namen in `game.json` (Spielname, Modi, Quellen) und Meldungen in Leveldaten Schlüssel oder fertige Texte sein.
  Auch ein ganzer deutscher Satz kann der Schlüssel sein: `"Halte die Basis!": "Hold the base!"` in `en.json` genügt dann.
- **Reihenfolge der Wörter** ist je Sprache anders: Setze Sätze nie aus Stücken zusammen, nimm Platzhalter wie `{gold}`.
- **Texte der Engine** beginnen mit `engine.` und stehen in `src/runtime/texts.cpp`. Ein Spiel kann jeden in seinen Dateien ersetzen,
  zum Beispiel `"engine.menu.play": "Abenteuer beginnen"`. Eine dritte Sprache übersetzt diese Schlüssel mit, sonst sind sie englisch.
- **Nicht merken:** Hol den Text jedes Mal beim Anzeigen. Die Sprache kann im Pausenmenü wechseln.
- Kaputte Dateien melden sich beim Start mit Dateiname und Schlüssel.

## Welche Sprache gilt?

1. `--language en` beim Start des Players
2. die Wahl im Menü („Sprache“, erscheint ab zwei Sprachen), gespeichert in `language.cfg` neben den Spielständen
3. die Sprache des Systems, wenn das Spiel sie anbietet
4. die Hauptsprache des Spiels

Läufe mit `--once` (Tests, Bilder) nehmen ohne `--language` immer die Hauptsprache, damit sie überall gleich sind.

## Grenzen

- Die eingebaute Schrift und die Schriften der Spiele kennen lateinische Buchstaben. Kyrillisch, Arabisch oder Chinesisch brauchen mehr.
- „Eins und viele“ reicht für Deutsch und Englisch, nicht für Sprachen mit mehr Formen, etwa Polnisch.
- Die Hinweise des Editors sind nicht dabei. `ui::i18n` in FuhGlGraphics übersetzt feste Beschriftungen von Editor-Fenstern mit einer
  eingebauten Tabelle und kennt weder Dateien eines Spiels noch Platzhalter; darum gibt es hier etwas Eigenes.
