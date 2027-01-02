# Basis-Mensch: ein Mesh und ein Skelett für alle

`assets/human/base_human.glb` ist die gemeinsame Grundlage des Menschen-Systems. Jede Figur hat dieselben Punkte,
dieselben UVs und dasselbe Skelett. Deshalb passen Animationen, Kleidung und später Wundmasken auf jeden Menschen.

**Stand: Phase 1.** Die Datei und ihr Erzeugungsskript sind da. Player, Editor und MCP benutzen sie noch nicht; es gibt
noch keine Befehle dafür.

## Inhalt

| Teil | Wert |
| --- | --- |
| Punkte | 31.432, gemeinsam für alle Detailstufen |
| Knochen | 71, höchstens vier je Punkt |
| Körperformen | `Female`, `Male`, `Old`, `MuscleLow/High`, `WeightLow/High`, `HeightLow/High` |
| Mimik | 15 Formen, z. B. `JawOpen`, `Smile`, `BlinkL` |
| Teile | `skin`, `eyes`, `mouth`, `underwear` |

| Stufe | Dreiecke | Gedacht für |
| --- | ---: | --- |
| `high` | 59.346 | Qualität Hoch, bis 3 m |
| `medium` | 25.000 | Qualität Mittel, bis 10 m |
| `low` | 9.999 | Qualität Niedrig, bis 25 m |
| `far` | 3.000 | bis 60 m |
| `distant` | 999 | darüber |

- Nur Erwachsene: Das Skript liest die Baby- und Kinderformen der Quelle nicht.
- Die Figur trägt immer Unterwäsche. Die Haut darunter fehlt im Mesh, so kann nichts durchstoßen.
- Gesichtszüge sind der Durchschnitt der drei Gesichtsgruppen der Quelle.

## Neu erzeugen

```bash
git clone https://github.com/makehumancommunity/makehuman
git -C makehuman checkout a8bc2d54ff0ac92e78ff71431b1023eda42bf482
python3 tools/human_base/bake.py makehuman assets/human/base_human.glb   # braucht numpy und Pillow
```

Die groben Stufen entstehen, indem Punkte weggelassen werden, nie durch neue. Die Stufe `high` teilt zusätzlich
Gesicht und Hände. Herkunft und Lizenz: [THIRD_PARTY](../../THIRD_PARTY.md).

## Grenzen

- Keine Hauttextur, keine Haare, Brauen oder Kleidung.
- `distant` sieht aus der Nähe grob aus.
- Laden und Zeichnen: `character::HumanBase` und `render::SkinnedForwardPass` in FuhGlGraphics.

## Verfahren

Nicht neu recherchepflichtig: lineares Skinning, lineare Formen, Unterteilung nach Catmull-Clark und Vereinfachung mit
quadratischem Fehlermaß sind seit Jahrzehnten veröffentlichte Standardverfahren. Sie laufen hier nur beim Erzeugen der
Datei oder sind in FuhGlGraphics schon in Gebrauch. Das ist eine technische Einordnung, keine rechtliche Freigabe.
