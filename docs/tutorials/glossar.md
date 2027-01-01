# Glossar: Was bedeutet welches Wort?

| Wort | Bedeutung |
| --- | --- |
| **Auslöser** | Eine unsichtbare Zone. Kommt jemand hinein, erscheint eine Meldung oder eine Spielregel läuft ([Tutorial 7](07-baelle-und-ausloeser.md)). Fachwort: *Trigger*. |
| **Baustein** | Eine Vorlage für ein Ding, z. B. ein Turm. Kann beliebig oft in die Welt gestellt werden. Fachwort: *Prefab*. |
| **Befehl** | Eine Anweisung an den Editor als Text, z. B. `level_list`. Siehe [Tutorial 10](10-befehle.md). |
| **Ding** | Ein Möbelstück, eine Tür, ein Werkzeug, ein Behälter oder eine Lampe aus einer Epoche. Der Editor baut es selbst ([Tutorial 6](06-dinge.md)). |
| **Dungeon** | Ein Labyrinth aus Räumen, Gängen und Türen, das der Editor für dich baut |
| **Editor** | Das Programm, mit dem du baust (`fuhgame_editor`) |
| **Importcache** | Ein entbehrlicher Ordner mit vorbereiteten Daten aus Bildern oder anderen Assets. Die Originaldateien bleiben bestehen; der Cache kann neu erzeugt werden. Siehe [Tutorial 31](31-effekt-assets.md). |
| **Emitter** | Ein Ort, an dem viele kleine sichtbare Teilchen entstehen, z. B. Regen oder Funken ([Tutorial 30](30-feuer-rauch-regen.md)). |
| **Effektvorlage** | Ein neues, unabhängiges Rezept als Ausgangspunkt: Feuer oder Funken. Name und eindeutige Kennung kannst du selbst wählen ([Tutorial 35](35-effekt-vorlagen.md)). |
| **Effekt-Inspektor** | Der Reiter Effekte zeigt registrierte Rezepte und ihre Schichten. Stärke, Größe, Partikelrate und Farbe lassen sich ohne Code ändern; gespeichert werden sie ausdrücklich ([Tutorial 34](34-effekt-inspektor.md)). |
| **Effektvorschau** | Eine unabhängige 3D-Bühne für den aktuellen (auch ungespeicherten) Effekt. Sie läuft mit der Partikel-/Licht-Runtime des Players, ohne das Spiel oder die Datei zu verändern ([Tutorial 37](37-effekt-vorschau.md)). |
| **Zeitachse** | Die Dauer eines Effekts mit Zeitfenstern seiner Schichten. Ein Zeitfenster ist ab Start bis ausschließlich Ende aktiv; Wiederholung startet die ganze Zeitachse erneut ([Tutorial 38](38-effekt-zeitachse.md)). |
| **Effektentwurf** | Ein noch nicht gespeichertes Effektrezept. Du kannst Änderungen rückgängig machen, wiederholen oder ausdrücklich speichern ([Tutorial 33](33-effekt-bearbeiten.md)). |
| **Ressourcenpool** | Die Engine behält eine begrenzte Anzahl vorbereiteter Partikelsysteme, um sie später erneut zu benutzen. Alte Teilchen bleiben unsichtbar; ein neuer Effekt startet sauber ([Tutorial 32](32-effekt-pool.md)). |
| **Partikel** | Ein kleines sichtbares Teilchen eines Effekts. Es kann sich bewegen, verblassen oder wachsen; es ist kein Spielobjekt mit Kollisionsphysik. |
| **Epoche** | Die Zeit, aus der ein Dungeon oder ein Ding stammt: Mittelalter, Antike oder Moderne |
| **Figur** | Ein Mensch im Level, der selbst läuft: Wache, Jäger oder Wächter ([Tutorial 26](26-figuren.md)). Fachwort: *NPC*. |
| **Spielordner** | Der Ordner, den **Weitergeben** baut: Player, dein Spiel und Lizenzen. Er läuft ohne Editor ([Tutorial 27](27-weitergeben.md)). Fachwort: *Export*. |
| **Feld** | Ein Kästchen im Schachbrett, auf dem der Dungeon liegt |
| **Gegenstand** | Etwas, das die Spielfigur mitträgt, z. B. ein Schlüssel, Münzen oder ein Heiltrank. Gilt im ganzen Spiel ([Tutorial 28](28-mehrere-level.md)). Fachwort: *Item*. |
| **game.json** | Die Datei mit allem, was im ganzen Spiel gilt: Werte wie Leben, Gegenstände und Spielregeln ([Tutorial 28](28-mehrere-level.md)) |
| **Geo-Welt** | Ein echter Ort aus der Landkarte ([Tutorial 8](08-echte-orte.md)) |
| **Level** | Ein Spielabschnitt mit Welt und Objekten. Ein Spiel kann mehrere haben; eine Regel wechselt hinüber ([Tutorial 28](28-mehrere-level.md)) |
| **MCP** | Eine Sprache, mit der KI-Programme den Editor bedienen |
| **Objekt** | Ein Ding, das in deinem Level steht. Fachwort: *Platzierung* (placement). |
| **Gewonnen / verloren** | Das Ende eines Spiels. Eine Spielregel entscheidet es; **R** fängt neu an ([Tutorial 24](24-spielregeln.md)). |
| **Meldung** | Ein kurzer Text unten im Bild, z. B. von einem Auslöser oder einer Spielregel |
| **Physik** | Dass Dinge fallen, abprallen und sich schieben lassen wie in echt ([Tutorial 7](07-baelle-und-ausloeser.md)) |
| **Player** | Das Programm, das ein fertiges Spiel ohne Editor abspielt (`fuhgame_player`) |
| **Projekt** | Ein Ordner mit allem, was zu deinem Spiel gehört |
| **Spawn-Regel** | Sagt, welcher Baustein in welchen Räumen eines Dungeons erscheint ([Tutorial 5](05-raeume-gestalten.md)). |
| **Spielregel** | Ein Satz „Wenn ... dann ...“, z. B. „Wenn du in die Zone läufst: Punkte + 1“ ([Tutorial 24](24-spielregeln.md)). |
| **Startbild** | Der erste Bildschirm im Player: Spielname, Spielen, Weiterspielen, Beenden ([Tutorial 3](03-spielen.md#ohne-editor-spielen)). Fachwort: *Title Screen*. |
| **Spielstand** | Gespeicherter Zwischenstand eines Spiels; F5 speichert, F9 lädt ([Tutorial 25](25-spielstaende.md)). Fachwort: *Save Game*. |
| **Reiter** | Die Knöpfe rechts oben: „Objekt“, „Welt“, „Räume“, „Dinge“, „Spiel“, „Physik“ und „Orte“. Sie schalten um, was darunter steht. |
| **Rückgängig** | Macht den letzten Schritt ungeschehen (Strg + Z). Fachwort: *Undo*. |
| **Rundweg** | Ein Extra-Weg im Dungeon, damit man im Kreis laufen kann |
| **Starthöhe** | Wie hoch ein Ball oder eine Kiste beim Spielstart hängt, bevor sie herunterfällt |
| **Sprungkraft** | Wie stark ein Ball oder eine Kiste vom Boden abprallt |
| **Startseite** | Das erste Bild nach dem Start des Editors: neues Spiel anlegen oder eins öffnen ([Tutorial 9](09-eigenes-projekt.md)) |
| **Timer** | Eine Uhr, die rückwärts zählt. Läuft sie ab, kann eine Spielregel starten. |
| **Szene** | Die Liste aller Objekte im Level |
| **Vorlage** | Womit ein neues Spiel anfängt („Leer“ oder „Dungeon“), oder eine fertige Spielregel zum Hinzufügen |
| **Wegenetz** | Die Felder, auf denen Figuren ihren Weg suchen. Fachwort: *Navigationsgitter*. |
| **Wert** | Eine Zahl im Spiel, z. B. Punkte oder Leben. Oben links sichtbar, wenn „angezeigt“. Fachwort: *Variable*. |
| **Zufallszahl** | Bestimmt, wie ein Dungeon aussieht. Gleiche Zahl = gleicher Dungeon. Fachwort: *Seed*. |
| **3D-Ansicht** | Das große Bild in der Mitte. Fachwort: *Viewport*. |
| **Effektschicht** | Ein Teil eines Effekts (z. B. Funken oder Licht). Du kannst eigene Schichten hinzufügen, entfernen und in der Liste verschieben ([Tutorial 36](36-effekt-schichten.md)). |
| **Scrubbing** | Zu einer bestimmten Zeit in der Effekt-Vorschau springen, vorwärts oder rückwärts ([Tutorial 39](39-effekt-scrubbing.md)). |
| **Lichtkurve** | Eine Folge von Zeit-/Stärke-Stützpunkten innerhalb einer Lichtschicht. Zwischen den Punkten ändert sich die Stärke linear; auf der Lichtkurvenseite lassen sich Punkte auswählen, einfügen, entfernen und bearbeiten ([Tutorial 40](40-lichtkurven.md)). |

| **Deckkraftkurve** | Ein Faktor auf die Geburts-Deckkraft jedes einzelnen Partikels über sein individuelles Alter (0 bis 1). Null blendet aus, ohne das Teilchen zu löschen ([Tutorial 43](43-partikeldeckkraft.md)). |
| **Partikelfarbkurve** | Drei unabhängige RGB-Multiplikatoren mit gemeinsamen Alterszeitpunkten. Weiß (1,1,1) ist neutral; Schwarz ändert nicht automatisch die Deckkraft ([Tutorial 44](44-partikelfarbe.md)). |
| **Größenkurve** | Ein Faktor auf die aktuelle Größe jedes einzelnen Partikels, abhängig von seinem eigenen Alter zwischen Geburt (0) und Lebensende (1). Sie ändert weder Geburtenrate noch Lebensdauer ([Tutorial 42](42-partikelgroesse.md)). |
| **Emissionskurve** | Eine Kurve, die regelt, wie viele neue Partikel zu einer Zeit hinzukommen. Im Effekte-Reiter per Emissionskurvenseite und Vorlage **Ansteigen** oder mit eigenen Zeit-/Ratenpunkten bearbeitbar. Bereits lebende Funken bleiben bis zum Ende ihrer Lebensdauer erhalten ([Tutorial 41](41-emissionskurven.md)). |
| **Spawn-Burst** | Einmalig viele neue Partikel zu einem Zeitpunkt, auch bei einer kontinuierlichen Rate von null; als Zeit und Anzahl in der Burst-Liste bearbeitbar ([Tutorial 45](45-spawn-bursts.md)). |

| **Ribbon / Strahl** | Kamerazugewandter Streifen entlang einer Punktliste. Zwei Punkte bilden einen Strahl, mehrere einen gebogenen Pfad; „+ Strahl“ legt einen sichtbaren Zweipunkt-Pfad an; die grafische Pfadpunktliste bearbeitet lokale XYZ-Koordinaten in Rezeptreihenfolge ([Tutorial 46](46-ribbon-pfade.md)). |

| **Mesh-Snapshot (VFX)** | Bereits geprüfte statische Dreiecke eines importierten Mesh-Assets im Arbeitsspeicher, die mehrere Effekte teilen. Auch für ungespeicherte Vorschau im Cache-Modus verfügbar; derselbe Forward-/Deferred-Adapter lädt bei Bedarf getrennte, begrenzte GPU-Geometrie ([Tutorial 31](31-effekt-assets.md)). |
| **Textur-Snapshot (VFX)** | Bereits geprüfter RGBA8-Pack einer importierten Textur mit begrenzter Breite und Höhe; gemeinsame unveränderte Bytes ohne zusätzlichen CPU-Pixelpuffer. Partikel-Sprites und statische Ribbon-Texturen teilen bei aktivem Cache das begrenzte GPU-Budget ([Tutorial 31](31-effekt-assets.md)). |
| **Decal-Box (VFX)** | Ein begrenzter Würfel am Effektursprung, in dem der vorhandene G8-Renderer im High-Player eine importierte Textur auf empfangende Oberflächen (Material-ID ungleich 0) projiziert. Beim grafischen Anlegen wird eine registrierte Bild-ID gewählt; sie ist später im Asset-Wähler änderbar, aber nicht löschbar. Die GL-freie Vorstufe sammelt höchstens 16 Kandidaten, ein opt-in-Adapter bindet nur gültige, gemeinsam gecachte GPU-Texturen ([Tutorial 31](31-effekt-assets.md)). |
| **VFX-Quelltypfilter** | Gemeinsame Prüfung registrierter Dateiendungen für die grafische Asset-Auswahl, neue Rezept-Patch-Referenzen und Importkatalog; ersetzt weder Datei- noch Cache-/Pack-Prüfung ([Tutorial 31](31-effekt-assets.md)). |

**Zurück zur Übersicht:** [Alle Tutorials](../README.md)

- **Mesh-Material-Snapshot:** schreibgeschützte CPU-Kopie der geprüften glTF-Materialfaktoren, Bilddaten und Primitivzuordnung aus dem Importcache; die opaken Faktoren werden über bestehende Material-Presets sichtbar, opake Base-Color-Bilder und Normalmaps (Standardstärke 1) werden über das vorhandene Material-Preset mit gemeinsamem begrenztem GPU-Budget gebunden; weitere Bilder bleiben vorerst ungenutzt.
