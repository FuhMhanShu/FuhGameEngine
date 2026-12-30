# ADR 008 – Gemeinsamer Logik- und Quest-Kern

**Status:** Angenommen als Entwicklungsrichtung mit PR #244, 30.12.2026.
**Bezug:** [QE-01–QE-16](../roadmap.md#qe), [QE-Analyse](../concepts/quest-system.md),
[ADR 001](001-entity-registry.md), [ADR 004](004-editor-first.md);
GP-4/8/11–13, ED-3/4/11/15/16/17, GEN-2/GEN-A1/3/5, SAV-1–3, NET-1, W2–W4.

## Ausgangslage

Die Roadmap aus PR #243 wurde gemergt. Geprüfter Main-Stand:
[`18f216ed`](https://github.com/FuhMhanShu/FuhGameEngine/commit/18f216edccc3ae48b6b5afd92a3d74cf5be7a689).
Die [Soll–Ist-Analyse](../concepts/quest-system.md) zeigt, welche Bausteine
bereits vorliegen. Drei konkrete Integrationsrisiken:

- `GameLogic::step` verarbeitet lokale und globale Regeln samt FIFO und
  Kaskadenlimit, kehrt aber bei leerer Logik vor der Zeitfortschreibung zurück
  ([Implementierung](../../src/runtime/game_logic.cpp)). Ein Projekt mit
  Questgraph, aber ohne alte Regeln, benötigt trotzdem einen Spieltakt.
- Player und PlaySession haben separate Host-Schleifen, beide führen zuerst
  eingebaute Logik und anschließend native Systeme aus. Native Travel kann
  vor dem nativen Tick abgearbeitet werden; die Host-Requests danach sind
  nicht identisch ([PlaySession](../../src/runtime/play_session.cpp),
  [Player](../../tools/player/main.cpp)). Kein ungeprüfter identischer
  Host-Zustand. `NativeModuleRun::step` kann bei Fehlern teilweise
  fortgeschritten sein.
- `SaveGame`/ `GameState` können native Zustandsobjekte im Desktop-Player
  erhalten; PlaySession lehnt native Save/Load noch ab. Native callbacks
  dürfen Engine-Entities nicht direkt mutieren und sollen keine globalen
  Zustände halten. Ein zweiter Save-/ECS-Kern würde diese Probleme verschärfen.

## Entscheidung 1 – Eine Runtime, zwei Authoring-Formen

Erweitert wird die Engine, nicht das Spiel. Der vorhandene Wenn-dann-Regelpfad
bleibt kompatibel: seine Daten, Ereignisreihenfolge, internen Kaskaden,
Timer, Debug-API und Save-Semantik ändern sich für alte Projekte nicht.
Der neue typisierte Kontrollfluss ist der **gemeinsame M5-Graphkern**;
Quest, Dialog und Subquest sind spezialisierte Workflows darauf, kein eigener
Interpreter je Fachbereich. Extraktion gemeinsamer Primitiven (Werte,
Validierung, Dispatch, Zeit/Requests) erfolgt schrittweise mit Golden-Tests.
Keine Pflicht, Legacy-Regeln automatisch in Graphen umzuschreiben.

Die Schichten orientieren sich an der vorhandenen Verzeichnisstruktur
(`project`, `runtime`, `editor`, `entity`); neue Unterbereiche oder
Zieldateien sind erst in QE-02 zu benennen. Der Graphkern ist GL-frei und
aus dem installierten SDK nutzbar. Project-Dokumente enthalten keine
Callbacks, die Runtime enthält keine UI. Der Editor arbeitet über
`editor::Session`/CommandStack und dieselbe Validator-API wie Loader/Export.
Laufzeit-Actions sind keine Editor-Commands und werden nicht per Undo rückgängig
gemacht.

**Alternative:** vollständige separate Narrative-Engine, eigene Scriptsprache,
oder sofortige Ersetzung des Regelinterpreters. Abgelehnt: doppelte
Zuständigkeiten, unnötige Abhängigkeit und Risiko bestehender Spiele.

## Entscheidung 2 – Definition, Instanz und Format

- Versionierte Graph-Assets werden opt-in als normale `Manifest::assets`
  registriert, mit dediziertem Dateityp `.quest.json` für die erste
  Fachansicht (spätere Dialog-/Regeldokumente verwenden denselben Graphkern).
  Asset-ID aus dem Manifest entspricht der Graph-ID. Der Loader verwendet
  `resolveProjectFile` und strikte Prüfung; kein absoluter Pfad, keine
  Inline-Skripte, keine neue Asset-Datenbank. Manifest v2 bleibt zunächst
  unverändert. Konfigurierbarer Start erfolgt über expliziten Host-Start/
  späteren Trigger; Laden eines Assets allein löst keine Quest aus.
- In QE-02 wird ein leeres gültiges `game.json` für narrative Projekte
  vorausgesetzt, damit `GameState` und Export denselben Session-Lebenszyklus
  haben. Bestehende Projekte ohne Quest-Assets brauchen kein neues Feld
  oder neues Spielprojekt. Eine fehlende Voraussetzung ist eine Diagnose,
  keine implizite Dateierzeugung durch den Player.
- Graph: `formatVersion` (Schema), `id`, `revision` (Inhaltsrevision),
  `nodes`, `edges` sowie optionale deklarierte Parameter/Lokale.
  Kein Positionsindex als Identität; stabile IDs, typisierte Ports,
  deklarierte Pflichtfelder, eindeutige Kanten-IDs und expliziter Einstieg.
  Enden haben keine ausgehende Kontrollflusskante; Verzweigungen haben
  eindeutige Anschluss-IDs, deterministische Reihenfolge und definierten
  Fehler-/Defaultpfad, wo nötig. Erst ein Kontrolltoken je Instanz
  (Fork/Join in QE-09). Keine beliebigen Expressions aus Zeichenketten.
  Editorpositionen sind getrennte, nicht semantische Metadaten.
- Ausführbare Graphen sind unveränderliche Snapshots pro Start. Eine
  Editoränderung ändert keine laufende Sitzung. Graph-ID, Revision und
  stabiler semantischer Fingerprint werden bei Persistenz gemeinsam geprüft;
  Fingerprint-Algorithmus in QE-02 spezifizieren (kanonische Encodierung,
  keine Plattform-/Zeigerhashes). Revision ist nicht die Schema-Version.
  Unbekannte Formate/Node-Kinds: ablehnen, nicht stillschweigend ignorieren.
- Instanz-ID ist pro Run monoton vergeben und unabhängig von
  Graph-ID/Entity-Handle; persistiert als exakte Dezimalzeichenkette,
  ebenso Tick-/Sequenz-/Ausführungs-IDs jenseits der sicheren JSON-Zahlen.
  Zustand: Definition-Identität, Instanz-ID, aktiver Knoten/Token, Status
  (running, waiting, completed, failed, cancelled), lokale Werte,
  Kontextbindungen, Wait/Ergebnis sowie später Historie/RNG/Scheduler.
  Eine Quest ist kein ECS-Entity, da sie Level überleben kann.
- Typen: Bool, begrenzter Integer, finite Number, String und stabile
  Referenz mit expliziter Art; Nutzung der bestehenden `FieldKind`/
  `FieldSchema`-Konventionen, kein Zwang zur ECS-Factory bei reinen
  Graphparametern. ID-/Range-/Größenvalidierung und Limits werden zentral
  geprüft. Unbekannte Referenz/Query ist ein definiertes Ergebnis, niemals
  stillschweigend 0 oder false. JSON-Roundtrip und Fehler ohne Teilmutation.

**Alternative:** Questzustand in Levelregeln, Entity-Komponenten oder
Indexpositionen speichern. Abgelehnt wegen Registry-Neuaufbau/Asset-Änderungen
und fehlender Mehrinstanz-Semantik.

## Entscheidung 3 – Tick- und Ereignisvertrag

Ein pro Spielsitzung besessener Koordinator (kein Singleton) führt die
narrativen Schritte an einer gemeinsamen, getesteten Fixed-Tick-Grenze
aus. Er verwendet den bestehenden Fixed-Step und nicht Wall Clock, Renderzeit
oder die aktuelle Level-Ticknummer. Ein monotoner Run-Tick und eine
sessionweite Spielzeit/Restzeit werden gemeinsam fortgeschrieben, auch
wenn `GameLogic::empty()` wahr ist. Bei variablen zulässigen Host-Step-
Längen wird die tatsächlich simulierte Dauer erfasst; WaitTime verwendet
kumulierte Spielzeit (numerische Toleranz spezifizieren), WaitTicks den
Run-Tick. Beides pausiert mit Simulation, nicht mit bloßer UI-Anzeige.

| Phase | Vertrag |
| --- | --- |
| T0 – Eingabe | Host validiert/sammelt Spielerwahl, externe Ergebnisse und vorgemerkte Owner-Requests. Keine UI-/Worker-Thread-Mutation. |
| T1 – Legacy und Welt | Bestehende Host-Reihenfolge (Physik/Regeln/Host-Requests/native Systeme) erhalten. Resultierende Ereignisse werden als geordnete, funktionsspezifische Daten erfasst; keine Query auf halb materialisierte Welt. |
| T2 – Gemeinsame narrative Grenze | Nach erfolgreichem Gameplay-/Modulschritt und vor nächstem Tick/Save/Level-Neuaufbau; deterministische Verarbeitung eines versiegelten Event-Batches und fälliger Waits. Nur lesende Provider und lokale Graphänderungen; Actions auf fremde Owner werden als Requests ausgegeben. |
| T3 – Commit/Übergang | Owner-Requests erhalten Ergebnis an expliziter Grenze (spätestens in folgendem Tick); neu entstandene externe Events gehen in den nächsten Batch. Save erst bei konsistentem Checkpoint. Legacy Travel/Spielende hat Vorrang: bei bereits angefordertem Wechsel kein Graphschritt auf alter Levelwelt; noch ungebuchte Run-Events bleiben bis nächstem sicheren Tick erhalten; levelgebundene werden nach Lebenszeitregel verworfen. |

Host-Wechsel/Neustart initiiert nicht erneut den Run-Start. Native
Travel-Sicherungsreihenfolge und `EndRunRequest` müssen in beiden Host-
Schleifen geprüft werden. T2/T3 sind Zielvertrag, nicht Behauptung, beide
Hosts seien schon vollständig gleich. QE-02 braucht nur die gemeinsame
GL-freie Schnittstelle und Host-Smoke mit einfacher Quest; in QE-05/06
werden Owner-Ergebnisse und Event-Brücken komplettiert, in QE-10 der
Save-Checkpoint. Kein Umbau aller Render-/Physikschleifen allein für QE-02.

Events haben registrierten Typ, validierte Payload, Scope, Run-Tick,
Quelle, Sequenz und Korrelation. Der Koordinator vergibt Sequenznummern
beim deterministischen Sammeln; gleichartige ECS-Ereignisse werden anhand
stabiler IDs bzw. einer dokumentierten Quellreihenfolge sortiert, nicht
nach Speicheradresse. Producer-Reihenfolge: Host-Eingabe, bestehende
Regel-/Weltphase in ihrer Ordnung, native Schedule-Reihenfolge. UI/Netz/AI
liefern nur Daten; asynchrone Entscheidungen werden als autorisierte und
aufgezeichnete Eingabe des akzeptierten Ticks behandelt.

Ein Event wird nicht konsumiert, indem die erste Quest es erhält:
globale Regeln und alle passenden Instanzen werden in stabiler
Prioritäts-/Instanz-/Knoten-Reihenfolge informiert. Eine Kandidatenliste
wird bei Batchbeginn eingefroren; neu gestartete Instanzen registrieren
Warteabos für den nächsten Batch (kein rückwirkendes Matching).
Interner Kontrollfluss (Kante zu Kante) darf im selben Tick weiterlaufen;
neue externe Events nicht rekursiv. Deterministische Reihenfolge und
gleiche Eingabe erzeugen gleiche semantische Traces, nicht zwingend
identische Renderer-/Physikdaten.

Legacy-Limit 256 bleibt bestehen. Für die opt-in Grapharbeit startet
QE-02 mit einem zusätzlichen begrenzten Arbeitsbudget von 256
Knotenausführungen je Run-Tick (konfigurierbare Policy erst nach
Profiling). In QE-06 zusammenhängende Budgets für Graph/Event/Regel-Bridge:
keine verketteten rekursiven Interpreter-Budgets. Ein Knoten verbraucht
einen Schritt; bei Budgetende bleibt ein genau definierter Cursor/Queue
für den nächsten Tick, inklusive Fairness über Instanzen. Statisch
erkennbare unmittelbare Zyklen abweisen; dynamischer No-Progress-Zyklus
bekommt einen expliziten Fehler nach begrenzten Resumes. Limits und
Diagnose für Gesamtqueue/Instanzen/Graphgröße, später Join/Untergraphentiefe
und History; QE-02 dokumentiert konkrete getestete Grenzen je Schema.
Legacy-Überlauf bleibt wie bisher sticky/diagnostizierbar.

## Entscheidung 4 – Erweiterungen und Konsequenzen

- Host-registrierte Deskriptoren über `NativeModuleCatalog` (Registry/
  Factory/Strategy/Adapter). Jede ID ist stabil, namespaced, versioniert
  und eindeutig; Parameter, Ports, Limits, Capability, Ergebnis und
  UI-Metadaten bilden einen gemeinsamen Vertrag. Modulaktivierung
  transaktional, fehlende/inkompatible Deskriptoren vor Ausführung
  erkennen. Native C++-Callbacks sind vertrauenswürdig; kein Code aus
  einem Quest-Asset. Keine zweite globale Plugin-Registry.
  QE-02C.2 konkretisiert zunächst versionierte Spezialisierungen der
  vorhandenen Objective-/Branch-/Wait-Nodes (optionaler Extension-Block
  bei unverändertem Built-in-Portvertrag). Optionaler Objective-Reader
  über NativeModuleCatalog und gemeinsamer read-only Host-Adapter auf
  GameLogic/ECS; keine freie Ausführung oder schreibende Konsequenz.
  Die generischen Query-/Condition-/Action-/Event-Verträge folgen QE-03–06.
- World State ist eine Query-Fassade auf GameState/ECS/Modul-Owner; nur
  narrative Fakten gehören dem narrativen Zustand. Stabile Entity-Refs
  (z. B. Level-ID/Placement-ID, oder vom Spiel zugewiesene persistente
  Entitäts-ID) werden bei Zugriff neu aufgelöst; generationengesicherte
  ECS-Handles sind nicht speicherbar. Unloaded, missing und stale getrennt.
- Pure Conditions (Composite/Specification) und Strategy-basierte
  Optionen nutzen denselben Kontext. Graph/Choice validiert angebotene
  Option nochmals beim Entscheiden (Instanz, Knoten/Token, Revision,
  Akteur, Berechtigung und Bedingung). Replay verwendet die protokollierte
  Wahl. Optional externe KI entscheidet nur innerhalb angebotener IDs.
- Effects/Actions haben operationId je **logischer Ausführung**, nicht
  bloß Node-ID (wiederholbare Quests/Schleifen!). Der erneute Versuch
  derselben Ausführung verwendet gleiche ID, eine erfolgreiche nächste
  Aktivierung eine neue. Resultat success/rejected/pending/failed;
  lokale Mutation atomar, Owner entscheidet über transaktionale Änderung.
  Pending ist kein Erfolg. Persistente Owner-Operationen benötigen
  deduplizierte Quittung oder dürfen nur an gemeinsamem transaktionalem
  Checkpoint gespeichert werden. Sonst Retry nicht automatisch; Fehler/
  Kompensation explizit. Kein allgemeines Exactly-once-Versprechen für
  unkontrollierbare externe Systeme. Audio/VFX sind optionale Presentation-
  Requests, keine autoritative Grundlage für Quest-Fortschritt.
- Globale verzögerte Folgen besitzen Run-/Scope, Fälligkeit, Guard,
  Ausführungs-ID und Abbruchregel. Quest-Ende löscht sie nicht implizit.
  Levelgebundene Actions an entladenen Zielorten warten oder nehmen
  einen definierten Fehlerpfad; sie lösen kein heimliches Level-Loading aus.

## Entscheidung 5 – Save, Migration, Export und Web

GameState wird um einen versionierten optionalen narrativen Abschnitt
erweitert, serialisiert über seinen bestehenden Snapshot innerhalb von
SaveGame. Definitionen liegen im Projekt, nicht in jedem Save. In QE-02
zunächst reines Snapshot-Modell und Roundtrip im Core; vollständige
Einbindung in den SaveGame-Dateipfad und NativeState-Parität QE-10.
Zähler, Run-Tick/-Zeit, aktive Tokens, lokale Werte und offene Waits
gehören von Anfang an zum Snapshot-Vertrag; spätere Stufen ergänzen
korrelierte Events, Entscheidungsangebote, RNG, Scheduler und Action-Belege.
Der aktuelle `RandomStream` besitzt noch keine dauerhafte Serialisierung;
QE-08/10 spezifizieren einen portablen Restore-Vertrag (z. B. Seed,
Streamname und belegte Zahl an Integer-Ziehungen mit begrenztem Restore
oder versionierter Engine-Zustand). Keine stdlib-abhängige
Verteilungsfunktion ohne Paritätstest.

- Run/Mode-Wechsel erzeugt eine neue narrative Session (Slot- und
  Modus-Isolation); normaler Levelwechsel erhält Run-Instanzen, globale
  Fakten und Jobs. Der alte `TravelRequest::fresh` setzt Werte/Timer/Items
  zurück, behält Level/Module/Elapsed: narrative Run-Daten bleiben
  ebenfalls erhalten; explizite narrative Reset-Action erst nach
  eigener Definition. Level-lokaler Kontext wird freigegeben;
  wartende Run-Instanzen lösen ihre Referenzen neu auf. Quests in
  entladenen Levels können abhängig von Scope auf globale Events reagieren.
- Alte Saves ohne narrativen Abschnitt starten ohne bereits aktive
  narrative Instanzen; nur explizite neue Startregeln/Host-Requests
  starten sie. Unbekannter neuer Abschnitt oder geänderte Definition
  mit aktiver Instanz verlangt explizite Migration oder klare Ablehnung;
  Originaldatei/Backup bleiben erhalten. Nicht `GameState::fit` blind
  auf aktive Graphknoten anwenden. Kein Replay eines quittierten Effekts
  durch Inhaltsänderung.
- Save nur zwischen konsistenten Simulationsschritten; noch offene,
  nicht serialisierbare Owner-Operationen blockieren/vertagen Save.
  NativeState-Callbacks aus Editor und Player vereinheitlichen unter
  Beibehaltung von Veto/Retry/Fatal-Fehlern; Restore-Daten zunächst
  validieren, neu materialisierte Sitzung laden und erst danach veröffentlichen.
  Kein Rollback-Versprechen für teilweise ausgeführte native Callbacks.
- Quest-Assets werden über Manifest in bestehende Projekt-Export-Kopie
  aufgenommen; Loader prüft ihre Abhängigkeiten vor Export und Start.
  Native Modulprojekte brauchen passenden verlinkten Host; bestehende
  Export-Ablehnung nicht aufheben, ohne diesen nachzuweisen (QE-15).
- C++17/WASM: Graphkern akzeptiert Daten und Tick/Input, keine Fenster-,
  GL-, Thread-, Dateisystem- oder Netzwerkpflicht. Projekt-/Save-I/O
  bleibt hinter Host-Grenzen, Web-Storage und asynchrone Eingaben in
  W2/W3/W4; keine ungemessene Browser-Zusage. Singleplayer bleibt
  unabhängig vom optionalen Netzwerk.

## Folgen, Abnahmen und nächster Schritt

QE-02 wird in kleine reviewbare Slices zerlegt (kein Produktivcode in
diesem ADR). Jeder Slice erhält Unit-Tests, dokumentierte API, explizite
Limits, passende Traceability und plattformübergreifende CI.

| Slice | Inhalt | Prüfnachweis (geplant) |
| --- | --- | --- |
| QE-02A | Versioniertes Graph-/Instanz-Grundmodell, typisierte Deskriptoren, Strikt-JSON und transaktionale Validierung; Manifest-Asset ohne Ordner-/Genre-Zwang. Minimaler Graph Start → Complete/Fail. | Format-/Roundtrip-, Duplikat-, falsche Typ-/Port-, unerreichbare Knoten-, Version/Limit-/Referenztests; Legacy-Projekte unverändert. |
| QE-02B | GL-freier Interpreter, explizite Übergänge, Objective als wartender Zielstatus mit Host-Signal, einfache lokale Bool-Verzweigung, WaitTicks, Cancel, zwei unabhängige Instanzen, Trace und begrenzte Schritte. Noch keine freie Query-/Action-Registry oder Dialoglogik. | Start/branch/wait/complete/fail/cancel, ungültige/veraltete Eingaben, Mehrinstanz, deterministischer Trace, Pause, Schleifenlimit und Snapshot-Roundtrip; verlinkter Headless-Consumer. |
| QE-02C | Gemeinsamer Fixed-Tick-Hook in PlaySession/Player, minimales projektgetriebenes Beispiel, Legacy-Semantik und Golden-Tests; opt-in NativeModuleCatalog-Deskriptoren für Flow-Nodes mit sicheren Grenzen. | Quest ohne Legacy-Regeln tickt korrekt; Projekt ohne Quest-Assets unverändert; Levelwechsel und Run-Tick; Host-Parität, falsche Modul-IDs abgelehnt; bestehende game_logic/world/native_modules Tests. |
| QE-02D | Erster authoringfähiger Inspector/GUI-MCP-Command-Slice im bestehenden Session-/Draft-Modell, Undo/Redo, Speichern, Exportvalidierung. Kein vollständiger Graph-Canvas (QE-11). | Visuell/MCP einfacher Graph, transaktionale Änderung, Undo/Redo, Play/Stop-Isolation, Save/Reopen, SDK-/Editor-Smoke und reale Screenshots. |

QE-03–16 erweitern diese Verträge inkrementell; sie benötigen keinen
zweiten Interpreter. Insbesondere QE-05/06 vervollständigen gemeinsame
Event-/Action-Primitiven, QE-10 setzt den Save-Dateipfad einschließlich
NativeState um. QE-14 vertieft die Validierung, ersetzt nicht frühe Tests.

**Prüfstatus:** ADR auf Basis der bestehenden Implementierung.
Kein Code/Schema implementiert, keine Unit-Tests ausgeführt.
Die Standardmuster (Graph/State Machine, Registry, Composite, Command,
Strategy, deterministischer Dispatcher) sind ausschließlich eigene
Architekturplanung; keine Fremdimplementierung oder neuen Abhängigkeiten.
Für neue spezielle Verfahren/Abhängigkeiten vor Integration Prüfbedarf
gemäß AGENTS.md dokumentieren, ggf. Rechteklärung; kein Nachweis einer
kommerziellen Freigabe. Die Verträge und Grenzwerte sind Entwicklungsziele, keine Behauptung über
bereits vorhandene API; konkrete Nachweise stehen in der Traceability.
