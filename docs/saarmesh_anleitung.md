# Anleitung: SaarMesh-Routing-Firmware für Repeater-Betreiber

Stand: 18.12.2026 · Firmware: Branch `feature/saarmesh-routing`, Build `9eeedb92`
Für: Betreiber, die die neuen Schalter auf **ihrem eigenen** Repeater ausprobieren wollen.

---

## 0. Das Wichtigste vorab

- **Nach dem Flashen ist alles aus.** Der Repeater verhält sich genau wie vorher, bis du selbst etwas einschaltest.
- **Jede Funktion lässt sich sofort wieder abschalten** (`off` bzw. `0`), ohne neu zu flashen.
- **Immer nur eine Funktion pro Woche** neu einschalten. Sonst weiß man hinterher nicht, was gewirkt hat.
- **`flood.weakgate` kann Pakete kosten, wenn sie am falschen Ort eingeschaltet ist.** Lies Abschnitt 3 ganz,
  bevor du sie benutzt.
- Einstellungen am besten **direkt am Gerät** (USB-Konsole) setzen. Fernzugriff per App geht auch, aber dann
  nur Werte ändern, deren Wirkung du kennst, und den Repeater danach eine Weile beobachten.

### Befehle eingeben
Über die USB-Konsole oder die Repeater-Verwaltung in der App (Admin-Login → Kommandozeile).
Einstellen mit `set …`, Abfragen mit `get …`. Die Antwort auf `set` ist `OK` oder eine Fehlermeldung mit dem
erlaubten Bereich.

### Kurzer Überblick

| Funktion | Was sie tut | Risiko | Empfehlung |
|---|---|---|---|
| Duty-Wächter (`dutycycle.*`) | bremst den Repeater, wenn er in der letzten Stunde zu viel gesendet hat | sehr gering | zuerst testen |
| Echo-Quittung (`direct.echo`) | wiederholt Direktnachrichten, wenn der nächste Repeater sie nicht weitergibt | gering (etwas mehr Sendezeit) | als zweites |
| Schwachlink-Sperre (`flood.weakgate`) | schweigt bei schwach empfangenen Floods, wenn ein Nachbar sie schon gut weitergibt | **Pakete können verloren gehen**, wenn falsch eingesetzt | nur auf passenden Standorten, siehe Abschnitt 3 |
| Linktabelle (`links`) | zeigt, wie gut die Verbindung zu jedem Nachbarn ist | keins (nur Anzeige) | immer da |
| Statistik (`stats-routing`) | Zähler für alle Funktionen | keins | regelmäßig ansehen |

---

## 1. Statistik und Linktabelle (immer verfügbar)

### `stats-routing`
Beispielausgabe:
```
duty1h=4.2% lvl=0 duty_drop=0 wg_held=37 wg_cancel=21 echo=180/164/12/4
```

| Feld | Bedeutung |
|---|---|
| `duty1h` | eigene Sendezeit in den letzten 60 Minuten |
| `lvl` | Stufe des Duty-Wächters: 0 = normal, 1 = soft, 2 = fast voll, 3 = voll (siehe Abschnitt 2) |
| `duty_drop` | Pakete, die der Duty-Wächter nicht weitergeleitet hat |
| `wg_held` | Floods, die die Schwachlink-Sperre zurückgehalten hat |
| `wg_cancel` | davon nicht gesendet, weil ein Nachbar sie schon gut weitergegeben hat |
| `echo=a/b/c/d` | Direktpakete: a = überwacht, b = Echo gehört, c = wiederholt, d = aufgegeben |

Die Zähler laufen seit dem letzten Neustart.

### `links`
Beispielausgabe:
```
A3F1 7 412 91% 88 B 1.1
5C 3 120 - 0 I -
E07B -9 35 40% 15 B 9.8
```

| Spalte | Bedeutung |
|---|---|
| 1 | Kürzel des Nachbarn (Anfang seines Schlüssels) |
| 2 | Empfangsstärke (SNR, dB, gleitender Mittelwert) |
| 3 | wie oft gehört |
| 4 | Echo-Quote: wie oft er unsere Direktpakete weitergegeben hat (`-` = noch keine Daten) |
| 5 | wie oft geprüft |
| 6 | `B` = beidseitig bestätigt, `I` = nur gehört, `O` = nur gesendet, `-` = länger als 1 h nichts |
| 7 | Kosten: 1,0 = perfekt, je größer, desto schlechter (`-` = zu wenig Daten) |

Die Echo-Quote (Spalte 4/5) gibt es nur, wenn `direct.echo` eingeschaltet ist und Direktverkehr über diesen
Nachbarn läuft. Per Fernzugriff ist die Liste auf 160 Zeichen gekürzt, an der USB-Konsole kommt sie vollständig.

**Beispiel lesen:** `A3F1` ist ein guter Nachbar (+7 dB, gibt 91 % weiter, `B`). `E07B` kommt zwar an,
gibt aber nur 40 % weiter (Kosten 9,8). Darauf sollte man sich nicht verlassen. `5C` wird nur gehört,
ob er uns hört, ist unbekannt.

---

## 2. Duty-Wächter: `dutycycle.soft` / `dutycycle.hard`

**Wozu:** Ein Repeater an einem guten Standort kann in Spitzenzeiten sehr viel senden. Der Duty-Wächter misst
die eigene Sendezeit der letzten 60 Minuten und lässt zuerst die unwichtigen Pakete weg.

| Stufe | ab | was passiert |
|---|---|---|
| 0 normal | – | alles wie immer |
| 1 soft | `soft` % | weite Floods (Anfragen, Adverts) mit mehr als 8 Hops und ohne Region werden nicht mehr weitergeleitet; eigene Adverts werden um 5 min verschoben |
| 2 fast voll | `hard` − 1 % | nur noch Nachrichten, ACKs, Pfade und Antworten |
| 3 voll | `hard` % | nichts mehr weiterleiten, bis die Last wieder unter `hard` − 0,5 % fällt |

**Beispiel:**
```
set dutycycle.soft 6
set dutycycle.hard 10
```
- Bei 4 % Sendezeit: alles normal.
- Bei 6,5 %: ein Advert über 12 Hops aus dem Nachbarland wird nicht weitergegeben. Eine Direktnachricht geht durch.
- Bei 9,2 %: eine Kanalnachricht (Gruppe) wird nicht mehr weitergegeben, eine Direktnachricht schon.
- Bei 10 %: Der Repeater schweigt, bis die Stunde unter 9,5 % gefallen ist.

**Abschalten:** `set dutycycle.soft 0` und `set dutycycle.hard 0`.
**Hinweis:** Welche Grenze für deinen Kanal gilt, musst du selbst prüfen; 6/10 sind nur Startwerte zum Testen.
In normalen Stunden sollte `lvl` immer 0 sein. Steht er oft auf 1 oder höher, ist das selbst schon ein Befund.

---

## 3. Schwachlink-Sperre: `flood.weakgate` (bitte genau lesen)

### 3.1 Die Idee
Ein Flood wird heute von **jedem** Repeater, der ihn hört, einmal weitergesendet, auch von Repeatern, die ihn
nur ganz knapp gehört haben. Oft liegt daneben ein Repeater, der dasselbe Paket viel besser empfangen hat
und die Gegend ohnehin abdeckt. Dann ist die zweite Aussendung nur zusätzliche Belegung des Kanals.

Mit eingeschalteter Sperre macht der Repeater bei einem **schwach** empfangenen Flood Folgendes:
1. Er wartet zusätzlich `wait` × Sendedauer des Pakets.
2. Hört er in dieser Zeit **dasselbe Paket von einem anderen Knoten mit mindestens `heard` dB**, sendet er nicht.
3. Hört er nichts Passendes, sendet er ganz normal, nur etwas später.

Gut empfangene Floods (SNR ≥ Schwelle) sind gar nicht betroffen. Direktnachrichten auch nicht.

### 3.2 Die Schalter

| Befehl | Werte | Startwert | Bedeutung |
|---|---|---|---|
| `set flood.weakgate X` | `off` oder −20…10 | (aus) | „schwach“ heißt: unter X dB empfangen. Eine Zahl schaltet die Sperre ein. |
| `set flood.weakgate.wait N` | 1–10 | 2 | zusätzliche Wartezeit in Sendedauern |
| `set flood.weakgate.heard X` | −20…20 | 0 | Mindeststärke, mit der die fremde Kopie gehört werden muss |
| `set flood.weakgate.bidi on/off` | | off | nur verzichten, wenn der andere Knoten ein beidseitig bestätigter, starker Nachbar ist |

### 3.3 Beispiel 1 – passt gut: zwei Repeater dicht beieinander
```
   Quelle ─ ─ ─ (−9 dB) ─ ─ ─►  R_klein (Balkon)
     │                              ▲
     └──── (+5 dB) ────► R_dach ────┘ (+8 dB)
                          │
                          ▼
                    gleiche Straße / gleiches Tal
```
`R_klein` steht 300 m neben `R_dach`, beide versorgen dieselbe Gegend.
Einstellung auf `R_klein`: `set flood.weakgate -5`
- Der Flood kommt bei `R_klein` mit −9 dB an. Das ist schwach, also wartet er.
- `R_dach` hat ihn mit +5 dB empfangen und sendet ihn weiter. `R_klein` hört diese Kopie mit +8 dB (≥ 0).
- `R_klein` verzichtet. Die Gegend ist durch `R_dach` versorgt, eine Aussendung weniger. ✔

### 3.4 Beispiel 2 – passt gut: niemand sonst sendet
Wie Beispiel 1, aber `R_dach` ist gerade aus.
- `R_klein` wartet 2 Sendedauern (bei 0,4 s Sendedauer also 0,8 s extra).
- Er hört keine Kopie und sendet dann ganz normal. **Nichts geht verloren**, das Paket ist nur knapp 1 s später.

### 3.5 Beispiel 3 – die Kopie ist zu schwach
Wie Beispiel 1, aber `R_klein` hört `R_dach` nur mit −3 dB.
- −3 dB liegt unter `heard` = 0, die Kopie zählt also nicht.
- `R_klein` sendet selbst. ✔ (Die Einstellung `heard` schützt davor, auf einen Nachbarn zu vertrauen, den man
  selbst kaum hört.)

### 3.6 Beispiel 4 – GEFAHR: Brücken-Repeater
```
   Quelle ──► R_berg1 ──(−8 dB)──► R_brücke ──► Tal (nur über R_brücke erreichbar)
                │                     ▲
                └──► R_berg2 ─(+4 dB)─┘
                       (erreicht das Tal NICHT)
```
`R_brücke` ist die **einzige** Verbindung ins Tal. Er hört den Flood von `R_berg1` schwach (−8 dB).
Kurz darauf sendet `R_berg2` dasselbe Paket weiter. `R_brücke` hört das mit +4 dB.
- Mit `flood.weakgate -5` denkt `R_brücke`: „Ist schon versorgt“ und **verzichtet**.
- `R_berg2` erreicht das Tal aber gar nicht. **Das Tal bekommt das Paket nicht.** ✘

Die Sperre weiß nicht, **wohin** der andere Repeater reicht. Sie weiß nur, dass er das Paket gesendet hat.
**Darum gilt: Auf Brücken-Repeatern, Repeatern am Rand des Netzes und Repeatern, die als Einzige ein Tal,
einen Ort oder ein anderes Netz anbinden, die Sperre NICHT einschalten.**

### 3.7 Woran erkenne ich einen Brücken-Repeater?
Ein Repeater ist eher eine Brücke, wenn:
- in `links` Nachbarn stehen, die sonst kaum jemand hört (Nachfrage in der Gruppe oder Blick auf die Karte),
- über ihn Knoten erreichbar sind, die man ohne ihn nicht erreicht (in den Pfaden auf live.saarmesh.de taucht
  er als einziger Weg zu einem Ort auf),
- er auf einem Berg, an einer Talkante oder an der Grenze zu einem anderen Netz steht.

Im Zweifel: **ausgeschaltet lassen.** Die Sperre spart nur Sendezeit; sie bringt keine zusätzlichen Pakete durch.

### 3.8 `bidi on` – zusätzliche Vorsicht
Mit `set flood.weakgate.bidi on` verzichtet der Repeater nur, wenn die fremde Kopie von einem Nachbarn kommt,
der in `links` als `B` (beidseitig) steht, mindestens `heard` dB hat **und** mindestens 50 % unserer
Direktpakete weitergibt.
- Das schützt vor Kopien von Repeatern, die man nur zufällig oder einseitig hört.
- **Es schützt nicht vor Beispiel 4**, wenn `R_berg2` ein guter, beidseitiger Nachbar ist.
- Die Echo-Werte gibt es nur, wenn **`direct.echo` eingeschaltet** ist. Ohne sie verzichtet der Repeater mit
  `bidi on` nie; die Sperre hält dann nur zurück und sendet immer (sicher, aber ohne Ersparnis).

### 3.9 Empfohlene Einstellungen

| Lage | Einstellung |
|---|---|
| Brücke, Rand, einziger Zugang zu einem Ort | `set flood.weakgate off` |
| unsicher | `off` lassen und erst `links` eine Woche beobachten |
| dicht bebaut, mehrere Repeater versorgen dieselbe Gegend | vorsichtig: `set flood.weakgate -8`, `set flood.weakgate.heard 3` |
| wie oben, nach einer guten Woche | `set flood.weakgate -5`, `heard 0`, eventuell `bidi on` (mit `direct.echo`) |

Je **niedriger** die Schwelle (z. B. −10 statt −5), desto seltener greift die Sperre, also vorsichtiger.
Je **höher** `heard` (z. B. 5 statt 0), desto stärker muss die fremde Kopie sein, also ebenfalls vorsichtiger.

### 3.10 Kontrolle im Betrieb
- `stats-routing`: `wg_held` und `wg_cancel` sollten beide steigen. Ist `wg_cancel` fast so groß wie `wg_held`,
  verzichtet der Repeater fast immer. Das ist nur auf einem wirklich doppelt versorgten Standort normal.
- Fragt in der Gruppe nach, ob Knoten hinter dem Repeater seitdem schlechter erreichbar sind.
- Auf live.saarmesh.de prüfen, ob Knoten in der Nähe weiterhin von genauso vielen Observern gehört werden.
- Bei jedem Verdacht: `set flood.weakgate off`. Das wirkt sofort.

---

## 4. Echo-Quittung: `direct.echo`

**Wozu:** Direktnachrichten laufen über einen festen Weg von Repeater zu Repeater. Geht unterwegs eine
Aussendung verloren, merkt das heute erst der Absender nach vielen Sekunden und versucht es noch einmal,
oft per Flood über das ganze Netz.

Mit `direct.echo` horcht der Repeater nach dem Weitersenden, ob der **nächste** Repeater das Paket seinerseits
weitergibt (das „Echo“). Hört er das nicht innerhalb von etwa 2,5 Sendedauern + 0,4 s, sendet er noch einmal.

**Beispiel:** `set direct.echo 2`
```
  A ──► R1 ──► R2 ──► R3 ──► B
```
- R1 gibt das Paket an R2 weiter. R2 sendet es an R3, R1 hört das: Echo bestätigt, fertig.
- R2 hat das Paket durch eine Störung verpasst: R1 hört kein Echo und wiederholt nach ~1,4 s, höchstens 2-mal.
- R2 ist wirklich aus: zwei Wiederholungen, dann gibt R1 auf (`stats-routing`: Feld d steigt).
  Ab dann übernimmt wie bisher der Absender.

**Gut zu wissen:**
- Funktioniert auch, wenn der nächste Repeater normale MeshCore-Firmware hat.
- Der **letzte** Repeater vor dem Empfänger wird nicht überwacht (das Handy gibt nichts weiter).
- Hört R1 den R2 nicht direkt (z. B. Hindernis nur in eine Richtung), wiederholt er unnötig. Das kostet etwas
  Sendezeit, aber keine Pakete.
- Hört ein Repeater oft kein Echo (`stats-routing`: c und d hoch im Verhältnis zu a), auf `set direct.echo 1`
  zurückgehen.

**Abschalten:** `set direct.echo off`.

---

## 5. Companion-Firmware (`…_saarmesh`)

Für die Handy-Verbindung (BLE) gibt es eigene Builds. Dort ist nichts einzustellen; folgendes ist fest eingebaut:
- Der Rückweg (PATH) einer Nachricht geht **direkt** über den gefundenen Weg zurück statt per Flood über das
  ganze Netz.
- Aus mehreren gefundenen Wegen wird 1,5 s lang gesammelt und **der beste** genommen.
- Kommt dieselbe Nachricht ein zweites Mal an (der Absender hat unser ACK nicht bekommen), geht das ACK per
  Flood zurück, damit es diesmal sicher ankommt.
- Längere Wartezeiten, bevor die App „nicht zugestellt“ meldet; wie oft wiederholt wird, bestimmt weiter die App.

Flashen nur per USB. Zurück zur normalen Companion-Firmware geht jederzeit.

---

## 6. Vorschlag für den Ablauf

| Woche | Einstellung | Worauf achten |
|---|---|---|
| 1 | nichts, nur flashen | läuft alles wie vorher? `links` und `stats-routing` ansehen |
| 2 | `dutycycle.soft 6`, `dutycycle.hard 10` | `lvl` sollte fast immer 0 sein |
| 3 | zusätzlich `direct.echo 2` | Echo-Quote in `stats-routing` (b / a) |
| 4 | nur wenn der Standort passt (Abschnitt 3.9): `flood.weakgate -8`, `heard 3` | `wg_held`/`wg_cancel`, Rückmeldungen aus der Umgebung |
| danach | je eine Woche an / aus im Wechsel | Auswertung über live.saarmesh.de |

Alles zurück auf Anfang:
```
set dutycycle.soft 0
set dutycycle.hard 0
set direct.echo off
set flood.weakgate off
set flood.weakgate.bidi off
```
