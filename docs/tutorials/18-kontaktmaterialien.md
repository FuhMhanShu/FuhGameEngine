# 18 – Kontaktmaterialien und eigene Vorlagen

Mit Kontaktmaterialien bestimmst du, wie bewegliche Dinge auf Boden,
Wände und andere Dinge reagieren. Das funktioniert unabhängig von Form,
Masse, Größe und sichtbarer Oberfläche, zum Beispiel für Rutschpuzzles,
Sportspiele, Maschinen oder kistenbasierte Rätsel. Du kannst jede beliebige
Kombination von Körpern und frei platzierten Hindernissen verwenden.

## 1. Material wählen oder frei eingeben

Wähle einen Körper im Level, öffne **Physik** und **Material bearbeiten**.
Wähle bei mehreren Körpern im Objekt zuerst den gewünschten Körper.
Vier optionale Startwerte sind verfügbar:

| Vorlage | Reibung | Abprallen |
|---|---:|---:|
| Holz | 0,55 | 0,3 |
| Metall | 0,4 | 0,15 |
| Gummi | 0,9 | 0,8 |
| Eis | 0,025 | 0,05 |

Die Zahlen sind Spiel-Startwerte, keine gemessenen Stoffkonstanten.
Beide Koeffizienten kannst du jederzeit frei zwischen 0 und 1 einstellen.
0 bedeutet keine Reibung bzw. kein Rückprall; 1 ist der höchste
unterstützte Wert. Wähle beispielsweise Gummi und ändere Reibung auf 0,625.
Der Entwurf ändert noch nicht die Szene.

![Gummivorlage mit eigener Reibung vor dem Übernehmen](../images/editor-material-draft.png)

## 2. Wiederverwendbare Vorlage und Instanzwert

Gib eine eigene ID ein, beispielsweise `grip`, und drücke **Vorlage
speichern**. Wähle diese Vorlage aus der Liste und drücke **Material
übernehmen**. Der Körper erhält eine Kopie der beiden Werte, keine
Referenz zur Vorlage. Ändern oder Löschen einer Vorlage berührt bereits
eingerichtete Körper nicht. Eigene Vorlagen werden im Level mitgespeichert.
Die Reibung kannst du auch ohne Vorlage einstellen.

![Eigene Kontaktwerte im schmalen Editorfenster](../images/editor-material-custom.png)

Mit **Material zurücksetzen** gelten wieder die darunterliegenden
Körperwerte (Physik-Eigenschaften bzw. Baustein/Variante). Undo und Redo
funktionieren für Vorlagen- und Körperänderungen. **Speichern** schreibt
das Level, nicht die Quelldatei des Bausteins.

## 3. Feste Kontaktflächen und Spieltest

Wähle etwa eine feststehende Kiste als Plattform und gib ihr Eis.
Ein beweglicher Körper mit hoher Reibung kann darauf dennoch gleiten.
Bullet kombiniert die beiden Reibungs- und Rückprallkoeffizienten
multiplikativ; der Lightweight-Solver verwendet eine vereinfachte
Kontaktantwort. Der direkt gesteuerte Spieler-Controller erhält dadurch
noch kein eigenes Eis-Rutschmodell. Terrain und generierte Meshes ohne
explizite Körpermaterialien behalten die bisherigen Eigenschaften.

![Feste Eisfläche und frei platzierte Körper im Spiel; die Bearbeitung ist gesperrt](../images/editor-material-fixed-play.png)

## Für Profis und KI

```text
material_list
material_set_preset {"id":"grip","material":{"friction":0.625,"bounce":0.8}}
body_set_material {"id":"material-crate-1","entity":"base","material":"grip"}
body_set_material {"id":"floor-1","entity":"base","material":"ice"}
body_set_material {"id":"floor-1","entity":"base","material":null}
material_set_preset {"id":"grip","material":null}
```

Die Werte können direkt als Objekt statt als Vorlagen-ID übergeben werden.
Der bisherige vollständige Befehl `body_set_properties` ersetzt auch die
Kontaktwerte und entfernt die separate Kontaktüberschreibung; dessen Reset
setzt alle vier Körperwerte und die separate Kontaktüberschreibung zurück.
Der Materialbefehl dagegen ändert weder Masse noch CCD oder Geometrie.
Alle Änderungen verwenden dieselben Undo-/MCP-Funktionen; eine laufende
Sitzung wird nicht verändert. Siehe [Level-Datenformat](../concepts/levels.md#kontaktmaterialien-seit-p43)
und [Physik-Konzept](../concepts/physics-engine.md#p43--kontaktmaterialien).

Weiter: [19 – Gelenkgeometrie bearbeiten](19-gelenkgeometrie.md).
