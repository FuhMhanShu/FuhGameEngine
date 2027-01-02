# Tutorial 56: Eigene Bilder, Modelle und Klänge im Effekt

Du gibst einem Effekt ein eigenes Funkenbild und einen Klang. Nimm eine Kopie des Beispiels:

```sh
cp -r examples/forge meine_schmiede
fuhgame_editor meine_schmiede
```

## 1. Datei holen

1. Rechts **Effekte** öffnen, `sparks` wählen, **Effekt öffnen**, dann **Schichten verwalten**.
2. Zieh eine Datei in das Fenster: PNG, JPG, GLB, OGG oder WAV.

Der Editor prüft die Datei, kopiert sie nach `assets/effects/` und trägt sie im Projekt ein. Eine kaputte Datei lehnt er mit Grund ab.

## 2. Eine Schicht daraus machen

Wähle die Datei in der Liste „Aus Datei“ und dann:

| Knopf | Ergebnis |
| --- | --- |
| **+ Klang** | Der Klang läuft mit dem Effekt und folgt ihm |
| **+ Mesh** | Das 3D-Modell ist zu sehen |
| **+ Decal** | Ein Abdruck auf dem Boden, nur in „Hoch“ |

Ein Bild für Partikel oder Bänder wählst du an der Schicht selbst: **Asset wählen**.

![Die Werte einer Klang-Schicht](../images/tutorial/vfx-sound-layer.png)

Bei einem Klang heißen die Felder **Lautstärke**, **Laut bis (m)** und **Tonhöhe**.
**Klang wiederholen: ja** lässt ihn laufen, bis die Schicht endet. Gut für ein Feuer, das knistert.

## 3. Ansehen und anhören

**Vorschau starten** zeigt und spielt den Effekt. Pause und Springen sind stumm.
Hast du das Bild in deinem Malprogramm geändert? **Asset wählen**, dann **Neu laden**.

![Neue Datei holen oder neu laden](../images/tutorial/vfx-asset-page.png)

**Effekt speichern** nicht vergessen. Das Spiel liest dieselben Dateien, du musst nichts umwandeln.

Technik: [Dateien eines Effekts](../concepts/effect-definition.md#dateien-eines-effekts-vfx-a7), [Klang-Schichten](../concepts/effect-definition.md#klang-schichten-vfx-c9).
