# Schnittstellen für Spiele

[Blickabfrage](eye-aim.md): `runtime::EyeAim` liest im Augenmodus die erste sichtbare Weltoberfläche oder den nächsten lebenden NPC; Spielregeln bleiben im Modul.
[Primäraktion](relative-mouse-look.md): opt-in `runtime::PointerCommands`, `Command{"pointer.primary"}` im Augenmodus (Spiel entscheidet die Aktion).

## Bewegung pro festem Tick

[Sprint](character-sprint.md): `PlayInput::sprint` wählt für diesen Tick die Laufgeschwindigkeit aus `CharacterSettings::sprintMultiplier`. Kein neuer Physikpfad; der Desktop-Player unterstützt Shift im Augenmodus.

[Ducken-Grundlage](character-crouch.md): `forCrouch` und `canOccupyPlayer` wählen und prüfen die kleinere Kapsel. Taste, Kamera und Savegame folgen getrennt.


FuhGameEngine bleibt allgemein. Ein Spiel liefert Regeln, Bilder, Modelle, Texte und Zahlen; die Engine kennt nur die Form.
Diese Seite sagt, was wohin gehört, und zeigt, was es schon gibt.

## Was gehört wohin?

| In die Engine | Ins Spiel |
| --- | --- |
| „Eine Figur läuft auf Klick, kämpft und wird verletzt“ | Name, Modell, Werte, Skills des Helden |
| „Ein Knopf mit Bild und Preis“ | Bild, Text, Farbe, Schrift, was der Knopf tut |
| „Ein Hindernis hat Leben und kann brechen“ | Zaun, Palisade, Preis, Ausbaustufen |
| „Kulisse geht umher, Vögel kreisen“ | Kuh, Dorfbewohner, wo und wie viele |
| Rechnen, Zeichnen, Laden, Prüfen | Balancing, Story, Orte, Lizenzhinweise |

Drei Fragen vor jeder Änderung an der Engine:

1. Könnte ein ganz anderes Spiel, etwa ein Aufbauspiel oder ein Rennspiel, das brauchen? Sonst gehört es ins Spiel.
2. Steht dort ein Name, ein Bild, ein Text, eine Schrift oder eine Zahl, die nur für ein Spiel passt? Dann wird daraus ein Feld mit neutralem Standardwert.
3. Funktioniert es auch, wenn das Spiel nichts angibt?

## Was gibt es?

Alles läuft über [native Module](native-modules.md) oder Leveldaten. Kopfzeile und Einzelheiten stehen in der verlinkten Seite.

| Schnittstelle | Wofür | Beispiele aus verschiedenen Spielen |
| --- | --- | --- |
| `NativeModule::models`, `runtime::Prop` | eigene Modelle an Platzierungen, Bild für Bild | Kiste öffnen, Ampel schalten |
| `NativeModule::hud`, `hudPictures`, `hudFont` | [gezeichnete Anzeige](native-modules.md#gezeichnetes-hud) mit eigenem Stil | Rohstoffe, Rundenzeit, Werkzeugleiste |
| `controls` in `game.json` | [Freie Tasten](tasten.md): Menüseite, gespeicherte Wahl, Hinweise und Knöpfe ziehen mit | jedes Spiel mit Tastatur |
| `hud::comfort()`, `hud::fitLight()` | [Lesen und Sehen](lesen-und-sehen.md): Größe, Farben und Blitze nach Wahl des Spielers | jedes Spiel, von selbst dabei |
| `texts/`, `runtime::text()` | [Texte in mehreren Sprachen](texte.md), Wahl im Menü ohne Neustart | jedes Spiel, das nicht nur eine Sprache spricht |
| `NativeModule::media` | liest [weitere Bild- und Filmformate](cinematics.md#bilder-und-filme) für Zwischenszenen | vorhandener Filmdecoder, animierte Logos |
| `NativeModule::loading` | [Ladebildschirm](native-modules.md#ladebildschirm) mit Bild, Titel und Tipp je Level; Balken und Schritte kommen von der Engine | jedes Spiel mit mehreren Leveln |
| `modes` in `game.json`, `CurrentLevel::mode`, `NativeModule::openStarts`, `runtime::EndRunRequest` | [Spielmodi](game-logic.md#spielmodi) im Startmenü mit eigenem Spielstand, Startorte zum Freischalten | Endlosmodus, Zeitrennen, Übungsplatz |
| `GameHud::guide` | [Anleitungsfeld](native-modules.md#gezeichnetes-hud) mit Fortschritt | Tutorial, Auftrag, Checkliste |
| `GameHud::meters` | [Messbalken](native-modules.md#gezeichnetes-hud) mit Bild und Knöpfen darunter | Wut, Schutzschild, Nachladen, Vorrat im Tank |
| `GameHud::map` | [Minikarte](native-modules.md#gezeichnetes-hud) mit Sichtweiten, Wegen und Alarmen | Strategie, Stadt, Erkundung, Übersicht einer Rennstrecke |
| `GameHud::board` | [Tafel](native-modules.md#gezeichnetes-hud) über dem ganzen Bild mit Marken, Wegen und Knöpfen | Reisekarte, Levelauswahl, Fähigkeitenbaum |
| `HudButton::tip` | [Karte zu jedem Knopf](native-modules.md#gezeichnetes-hud): was er bewirkt, vorher und nachher | Türme, Fähigkeiten, Werkzeuge, Fahrzeugteile |
| `PlayCinematic`, `StopCinematic`, `CinematicEvent`, `CinematicEnded`, Regel `cinematic` | [Zwischenszenen](cinematics.md#stand) mit Kamera, Figuren, Licht, Wetter, Filmen, Stimmen und Entscheidungen | Intro, Auftritt eines Gegners, Zieleinlauf, Abspann |
| `hud::meshPicture()` | [Bild aus einem 3D-Modell](native-modules.md#gezeichnetes-hud), einmal beim Start gerechnet | Ausrüstung, Fahrzeugteile, Möbelkatalog |
| `GameHud::inventory` | [Inventar](native-modules.md#gezeichnetes-hud): Figur mit Plätzen, Tasche in Fächern, Vergleichskarte an der Maus | Ausrüstung, Werkstatt, Laderaum, Teile eines Fahrzeugs |
| `Hero::wears`, `SpawnRequest::wears`, `ModelSocket` | [Tragen](tragen.md): Gegenstände als 3D-Modelle an jeder Figur, auf ihr Maß gestreckt | Ausrüstung, Hüte für Dorfbewohner, Werkzeug, Rucksack |
| `runtime::DamageNumbers` | Zahlen über Getroffenen | Kampf, Punkte beim Flipper |
| `runtime::StrategyView`, `PickTarget`, `Picked` | freie Kamera und Klicks in die Welt; `active` schaltet Ziele zu und ab, die Scheibe am Boden folgt sofort | Bauplätze, Haltestellen |
| `runtime::Siting`, `Site` | [Frei bauen](../entwickler.md#frei-bauen): Vorschau an der Maus, geprüfter Boden, neue Platzierungen zur Laufzeit | Türme, Möbel, Haltestellen, Pflanzen |
| `Siting::piece`, `Picked::pieces` | [Linien ziehen](../entwickler.md#frei-bauen): Stücke bis zur Maus, jedes geprüft | Mauern, Zäune, Straßen, Gleise |
| `Strike::cameraKick`, `Blast::cameraKick`, `Hero::criticalCameraKick`, `Hero::hurtCameraKick` | Opt-in für kurze sichtbare Trefferreaktionen der Strategieansicht (0..1, Standard 0); abschaltbar in Lesen und Sehen. Unabhängig von Schaden und Kamerasteuerung. | Nahkampf, schwere Zauber |
| Effekt-Schichten `fire` und `haze`, `runtime::gatherEffectFires` | [räumliches Feuer und flimmernde Luft](effect-definition.md#räumliches-feuer-und-flimmernde-luft-vfx-c12), ohne hohe Stufe eine Partikelflamme | Lagerfeuer, brennendes Öl, heißer Auspuff |
| Effekt-Schicht `shake`, `runtime::EffectShake` | [Kamera-Ruck im Effekt](effect-definition.md#kamera-ruck-vfx-c11), mit jeder Kamera, schwächer mit der Entfernung, abschaltbar | Explosion, Erdbeben, schwere Tür |
| `Strike::hitstopSeconds`, `Blast::hitstopSeconds`, `Hero::criticalHitstopSeconds` | Opt-in für rein visuelle Trefferpausen; maximal 75 ms, mindestens 250 ms Abstand pro Figur. Nur tatsächlicher Schaden, keine Verzögerung von Tod, Bewegung oder Abklingzeit; Komfortschalter unabhängig von Kamera. | Kampfgefühl |
| `gameplay::ThirdPersonCamera::eyeDirection()` | Blickrichtung der Ego-Kamera als Einheitsvektor (sofort nach Mausbewegung); eigener Nickwinkel ±85°, unabhängig vom Orbit | Ego-Erkundung, Blick-Interaktion |
| `StrategyView::follow` | [Kamera, die bei der Figur bleibt](../entwickler.md#kamera-die-folgt) und Häusern ausweicht | Action-Rollenspiel, Rennen |
| `runtime::Hero` | Figur auf Klick steuern, mit `lantern` trägt sie Licht durch dunkle Dungeons | Held, Kurier, Roboter |
| `Hero::criticalHits` | Optionale Chance und Schadensfaktor je normalem Nahkampfschlag; deterministische, speicherbare Saat; Standard aus. Ein kritischer Treffer wird mit größerer Schadenszahl und `!` angezeigt. | Nahkampf |
| `Hero::locomotion` | [Vorbereitete Anlauf- und Bremsclips](held-bewegung.md), opt-in | Figuren mit weichen Gangübergängen, ohne neue Renderpfade |
| `Hero::sight`, `Hero::seen` | [wen die Figur sieht](../entwickler.md#angriffe-td-05-erster-teil), nächste zuerst | Blitz auf die Nächsten, Radar, automatisches Zielen |
| `runtime::SpawnRequest`, `Arrived`, `ChangeRequest` | NPCs zur Laufzeit schicken | Gegner, Kunden, Verkehr |
| `SpawnRequest::motion` | [Vorgefertigte NPC-Übergänge](meshes.md#optionale-übergänge-für-npcs) zwischen Gang, Nahkampf und Tod | optionale Phasenwahl ohne Laufzeit-Skinning |
| `SpawnRequest::aura` | [Aura](../entwickler.md#angriffe-td-05-erster-teil): Figuren reißen andere um sich herum mit | Trommler, Priester, Hirte, Antreiber |
| `SpawnRequest::leave` | [Abgang](../entwickler.md#angriffe-td-05-erster-teil): Besiegte sinken, schrumpfen, schweben oder fliegen davon | Comic-Kämpfe, Geister, Luftballons |
| `runtime::Pickup`, `Taken` | [Aufheben](game-logic.md#aufheben): Dinge liegen am Boden, bis die Figur darüberläuft oder ihre Zeit um ist | Bonus, Schlüssel, Münzen, Werkzeug |
| `runtime::Lookout`, `Defeated::at` | [Überblick](game-logic.md#überblick-über-alle-gegner): wer gerade wo steht und wo jemand fiel | Radar, Flächenzauber, Zielhilfe, Beute |
| `ModelMesh::marks`, `MeshSettings::marks` | [Animationsmarker](animation-marker.md): Effekt oder Klang zu einem Moment einer Bewegung, an einem Körperteil | Hammerschlag, Schritte, Mündungsfeuer, Flügelschlag |
| Schicht `sound` in `.vfx.json`, `runtime::EffectSounds` | [Klang im Effekt](effect-definition.md#klang-schichten-vfx-c9), folgt ihm und endet mit ihm | Knistern, Aufprall, Motor, Zauber |
| Schicht mit `asset` in `.vfx.json` | [Eigene Bilder und Modelle](effect-definition.md#dateien-eines-effekts-vfx-a7) direkt aus dem Projekt | Blätter, Splitter, Funkenform |
| `LastingEffect::socket` | [Dauereffekt an einem Körperteil](animation-marker.md#dauereffekt-an-einer-figur) | Fackel in der Hand, Auspuff, Heiligenschein |
| `runtime::LastingEffect` | [Dauereffekt](../entwickler.md#angriffe-td-05-erster-teil): Partikel, solange die Entität lebt | Portal, Schornstein, Brunnen, Spuren |
| `runtime::Fire` | [Feuer](../entwickler.md#angriffe-td-05-erster-teil): brennende Stelle, die auf Figuren übergreift | Ölrinne, Lava, Waldbrand |
| `RangedAttack::cargo…`, `runtime::Landed`, `SpawnRequest::point` | [Fracht werfen](../entwickler.md#angriffe-td-05-erster-teil) und am Landeplatz etwas entstehen lassen | Belagerung, Fallschirmkisten, Netze |
| `SpawnRequest::space` | [Menschenmengen](game-logic.md#mengen-und-schwärme): Figuren halten Abstand und stauen sich | Horden, Festumzug, Fußgängerzone |
| `push` in `Attacker`, `Blast`, `Body`, `Swing` | [Druckwelle](game-logic.md#druckwelle): Getroffene fliegen weg | Explosion, Bowling, Windstoß |
| `runtime::Attacker`, `Obstacle`, `Body`, `Swing`, `Blast`, `Sensor` | Schießen, Sperren, rollende Körper, Kettenreaktionen | Turm, Tor, Bowlingkugel |
| `slow` in `Attacker`, `Blast` | [Bremsen](game-logic.md#druckwelle), auch ohne Schaden | Kälte, Schlamm, Netz |
| `Attacker::crew`, `pierce`, `pieces`, `fireSeconds` | [Besondere Geschütze](game-logic.md#besondere-geschütze): mehrere Schützen, Durchschlag, Splitter, brennender Boden | Wachturm, Schiff mit vielen Kanonen, Harpune, Feuerwerk |
| `runtime::SpendRequest`, `VariableRequest` | mit Regelwerten bezahlen und belohnen | Laden, Bauen |
| `Hero::hurtImpact`, `dodge`, `flinch` | [Sichtbare Schläge](../entwickler.md#angriffe-td-05-erster-teil) gegen die Hauptfigur, denen sie ausweichen kann | Nahkampf, Stierkampf, Boxen |
| `runtime::Daylight`, `Lamp` | Tageszeit, Wetter, Lichter | Nachtphase, Leuchtturm |
| `Daylight::fog`, `fogColor` | [Bodennebel](levels.md#bodennebel), der über das Gelände kriecht | Moor, Friedhof, Morgen am See, Giftgas |
| Effekt mit dem Namen eines `projectile` | [Spur hinter Geschossen](effect-definition.md#spuren-hinter-geschossen) | Zauber, Raketen, Schneebälle |
| `landscape.scenery` mit `roam` (`runtime::Roamer`) | [Kulisse, die umhergeht](levels.md#landschaft-pflanzen-wind-tiere-epoche) | Vieh, Passanten, Wachroboter |
| `landscape.plants`, `scenery` mit `size` | [einzelne Bäume und Kulisse in jeder Größe](levels.md#landschaft-pflanzen-wind-tiere-epoche) | Garten, Allee, Vermessung |
| `ModelMesh::solid`, `ModelMesh::stand` | [feste Kulisse und feste Props](levels.md#boden-und-feste-kulisse): Niemand läuft durch Häuser oder Türme, Zäune legen sich an den Hang | Stadt, Hindernisparcours |
| `landscape.pads`, `settle` | [ebene Standplätze](levels.md#boden-und-feste-kulisse) im Gelände | Bauplätze, Parkplätze, Zeltlager |
| `landscape.climate`, `conifers` | mitteleuropäische Pflanzen überall statt Klimazonen, mit einem Anteil Nadelbäume | echte Orte |
| `ModelMesh::materials` | [Farbzuordnung zu Reliefmaterialien](lod.md#relief-ohne-dreiecke-parallax-mapping), auch Fell, Leder, Wolle, Federn, Schuppen, Horn und Messing | Figuren, Tiere, Ausrüstung |
| `ModelMesh::surfaceMaterial` | [Wand- und Dachtexturen mit Relief](lod.md#relief-ohne-dreiecke-parallax-mapping) | eigene Häuser |
| `landscape.flocks` | [Vogelschwärme](levels.md#landschaft-pflanzen-wind-tiere-epoche) mit Ort, Höhe, Größe | Möwen am Hafen |
| Effekt mit dem Namen eines `impact`, `ModelMesh::shine`, `besideEffect` | [Partikel für Einschläge](effect-definition.md#effekte-für-einschläge), auch als kleine Wolken | Explosion, Staub, Zauber, Feuerwerk |
| `audio.json`, `runtime::PlaySound`, `runtime::Music` | [Klänge und Musik](audio.md); Schüsse, Treffer und Schritte erkennt die Engine selbst, umhergehende Kulisse redet und grüßt je nach Nähe | Kampf, Motoren, Lager voll |
| Menüseite „Grafik“ | [Schalter für Teile des Bildes](grafik.md), ohne Zutun des Spiels | alle |
| `credits` in `game.json` | [Quellen und Lizenzen](game-world.md) auf dem Startbildschirm | Karten, Musik, Schriften |
| `QuestEventRequest`, `NativeModule::questEvents`, `questStrategies`, `questNodes`, `actions` | [Quests](quest-ablauf.md): eigene Ereignisse melden, Entscheidungen und Aktionen beisteuern | Kampagne, Wirtschaft, Rennserie, Lernspiel |
| `QuestView`, `QuestDecisionRequest`, `QuestStartRequest` | Gespräche und Tagebuch auf einem eigenen Bildschirm zeigen und beantworten, Quests anstoßen | Telefon, Funkgerät, Zeitung |
| `GameHud::dialog` | Dialogfeld über den Karten, auch ohne Quest nutzbar | Ratgeber, Händler, Funkspruch |
| `HudDialog::bottom`, `row`, `steps` | Gespräch am unteren Rand statt der Karten; kurze Antworten nebeneinander; Fortschritt einer Szene | Zwischenszene, Funkgespräch |
| `GameHud::viewModel` | optionales beleuchtetes Modell aus dem Katalog im unteren rechten Ego-HUD; ohne Eingabefläche | Werkzeuge, fiktive Ausrüstung |
| `GameHud::reticle` | optionales Spielbild in der Fenstermitte; keine Klickfläche | Ego-Ansicht und andere Zielanzeigen |
| `HudStyle::talkBelow` | Gespräche aus Quests stehen am unteren Rand | Rollenspiel, Abenteuer |
| `HudStyle::compact` | flachere Karten und Leisten; Knöpfe oben rechts mit Taste zeigen nur ihr Bild, den Namen unter der Maus | Spiele, in denen man viel von der Welt sehen soll |
| `Command{"key.1"}` bis `key.9` | Ziffern kommen beim Spielmodul an, außer ein Gespräch wartet auf Antwort | Plätze für Fähigkeiten, Waffenwahl |
| `NativeModule::state`, `TravelRequest` | [Zustand über Level und Spielstände](native-modules.md#zustand-über-level-und-spielstände) | Reise, Hub-Level, mit `fresh` Neubeginn nach einem Tutorial |
| `TravelRequest::near`, `PrepareLevel`, `HudLoading::quiet` | [Welt aus Abschnitten](#welt-aus-abschnitten): an einer beliebigen Stelle ankommen, den Nachbarn im Hintergrund bauen, ohne Ladebild wechseln | große Länder, Rennstrecken in Etappen, Stadtteile |
| `landscape.walkAll` | [Wegsuche über das ganze Level](levels.md#landschaft-pflanzen-wind-tiere-epoche) statt nur um die Platzierungen | offene Welt, Wanderspiel |
| `landscape.roadWear` | [alte Wege](levels.md#alte-wege-und-brücken) mit ausgefransten Rändern, Löchern, Pfützen, Bewuchs, dazu passende Brücken | Mittelalter, Endzeit, Wanderwege |
| `landscape.flowers` | [Wildblumen](levels.md#wildblumen) in Flecken auf offenem Gras | jede Landschaft |

## Welt aus Abschnitten

Eine Welt, die zu groß für ein Level ist, besteht aus mehreren Leveln mit überlappendem Rand:

1. **Vorbereiten:** Kommt die Figur dem Rand nahe, legt das Spiel eine Entität mit `runtime::PrepareLevel{level, near}` an. `near` ist die Stelle, an der sie
   vermutlich ankommt. Ein eigener Thread rechnet Gelände, Straßen, Pflanzen, Kollision und Wegnetz, das Spiel läuft weiter.
2. **Hochladen:** Danach wandert alles Stück für Stück auf die Grafikkarte, höchstens 3 ms je Bild (ein einzelner Schritt darf länger dauern).
3. **Wechseln:** `runtime::TravelRequest` mit `near` = Position im neuen Level. Die Figur steht dort auf dem Boden, Kamera und Blickrichtung bleiben,
   Ton und Musik laufen durch.
4. **Kein Ladebild:** Meldet `NativeModule::loading` `quiet = true`, bleibt das letzte Bild stehen, bis das neue fertig ist.

Ohne `near` entsteht nur die Welt vorab. Auch der Weg zurück in den eben verlassenen Abschnitt wird so vorbereitet, seine Welt ist noch da.

**Gemessen** (28.12.2026, zwei langsame Kerne, Grafik in Software): Der Wechsel dauert 55 bis 100 ms statt rund 2 s. **Preis:** Zwei Abschnitte liegen
zugleich im Speicher, das sind rund 500 MB mehr. Kommt die Figur schneller an, als der Thread rechnet, wartet das Spiel auf den Rest.

**Für Änderungen an der Engine:** `tools/player/groundwork.hpp` sammelt die Vorarbeit. Im Thread darf kein Objekt der Grafikkarte entstehen, schon ein leeres
`fuhgl::render::Mesh` braucht den Grafikkontext. Messen: Der Player meldet `Groundwork: …` und `Switched in … ms`; `--pick live:SEKUNDEN` spielt in Echtzeit,
damit der Thread seine Zeit bekommt. Tests: `land_grid_test`, `chunk_collision_test`, `game_sounds_test`, `npc_spawn_test`.

## Questgraph-Dokumente (QE-02A/B/C)

Ein Spiel kann in seinem Projektmanifest freiwillig `.quest.json`-Assets
registrieren. `GameProject::quests` liefert validierte Definitionen;
`runtime::createQuestInstance` erstellt eine unabhängige Instanz mit
geprüften Parametern. `runtime::QuestRuntime` führt sie GL-frei mit
Fixed-Tick-Schritten, Bool-Verzweigungen, Zielsignalen und WaitTicks aus;
Core-JSON-Snapshot/Trace und Host-Hook vorhanden. Save-Datei-Integration und
visueller Quest-Editor folgen. Format und SDK: [Questgraph v1](quest-graph.md).
Die Engine kennt keine konkrete Handlung oder Spielregeln.

Für die Laufzeit verwenden Player und Editor-PlaySession denselben
`runtime::QuestHost`. Über `PlaySession::startQuest`, `signalQuestObjective`,
`cancelQuest` und die konstante Ansicht `quests()` kann ein SDK-Nutzer
Instanzen steuern. Native Flow-Deskriptoren werden über `NativeModule::questNodes`
registriert; optionale `questObjectiveReaders` erhalten lesenden Zugriff
auf ECS, Regelwerte und Inventar. Levelwechsel lassen die Quests weiter bestehen;
Spielstände enthalten die Quests.

## Typisierte Bedingungen (QE-04A)

`runtime::ConditionPlan` wertet einen validierten, verschachtelten
`project::Condition`-Baum über die vorhandenen World Queries aus.
AND/OR/NOT, typisierte Vergleiche und explizite Status-Abfragen
benötigen keine spielspezifischen Erweiterungen. Die vier Ergebnisse
unterscheiden False von fehlenden Fakten und Diagnosen.
Die vollständige Dependency-Liste kann ein SDK-Host an den vorhandenen
Observer übergeben. Versionierte Dokumente und Prädikat-Registry liefert QE-04B;
Quest-Guard und Inspector folgen in QE-04C. [Vertrag und SDK-Beispiel](conditions.md).

QE-04B: `NativeModule::conditionPredicates` definiert versionierte,
typisierte Prädikatschemata und reine C++-Callbacks.
`buildConditionRegistry` selektiert nur aktive Manifest-Module. Der
`ConditionDocument`-Codec referenziert Prädikate ausschließlich über
ID/Version und typisierte Fact-/Literal-Argumente. Der Callback erhält
keinen Welt- oder Action-Handle. [Dokumentformat und SDK](conditions.md#qe-04b--versionierte-condition-dokumente-und-registry).

## Herkunft

Viele dieser Teile sind mit [FuhTowerDefense](https://github.com/FuhMhanShu/FuhTowerDefense) entstanden. Dessen Bilder, Schrift, Farben und Figuren liegen
im Spiel, nicht hier. Ein Beispiel ohne Bezug dazu ist `examples/package_consumer/desktop_module.cpp`.



QE-02D.1: Das gemeinsame Session-/MCP-Authoring bearbeitet registrierte
Quest-Assets in einer isolierten, validierten `QuestDraft` mit eigener
History. Tools und Beispiel: [Questgraph-Authoring](quest-graph.md#quest-authoring-über-session--mcp-qe-02d1).


## World-State-Abfragen (QE-03A)

`runtime::WorldQueries` registriert lesende, typisierte Provider nach
Namespace, Query und Scope. `addLegacyWorldQueries` bindet vorhandene
GameLogic-/GameState-Variablen, Inventar und Timer ohne Zustandsduplikat an.
Fehlende oder entladene Fakten sind kein Null-/False-Wert. Das SDK ist
GL-frei; ECS-/Native-Resolver und gemeinsames Host-Wiring folgen QE-03B.
[Vertrag und Beispiel](world-query.md).


QE-03B.1: `runtime::EntityFactResolver` löst authored Entity-Tupel (Level,
Placement, Prefab-Entity) generationensicher auf; `levelEntityResolver`
verwendet den bestehenden `LevelInstance`-Index. `ecs.exists` und weitere
lesende typisierte Entity-Provider unterscheiden Unknown/Destroyed/Unloaded.
NativeModuleCatalog-Registrierung und automatisches Host-Wiring folgen B.2.
[Resolver-Vertrag](world-query.md#qe-03b1-stabile-ecs-identität-und-lesende-entity-provider).


QE-03B.2a: `NativeModule::worldQueries` registriert opt-in typisierte native
Facts im eigenen Modul-Namespace, `NativeModuleCatalog::worldQueryDescriptors`
liest ausgewählte Metadaten. Player und PlaySession bieten native Objectives
`NativeQuestObjectiveContext::fact` über dieselbe lesende Query-Brücke an.
Dynamische Entity-Owner und konkrete externe Referenzspiel-Abnahme folgen B.2b.
[Native Provider](world-query.md#qe-03b2a-nativemodulecatalog-und-gemeinsame-host-brücke).


QE-03B.2b.1: `NativeModule::dynamicEntityResolver` löst nicht platzierte,
modul-eigene Entitäten über `(Owner-Modul-ID, Level-ID, Inkarnations-ID)` auf.
`FactScopeKind::DynamicEntity` und die getrennte `ecs.exists`-Query bewahren
Status und Generation; keine wiederverwendbaren Spawn-Namen oder ECS-Handles
als dauerhafte IDs. Der Owner hält seine Identität in vorhandenen Daten und
`NativeState`. Host-eigene NPCs aus `SpawnRequest` erhalten seit B.2b.2 einen eigenen
run-lokalen Identitätsvertrag. Details: [World Queries](world-query.md#qe-03b2b1-dynamische-modul-eigene-entitäten).


QE-03B.2b.2: Host-NPCs in `NpcAgents` erhalten eine run-lokale Inkarnations-ID.
`npc.incarnation` löst den gegenwärtigen Namen einmalig auf; `npc.exists`,
`npc.defeated` und `npc.health` lesen anschließend die ID im Scope
`SpawnedNpc`. Keine Wiederverwendung bei Slot-/Namensrecycling oder Levelwechsel.
SDK-Hosts reichen eine gemeinsame `NpcSpawnEpochs`-Quelle für alle Level-Builds
weiter; Quest-Persistenz folgt QE-10. [Vertrag](world-query.md#qe-03b2b2-host-eigene-npc-inkarnationen).


QE-03C.1: `runtime::WorldFactObserver` beobachtet maximal 256 explizite
Fact-Adressen, dedupliziert vollständige Scope-Tupel und liefert einen
geordneten `WorldFactChange`-Batch mit Tick, vorherigem und aktuellem
Wert/Status. Keine implizite Mutation, kein Callback-Dispatch, keine zweite
World-State-Datenbank. Host-Wiring und gemeinsame Abhängigkeiten liefert C.2.
[Vertrag](world-query.md#qe-03c1-begrenzte-beobachtung-konkreter-fakten).

QE-03C.2: `NativeModule::worldFactDependencies` deklariert die expliziten
Abhängigkeiten. Player und PlaySession sampeln nach Owner-Updates auch
ohne aktive Quest. Native Objective-Reader erhalten den geliehenen
`factChanges`-Batch; SDK-Clients können über PlaySession zusätzliche
Adressen registrieren. Keine Mutation, keine Save-Format-Änderung.
[Tick-Vertrag](world-query.md#qe-03c2-gemeinsame-run--und-tick-anbindung).

QE-03C.3: `NativeModule::narrativeFacts` deklariert initialisierte oder
unbesetzte, typisierte Narrative-Fakten. Der gemeinsame `QuestHost` hält
nur diese neuen Werte über Levelwechsel; Native Objectives lesen
`narrative`-Adressen über `context.fact`. SDK-Hosts können atomare
`applyNarrativeFacts`-Transaktionen zwischen Ticks ausführen; die spätere
Action-Registry nutzt dieselbe Owner-Schnittstelle. SaveGame-Integration
und Migration QE-10, keine neue Save-Datei.
[Vertrag](world-query.md#qe-03c3-narrativer-weltzustand).


### Quest-Guards (QE-04C.1)

`QuestRuntime::step(signals, error, reader, typeLookup)` und
`QuestHost::fixedWorldTick(continues, error, reader, probe, typeLookup)`
akzeptieren die bestehende lesende FactReader-Schnittstelle sowie optional
die deklarierte Typauflösung. `QuestRuntime::guardDependencies()` liefert
die exakten Katalog-Abhängigkeiten; der QuestHost registriert sie automatisch
unter dem reservierten Owner `quest-guards`. Der gemeinsame native Adapter
liefert beide Funktionen; SDK-Reader müssen während eines Ticks stabil und
rein lesend sein. Aufrufe ohne Guards bleiben kompatibel.

### Native Guard-Prädikate (QE-04C.2)

`NativeModuleCatalog::questNodes(manifest, registry, error)` komponiert
auch ausgewählte, rein deklarative ConditionPredicateSchemas.
`QuestHost::configure` und `QuestRuntime::configure` akzeptieren optional
eine ConditionRegistry als letztes Argument. SDK-Aufrufer reichen für
native Guards sowohl ausgewählte Metadaten als auch die gebundenen
Callbacks ein. Player/PlaySession nutzen `buildConditionRegistry` dafür.
Bei nicht passenden oder fehlenden Bindungen wird die Konfiguration
abgelehnt. Keine Callback-Ausführung während Laden/Authoring.


### Generische Commands / Actions (QE-05A)

Mit `project::ActionSchemas` werden Capability-ID, Version und
erforderliche benannte Skalare deklariert; `runtime::ActionRegistry`
bindet einen vertrauenswürdigen synchronen Owner-Handler. Ein
`runtime::ActionDispatcher` je Run prüft Aufrufe gegen Registry und
Manifest-Asset-IDs. Derselbe logische Ausführungsschlüssel kann nicht
zweimal mutieren. `Applied`, `Rejected` (Owner garantiert keine
Mutation) und `Indeterminate` (Ausgang unklar, kein automatisches
Retry) sind explizite Belegzustände. Host/NativeModule-Anbindung und
Action-Knoten folgen; A ist bereits als GL-freie C++17-SDK-Schnittstelle
nutzbar. [Konzept](actions.md) · [SDK-Tutorial](../tutorials/48-quest-actions.md).


### Native und narrative Action-Adapter (QE-05B.1)

`NativeModule::actions` enthält `NativeAction` mit eigener stabiler
Capability-ID im Modulnamespace und synchronem Callback auf der aktiven
ECS-Registry. `NativeModuleCatalog::actionSchemas` liefert die
ausgewählten nativen sowie zehn narrative Set-/Unset-Schemas (ab B.2a
plus sechs Legacy-State-Schemas) ohne
Callback-Ausführung. `runtime::buildActionRegistry` bindet diese
Capabilities an einen run-eigenen NarrativeFacts-Owner und einen
Resolver der jeweils aktuellen ECS-Registry. Kein gespeicherter
Level-Handle; ohne materialisierte Registry wird eine native Action
abgelehnt. Die narrativen Commands verwenden direkt `NarrativeFacts::apply`
und sind über bestehende Queries/Conditions lesbar. Diese SDK-API
ist noch nicht automatisch in Player/PlaySession und QuestGraph
verdrahtet; C ergänzt den Fixed-Tick-Pfad.
[Vertrag](actions.md#qe-05b1--ausgewählte-fähigkeiten-und-echte-owner) ·
[Tutorial 48](../tutorials/48-quest-actions.md).


### Legacy-State-Action-Adapter (QE-05B.2a)

`runtime::buildActionRegistry(..., activeLogic)` akzeptiert als
optionalen letzten Parameter den `ActiveLegacyLogic`-Resolver der
aktuellen GameLogic und Level-ID. `GameLogic::applyStateAction`
prüft und mutiert bestehende Variablen, Inventar und Timer synchron
zwischen Ticks; abgelehnte Kosten/Grenzen ändern nichts. Spiel- und
Level-ID sind explizite Scope-Argumente, keine gespeicherten
Level-Referenzen. Erfolgreiche Variable-/Item-Marker gelangen im
nächsten normalen Schritt in die bestehende Regelqueue, mit deren
Kaskadenbudget; game-weite Marker überleben gewöhnliches Travel.
Die Marker sind noch nicht im Save-Format enthalten. Host-Requests
folgen in B.2b, automatische Quest-/Fixed-Tick-Anbindung in C.
[Vertrag](actions.md#qe-05b2a--aktionen-auf-bestehendem-gamelogicgamestate) ·
[Tutorial 48](../tutorials/48-quest-actions.md).


### Host-Request-Action-Adapter (QE-05B.2b)

`runtime::buildActionRegistry(..., activeLogic, activeHost)` nimmt optional
einen `ActiveHostRequests`-Resolver entgegen. Er liefert den synchron
gültigen `HostActionContext` nach dem Logic-Step und vor der bisherigen
Request-Verarbeitung. Der Resolver muss bei Pause, Unload und Travel
invalidiert sein. Der SDK-Adapter prüft die aktive Level-ID, Ziel-Level
und Eintrittsplatzierung, Manifest-Asset-Typ, aktuelle Anker sowie
Servo-Grenzen. Er fügt ausschließlich bestehende LogicRequests hinzu;
Applied bedeutet angenommen, nicht ausgeführt. Ohne Resolver bleiben
die Schemas auffindbar, neue Aufrufe werden abgelehnt. Die automatische
Player-/PlaySession-Einbindung folgt in C.
[Vertrag](actions.md#qe-05b2b--host-requests) ·
[Tutorial 48](../tutorials/48-quest-actions.md).


### Action-Knoten und SDK-Runtime (QE-05C.1)

`QuestNodeRegistry::actionSchemas()` enthält die ausgewählten
Capability-Schemas. `quest_node_catalog` liefert diese unter actions.
`QuestRuntime::configure(catalog, error, assetIds, registry, predicates, &actions)`
kopiert die vertrauenswürdige ActionRegistry und prüft alle referenzierten
Capabilities auf exakte Metadatenübereinstimmung. Referenzierte Owner
müssen die Runtime überleben. Ein eigener Dispatcher pro Run liefert
Applied/Rejected/Indeterminate; der Graph folgt applied/rejected/error.
Start eines Action-Graphs ohne ausführbare Bindings und Restore eines
Action-Katalogs sind explizit gesperrt. Runtime ist bewegbar, aber nicht
kopierbar. Der automatische Fixed-Tick-Pfad in Player und PlaySession
folgt in C.2.
[Vertrag](actions.md#qe-05c1--action-knoten-im-quest-graph) ·
[Tutorial 48](../tutorials/48-quest-actions.md).

### Zwischenszenen (CIN-01–CIN-16)

[Alle Felder und Bausteine](cinematics.md#stand). Ein Spiel liefert nur Dateien: Szenen, Bilder, Klänge, Texte. Was es selbst beitragen kann:

- `PlayCinematic`, `StopCinematic`, `CinematicEvent`, `CinematicEnded` im Modul, oder Regeln und Quests ohne Code.
- `NativeModule::media`: weitere Bild- und Filmformate (`project::MediaReader`).
- Ereignisse der Entscheidungen (`choices`) kommen wie jedes andere Ereignis an.

## Ego-Maussteuerung

[Relative Maussteuerung](relative-mouse-look.md): der Player nutzt die Desktop-Maus-Fixierung der neuen Core-Version auf einen bewussten Klick hin. Keine Spielmodule oder Inhalte erforderlich; Menü/Strategie bleiben unverändert.
