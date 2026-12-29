# Level-Dokument v2 (M3.3, Geo-Welt seit M3.5, Dungeon-Welt seit M3.6)

Editor und Player verwenden dieselben Headless-Dokumente aus
`<fuhgame/project/level.hpp>` und den Szenen-Materializer aus
`<fuhgame/project/level_scene.hpp>`. Ein Level kennt stabile Platzierungs-IDs
und verweist über die logischen IDs des Projektmanifests auf Prefab- und
optionale Varianten-JSON-Dateien. Die tatsächliche Laufzeit-Hierarchie wird
vom vorhandenen FuhGlGraphics-Szenengraphen und SceneBindings verwaltet.

## Drei Modi

| Modus | Inhalt |
| --- | --- |
| authored | Handgesetzte Platzierungen, auch ein leeres Level; kein Seed nötig |
| procedural | Registrierter Generator mit ID, Version, Seed und Parametern |
| hybrid | Generator plus handgesetzte Platzierungen und gezielte Overrides |

Ein Beispiel mit Generator und manueller Platzierung:

```json
{
  "formatVersion": 1,
  "id": "courtyard",
  "mode": "hybrid",
  "authored": [
    {
      "id": "manual-marker",
      "prefabAsset": "marker-prefab",
      "variantAsset": null,
      "transform": {
        "translation": [12, 0, 0],
        "rotation-degrees": [0, 0, 0],
        "scale": [1, 1, 1]
      }
    }
  ],
  "generator": {
    "id": "demo-row",
    "version": 1,
    "seed": 42,
    "parameters": {"spacing": 3}
  },
  "overrides": [
    {"targetId": "generated-0", "replacement": null},
    {
      "targetId": "generated-1",
      "replacement": {
        "id": "generated-1",
        "prefabAsset": "marker-prefab",
        "variantAsset": null,
        "transform": {
          "translation": [10, 0, 0],
          "rotation-degrees": [0, 0, 0],
          "scale": [1, 1, 1]
        }
      }
    }
  ]
}
```

Ab `formatVersion` 2 ist zusätzlich `"world"` verpflichtend (`null` ohne Welt).
v1-Dokumente ohne dieses Feld werden weiter gelesen, im Speicher zu v2 migriert und als
v2 gespeichert. Höhere Versionen werden abgelehnt.

Alle Felder sind verpflichtend, ungenutzte Optionen verwenden `null` bzw.
leere Arrays. Stabile IDs folgen der v1-Konvention des Projektmanifests.
TRS-Werte bestehen aus genau drei endlichen Zahlen; die Grenzen und
Euler-Konvention sind dieselben wie bei
[`scene.transform`](prefabs.md#szenen--und-asset-anbindung).
`variantAsset` ist optional (null) und muss bei Angabe ein anderer, im
Manifest registrierter Asset-ID sein. Das Varianten-Dokument wird später
gegen die Basis-Prefab-Datei geprüft.

## Kollisionsgeometrie je Instanz (optionales Feld seit P4.2)

Eine Platzierung in einem v2-Level kann neben `bodyProperties` eine unabhängige
`colliders`-Map besitzen. Schlüssel ist die stabile Prefab-Entity-ID (max.
256 Einträge je Platzierung); jeder Eintrag ersetzt genau eine Körperform:

```json
"colliders": {
  "base": {"shape":"capsule", "size":[0.75,2,0.75], "offset":[0.5,-0.25,0]}
}
```

- `shape`: `box`, `ball`, `capsule`, `cylinder`; stationär nur `box`.
- `size`: drei volle Abmessungen in Metern vor Skalierung (je 0,1–100).
  Bei Kugeln X=Y=Z, bei Kapseln/Zylindern X=Z; Kapsel-Y ist mindestens X.
- `offset`: XYZ in Metern vor Skalierung (je -100 bis +100), additiv zur
  üblichen unteren Mitte. Die Achsen sind beim Spawn wie bei bisherigen
  Spielkörpern weltparallel, nicht die gedrehten visuellen Node-Achsen.

Die Map gilt auch für generierte Platzierungen über deren bestehende
Replacement-Overrides. Instanziierung löst erst Prefab/Variante auf, dann
Geometrie und Material pro Entity. Fehlende/stale Entity-IDs und ungültige
Formen führen zu Transaktions-Rollback; andere Instanzen bleiben unverändert.
Fehlt die Map, bleibt die alte Geometrie unverändert. Kein Asset wird
umgeschrieben. Ein altes Engine-Build ohne dieses optionale Feld kann
entsprechend neue Level nicht lesen. [Tutorial 17](../tutorials/17-kollisionsformen.md).

## Körper-Eigenschaften je Instanz (optionales Feld seit P4.1)

Ein Placement (auch die vollständige `replacement` eines generierten Objekts)
kann optional ein `bodyProperties`-Objekt enthalten. Schlüssel sind stabile
**Entity-IDs innerhalb seines Prefabs** (nicht Laufzeithandles). Jeder Eintrag
ersetzt die vier Eigenschaften eines existierenden, dynamischen `physics.body`:

```json
"bodyProperties": {
  "base": {"mass": 4.125, "bounce": 0.125, "friction": 0.875, "ccd": false}
}
```

Masse: 0,05–1000 kg; Rückprall und Reibung: 0–1; `ccd`: boolesch. Alle Werte
müssen vorhanden und gültig sein. Maximal 256 Einträge pro Placement;
die normale Level-/Entity-Grenze gilt zusätzlich. Das Fehlen eines Eintrags
bedeutet, dass die zugrunde liegenden Prefab-/Variantenwerte gelten. Leere
Maps werden nicht gespeichert. Ältere Projekte ohne dieses optionale Feld
bleiben lesbar; ältere Engine-Versionen können Level mit dem neuen Feld nicht
lesen. Der Level-Materializer prüft die Entity-ID und dass tatsächlich ein
dynamischer Körper vorliegt. Die Werte werden nach der Variantenauflösung in
nur diese Instanz geschrieben – auch im standalone Player. Eine ungültige
Referenz bricht die gesamte Materialisierung ohne Teilzustände ab. Form,
Größe, vorhandene Beziehungen und Quelldateien bleiben unverändert.
`level_duplicate` kopiert die Instanzwerte; spätere Änderungen an der Kopie
sind unabhängig. `body_set_properties` mit `properties: null` entfernt einen
vorhandenen Eintrag. Alles wird erst mit `project_save` dauerhaft gespeichert.

## Physik-Verbindungen (optionales v2-Feld)

`joints` verbindet zwei **authored** Placement-IDs mit jeweils genau einer
`physics.body`-Komponente. Die Level-Datei speichert keine Bullet-Handles.
Fehlt das Feld, besitzt das Level keine Verbindungen; alte v1/v2-Dateien
bleiben lesbar. Ein älterer Editor ohne diese Erweiterung kann Level mit
`joints` nicht öffnen. Leere Listen werden beim Speichern weggelassen.

```json
"joints": [
  {"id":"link","a":"box-a","b":"box-b","kind":"fixed","axis":"z","limitDegrees":null},
  {"id":"hinge","a":"halterung","b":"ball","kind":"hinge","axis":"z","limitDegrees":90,"pivotOffset":[-1,0.5,0],"motor":{"speedDegreesPerSecond":45,"maxTorque":100}}
]
```

- Maximal 256 Verbindungen pro Level; stabile, eindeutige IDs und höchstens
  eine Verbindung je ungeordnetem Paar. Beide Endpunkte müssen verschieden sein.
- `fixed`: feste Verbindung, Achse `z`, Grenze `null`.
- `hinge`: Drehachse `x`, `y` oder `z` in Weltkoordinaten, symmetrischer
  Winkelbereich von minus bis plus `limitDegrees` (1–179 Grad), `null` für frei.
- Standardmäßig liegt der Verbindungspunkt in der Mitte der beiden Schwerpunkt-Ruhepositionen.
  Optional verschiebt `pivotOffset` ihn um drei endliche Weltachsen-Abstände (X/Y/Z in Metern,
  je ±1.000.000; fehlend = Mitte). Derselbe Offset folgt beim Editieren dem Mittelpunkt.
  Editor und Player berechnen ihn beim Start identisch; Solver-Laufzeitdaten ändern niemals das Dokument.
- `slider` (ab P3.5): verschiebt B relativ zu A entlang der Weltachse
  `x`, `y` oder `z` beim Spielstart; relative Drehung ist gesperrt.
  Optional `travelMeters: [untereGrenze, obereGrenze]` in Metern, relativ zur
  Ausgangsposition; beide Grenzen müssen null einschließen, im Bereich
  ±1000 m liegen und mindestens 0,01 m auseinanderliegen. Fehlend oder
  `null` = freier Schieber. `limitDegrees` muss `null` sein.
  Optional `sliderMotor` mit exakt `speedMetersPerSecond` (−20 bis +20 m/s)
  und `maxForce` (0,01–100.000 N). Nullgeschwindigkeit bremst; fehlt der
  Motor oder ist er `null`, bleibt der Schieber passiv. Scharnier- und
  Schieber-Felder dürfen nicht vermischt werden.
- Ein Scharnier kann ab P3.4 optional einen `motor` besitzen. Das Objekt enthält
  genau `speedDegreesPerSecond` (−360 bis +360 Grad/s) und `maxTorque`
  (0,01 bis 100.000 Newtonmeter, beide endlich). Positive Werte drehen B
  relativ zu A um die gewählte Achse; negative Werte umgekehrt. Bei null
  Geschwindigkeit bremst der Motor; fehlt das Feld oder ist es `null`, bleibt
  das Gelenk passiv. Feste Verbindungen erlauben keinen aktiven Motor.
  Die Winkelgrenzen gelten weiterhin; der Motor ist keine Positionssteuerung.
  Alte Level bleiben lesbar, ältere Reader verstehen das neue Feld nicht.
- Die Dokumentprüfung validiert IDs und Felder ohne Datei-I/O. Die
  Materialisierungsprüfung verlangt genau einen Körper pro Endpunkt und mindestens
  einen dynamischen Körper. Eine `physics.body`-Box mit `stationary:true` ist eine
  feste kollidierende Halterung. Zwei Halterungen, Trigger, andere statische Deko,
  generierte Objekte und Mehrkörper-Prefabs sind nicht zulässig.
  Die optionale Pivot-Erweiterung benötigt P3.3 oder neuer.
- Löschen eines Endpunkts im Editor entfernt die zugehörigen Verbindungen;
  Undo stellt Objekt und Verbindungen gemeinsam wieder her. Duplizieren
  eines Körpers kopiert keine Verbindung.

Beispiel für einen Aufzug mit zwei Metern Weg nach oben ab Ruheposition:

```json
{"id":"lift","a":"halterung","b":"plattform","kind":"slider","axis":"y",
 "limitDegrees":null,"travelMeters":[0,2],
 "sliderMotor":{"speedMetersPerSecond":1.5,"maxForce":100}}
```

Alte Level ohne die neuen Felder bleiben lesbar und ihr kanonisches Format
bleibt unverändert. Reader vor P3.5 können keine Slider-Dokumente lesen.

Ab P3.6 kann ein Scharnier oder Schieber alternativ zu einem
Geschwindigkeitsmotor einen `servo` mit `target`, `maxSpeed`, `maxEffort`
und optionalen `actions` enthalten. Die Einheiten entsprechen dem Gelenk
(Grad, Grad/s, Nm bzw. m, m/s, N). Ziel und alle Aktionsziele müssen
innerhalb der Grenzen liegen; freie Scharniere erlauben ±179 Grad,
freie Schieber ±1000 m. Tempo mindestens 0,01, höchstens 360 Grad/s
bzw. 20 m/s; Kraft/Drehmoment 0,01–100.000. Eine Regel besteht aus
`trigger` (stabile authored Placement-ID mit genau einer Zone),
`phase` (enter/exit) und `target`. Bis zu 32 Regeln pro Gelenk,
je Zone/Phase maximal eine; eine Zone darf mehrere Gelenke steuern.
Der Trigger behält seine eigenen Filter und Einmal-Semantik.
Beim Entfernen einer Zone werden betroffene Regeln entfernt (Undo möglich).

Ab P3.7 kann die Figur in nativen Bullet-Spielsitzungen auf jeder tatsächlich
begehbaren dynamischen Auflage mitfahren. Dafür existiert bewusst kein
zusätzliches Plattform- oder Pfad-Feld: Das bestehende `physics.body` und
die physischen Bewegungen des Körpers genügen. Gelenke, Antriebe und
Trigger bleiben unabhängige optionale Bausteine. Die mitfahrende Figur,
Laufzeitpose und Auflage-ID werden nicht in die Leveldatei geschrieben.
Siehe [Tutorial 12](../tutorials/12-bewegliche-plattformen.md).

Ab P3.8 akzeptiert `kind` zusätzlich `ball` (freies Kugelgelenk).
Die bisherigen Endpunktregeln gelten. `pivotOffset` darf wie bei anderen
Verbindungen einen XYZ-Offset in Metern enthalten. `axis` wird weggelassen
oder auf den kanonischen Wert `z` gesetzt; sie definiert keine Drehachse.
Winkel-/Weggrenzen, Motoren und Positionsservos sind für `ball` ungültig.
Alle drei relativen Drehfreiheitsgrade bleiben erhalten. Beispiel:

```json
{"id":"socket","a":"halterung","b":"pendel","kind":"ball","pivotOffset":[-1,0.5,-0.6]}
```

Ältere Reader benötigen ein Update, um `ball` zu laden.
[Tutorial 13](../tutorials/13-kugelgelenke.md) erklärt die freie Anordnung.

Ab P3.9 ist `kind: "spring"` eine passive axiale Feder/Dämpfer-
Verbindung mit der gewählten X/Y/Z-Achse, optionalem Pivot und
`travelMeters` (wie Schieber). Ein vollständiges `spring`-Objekt
mit drei endlichen SI-Werten ist Pflicht. Positive Ruhelage bedeutet
Verschiebung B relativ zu A entlang der Achse; Null entspricht der
zusammengebauten Pose. Mindestens k oder c muss positiv sein.
Keine Motor-, Servo- oder Winkelparameter für diesen Typ.

```json
{"id":"shock","a":"halterung","b":"gewicht","kind":"spring","axis":"y",
 "travelMeters":[-2,1],"spring":{"stiffnessNewtonsPerMeter":30,
 "dampingNewtonSecondsPerMeter":8,"equilibriumMeters":-0.5}}
```

Die Koeffizienten liegen in [0,100000] N/m bzw. N·s/m, die Ruhelage
in [−1000,1000] m und ggf. innerhalb der Weggrenzen. Effektive
Solver-Werte können massen-/zeitschrittabhängig begrenzt werden;
keine Änderung der gespeicherten Werte. Ohne Bullet bleibt das
Dokument bearbeitbar, nicht spielbar. Ältere Reader müssen für
diesen neuen Typ aktualisiert werden. [Tutorial 14](../tutorials/14-federn-und-daempfer.md).

Ab P3.10 darf jede Verbindungsart zusätzlich ein optionales
`breakLimits`-Objekt enthalten. Es hat mindestens eines der Felder
`forceNewtons` bzw. `torqueNewtonMeters` (endliche Werte von 0,01
bis 100.000.000). Fehlende Felder werden nicht überwacht; beide
fehlen nur, wenn das komplette Objekt weggelassen oder null ist.
Die Schwellen beziehen sich auf die resultierende native
Constraint-Reaktionskraft bzw. das Moment um einen der
Körpermassenschwerpunkte, im jeweiligen Tick. Beispiel:

```json
{"id":"weak","a":"halterung","b":"gewicht","kind":"fixed",
 "breakLimits":{"forceNewtons":5,"torqueNewtonMeters":20}}
```

Der Bruch löscht nur den Laufzeit-Constraint, nie die authored
Verbindung. Stoppen und erneutes Spielen stellt sie wieder her.
Ohne zusätzliche Felder bleiben alte Level unverändert lesbar.
Ältere Reader müssen für `breakLimits` aktualisiert werden.
[Tutorial 15](../tutorials/15-brechbare-verbindungen.md).




Siehe [Editor-Bedienung](editor.md#verbindungen) und
[Physik-Runtime](physics-engine.md#p32--verbindungen-im-level-und-editor).

## Geo-Welt (v2)

`world` legt echtes Gelände unter die Platzierungen. Das Level speichert nur
Referenzen und Parameter, keine erzeugten Meshes:

```json
"world": {
  "kind": "geo",
  "heightmapAsset": "plauen-heightmap",
  "featuresAsset": "plauen-osm",
  "seed": 1,
  "grid": 257,
  "worldSize": null
}
```

| Feld | Bedeutung |
| --- | --- |
| `heightmapAsset` | Manifest-Asset der Höhenkarte (PNG). Die Sidecar-JSON gleichen Namens liegt daneben. |
| `featuresAsset` | Optional: OSM-Flüsse, Seen, Straßen, Gebäude und Landnutzung in Höhenkarten-Pixeln |
| `seed` | Prozedurale Details (Vegetation, Material) |
| `grid` | Geländeauflösung 33–1025 Samples pro Seite |
| `worldSize` | Welteinheiten über den quadratischen Ausschnitt; `null` = echte Meter (1 Einheit = 1 m) |

### Landschaft: Pflanzen, Wind, Tiere, Epoche

Optional im geo-`world`. Fehlt `landscape`, bleibt alles wie bisher (wenige Pflanzen, keine
Texturen, kein Wind). Fehlende Felder bekommen den Standardwert.

```json
"landscape": { "era": "medieval", "trees": 6000, "bushes": 7000, "treeSize": 2, "grass": 150000, "wind": 5 }
```

| Feld | Bedeutung | Standard |
| --- | --- | --- |
| `era` | Häuser, Straßen, Brücken: `modern`, `medieval`, `antique`. `medieval` macht aus den heutigen Umrissen krumme Fachwerkhäuser, Scheunen und mittelalterliche Kirchen | `modern` |
| `climate` | Pflanzen und Bodenfarbe: `zones` (warm in der Mitte der Karte, kalt am Nord- und Südrand, für erfundene Welten) oder `temperate` (überall Mitteleuropa, für echte Orte) | `zones` |
| `trees`, `bushes` | Höchstzahl, 0–20000. Wo sie stehen, bestimmen Landnutzung und Klima | 1500, 2000 |
| `treeSpacing` | kleinster Abstand zweier Bäume, 2–50 | 5 |
| `conifers` | Anteil an Fichten und Tannen, 0–1, in Gruppen; gedacht für `climate` „temperate“ | 0 |
| `treeSize` | vergrößert Bäume bis höchstens etwa 20 Einheiten, 1–4. Der Generator baut meist 3–5 hohe | 1 |
| `variants` | verschiedene Pflanzen je Klima, 1–16. Mehr kostet Ladezeit | 3 |
| `grass` | Grasbüschel rund um die Platzierungen, nur Bild „high“, 0–200000 | 40000 |
| `flowers` | [Wildblumen](#wildblumen), Höchstzahl der Büschel, 0–40000; „standard“ zeigt ein Drittel | 0 |
| `roadWear` | [alte Wege und Brücken](#alte-wege-und-brücken), 0–1; nicht mit `era` „modern“ | 0 |
| `walkAll` | Figuren finden ihren Weg über das ganze Level statt nur rund um die Platzierungen | `false` |
| `clearRadius` | so weit bleiben Platzierungen frei von Pflanzen und Steinen | 6 |
| `wind`, `windDirection` | m/s und Grad, wohin er weht (0 = +Z). Wolken, Regen und Sturm verstärken ihn ([Wind](#wind-laub-und-schritte-im-gras)) | 4, 45 |
| `life` | Vögel über Seen und Wäldern, Insekten, treibende Blätter; nachts Glühwürmchen | `true` |

| `colour` | Stärke aller Farben im Bild „high“, 0,5–2 | 1 |
| `mood` | eigener Nachbearbeitungsschritt im Bild „high“, 0–1: Bodennebel, Farben nach Tageszeit, schärferes Relief, dunklere Ecken | 0 |
| `fields` | Felder, höchstens 128, siehe unten | leer |
| `paths` | Feldwege, höchstens 128, siehe unten | leer |
| `scenery` | Kulisse, höchstens 1024, siehe unten | leer |
| `plants` | einzelne Bäume an festen Orten, höchstens 2048, siehe unten | leer |
| `pads` | ebene Standplätze, höchstens 1024, siehe [Boden und feste Kulisse](#boden-und-feste-kulisse) | leer |
| `settle` | Platzierungen, die höchstens so viele Meter über oder unter dem Boden liegen, stehen genau darauf, 0–10; 0 = aus | 0 |
| `flocks` | eigene Vogelschwärme, höchstens 16, siehe unten | leer |

```json
"fields": [{"crop": "strips", "x": -120, "z": 40, "width": 45, "length": 80, "turn": 20, "seed": 7}],
"paths": [{"width": 2.6, "points": [[-95, 40], [-80, 52], [-60, 55]]}],
"scenery": [{"model": "barn", "x": -95, "z": 30, "turn": 90}]
```

- **Felder** (`<fuhgame/project/field_mesh.hpp>`): `crop` ist `wheat`, `rye`, `plough`, `stubble`, `cabbage`, `flax`, `flowers` oder
  `strips` (schmale Streifen mit wechselnder Frucht). Sie folgen dem Gelände, die Furchen schwingen leicht, die Ränder sind
  unregelmäßig und gehen in die Bodenfarbe über. Aus der Ferne werden die Reihen breiter und flacher.
- **Stimmung (`mood`):** ein eigener Schritt nach dem Tone Mapping (`tools/player/mood_pass.cpp`, FuhGlGraphics `addPostPass`):
  Nebel in Senken, dichter nachts und am Morgen, warme Lichter und kühle Schatten nach Sonnenstand, etwas Schärfe für das Relief.
- **Feldwege:** folgen dem Gelände, mit runden Kurven, zwei Radspuren und Gras in der Mitte. Auch auf grauem oder braunem Boden bleiben die Spuren erdfarben. Nur Bild, kein Weg für NPCs.
- **Kulisse:** Modelle eines Spielmoduls oder aus der Mesh-Bibliothek. Sie stehen von selbst auf dem Boden, mehrere Bilder laufen
  in einer Schleife. Ob man hindurchlaufen kann, sagt das Modell, siehe [Boden und feste Kulisse](#boden-und-feste-kulisse).
  `size` (0,2–5) vergrößert oder verkleinert ein Modell, etwa für Bäume verschiedener Höhe.
- **Einzelne Bäume** (`LevelPlant`): `{"x": 12, "z": -4, "height": 9}` setzt einen Baum aus dem erzeugten Wald an einen festen Ort, etwa
  in einen Garten oder nach einer Vermessung. Er teilt Mesh, Wind, Fernbild und Sammelzeichnung mit dem Wald; darum muss `trees` über 0 liegen.
- **Vogelschwärme** (nur mit `life`): `{"x": 0, "z": 0, "height": 25, "radius": 25, "count": 12, "size": 1}` kreist über einem Ort. `size` über 1 macht
  die Vögel für eine weit entfernte Kamera sichtbar. Nachts und bei starkem Regen fliegen sie nicht, direkt vor der Kamera auch nicht.
- **Kulisse, die umhergeht** (`runtime::Roamer`, `<fuhgame/runtime/roaming.hpp>`): für Vieh, Hunde, Dorfbewohner.
  `{"model": "cow", "x": 10, "z": 5, "turn": 0, "roam": 6, "speed": 0.6, "walk": "cow-walk", "day": true}`

  | Feld | Bedeutung | Standard |
  | --- | --- | --- |
  | `roam` | Umkreis in Metern, 0–80; 0 = steht still | 0 |
  | `speed` | m/s, 0,1–8 | 1 |
  | `walk` | Modell beim Gehen; seine Schrittlänge (`Model::stride`) bestimmt das Tempo der Bilder | wie `model` |
  | `day` | geht in der Dämmerung heim und kommt morgens wieder; ohne `day` bleibt es nachts stehen | `false` |

  Modelle blicken nach +Z. Häuser, Wasser und [feste Kulisse](#boden-und-feste-kulisse) meidet sie. Mit einem Klang `voice.<Modell>` [redet sie](audio.md), solange sie unterwegs ist.
  Spielregeln, Gegner und Spielstand sehen sie nicht. Weiter als 170 m von der Kamera wird sie nicht gezeichnet.
- Auf beiden wachsen keine Bäume und kein Gras. Der Player zeigt sie; in der 3D-Ansicht des Editors fehlen sie noch.

#### Alte Wege und Brücken

`"roadWear": 1` lässt Straßen in die Landschaft wachsen: Der Rand franst Stein für Stein aus, Erde liegt in den Fugen, es gibt Schlaglöcher,
auf ebenem Boden mit Pfützen, dazu Grasbüschel, Blumen und Steine am Rand. Pflaster geht am Ende in Erde über. Über Wasser
führt eine gepflasterte Straße auf einer Steinbrücke mit Buckel, ein Feldweg auf einer Holzbrücke aus einzelnen Bohlen.
Alles ist Relief aus Texturen: im Bild „high“ Parallax und Normal Map, in „standard“ Bump Mapping aus der Helligkeit.
Technik: [FuhGLCore „Worn surfaces“](https://github.com/FuhMhanShu/FuhGLCore/blob/main/docs/USER_GUIDE.md), `tools/player/town_look.cpp` (`Wayside`).

#### Wildblumen

`"flowers": 15000` streut Margeriten, Mohn, Kornblumen, Hahnenfuß, Glockenblumen und Klee in Flecken auf offenes Gras, nie auf Wege, Felder oder
Bauplätze. Im Bild „high“ wiegen sie sich im Wind und gehören zum Schalter „Gras“, in „standard“ stehen weniger und einfachere.

#### Wind, Laub und Schritte im Gras

`tools/player/breeze.cpp` rechnet das für beide Bildarten, ohne Einstellung im Spiel:

- **Wetter:** Aus `wind` und dem `runtime::Daylight` des Spiels (`clouds`, `rain`, `storm`) wird die Windstärke. Sie schwillt langsam an und ab.
- **Pflanzen:** Bäume, Büsche und Gras biegen sich, Böen laufen als Wellen hindurch. In „high“ macht das `VegetationWind`, in „standard“ `ForwardLook::wind`.
- **Laubwirbel:** Alle 10 bis 60 Sekunden hebt sich unter einem Baum in der Nähe trockenes Laub, bei Wind öfter, bei Regen nicht. Braucht `life`.
- **Schritte:** Die acht nächsten Figuren drücken Gras und Büsche zur Seite, sie richten sich danach wieder auf.

### Boden und feste Kulisse

```json
"settle": 2,
"pads": [{"x": 12, "z": -4, "radius": 3.4}]
```

- **Standplätze (`pads`):** Auf schrägem Boden versinkt Breites auf einer Seite und schwebt auf der anderen. Ein Standplatz macht den Boden im
  Umkreis `radius` (1–40 m) eben, auf der mittleren Höhe, und läuft am Rand weich aus. Neben einer Straße nimmt er deren Höhe. Nah beieinander
  liegende Plätze werden zu Terrassen. Das geschieht einmal beim Laden, also ohne Kosten im Spiel, und gilt für Bild, Wege und Physik zugleich.
- **Höhe (`settle`):** Die Höhe einer Platzierung im Level muss dann nur ungefähr stimmen. Was absichtlich schwebt, liegt höher als dieser Wert.
  Auf einem Standplatz halb auf der Straße steht es bis zu 20 cm höher, damit kein Pflaster hindurchscheint.
- **`ModelMesh::stand`** für Kulisse und `runtime::Prop`: `Upright` steht senkrecht, `Lean` legt sich an den Hang (Zaun, Hecke, Auto, höchstens
  25 Grad), `Follow` steht senkrecht auf der Höhe unter seinem Fuß (Laterne neben ihrem Punkt).
- **`ModelMesh::solid`** für Kulisse: `Mesh` nimmt die Wände (die Fläche mit Textur, sonst das erste Bild), `Box` den Kasten darum, gut für Zäune und
  Autos mit Lücken, `No` lässt alle durch. Feste Kulisse gilt für NPCs, Helden, rollende Körper, Klicks und die Kamera. Der Player meldet beim
  Laden `Solid scenery: N triangles`. Umhergehende Kulisse ist nie fest.
- **`ModelMesh::solid`** für `runtime::Prop`: Türme, Burgmauern oder ein Wohnmobil, die ein Modul aufstellt, sperren die Laufwege unter sich
  (`runtime::SolidProps`), mit ihren Wänden zwischen Knie- und Kopfhöhe oder ihrem Kasten. Verschwindet das Prop, ist der Weg wieder frei. Das gilt für
  NPCs und Helden, nicht für rollende Körper, und es braucht kein eigenes `Obstacle`.

Warum nicht alles als Körper der Physik? Türme und Zäune würden auf Schrägen kippen, rutschen und in jedem Bild rechnen. Fest stehende Dinge
gehören in die Kollisionswelt; die Physik benutzt sie von dort, etwa wenn ein Fass gegen eine Hauswand rollt.

Alles kommt aus FuhGlGraphics (`VegetationWind`, `AmbientLifeSystem`, `scatterGrass`,
`makeFacadeTextures`); der Player verbindet es nur (`tools/player/living_landscape.hpp`):

- **high:** Bäume und Büsche sind Instanzen, biegen sich im Wind und werden einzeln aussortiert.
  Wände und Dächer haben Farbe, Normal-Map und Parallax-Relief.
- **standard** (auch Raspberry Pi): gleiche Pflanzen, stark vereinfacht und fest in den Chunks;
  kein Gras. Wände, Dächer und Wege haben bis 60 m Entfernung Normal Map und einen einzelnen Parallax-Schritt (Schalter `relief`). Im Wind bewegen sie sich auch hier.
- `simplifyPlants` kürzt jede Pflanze beim Laden auf 2.500 (high) oder 600 Dreiecke (standard).
  Der Generator baut bis zu 28.000, fast nur lose Blätter. Die kann `reduceMesh` nicht
  verschmelzen, deshalb bleiben dicke Äste und weniger, dafür größere Blätter.
- **Straßen, Brücken, Wasser, Licht** gehören dazu (`tools/player/town_look.hpp`):
  - Straßen bekommen helles Natursteinpflaster mit unregelmäßigem Rand (`medieval`), Asphalt (`modern`) oder Platten (`antique`), Feldwege
    Schotter. Steinbrücken haben eine gepflasterte Fahrbahn und Mauerwerk.
  - Flüsse und Seen aus OSM sind sichtbar: „high“ mit Strömung und Spiegelung, „standard“ als Fläche. In beiden treiben
    Schaumstreifen flussabwärts.
    Lange, schmale Wasserflächen vorher in einen Flusslauf umwandeln, sonst liegen sie flach wie ein See
    (Beispiel: `tools/crop_geo.py` in FuhTowerDefense).
  - In der Dämmerung sinkt die Sonne und wird orange, nachts scheint ein bläulicher Mond. Knapp ein
    Drittel der Fenster leuchtet, Fackeln an Straßen brennen.
- **Ferne** (`surroundings`, `horizonTrees`): Rund um die Karte liegen erfundene Hügel mit Wald, damit eine flache
  Kamera einen Horizont sieht. Nur Bild, keine Kollision; der Wald nur in „high“.
- **Impostors** (nur „high“): Bäume und Büsche ab 130 m sind ein Bild auf einem Viereck statt eines Meshes. Ihre Schatten
  kommen weiter vom Mesh. Messung auf echter Hardware offen.
- Schatten folgen der Biegung nicht, das fällt erst bei Sturm auf. Bäume haben keine Kollision.
- Mit `ambience` ändern sich auch die Geräusche: Vögel am Tag, Grillen nachts, Regen.

`generateLevelWorld()` aus `<fuhgame/project/level_world.hpp>` erzeugt daraus mit dem
FuhGlGraphics-Geo-Import (`procedural/heightmap_import.hpp`, `procedural/geo_features.hpp`)
eine `GeneratedWorld`. Editor und `fuhgame_player` nutzen denselben Aufruf. Prozedurale
Siedlungen sind aus; Gebäude kommen nur aus OSM. Die Daten erzeugt der Editor-Befehl
[`geo_import`](editor.md#geo-import-overpass-api) oder die FuhGlGraphics-Werkzeuge
`tools/geo_prep/fetch_terrarium.py` und `fetch_osm.py`; Ortsnamen löst `geocode.py` auf,
Vorschaubilder für die Karte erzeugt `map_preview.py`.

## Dungeon-Welt (v2)

`"kind": "dungeon"` erzeugt statt Gelände einen modularen Dungeon mit dem FuhGlGraphics-Generator
`procedural/dungeon_level.hpp`: Räume auf einem Zellenraster, Korridore mit Portalen, optional
Türen, Möbel, Behälter und Lichter in der gewählten Epoche. Gespeichert werden nur Parameter;
dieselben Werte ergeben immer denselben Raumgraphen (`topologyHash`).

```json
"world": {
  "kind": "dungeon", "seed": 7, "era": "medieval",
  "gridWidth": 6, "gridDepth": 6, "roomCount": 9, "loops": 2,
  "largeRoomChance": 0.45, "cellSize": 9, "doorChance": 0.5,
  "furnish": true, "ornate": true
}
```

| Feld | Bedeutung |
| --- | --- |
| `seed` | Layout-Seed (0 … 2³²−1) |
| `era` | `medieval`, `antique` oder `modern` (Architektur und Requisiten) |
| `gridWidth`, `gridDepth` | Zellenraster 2–24 je Achse |
| `roomCount` | 2–64 Räume, höchstens Breite × Tiefe |
| `loops` | 0–64 zusätzliche Verbindungen (Rundwege) |
| `largeRoomChance` | 0–1, Anteil der Räume über 2×1 oder 2×2 Zellen |
| `cellSize` | 6–20 Einheiten Rasterabstand |
| `doorChance` | 0–1, Portale mit Tür (Schatzkammern und Ausgang immer) |
| `furnish`, `ornate` | Möbel und Lichter; Fliesen, Mauerwerk und Zierleisten |
| `grandRooms` | 0–8, wahlfrei: große Hallen aus 6 bis 9 Zellen, abwechselnd Kapelle und Speisesaal |
| `decay` | 0–1, wahlfrei: Spinnweben, Schutt, Knochen, Moos, Stützbalken (nur fürs Auge) |
| `crooked` | 0–1, wahlfrei: schiefe Wände, keine rechten Winkel; Durchgänge bleiben offen |
| `chapels`, `prisons`, `kitchens`, `armories`, `libraries`, `crypts` | 0–1, wahlfrei: Anteil der gewöhnlichen Räume mit dieser Rolle, höchstens zwei je Rolle |
| `gloom` | 0–1, wahlfrei: so viel des Lichts ohne Quelle fehlt. 0 = gleichmäßig hell, 1 = nur Fackeln, Lampen und die Laterne des Helden (`Hero::lantern`) |

#### Naturhöhlen

`"cave": 1` lässt aus dem Seed statt gemauerter Räume eine gewachsene Höhle entstehen: Kammern, verbunden durch gewundene Gänge. Kamera,
Platzierungen, Spawn-Regeln, Licht und Wege funktionieren wie im Dungeon, die Raumnummern sind Kammernummern. Raumarten und Türen gibt es nicht.

| Feld | Wirkung in der Höhle |
| --- | --- |
| `roomCount`, `loops`, `cellSize` | Zahl der Kammern (höchstens 32), zusätzliche Gänge, Abstand (doppelter Wert in Metern) |
| `grandRooms` | bis zu vier riesige Hallen mit 14 bis 23 m Radius und Felssäulen; mit `water` liegt in jeder zweiten ein See |
| `largeRoomChance` | Größe der Kammern und Hallen |
| `water` | 0–1: Pfützen und Seen, ab 0,5 dazu ein Bach mit Wasserfall, Stege und Brücken |
| `crystals`, `fungi` | 0–1: Kammern mit leuchtenden Kristallen oder Pilzen |
| `mines` | 0–1: Anteil der Gänge als Stollen mit Balken und Gleisen |
| `rugged` | 0–1: Wände aus Blöcken, Simsen und Spalten statt glattem Fels |
| `relief` | 0–1: Höhenstufen zwischen den Kammern, Rampen in den Gängen |
| `decay` | 0–1: mehr Tropfsteine und Geröll |

Weite Hallen rechnet die Engine mit gröberem Fels, damit der Speicher reicht.

`generateLevelDungeon()` aus `<fuhgame/project/level_world.hpp>` liefert Räume, Portale, Sockel,
Architektur-Meshes und die gebackenen Requisiten (`LevelDungeonContent`). Böden liegen auf y = 0,
das Raster liegt um den Ursprung; Decken werden nicht erzeugt. Editor, Play-Sitzung und
`fuhgame_player` nutzen denselben Aufruf. Kollision: Böden, Wände und Zierleisten als
Dreiecke, Möbel als Boxen, geschlossene Türen als Boxen über dem Portal (öffnen mit
[Interagieren](editor.md#türen)). Die Figur
startet bei der Platzierung `spawn`, sonst frei im Eingangsraum mit Blick zum ersten Portal.

### Raum-Overrides

Einzelne erzeugte Räume lassen sich ändern, ohne den Generator zu verlassen. Das optionale Feld
`roomOverrides` bindet die Änderungen an den Raumgraphen, für den sie gemacht wurden:

```json
"roomOverrides": {
  "topologyHash": "4847219342163503949",
  "rooms": [{"room": 3, "tag": "boss", "clearProps": true},
            {"room": 5, "tag": null, "clearProps": false, "type": "vault"}]
}
```

| Feld | Bedeutung |
| --- | --- |
| `topologyHash` | `topologyHash` des Layouts als Dezimaltext (64 Bit passen nicht in eine JSON-Zahl) |
| `room` | Raum-ID des Generators, aufsteigend sortiert, eindeutig, höchstens 64 Einträge |
| `tag` | Spiel-Kennzeichnung nach den ID-Regeln (z. B. `boss`, `treasure`) oder `null` |
| `clearProps` | Möbel und Lichter des Raums entfernen, z. B. für handgebauten Inhalt; Türen bleiben |
| `type` | optional: neue Raumrolle `hall`, `chamber`, `storage`, `vault` oder `workshop`; nicht für Eingang (Raum 0) und Ausgang |

Ein Eintrag braucht ein Tag, `clearProps` oder einen Typ. Mit `type` richtet der Generator
Möbel, Lichter, Zierrat und Türen nach der neuen Rolle aus (Zugänge zu Tresorräumen bekommen
immer eine Tür); der Raumgraph und damit `topologyHash` bleiben gleich, `generatedType` hält die
ursprüngliche Rolle. Spawn-Regeln mit `roomType` folgen der neuen Rolle. Raumgrößen ergeben sich
aus dem Raumgraphen und lassen sich nicht überschreiben. Passt der Hash nicht zum erzeugten Layout, schlägt
die Erzeugung mit einer Diagnose fehl, statt Änderungen auf fremde Räume anzuwenden. Der Editor
verwirft Overrides deshalb, sobald neue Parameter den Raumgraphen ändern (z. B. ein anderer Seed),
und meldet die Anzahl; Epoche, Türen oder Zierrat ändern den Graphen nicht. `LevelDungeonContent`
enthält die gefilterten Requisiten und `roomTags` je Raum; Spielcode kann darüber z. B. den
Bossraum finden.

### Spawn-Regeln

Das optionale Feld `spawnRules` (höchstens 32 Regeln) setzt Prefabs auf die Spawn-Sockel
(`room/<id>/spawn_<n>`, 2–4 je Raum) passender Räume:

```json
"spawnRules": [
  {"tag": null, "roomType": null, "prefabAsset": "marker", "count": 1},
  {"tag": "boss", "roomType": null, "prefabAsset": "boss", "count": 2}
]
```

| Feld | Bedeutung |
| --- | --- |
| `tag` | nur Räume mit diesem Override-Tag, oder `null` |
| `roomType` | nur Räume dieses Typs (`entrance`, `exit`, `hall`, `chamber`, `storage`, `vault`, `workshop`), oder `null` |
| `prefabAsset` | Prefab-Asset aus dem Manifest |
| `count` | 1–4 Instanzen je Raum, solange freie Sockel da sind |

Sind `tag` und `roomType` gesetzt, müssen beide passen; ohne beide gilt die Regel für alle Räume
außer dem Eingang. Regeln belegen die Sockel in Regelreihenfolge, Räume nach ID, und teilen sich
keinen Sockel. Jeder Spawn blickt zur Raummitte und heißt `dungeon-r<raum>-s<sockel>`. Da Regeln
an Tags und Typen hängen, überstehen sie einen Reroll. `LevelDungeonContent::spawns` enthält die
Platzierungen; Play-Sitzung und `fuhgame_player` hängen sie per `appendDungeonSpawns` an eine Kopie
des Levels und instanziieren sie wie authored Platzierungen. Eine authored Platzierung mit einer
Spawn-ID ist dann ein Fehler.

## Generatoren und manuelle Overrides

`LevelGenerators` ist eine Registry vertrauenswürdiger nativer Strategien.
Dokumente dürfen keine ausführbare Funktion und keinen Modulpfad bestimmen.
Eine ID bindet eine explizite Version; unbekannte Versionen werden beim
Auflösen abgelehnt, nicht stillschweigend aktualisiert.

Ein Generator erhält nur das gespeicherte `LevelGeneratorSpec` und liefert
eine geordnete Liste aus `LevelPlacement`. Für identische Version, Seed
(32-Bit unsigned) und Parameter muss er reproduzierbare IDs, Reihenfolge und
Werte erzeugen. Die Semantik seiner Parameter validiert der jeweilige
Generator. Die Engine prüft zusätzlich JSON-Struktur, endliche Zahlen,
UTF-8-Text, max. 16 Verschachtelungsebenen und 4096 Parameterwerte.

Overrides betreffen genau eine erzeugte stabile ID. `replacement: null`
unterdrückt sie; ein vollständiges Placement ersetzt sie, behält aber
dieselbe ID. Unbekannte Ziele, doppelte Ziele und Kollisionen zwischen
generierten und manuellen IDs führen zu einer Diagnose. Auch eine
unterdrückte erzeugte ID bleibt reserviert. Die Ergebnisreihenfolge ist
Generator-Reihenfolge (mit Ersetzungen/Entfernungen), dann authored-Reihenfolge.
Das Generatorergebnis wird nicht verändert oder als Mesh gespeichert.

Die Demo registriert lediglich eine neutrale, deterministische Marker-Reihe.
Sie ist kein Dungeon-Generator und legt keinen Grafikstil fest.

## Laden, Speichern und Auflösen

- `validateLevel`, `encodeLevel` und `decodeLevel` prüfen das Dokument ohne
  Datei-I/O und ohne Generatorausführung. Unbekannte Felder und doppelte
  JSON-Schlüssel werden abgewiesen. Das Format ist auf 1 MiB begrenzt.
- `saveLevel` schreibt über ein eigenes temporäres Verzeichnis und ersetzt das
  Zieldokument erst nach erfolgreichem Schreiben. Der vorhandene Elternordner
  muss innerhalb des Projekts liegen; symbolische Links auf das Ziel und
  verlinkte Elternpfade werden abgelehnt. Projektmanifest und registrierte
  Manifest-Assetpfade dürfen nicht überschrieben werden. Der Zielpfad muss
  auf .json enden. Es gilt dieselbe portable Pfadkonvention wie für das Manifest.
- `loadStartLevel` folgt dem gespeicherten `startLevel` aus dem Manifest.
  Fehlende Dateien und ungültige Daten lassen den bisherigen Output unverändert.
- `resolveLevel` ruft die registrierte Strategie auf und validiert deren
  Ergebnis und Override-Ziele; es entstehen noch keine Entities oder Nodes.

Die Dateiprüfung schützt nicht vor konkurrierenden Manipulationen zwischen
Prüfung und Nutzung; sie ist keine Sandbox. Es gibt keine fsync-Garantie.

## Szenenmaterialisierung

`instantiateLevel` löst das Level auf, liest verwendete Prefab-/Varianten-
Dokumente über sichere Projektpfade und validiert alle Dokumente vor
Szenenänderungen. Die Operation verwendet zustandslose lokale Caches für
die gelesenen Dokumente (max. 1 MiB pro Datei, 16 MiB insgesamt; max.
1024 aufgelöste Platzierungen und 8192 neue Runtime-Entities).

Jedes Level erhält einen Level-Root mit SceneBinding. Jede Platzierung
erhält darunter einen eigenen gebundenen Anchor-Node, der die lokale
Placement-TRS hält. Das bestehende Prefab wird darunter instanziiert.
Das hält Placement-TRS und die eigene Prefab-Root-TRS unabhängig und
vermeidet ein fehlerhaftes Zusammenfalten von Transform-Kompositionen.

Die AssetDatabase- und Adapter-Verträge sind dieselben wie in M3.2;
die bereits vorbereitete AssetDatabase muss zum Projekt passen. Prefab-
und Variantendokumente werden aus ihren Quelldateien geladen, die dort
referenzierten Grafik-Assets über die AssetDatabase. Bei einer verspäteten
Instanziierungsstörung entfernt die Level-Transaktion ausschließlich ihre
neu erzeugten Nodes, Entities und Bindings. Vorhandene Level bleiben gültig.
Der Rückgabewert `LevelInstance` enthält die Handles, keine zweite
Szenenhierarchie. Zum Entladen die Root-Entity zerstören und anschließend
`SceneBindings::synchronize()` aufrufen.

Noch offen: fachliche Generatoradapter für Seed-Welt und Platzierungen aus Dungeon-Sockeln,
automatische GPU-Mesh-/Materialadapter, grafische Editor-Shell, Undo/Redo,
Play-/Stop-Isolation und vollständige Performance-Abnahmen.

## Entwicklungsnachweis M3.3

![Tatsächlich ausgeführte Level-Demo](../images/m3-level.png)

[Originalausgabe](../images/m3-level.txt). Die Demo führt alle drei Modi
aus, speichert das hybride Level und lädt es über das Projektmanifest erneut.
Sie überprüft die konkreten gebundenen Nodes und ECS-Handles und entlädt
die ganze Instanz. Die PNG-Datei ist eine Darstellung realer Headless-Ausgabe,
kein Screenshot einer Editor-Oberfläche oder gerenderten Dungeon-Szene.

Der Unit-Test `project_level` prüft zusätzlich strikte JSON-Validierung,
deterministische Auflösung, Generatorversion und Fehlerfälle, sichere
Dateipfade, Varianten-TRS, späten Rollback und Lebenszyklus. Der separat
gebaute Paket-Consumer lädt das öffentliche Level-API.

Reproduktion (siehe auch [M3.2](prefabs.md#reproduktion-der-entwicklungsnachweise)):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target fuhgame_project_manifest_demo fuhgame_prefab_demo fuhgame_scene_prefab_demo fuhgame_level_demo
python tools/capture_headless_docs.py build/fuhgame_project_manifest_demo build/fuhgame_prefab_demo build/fuhgame_scene_prefab_demo build/fuhgame_level_demo
```

## Kontaktmaterialien (seit P4.3)

Optionales Feld auf v2-Level-Ebene:
```json
"materialPresets": {"grip":{"friction":0.625,"bounce":0.8}}
```

Optionales Feld je Placement bzw. Replacement:
```json
"bodyMaterials": {"base":{"friction":0.625,"bounce":0.8}}
```

Jeweils genau zwei endliche Zahlen zwischen 0 und 1; Schlüssel sind
gültige IDs, maximal 64 eigene Vorlagen je Level und 256 Körper je Placement.
Die eingebauten Vorlagen-IDs `wood`, `metal`, `rubber`, `ice` sind
reserviert und werden nicht gespeichert. Angewendete Werte sind Kopien.
Keine Vorlagenbindung, keine automatische Änderung bestehender Körper.
Körper-IDs müssen auf ein tatsächliches `physics.body` zeigen; auch feste
Kisten sind zulässig. Die Kontaktwerte gelten nach Prefab/Variante und
`bodyProperties`. Fehlende Felder behalten alte Semantik, ältere Reader
können Level mit den neuen Feldern nicht lesen. Null beim Materialcommand
entfernt nur dieses Overlay; vollständiges Setzen/Reset von
`bodyProperties` ersetzt auch dieses Overlay.


## Gelenkgeometrie (seit P4.4)

Es gibt keine Änderung des Level-Formats. `joint_set_geometry` ist ein
Teilupdate eines vorhandenen Gelenks über dessen ID. Unterstützt sind
`pivotOffset` (drei Weltachsen-Meter relativ zur Mitte der Start-Schwerpunkte,
je ±1.000.000; null entfernt das Feld), `axis` (x/y/z bei Scharnier,
Schieber, Feder), `limitDegrees` (Scharnier, 1–179 oder null) und
`travelMeters` (Schieber/Feder, [untere, obere Grenze], jeweils innerhalb
±1000 m; Null muss eingeschlossen sein, Länge mindestens 0,01 m; null
entfernt die Grenzen). Nur angegebene Felder ändern sich. Fest/Kugel
akzeptieren nur Pivot. Die vollständige gemeinsame Gelenkvalidierung
schützt außerdem bestehende Servo-/Trigger-Ziele und Feder-Ruhelagen.
Kein automatisches Ersetzen von Antrieben oder Bruchgrenzen, Endpunkten
oder Typ. Das nächste Play verwendet das geänderte Dokument.

### Physikdiagnose seit P4.5

Die Debug-Ansicht und `physics_debug`/`physics_raycast` sind
reine Diagnosewerkzeuge. Sie fügen keine Felder zum Level-JSON hinzu,
ändern keine Körper oder Materialwerte und werden nicht gespeichert.

### Eigene native Modulwerte (TD-01B.2a)

Eine Platzierung kann im v2-Level optional ein `nativeFields`-Array
(max. 256 eindeutige Entity-/Komponenten-/Feldziele) besitzen:

```json
"nativeFields": [
  {"entity":"base","component":"example.counter","field":"initial","value":25}
]
```

Die Werte werden erst nach dem Prefab und seiner Variante aufgelöst.
Die registrierten nativen Komponentenschemata validieren Typen, Grenzen
und Asset-IDs, bevor Instanzen materialisiert werden. Engine-eigene
Komponenten werden weiterhin über ihre bestehenden spezialisierten
Eigenschaften bearbeitet. Ohne diese optionalen Werte bleibt das bisherige
Levelverhalten unverändert. GUI und MCP verwenden denselben Undo-/Redo-Befehl
`native_set_field` (`null` erbt wieder); siehe
[Native Gameplay-Module](native-modules.md#native-modulwerte-bearbeiten-td-01b2a).

### Polygone je Platzierung (`meshDetail`)

Optionales Feld je Placement bzw. Replacement, ganze Zahl von 5 bis 100:

```json
"meshDetail": 25
```

Anteil der Dreiecke in Prozent, mit dem die Epochen-Objekte (`prop.period`) dieser Platzierung
gezeichnet werden. Fehlt das Feld, gilt 100 (alle Dreiecke); 100 wird nicht gespeichert. Platzierungen
ohne `prop.period` werden abgewiesen. Die Kollision ändert sich nicht. Ältere Reader können Level mit
diesem Feld nicht lesen. GUI und MCP nutzen `prop_set_detail`
([Editor](editor.md#polygone-eines-objekts-reduzieren)).

## Bodennebel

`runtime::Daylight::fog` (0–1) legt Nebelbänke über das Land, `fogColor` färbt sie (bei Tag; nachts so dunkel wie die Umgebung).

- **Bild „high“:** Der Stimmungsschritt (`tools/player/mood_pass.cpp`) kennt die Geländehöhe und rechnet eine etwa drei Einheiten hohe,
  ziehende Schicht. Figuren waten darin, Häuser und Bäume ragen heraus, Lampen scheinen durch. Schalter „Dunst und Stimmung“.
- **Bild „standard“:** eine gleichmäßige, tiefe Dunstschicht ohne Bänke, weil sie auf kleinen Geräten nichts extra kostet.
- Ändere den Wert langsam, sonst springt das Bild. In Dungeons wirkt er nicht.

## Bäume im Bild „high“ und „standard“

Im Bild „high“ bekommt jede Krone Blattkarten (`project::leafyPlant`, `distantPlant`; FuhGlGraphics `procedural/foliage.hpp`): Der Shader
schneidet aus wenigen Flächen viele Blätter oder Nadelzweige. „standard“ kann das nicht und zeigt runde, geschlossene Kronen mit einzelnen
Blättern (`project::simplifiedPlant`). Beide bleiben im bisherigen Budget von höchstens etwa 2.500 und 900 Dreiecken je Pflanze.
Wiesen laufen am Rand aus, statt an einer Linie zu enden.

### Effektressourcen während des Spielens

Der Player reserviert acht Partikelsysteme und den Ribbon-Renderer während des Ladebildschirms, wenn Effekte vorhanden und Partikel eingeschaltet sind. Der logische Effektpool bleibt pro Level getrennt; die inaktiven GPU-Ressourcen verbleiben zwischen Leveln im Player und werden vor einer neuen Nutzung zurückgesetzt. So entfällt die erste Shader-/Pufferanlage für typische Effekte im Spieltakt. Weitere gleichzeitige Systeme können weiterhin bedarfsgerecht angelegt werden; die Render-Smoke-Tests prüfen die Wiederverwendung.
