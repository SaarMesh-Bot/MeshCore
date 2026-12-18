# SaarMesh-Routing (Fork-Erweiterungen) – Schalter und Testplan

Branch `feature/saarmesh-routing`. Alle Erweiterungen sind **standardmäßig aus**. Ausgeschaltet verhält sich die Firmware wie die Basis.
Hintergrund, Messdaten und Simulation: SaarMesh-Projektdokumente Phase 1/2 (`01-netzdaten.md`, `10-design.md`).

## Bausteine

| Baustein | Wo | Standard |
|---|---|---|
| B6 Duty-Wächter (gleitende 1-h-Airtime) | Repeater | aus |
| B2 Schwachlink-Sperre für Floods | Repeater | aus |
| B4a Echo-Hop-Quittung für Direct-Pakete (Konzept aus #2670) | Repeater | aus |
| B1 Linktabelle je Nachbar und Richtung | Repeater | sammelt passiv; wirkt nur mit `flood.weakgate.bidi on` |
| B3 Pfad-Sammeln, B5 PATH direct / Flood-ACK bei Duplikat / längere Timeouts | Companion | nur in den `*_saarmesh`-Builds |
| B4b Pfadreparatur | – | nicht umgesetzt, braucht den Pfad-Cursor aus #3630 |

## Repeater-CLI

| Befehl | Werte | Startwert | Wirkung |
|---|---|---|---|
| `set dutycycle.soft N` | 0–100 % (0 = aus) | 6 | ab N %: ungescopte REQ/ANON_REQ/ADVERT-Floods mit > 8 Hops nicht weiterleiten, eigene Adverts 5 min später |
| `set dutycycle.hard N` | 0–100 % (0 = aus) | 10 | ab N−1 %: nur TXT_MSG/ACK/PATH/RESPONSE; ab N %: nichts, bis unter N−0,5 % |
| `set flood.weakgate X` | `off` / −20…10 dB | −5 | Flood unter X dB empfangen → länger warten, bei guter Kopie verwerfen |
| `set flood.weakgate.wait N` | 1–10 Airtimes | 2 | zusätzliche Wartezeit |
| `set flood.weakgate.heard X` | −20…20 dB | 0 | Mindest-SNR der abdeckenden Kopie |
| `set flood.weakgate.bidi on/off` | | off | nur verzichten, wenn die abdeckende Kopie von einem beidseitig bestätigten starken Nachbarn kommt (`links`: `B`, SNR ≥ `heard`, Echo-Quote ≥ 50 %). Braucht `direct.echo`, sonst wird nie verzichtet. **Kein sicherer Schutz für Brücken-Repeater**, siehe Anleitung |
| `set direct.echo N` | `off` / 1–3 | 2 | Wiederholungen je Hop, wenn kein Echo kommt (Wartezeit Airtime × (1 + 5 × d_txdelay) + 400 ms) |
| `stats-routing` | | | `duty1h lvl duty_drop wg_held wg_cancel echo=gesendet/bestätigt/wiederholt/aufgegeben` |
| `links` | | | Hash, SNR rein, Anzahl, Echo-Quote, Anzahl, B/I/O/-, Kosten |

Gespeichert wird unter dem neuen Schlüssel `routing` in der Prefs-Datei. Ältere Firmware ignoriert ihn.

> **Achtung `flood.weakgate`:** Die Sperre weiß nicht, wohin der abdeckende Repeater reicht. Auf Brücken-Repeatern
> (einziger Zugang zu einem Tal, Ort oder Netz) und am Netzrand kann sie Pakete kosten – dort ausgeschaltet lassen.
> Beispiele und empfohlene Werte: [saarmesh_anleitung.md](saarmesh_anleitung.md).

## Companion-Builds

`Heltec_v3_companion_radio_ble_saarmesh` und `heltec_v4_companion_radio_ble_saarmesh` setzen:
`PATH_COLLECT_MILLIS=1500`, `PATH_RETURN_DIRECT=1`, `DUP_MSG_ACK_FLOOD=1`, Flood-Timeout 32 × Airtime (statt 16), Direct-Timeout × 1,5.
Die Zahl der Wiederholungen bestimmt weiterhin die App.

## Testplan

### Automatisch
`pio test -e native`: alle Tests grün, darunter `test_duty_guard`, `test_flood_gate`, `test_echo_tracker`, `test_link_table`, `test_chat_routing`.
Builds: `Heltec_v3_repeater`, `heltec_v4_repeater`, die Companion-Standard-Builds und die `*_saarmesh`-Builds.

### Labor (3–4 Heltec V3/V4)
Laborgeräte abschirmen oder dämpfen und **lokal** auf einen eigenen Laborkanal stellen, damit das Netz nichts abbekommt. Netz-Repeater dafür nicht verwenden.

1. **Schalter aus = Basis:** Gerät mit gespeicherten Einstellungen flashen → Einstellungen erhalten, neue Werte 0/off.
   Paketlog im Vergleich zur Basis gleich. Zurück auf Upstream flashen → bootet, Einstellungen erhalten.
2. **B6:** `dutycycle.soft 1` / `hard 2`, Floods erzeugen.
   - Level 0 → 1 → 2 → 3.
   - Bei Level 2 kommen DMs durch, Gruppennachrichten nicht.
   - Level 3 wird erst unter 1,5 % verlassen.
   - Adverts werden zurückgestellt.
3. **B2:** R_schwach (< −5 dB zur Quelle) und R_stark (≥ 0 dB).
   - `wg_held` und `wg_cancel` steigen.
   - **R_stark aus → R_schwach muss weiterleiten.**
   - Mit `bidi on` (und `direct.echo`): Cancel nur, wenn `links` R_stark als `B` führt.
   - Brückenfall: R_berg2 sendet weiter, erreicht aber R_tal nicht → mit Sperre geht das Paket für R_tal verloren (bekannte Grenze, dokumentieren).
4. **B4a:** Kette A–R1–R2–B.
   - R2 an: Echo bestätigt.
   - R2 kurz aus: 2 Wiederholungen, dann aufgegeben.
   - R2 mit Upstream-Firmware: Echo geht trotzdem.
   - Hidden Node: Wiederholungen ja, Schaden nein.
5. **B1:** `links` passt zu `neighbors` und zur Echo-Quote aus Punkt 4.
6. **Companion:**
   - PATH kommt direct zurück (Repeater-Log: route=D, type=8).
   - Wird ein DM wiederholt, geht das ACK per Flood, und der Pfad wird gelöscht.
   - Die App zeigt längere Timeouts.

### Feld (eigene Repeater, je ≥ 1 Woche, A/B im Wochenwechsel)
Reihenfolge B6 → B2 → B4a → `bidi on`. Auswertung mit den Phase-1-Skripten, nur lesend:
- Observer-Abdeckung darf nicht sinken.
- Flood-TX: Erwartung −5 bis −10 %.
- DM: weniger Wiederholungen, kürzere Zeit bis zum ACK.
- Keine Stunde über 10 % Duty-Cycle.

Abbruch bei messbar sinkender Abdeckung. Rückfall jederzeit per CLI (`off` / `0`).
