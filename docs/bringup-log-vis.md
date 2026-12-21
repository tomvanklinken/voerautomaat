# Bring-up-logboek: visautomaat ("vis")

Eerste bring-up van de controller in de vijver-voerautomaat. Procedure en pass-criteria:
[bringup.md](bringup.md) en [review-2026-12-07.md](review-2026-12-07.md) §C. Dit logboek houdt
per stap bij wat verwacht werd, wat gemeten is en het oordeel. Coördinaten: mm vanaf de
linkerbovenhoek, bovenaanzicht (opdruk leesbaar, USB-C rechts).

## Waar we staan

**Stand 2026-12-13** (branch `feat/native-api`): firmware en HA-packages omgebouwd van MQTT naar de
ESPHome native API (PLAN.md §3). Host-tests (58) groen, `esphome compile` voor kat en vis groen
(ESPHome 2026.10.1, placeholder-secrets). **Nog niet geflasht en niets in HA gedeployed.** Op het bord
staat nog commit `20981ad` (config hash 0x8b3a0c94, MQTT). Testplan op de hardware: zie
"Native API: test op de vis" hieronder; bevindingen V18–V23.

**Stand 2026-12-11, 20:40** (bord 1, op de werkbank; kaart: [renders/bringup-map.png](renders/bringup-map.png)):

- Klaar: stap 0 (visueel zonder loep, weerstanden, diodetest U4), stap 1 (eerste spanning, lage spanning,
  ompolen, USB, USB + labvoeding), flashen, LED, wifi, MQTT (eigen Mosquitto-gebruiker), HA-discovery,
  SNTP via de FortiGate op .130, OTA via retained `set/ota`, batterijmeting (6,06 V bij 6,0 V).
- Afwijkingen: SW3V3 2,0 V tijdens boot (V3); B1 bevestigd maar zonder effect tot 3,4 V bij lage stroom
  (V4); firmwarefouten V8 (SNTP-status) en V9 (mDNS) verholpen; V5 en V7 open (firmware, niet blokkerend).
- Open: slaapstroom (stap 2) overgeslagen, besluit Tom; wel nog VBUS/TP5 in slaap met de multimeter; 5 koude starts (stap 3), drift (stap 4),
  sensor (stap 8), motor (stap 5), vermoeide batterij (stap 6–7), OTA via `ota_mode`, eindtest in de automaat.
- Sensor 8.1/8.2 gedaan: COM = kathode, JP2 op 1-2, `com_to_vcc: false` blijft. Originele print
  gearchiveerd in [original-vis/](original-vis/README.md).
- Motor en sensor (meetrun 2 en 3) pass: 44–46 mA, 14,8 s per omwenteling, 1 spleet; `timeout_ms` naar 30000.
- Blokkeerstroom 304 mA (5.3), `stall_ma` naar 175.
- Firmware met de gemeten waarden staat op het bord (21:27, config hash 0x8b3a0c94).
- Stap 6–7 pass op 4,4 / 4,2 / 3,6 V: geen brownout, voeding `ok` op 4,2 V (V12–V14 nieuw).
- Eindtest in de automaat: voeding via MQTT en via het schema pass; HA-package voor de vis in gebruik.
- Open: eerste voeding op `09:00,1,/2`; V16 (`driver_fout`) in de gaten houden.

## Opstelling

| Gegeven | Waarde |
|---|---|
| Bord | besteld uit commit `6036bb7` (zonder pijlen bij de klemmen); welk exemplaar (1–5): _nog invullen_ |
| Firmware | `firmware/vis.yaml`, commit _nog invullen_ |
| Multimeter | aanwezig (type en µA-bereik: _nog invullen_) |
| Labvoeding (stroombegrensd) | aanwezig (laagste stroomgrens: _nog invullen_) |
| µA-meting | _nog invullen_ |
| Scoop | geen |
| Loep / microscoop | geen; telefooncamera met zoom |

## Controles in de repo vóór de bring-up

| Datum | Controle | Resultaat | Wie |
|---|---|---|---|
| 2026-12-11 | `firmware/tests/run_tests.sh` | 52 tests, 1165 checks, 0 fouten | zelf gedraaid |
| 2026-12-11 | `esphome config vis.yaml` (ESPHome 2026.10.1, dummy-secrets) | geldig | zelf gedraaid |
| 2026-12-11 | `esphome compile vis.yaml` | geslaagd (RAM 34,5 %, flash 26 %); strapping-waarschuwingen voor de bekende strap-pinnen | zelf gedraaid |

## Metingen

Oordeel: **pass**, **fail**, of **open** (niet gemeten / nog te doen).

### 0. Zonder spanning

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| 2026-12-11 | 0.1 U2 pin-1-punt (19,5; 8,6) | linksboven | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 U3 pin-1-punt (12,4; 25,0) | rechtsboven, naar de module | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 U4 pin-1-merk (33,2; 39,0) | linksboven, weg van J6 | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 U5 (31,8; 56,4) | drie pootjes links | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 Q1 / Q2, Q4 / Q5 | enkel pootje links / rechts / boven | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 D1, D3–D7, D9, D10 | kathodestreep links | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 J1–J4 | draadopening naar de rand, pootjes doorgesoldeerd | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 JP1 / JP2 | open / 1-2 (GND) | ziet er goed uit (Tom, zonder vergroting; niet per onderdeel bevestigd) | pass, beperkt |
| 2026-12-11 | 0.1 D2 LED | licht op als de firmware GPIO8 laag zet | rode LED brandt met firmware (Tom) | pass: polariteit goed |
| 2026-12-11 | 0.2 TP4 VBAT–GND | stijgt naar > 100 kΩ | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 TP2 +3V3–GND | > 10 kΩ na opladen | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 VSYS (C3/C4)–GND | > 100 kΩ | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 VBUS-net (R2 linkerpad)–GND | ≈ 100 kΩ | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 TP5 SW3V3–GND | ≈ 74 kΩ | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 EN (C13) / BOOT (R13)–GND | niet 0 Ω (0 Ω alleen met knop ingedrukt) | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 J2 M1–M2 | open | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.2 J3 COM–GND (controle JP2) | ≈ 0 Ω | binnen verwachting volgens Tom; geen getallen doorgegeven | pass |
| 2026-12-11 | 0.3 diodetest rood GND, zwart VBUS-net (rechterkapje D1) | 0,6–0,8 V; omgekeerd OL | binnen verwachting volgens Tom; geen getallen doorgegeven | pass: U4 goed om, USB mag |

### 1. Eerste spanning (labvoeding op J1, zonder motor en sensor)

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| 2026-12-11 | 1.1 stroom bij 4,5 V | tientallen mA (lege flash: ROM herstart) | display labvoeding: 0 A (resolutie onbekend); voeding 4,58 V | open: geen spullen voor een meting in serie (2026-12-11) |
| 2026-12-11 | 1.1 TP2 +3V3 | 3,27–3,33 V (TPS7A26 ±1 %) | 3,29 V | pass |
| 2026-12-11 | 1.1 TP4 VBAT / VSYS | ≈ voeding (4,58 V) / ≈ voeding | 4,59 V / 4,58 V | pass |
| 2026-12-11 | 1.1 TP5 SW3V3 | 0 V | **2,0 V** (lege flash, ROM draait) | **afwijking**, zie V3 |
| 2026-12-11 | 1.1 VBUS-net (rechterkapje D1) | 0 V (geen B1) of 2,5–2,9 V (B1) | 2,5 V | B1 speelt, zie V4 |
| 2026-12-11 | 1.1 J2 M1 / M2 tegen GND (zonder motor, ROM draait, SW3V3 2,0 V) | < 0,5 V (driver stuurt niet) | ≈ 0,3 V / ≈ 0,3 V | pass: uitgangen zweven, geen aansturing |
| 2026-12-11 | 1.1 TP5 met RST ingedrukt | (diagnose V3) | 0 V | ESP in reset: geen terugvoeding; de 2,0 V ontstaat pas als de chip draait |
| 2026-12-11 | 1.2 voeding 4,0 V (display): VSYS / TP2 | VSYS ≈ voeding; 0,5–0,7 V lager = B1 | 4,0 V / 3,29 V | pass: Q2 aan |
| 2026-12-11 | 1.2 voeding 3,7 V (display): VSYS / TP2 | idem | 3,78 V / 3,29 V | pass: Q2 aan |
| 2026-12-11 | 1.2 voeding 3,4 V (display): VSYS / TP2 | idem; review verwachtte TP2 < 3,0 V | 3,44 V / 3,29 V | pass: Q2 aan, geen B1-effect bij ROM-stroom |
| 2026-12-11 | 1.3 ompolen | < 1 mA, niets warm; spanning blijft op de ingestelde waarde | 3,4 V (instelling uit 1.2): 0 A, 3,4 V; 4,5 V: 0 A, 4,5 V (display, resolutie tientallen mA) | pass: Q1 blokkeert |
| 2026-12-11 | 1.4 alleen USB-C: TP2 / VSYS / TP4 / TP5 | 3,3 V / 4,0–4,3 V / ≈ 0 V / ≈ 2 V (V3) | "precies zoals verwacht" (Tom; geen getallen) | pass |
| 2026-12-11 | 1.4 Mac ziet het bord | USB JTAG/serial debug unit | `/dev/cu.usbmodem101`, Espressif "USB JTAG_serial debug unit" (VID 0x303A, PID 0x1001) | pass |
| 2026-12-11 | 1.4 `esptool flash-id` (alleen lezen) | ESP32-C6, 8 MB flash, 40 MHz | ESP32-C6, 8 MB (fabrikant 0x20, device 0x4017), 40 MHz, BASE MAC 84:c7:bb:2d:ae:74. Eerste poging: poort "busy" (bootlus van de lege flash), tweede lukte | pass |
| 2026-12-11 | 1.5 USB + labvoeding 3,4 V en 4,5 V: TP4 / VSYS / TP2 | TP4 = voeding (niet hoger: geen terugvoeding van USB naar de batterij), VSYS 4,0–4,3 V bij 3,4 V, TP2 ≈ 3,3 V | "zoals verwacht" (Tom; geen getallen) | pass |
| 2026-12-11 | 1.6 flashen `vis.yaml` via USB (ESPHome 2026.10.1) | upload slaagt, bord start | 1 090 160 bytes geschreven, hash geverifieerd | pass |
| 2026-12-11 | 1.6 wifi | verbindt met het IoT-VLAN | verbonden, IP 172.31.255.185 (volgens Mosquitto-log) | pass |
| 2026-12-11 | 1.6 MQTT naar 172.31.255.172:1883 | verbonden | `Connection refused 0x5`; Mosquitto: "not authorised" (login onbekend of fout wachtwoord) | fail: login in Mosquitto aanmaken/corrigeren (Tom) |
| 2026-12-11 | 1.6 MQTT na nieuwe Mosquitto-gebruiker `voerautomaat` en herflashen (19:46) | verbonden | verbonden (Mosquitto: `u'voerautomaat'`); HA maakt 22 entiteiten via discovery; RSSI −60 dBm | pass |
| 2026-12-11 | 1.6 SNTP naar 172.31.255.129 | tijd binnen 15 s | `ntp_timeout`; verkeerd adres, de FortiGate is .130 (V6) | fail: config, opgelost in de volgende firmware |
| 2026-12-11 | 1.6 Batterij-entiteit op alleen USB | ≈ 0 V (TP4 ≈ 0 V) | `unknown` | open: nakijken met labvoeding op J1 |
| 2026-12-11 | Batterij-entiteit met labvoeding 6,0 V op J1 | ≈ 6,0 V (deler 147/47, ADC ongekalibreerd ±?) | 6,06 V, niveau 94 % | pass (+1 %) |
| 2026-12-11 | SNTP naar .130 (na OTA) | tijd binnen 15 s | sync lukt (~2 s), maar firmware meldt `ntp_timeout` en "No valid clock" (seriële log 20:30:51 en 20:31:13); klok geldig bij de wekbeurt daarna | fail: firmwarefout V8, fix gebouwd |
| 2026-12-11 | SNTP met fix V8 + mDNS uit (V9), via USB geflasht, daarna RST | tijd binnen 15 s, "Fout" = geen | "SNTP sync ok" 4,6 s na MQTT; "Fout" geen, "Laatste sync" 20:36:28, config hash 0x57baeb6a; wakker van wifi-verbinding tot slaap ≈ 5 s; slaapt 86 400 s (sync), volgende voeding 13-12 09:00 | pass |
| 2026-12-11 | 1.6 deep sleep na mislukte sessie | "Sleeping" | "No valid clock, retry in 60 s", USB verdwijnt, bord wordt na 60 s weer wakker | pass |

### 2. Slaapstroom

Besluit 2026-12-11 (Tom): de stroommeting wordt overgeslagen. Leeg binnen drie maanden betekent een
fout. Let op: dat vangt alleen grove fouten. 4 C-alkalinecellen (≈ 7 Ah) zijn in drie maanden leeg bij
≈ 3 mA gemiddeld; een slaapstroom van 100–200 µA (5–10× het doel) haalt nog jaren en valt zo niet op.

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| | 2 slaap bij 6,0 V, J3/J4 los | ≈ 10 µA berekend; pass ≤ 20 µA | | overgeslagen: besluit Tom 2026-12-11, bewaken via de batterij in HA |
| | 2 slaap bij 4,5 V, J3/J4 los | idem | | overgeslagen: besluit Tom 2026-12-11, bewaken via de batterij in HA |
| | 2 VBUS-net en TP5 in slaap | 0 V / 0 V | | open (kan met alleen de multimeter) |
| | 2 slaap met sensor en knop aan | ≤ 20 µA | | overgeslagen: besluit Tom 2026-12-11, bewaken via de batterij in HA |

### 3–4. Kristal en drift

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| 2026-12-11 | 3 Klokbron na 5 koude starts | `kristal` elke keer | `kristal` na flashen + RST (USB), na OTA, en na flashen + RST (USB + 6,0 V). Nog geen start ná echt spanningsloos maken | open: 5× voeding los/vast |
| | 4 drift over 24 h | ≤ 1 min/dag; verwacht ~2 s | | open |

### 8. Sensor (IR-spleetsensor, groen TX / bruin RX / zwart COM)

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| 2026-12-11 | 8.1 diodetest groen ↔ zwart | geleidt met rood op groen → COM = kathode, JP2 op GND | rood op groen: 1,0 V; omgekeerd: OL. Opdruk originele print: groen `TX+`, bruin `RX+`, zwart `COM−` | pass: JP2 op 1-2, `com_to_vcc: false` blijft |
| 2026-12-11 | 8.2 VF IR-LED (diodetest) | 1,1–1,5 V (aanname datasheet-notes §9) | 1,0 V | pass, net onder de verwachting (diodestand meet bij lage stroom); bruin ↔ zwart beide richtingen OL (fototransistor donker), lichtgevoeligheid niet getest: blijkt bij 8.3 |
| 2026-12-11 | 8.3 `signal_max_mv` / `signal_min_mv` | > 1900 / < 900 mV (Schmitt-drempels bij 3 V) | meetrun 1: 3275 / 3262 mV, 10 s lang hoog | fail of te kort: nooit laag, dus geen licht op de fototransistor gezien; uitzoeken |
| 2026-12-11 | 8.3 `edges` per omwenteling | 1 | meetrun 1: 0 flanken in 10 s | open: weten of de trommel een hele omwenteling maakte |
| 2026-12-11 | 8.3 meetrun 2: 20 s, gain mid | signaal < 900 en > 1900 mV, flanken | `signal_min_mv` 87, `signal_max_mv` 3279; 2 flanken op 4358 en 19194 ms, dus één omwenteling ≈ 14,8 s | pass: sensor werkt; run 1 (10 s) ving de spleet niet |
| 2026-12-11 | 8.3 meetrun 3: 20 s, gain mid | idem, 1⅓ omwenteling | signaal 91–3278 mV; 1 flank op 14103 ms (start 0,8 s na de spleet van run 2, past bij 14,8 s per omwenteling); Tom ziet ≈ 1⅓ slag, juiste draairichting; `avg_ma` 46, `peak_ma` 286 | pass: één spleet per omwenteling, M1 = oranje, M2 = grijs is de goede richting |
| | 8.3 spleetbreedte uit `edges_ms` | onbekend, voor `sensor_blank_ms` | | open |

### 5. Motor (labvoeding, stroomgrens 1 A)

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| | 5.0 TP5 SW3V3 met firmware aan | 3,2–3,3 V | | open |
| | 5.0 nFAULT (GPIO20) / TP6 IPROPI in rust | hoog / ≈ 0 V | | open |
| | 5.2 loopstroom, meetrun vs multimeter | binnen ±10 % | | open |
| 2026-12-11 | 5.2 meetrun 1: 10 s, gain low, labvoeding 6,0 V / 1 A | motor draait, loopstroom onbekend | draait 10 s; `avg_ma` 52, `inrush_ma`/`peak_ma` 314, `vbat_rest_mv` 6108, `vbat_min_mv` 5257, niet afgebroken. Geen multimeter in serie | deels: 52 mA ligt ver onder het bereik van gain low (350 mA–2 A, IPROPI ≈ 38 mV), dus onnauwkeurig; herhalen met gain mid |
| 2026-12-11 | 5.2 meetrun 2: 20 s, gain mid, 6,0 V | loopstroom binnen bereik mid | `avg_ma` 44, `inrush_ma`/`peak_ma` 310 (= ITRIP mid 312 mA: aanloop begrensd), `vbat_min_mv` 5273 | pass voor de meting; geen multimeter in serie ter controle |
| 2026-12-11 | 5.3 blokkeerstroom: meetrun 5 s, gain mid, trommel tegengehouden | begrensd door ITRIP mid (312 mA) | `avg_ma` 304, `peak_ma` 312, `inrush_ma` 298, `vbat_min_mv` 5601; labvoeding 0,21 A | pass: tegen ITRIP. Labvoeding = pwm 70 % × 304 mA ≈ 213 mA, dus de IPROPI-meting klopt met de voeding (≈ 1 %) |

### 6–7. Vermoeide batterij

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| | 6 wifi-sessie bij 3,6 / 3,4 / 3,2 V (1 Ω serie) | geen brownout; voor de vis (4 cellen) is 3,2 V = 0,8 V/cel | | aangepast voor 4 cellen, zie hieronder |
| 2026-12-11 | 6/7 ronde 1: labvoeding 4,4 V (geen serie-R: voeding + draden gaven al ≈ 1,7 Ω bij de meetruns), RST + meetrun 5 s gain mid | geen brownout | wifi + MQTT ok; motor 5 s, 39 mA, aanloop 228 mA; VBAT 4388 → min 4078 mV; wifi daarna weer ok, SNTP ok; HA Batterij 4,39 V (24 %), Fout geen | pass |
| 2026-12-11 | 6/7 ronde 2: 4,2 V, idem | geen brownout | VBAT 4272 → min **3947** mV; motor 5 s, 39 mA, aanloop 188 mA; geen reset, wifi voor en na ok | pass (brownout). Meetrun gebruikt alleen de bodem van 3050 mV, niet de motorgrens van 4000 mV |
| 2026-12-11 | 6 ronde 3: 3,6 V (onder leeg voor 4 cellen, 3,8 V), RST, alleen wifi | geen brownout, geen reset-lus | wifi in ≈ 2 s, MQTT, SNTP ok, slaap; HA Batterij 3,66 V (0 %) | pass: ook B1 (V4) speelt voor de vis niet tot onder leeg |
| | 6 wifi-piekstroom bij 17 dBm | onbekend (niet in datasheet) | | niet gemeten: geen scoop of stroomprobe |
| | 7 motoraanloop bij 3,4 V | geen brownout; anders `batterij_zwak` | | aangepast, zie hieronder |
| 2026-12-11 | 7 echte voeding (`feed_now` 1) bij 4,2 V, hopper niet vol | geen brownout; `ok` of `batterij_zwak` | `ok`, looptijd 2,9 s, 43 mA gemiddeld, piek 124 mA (zachte start), Batterij onder last 4,27 V; geen reset. Trommel stopte op de spleet: de meetruns hadden hem halverwege een omwenteling laten staan | pass; de motorgrens (4,0 V) greep niet in, want met zachte start zakt VBAT nauwelijks. Bewaking zelf dus niet op hardware getest |

### Eindtest in de automaat (4 C-cellen)

| Datum | Stap | Verwacht | Gemeten | Oordeel |
|---|---|---|---|---|
| 2026-12-11 | `feed_now` 1 via MQTT (er komt geen knop, besluit Tom 2026-12-11), volle hopper, 4 gebruikte C-cellen, na RST | 1 omwenteling ≈ 15 s, stopt op de spleet, loopstroom ruim onder `stall_ma` 175 (V14) | hele slag, `ok`, 15,8 s, 46 mA, piek 90 mA; Batterij 6,08 V, onder last 5,77 V. Voer nog niet helemaal door de schroef (ontwerp van de automaat). **Fout `driver_fout`** (V16) | pass, met V16 |
| 2026-12-11 | geplande voeding: tijdelijk schema `22:08,1`, geen RST | voert om 22:08 uit zichzelf | wekreden `timer`, `ok`, 15,7 s, 47 mA, piek 92 mA, Laatste voeding 22:08:00, Fout geen; daarna wifi in 2 s en slaap tot de volgende voeding. Schema daarna terug naar `09:00,1,/2` | pass |
| | schema `09:00,1,/2` | voert op tijd, meldt in HA | | open: eerste geplande voeding op dit schema afwachten |
| 2026-12-11 | MQTT naar HA | entiteiten verschijnen, heartbeat | 22 entiteiten, heartbeat telt; HA-package `voerautomaat_vis.yaml` in gebruik (schema, voeding klaarzetten, schema aangekomen, meldingen) | pass |
| | terug in slaap | "Sleeping" in de log; slaapstroom niet gemeten (stap 2 overgeslagen) | | open |
| 2026-12-11 | OTA via retained `set/ota` (url + md5), labvoeding 6,0 V op J1; binary tijdelijk in HA `/local` (na de test verwijderd) | bord haalt de binary bij de volgende wifi-sessie, meldt de nieuwe firmware, wist `set/ota` | 20:26:57 verbonden (oude firmware), daarna sessies om 20:27:23 en 20:28:31; config hash 0xf5d8e968 → **0x06d07aee**; retained `set/ota` gewist door het bord | pass (seriële log ontbrak; volgorde uit Mosquitto-log) |
| | OTA via `set/ota_mode` ON + `esphome upload --device <ip>` | bord blijft na wekken wakker (max. 30 min), upload slaagt; zonder knop is dit (naast `set/ota`) de enige manier om hem wakker te houden | | open |

### Native API: test op de vis (2026-12-13)

Eerst de huidige firmware-binary bewaren (terug naar `20981ad`). Flashen en alles wat de motor laat
draaien alleen na akkoord van Tom.

| Stap | Verwacht | Gemeten | Resultaat |
|---|---|---|---|
| Eigen ESPHome-apparaat in HA, toegevoegd op IP | entiteiten `sensor.voerautomaat_vis_...` zonder `_2` | 15:10 toegevoegd door Tom; ids zijn `sensor.achtertuin_voerautomaat_vis_...` (V24), geen `_2`; projectversie 2.0.0, klokbron kristal, batterij 5,99 V | pass |
| Schema wijzigen terwijl het bord slaapt | "instellingen toegepast" `nee`, na de volgende check-in `ja` | config `{}` en pauze `0` gezet terwijl het bord sliep: `nee`; na de knop-wekbeurt van 15:16 (Tom) `ja`, Config toegepast `{}`, Pauze toegepast `0` | pass |
| Voer nu = 2 | precies 2 porties, één keer; teller terug op 0; ook na een RST tijdens de motor niet opnieuw | 15:18 voer nu 2 → `2@1797171505`; Tom wekte met de knop (behuizing dicht, geen RST): 1 knop + 2 opdracht = 3 gevraagd, vandaag al 1, dus 2 gevoerd (`ok`) en fout `max_porties_per_dag`; opdracht één keer opgepakt (Laatste voeropdracht `1797171505`), teller terug op 0, voeropdracht leeg. "Precies 2 uit de opdracht" niet los aangetoond; Tom: geen aparte test nodig. RST tijdens de motor niet gedaan (host-test `feed_request_at_most_once` dekt het) | pass (Tom) |
| Wakker blijven aan / "Ga slapen" | blijft wakker (max. 30 min) / slaapt meteen, schakelaar uit | 15:23 schakelaar aan, 15:24 knop-wekbeurt (geen motor: dagmaximum, fout `max_porties_per_dag`): Verbonden aan 15:24:24, Wakker voor `wakker_blijven`, bleef wakker. "Ga slapen" 15:25:20,376 → schakelaar uit door het bord 20,395, Verbonden uit 20,957. Grens van 30 min niet afgewacht | pass |
| Nieuwe projectversie aangekondigd | Update Manager flasht bij de volgende check-in, zonder handmatige timing | 2.0.1 in de Device Builder gezet en `voerautomaat_firmware_versie` op `2.0.1`; Tom wekte met de knop (geen motor: dagmaximum). Verbonden 15:36:17, Wakker voor `update`; Update Manager zette om 15:36:47 een force install klaar, compile 15:36:47–15:38:46 (2 min), upload 15:38:47–15:38:54 (7 s, zonder mDNS); 15:38:58 meldt het bord `2.0.1 (ESPHome 2026.11.3)`, config hash 0xbf79f569, fout `geen`, instellingen toegepast `ja`, en slaapt om 15:38:59. Bord 2 min 41 s wakker voor de update. Daghoeveelheid (3), volgende voeding (15-12 07:54:33 UTC) en toegepaste instellingen bleven bewaard; geen voeding na de herstart | pass |
| `sunrise+15,1,/3` | "Volgende voeding" = zonsopgang + 15 min op een dag met dagnummer deelbaar door 3 (eerste: 2026-12-15 ≈ 09:00) | 2026-12-15 07:54:33 UTC (08:54 lokaal); HA `sun.sun`: zonsopgang 14-12 07:37:56 UTC, de 15e ~1,5 min later | pass |
| Bodemtemperatuur-template op −1 (gesimuleerd) | geplande voeding overgeslagen, resultaat `overgeslagen_vorst (-1.0 C)` | 15:42 template-helper tijdelijk op `-1.0` (availability `true`); 15:43 knop-wekbeurt (Tom; de knop-voeding gaat ook door de vorstcheck, vóór het dagmaximum): Resultaat laatste voeding `overgeslagen_vorst (-1.0 C)`, fout `geen`, porties laatste voeding 0, totaal bleef 3, motor niet gedraaid. HA 13,3 s na wifi. Template daarna terug op de echte bodemsensor | pass |
| Wektijd per check-in in de log | `Sleeping … awake x s` en sensor "Wektijd vorige keer"; ≥ 10 check-ins, ook "Verbindtijd HA" | eerste start: wifi 15:09:31, SNTP ok 15:09:35, HA 41 s na wifi (incl. handmatig toevoegen, niet representatief), `Sleeping 86399 s (sync), awake 50.9 s`. Knop-wekbeurt 15:16: HA **8,0 s** na wifi. Knop-wekbeurt 15:18: HA 8,9 s na wifi; wektijd van de wekbeurt van 15:16 (met 16 s motor) 26,4 s. Knop-wekbeurt 15:24: HA 14,2 s na wifi; wektijd van de wekbeurt van 15:18 (2 porties, ± 32 s motor) 43,9 s. OTA-wekbeurt 15:36: HA 14,2 s na wifi; wektijd van de wekbeurt van 15:24 (wakker blijven tot "Ga slapen") 73,0 s. Na de OTA (15:38:58, koude start): HA 0,2 s. Vorst-wekbeurt 15:43: HA 13,3 s; wektijd van de start na de OTA 5,2 s. Sync 2026-12-14 15:50 (2.0.1): HA 2,7 s; wektijd van de vulbeurt van 13-12 15:50 19,9 s. Na de OTA naar 2.1.0 (14-12 15:51, koude start): HA 0,7 s. Geplande voeding 2026-12-15 08:54 (2.1.0, snellere reconnect): HA **0,12 s**; wektijd van de start na de OTA **3,8 s** | loopt (9/10) |

Hopper gevuld 2026-12-13 15:48–15:50 (Tom, 5× knop): config tijdelijk `{"max_portions_per_day":20}`, door het bord toegepast vóór de eerste portie; daarna terug op `{}` (komt bij de volgende check-in aan). Totaal 8 porties. Daarna buiten geplaatst; de eerste geplande voeding is 2026-12-15 08:54.

Flash 2026-12-13 15:05: oude firmware en de volledige flash (8 MB, met NVS) bewaard in
`firmware/.esphome/backup/vis-20981ad/` (lokaal, gitignored; bevat secrets). Nieuwe firmware via USB,
config hash 0x4c9bff28. Het bord bleef na het flashen in de ROM-bootloader (reset over USB hielp niet);
na RST door Tom startte de app. Eerste check-in zonder packages in HA: alle helpers gemeld als
ontbrekend (`ha_waarde_ontbreekt`), zoals verwacht.

Knop-wekbeurt 2026-12-13 15:16 (Tom, zonder hopper): vorstcheck eerst (7,4 °C, voeren), 1 portie `ok`,
15,9 s, gemiddeld 44 mA, piek 90 mA, batterij onder last 5,35 V; check-in 16 s na de start van de voeding.
De seriële logger zag deze wekbeurt niet (USB-poort na deep sleep niet opnieuw geopend); waarden uit HA.

HA-deploy 2026-12-13 ~15:15 (op verzoek van Tom, via `ssh tom-haos1` en de HA-API): oude package bewaard
als `/config/voerautomaat_vis.yaml.bak-20261213-mqtt`; `voerautomaat_vis.yaml` en
`voerautomaat_algemeen.yaml` naar `/config/packages/`; `ha core check` ok; input_text, input_number,
input_boolean, automation, template en script herladen (geen herstart). Vier verweesde entries van het
MQTT-package verwijderd (twee automations, het feed-now-script, de sensor "schema aangekomen"); de
nieuwe automation "gemist contact" kreeg daardoor eerst `_2` en is hernoemd. Template-helper
`sensor.voerautomaat_vis_bodemtemperatuur` gemaakt in de UI (7,4 °C). Startwaarden: schema
`sunrise+15,1,/3`, config `{}`, pauze `0`, firmware versie `2.0.0`. Daarna stond "instellingen
toegepast" op `nee` (config en pauze nog niet bij het slapende bord).

## Wijzigingen in `firmware/vis.yaml`

| Datum | Instelling | Was (aanname) | Wordt | Op grond van |
|---|---|---|---|---|
| 2026-12-11 | `timeout_ms` | 15000 | **30000** | één omwenteling duurt 14,8 s bij 6,0 V en pwm 70 (meetrun 2 en 3); 15 s zou al op een volle batterij afslaan, op een vermoeide batterij draait de motor trager |
| 2026-12-11 | `com_to_vcc` | false | false (bevestigd) | diodetest 8.1: COM is de kathode |
| 2026-12-11 | `gain` | mid | mid (bevestigd) | loopstroom 44–46 mA: binnen het bereik van mid, te laag voor low |
| 2026-12-11 | `pwm`, `current_limit`, `sensor_blank_ms` | 70, true, 500 | ongewijzigd | motor start goed met begrensde aanloop (≈ 290–310 mA); 500 ms is 3 % van een omwenteling, spleetbreedte onbekend (V11) |
| 2026-12-11 | `stall_ma` | 250 | **175** | halverwege loopstroom 44–46 mA en blokkeerstroom 304 mA (stap 5.3); 250 lag maar 54 mA onder de blokkeerstroom, te krap als een vermoeide batterij de blokkeerstroom onder ITRIP laat zakken |
| 2026-12-11 | (op het bord) | | commit `20981ad` via USB geflasht 21:27 | config hash 0x57baeb6a → 0x8b3a0c94; SNTP ok, Fout geen, Batterij 6,10 V |
| 2026-12-13 | `default_schedule` | `09:00,1,/2` | **`sunrise+15,1,/3`** | winterschema van Tom: elke 3 dagen bij zonsopgang + 15 min |
| 2026-12-13 | `wifi_during_motor` (nieuw) | | true | de vis is voor de vorstcheck al verbonden; scheelt een tweede verbinding |
| 2026-12-13 | `location`, `frost_temperature` (nieuw) | | uit secrets / `sensor.voerautomaat_vis_bodemtemperatuur` | zonsopgang en vorstcheck |
| 2026-12-19 | (op het bord) | 2.1.0 via OTA, DIO-bootloader van 2.0.0 | factory-bin **2.3.0** via USB (bootloader + partities + app), config hash 0xa91c2411 | V37: QIO-app op een DIO-bootloader kon de flash niet lezen |
| 2026-12-19 | (ander bord) | 2.3.0 op bord met MAC 84:c7:bb:2d:ae:74 (GPIO6 vast laag) | reservebord MAC 84:c7:bb:27:9b:fc, flash gewist, factory-bin **2.3.0** via USB | V38: knop-wekloop door defecte pull-up op het oude bord |

## Bevindingen voor een volgende revisie

Afwijkingen van het ontwerp of de docs die tijdens deze bring-up gevonden worden.

| # | Datum | Bevinding | Gevolg / voorstel |
|---|---|---|---|
| V1 | 2026-12-11 | `bringup.md` §1.1 zegt stroomgrens 50 mA, review §C3.1 zegt 100 mA | Begin op 50 mA; zakt +3V3 omdat de voeding begrenst (lege flash, ROM-herstarts), dan naar 100 mA. Docs gelijktrekken |
| V2 | 2026-12-11 | `bringup.md` §1.6 flasht `kat.yaml`; §2.3 noemt de microswitch | Voor de vis: `vis.yaml`, en de IR-sensor in plaats van de microswitch |
| V3 | 2026-12-11 | TP5 (SW3V3) staat op 2,0 V terwijl de ROM draait (lege flash, 4,58 V op J1). Verwacht 0 V: GPIO10 heeft volgens chip-datasheet v1.6 tabel 2-4 geen pull bij en na reset. Hypothese (niet bewezen): GPIO18 (IMODE) en GPIO20 (nFAULT) hebben een interne pull-up tijdens reset en voeden SW3V3 terug via hun 10 kΩ pull-ups naar SW3V3. Met RST ingedrukt zakt TP5 naar 0 V; welke pin het is (GPIO10 zelf of GPIO18/20 via de 10 kΩ) is daarmee nog niet beslist. J2 M1/M2 bleven op ≈ 0,3 V: de driver stuurt niet. Gevolg: de DRV8213-logica (VCC ≥ 1,65 V) is tijdens boot gevoed; dat de motor dan niet loopt, hangt alleen nog af van de 100 kΩ pull-downs op IN1/IN2 | Rev. B: pull-ups van IMODE en nFAULT niet aan SW3V3 hangen zolang hun GPIO's een reset-pull-up hebben, of andere GPIO's kiezen. Nameten: TP5 in deep sleep (stap 2) en met firmware |
| V4 | 2026-12-11 | Review §B1 deels bevestigd: VBUS-net 2,5 V met de ESP wakker en zonder USB. Maar bij de lage stroom van de ROM (tientallen mA, niet gemeten) blijft VSYS gelijk aan de voeding tot 3,4 V en TP2 op 3,29 V: Q2 geleidt nog (VGS ≈ −0,9 V). De schatting van de review (uitval rond 3,8–3,9 V) klopt bij deze stroom niet | Geen ingreep aan U4 voor de vis (4 cellen: 3,4 V = 0,85 V/cel, onder `battery_empty_cell_mv` 950). Stap 6 (2026-12-11): wifi werkt ook op 3,6 V zonder reset, dus voor de vis afgesloten. Voor de kat (3 cellen, tot 2,85 V) blijft het open |
| V5 | 2026-12-11 | Firmware: SNTP draait pas ná een geslaagde MQTT-verbinding (`feeder.cpp`, fase WAIT_INBOX → SNTP). Als de broker weigert of onbereikbaar is, krijgt het bord geen tijd, ook al werkt wifi, en voert het niet op schema | Firmware: SNTP direct na wifi starten, los van MQTT. Niet nodig voor deze bring-up |
| V6 | 2026-12-11 | Geen bordfout: `ntp_server` stond op 172.31.255.129, maar de FortiGate zit op het IoT-VLAN op **172.31.255.130** (Tom). Vanaf de Mac antwoordt .130 op NTP | `secrets.yaml` aangepast naar .130; nieuwe firmware gaat er via OTA op (test van de OTA-route) |
| V7 | 2026-12-11 | Firmware, cosmetisch: het bord gaat slapen zonder MQTT-DISCONNECT; Mosquitto meldt ~22 s later "exceeded timeout" (keepalive 15 s × 1,5). Waarschijnlijk is `esp_mqtt_client_disconnect` in de shutdown-hook van ESPHome asynchroon en is de deep sleep er eerder. Geen will-bericht ingesteld, dus HA zet niets op unavailable; sessie is persistent (`c0`) | Firmware: vóór `begin_sleep` expliciet disconnecten en kort (≤ 200 ms) wachten op `MQTT_EVENT_DISCONNECTED`. Niet nodig voor de werking |
| V8 | 2026-12-11 | Firmwarefout, gevonden met de seriële log: na elke koude start meldt het bord `ntp_timeout` binnen ~2 s na MQTT en slaapt het 60 s met "No valid clock", terwijl de sync wél lukt. Oorzaak: `feeder.cpp` (fase SNTP) roept `sntp_get_sync_status()` twee keer aan; ESP-IDF zet COMPLETED bij het lezen terug op RESET (`lwip/apps/sntp/sntp.c` r. 82–88), dus de tweede lezing ziet een time-out. De RTC-tijd is wel gezet, daardoor werkt de volgende wekbeurt toch en zet PUBLISH "Laatste sync" | Opgelost in `feeder.cpp`: status één keer lezen. Host-tests (52) groen; op hardware bevestigd 2026-12-11 20:36 ("SNTP sync ok", Fout = geen). Kleinigheid: na een koude start logt de drift-regel een onzinnig groot getal (RTC begon op 0). Los daarvan: `last_sync_utc` alleen bij een geslaagde sync zetten |
| V9 | 2026-12-11 | Firmware-config: ESPHome zette mDNS standaard aan (Tom zag het in de capture). Niet nodig: MQTT gaat naar een vast IP, mDNS komt niet over het IoT-VLAN en de native API wordt niet gebruikt | `mdns: disabled: true` in `common/feeder.yaml` (kat en vis). Flash 26,0 → 25,3 %. Netwerk-OTA en -logs voortaan met `--device <ip>` |
| V10 | 2026-12-11 | Eerste meetrun (10 s, gain low) brak na 201 ms af met `aborted: true`, `vbat_rest_mv` 28: er stond geen spanning op J1 (bord liep op USB). De batterijbewaking deed wat ze moest: motor niet gestart, wifi weer aan, opdracht gewist. Wel: de meetrun-JSON zegt niet *waarom* hij afbrak | Firmware (klein): reden van afbreken in de meetrun-JSON zetten (`battery_low`, `timeout`, `fault`) |
| V11 | 2026-12-11 | De meetrun telt alleen het binnengaan van de spleet (`switch_isr_`), dus `edges_ms` geeft de omlooptijd maar niet de breedte van de spleet. README stap 4 verwacht de spleetbreedte uit `edges_ms` voor `sensor_blank_ms`, `stop_on_leave` en `run_on_ms` | Firmware: in de meetrun ook het verlaten van de spleet vastleggen, of README aanpassen |
| V12 | 2026-12-11 | `low_cell_mv` (1150 mV/cel, voor de vis 4,6 V) wordt ingesteld (`set_battery_thresholds`) maar nergens gebruikt: bij 4,39 V meldt het bord geen `batterij_zwak`. Die fout komt alleen uit een voeding die op de batterij afbreekt | Firmware: bij VBAT in rust < `low_cell_mv` × cellen `batterij_zwak` melden, of de instelling schrappen. Tot dan: HA-melding op Batterij-niveau |
| V13 | 2026-12-11 | Na een koude start (RST) voert het bord `feed_now` uit vóór SNTP; "Laatste voeding" wordt dan 1970-01-01T00:00:05. De teller voor `max_portions_per_day` hangt daarmee waarschijnlijk aan dag 0. In het veld alleen na een batterijwissel | Firmware: tijdstempel en dagteller pas na een geldige klok vastleggen, of achteraf corrigeren na de sync |
| V14 | 2026-12-11 | Alle motorstromen (44–46 mA lopend, 304 mA blokkerend) zijn gemeten met een lege of bijna lege hopper | Afgesloten in de eindtest: met volle hopper 46–47 mA, dus `stall_ma` 175 houdt ruim marge |
| V15 | 2026-12-11 | De vis krijgt geen knop (Tom: geen gaten in de behuizing). J4 blijft leeg, maar GPIO6 blijft wekbron en een wekbeurt via de knop geeft 1 portie. IN heeft een pull-up van 1 MΩ: lekstroom over de lege klem (condens bij de vijver) van een paar µA kan het bord wekken en laten voeren, begrensd door `max_portions_per_day` 3. Ook vervallen het lang indrukken voor `ota_mode` en de noodvoeding "alleen de knop geeft 1 portie" zonder geldige klok | Besluit Tom 2026-12-11: niet nodig, zo laten. Valt het in de praktijk op (Wekreden `knop` in HA zonder dat iemand iets deed), dan alsnog: knop per apparaat uit te zetten in de firmware |
| V16 | 2026-12-11 | Eenmalig `driver_fout` (nFAULT laag gezien) bij de voeding direct na een RST op batterijen; resultaat wel `ok`, piek 90 mA, dus geen echte overstroom aannemelijk. Bij de geplande voeding daarna niet. Geen seriële log van het moment | In de gaten houden via de foutmelding in HA; komt hij terug, met USB-log uitzoeken (opstart van de driver na `power_aux_`, of remmen op de spleet) |
| V17 | 2026-12-11 | Het voorbereide HA-package had twee fouten: `initial` op het schema (HA zet de waarde bij elke herstart terug en publiceert hem opnieuw) en een publicatie bij HA-start (bij een leeg veld zou de vis een leeg schema krijgen = alleen voeren met de knop, en de vis heeft geen knop) | Opgelost in `homeassistant/voerautomaat_vis.yaml`; het kat-package heeft dezelfde fouten nog, nalopen vóór gebruik |
| V18 | 2026-12-12 | Eén retained `feed_now` is rond 22:20 vier keer uitgevoerd, over herstarts heen. Oorzaak van de herstarts onbekend. De MQTT-versie wiste de opdracht pas na het ontvangen en vóór de motor, maar bij een herstart vóór die wis-publicatie bij Mosquitto aankwam, kwam hij terug | Opgelost door het ontwerp van de native-API-versie: de id van de opdracht staat in NVS (commit) vóór de motor draait; host-test `feed_request_at_most_once`. Herstarts zelf: in de gaten houden (Wekreden, Heartbeat) |
| V19 | 2026-12-13 | "Voerautomaat Vis schema aangekomen" stond altijd op `nee`, terwijl het bord gelijk had: checksum 16c5fa25 = CRC32("09:00,1,/2") (nagerekend met zlib). De template vergeleek met `sensor.voerautomaat_vis_schedule_checksum`; de entity heet `sensor.voerautomaat_vis_schema_checksum` (naar de Nederlandse naam "Schema checksum") | Nieuwe packages vergelijken de exacte tekst met "Schema toegepast" enz.; entity-ids volgen de Nederlandse namen. Na het toevoegen in HA nalopen |
| V20 | 2026-12-13 | Zonsopgang op het bord (zonsopgangsvergelijking, −0,833°) gecontroleerd: Londen en Amsterdam 21 juni / 21 december binnen 1–2 min van gepubliceerde tabellen; Tromsø poolnacht/middernachtzon geeft geen tijd; op Toms locatie zonsopgang 2026-12-14 +44 s en zonsondergang 2026-12-13 +103 s t.o.v. HA `sun.sun` | Goed genoeg voor "zonsopgang + 15 min". Locatie staat alleen in `secrets.yaml` |
| V21 | 2026-12-13 | ESPHome Update Manager (KriVaTri, v1.11.10) gelezen: maakt geen entiteiten, start een upload als de connectivity-sensor van het apparaat aan gaat (5 s debounce), compileert in de Device Builder en uploadt naar het IP uit de config-entry; probeert niet opnieuw als het apparaat slaapt voor de upload begint en drukt nooit zelf op een slaapknop. Het voorbeeld in zijn README houdt het apparaat 120 s wakker per wekbeurt: te duur op batterijen | Bord blijft alleen wakker als `input_text.voerautomaat_firmware_versie` nieuwer is dan de eigen versie (max. 15 min, twee wekbeurten per versie, dan fout `update_mislukt`). Op de hardware testen |
| V22 | 2026-12-13 | ESPHome 2026.10 kan zelf naar HA bellen (`api: outgoing_connection`, TCP 6054); dat HA daarop luistert staat niet in de HA-docs. Zonder mDNS hangt de verbindtijd anders af van HA's reconnect-back-off | Optioneel `common/ha_dial.yaml`. Eerst meten zonder ("Verbindtijd HA"), dan eventueel aanzetten (Toms keuze: verbinding tweaken als hij traag blijkt) |
| V23 | 2026-12-13 | Beveiligingsmelding ESPHome/HA december 2026: ESPHome ≥ 2026.11.3, HA ≥ 2026.12.2. HA draait 2026.12.2, de Device Builder 2026.11.3; lokaal staat 2026.10.1 | Releases bouwen via de Device Builder (zo doet de Update Manager het ook); de lokale build is alleen een controle. `min_version` blijft 2026.10.0 tot lokaal is bijgewerkt |
| V24 | 2026-12-13 | HA zet het gebied van het apparaat voor de entity-ids: `sensor.achtertuin_voerautomaat_vis_fout` in plaats van `sensor.voerautomaat_vis_fout` (de friendly names hebben het gebied niet). Het package verwees naar de ids zonder gebied | `homeassistant/voerautomaat_vis.yaml` aangepast; bij de kat de ids na het toevoegen nalopen. Helpers en template-sensoren uit packages krijgen geen gebied |
| V25 | 2026-12-13 | ESPHome 2026.11 (Device Builder) bouwde de feeder niet: de tekstvelden van `HomeassistantActionRequest` en `HomeassistantServiceMap` zijn `ProgmemStringRef` geworden (alleen expliciete constructor uit `StringRef`) | Omzetten via het type van het veld (`decltype`): bouwt met 2026.10 (lokaal) en 2026.11 (commit 1301aff) |
| V26 | 2026-12-13 | De Device Builder heeft één `secrets.yaml` voor alle apparaten (ook de DBH's) | Feeder-secrets heten nu `voerautomaat_…`; toegevoegd aan de Device Builder (back-up `secrets.yaml.bak-20261213`). `firmware/deploy-device-builder.sh` kopieert de firmware zonder secrets naar `/config/esphome/voerautomaat-vis.yaml` |
| V27 | 2026-12-13 | Na een OTA start het bord koud: RTC-tellers weg (Heartbeat terug naar 1, "Wektijd vorige keer" `unknown`, Wekreden `reset`); de wektijd van de update-wekbeurt zelf staat dus niet in HA. NVS (daghoeveelheid, toegepaste instellingen, voeropdracht) blijft | Geen actie; de wektijd van een update-wekbeurt halen uit de Update Manager (online → klaar) |
| V28 | 2026-12-13 | De Update Manager stopt standaard de Studio Code Server-app tijdens een update (`stop_addon_during_update`) en start hem daarna weer; dat gebeurde hier ook | Laten zo (bespaart geheugen tijdens het compileren); uitzetten kan in het paneel van de Update Manager |
| V29 | 2026-12-13 | Auto-update in de Update Manager staat aan met scope `project`: alleen een hogere projectversie in de YAML start een update, een nieuwe ESPHome-versie niet. Geldt voor alle ESPHome-apparaten in de Device Builder; de andere apparaten hadden geen projectbump | Een vis-release = versie in `common/feeder.yaml` ophogen, `deploy-device-builder.sh`, en `input_text.voerautomaat_firmware_versie` op de nieuwe versie zetten |
| V30 | 2026-12-13 | V16 komt terug: bij het vullen van de hopper (5 knop-porties, 15:48–15:50, dagmaximum tijdelijk 20) meldde het bord 3× `driver_fout`; alle porties `ok`, looptijd 16,2–16,4 s, gemiddeld 45–46 mA, piek 89–92 mA, batterij onder last 5,09–5,25 V. Geen overstroom aannemelijk; wanneer nFAULT laag gaat (opstart van de driver, remmen op de spleet, of lage VM) is niet bekend | Vis toch buiten geplaatst (Tom). Datasheet nagelezen (datasheet-notes §3.1): alleen OCP, TSD en VCC-UVLO trekken nFAULT laag, choppen en de VM-dip niet. Kandidaten: echte OCP door een korte piek, of nFAULT gelezen tijdens het opstarten van de driver. Tom: geen ontstoorcondensator op de motor (die zit direct op het bord). Firmware 2.0.2 (b237bfc) meldt het moment in de diagnose-tekstsensor "Driver-fout detail": portie, ms na de start van die portie, fase (opstart = vóór de eerste motoropdracht, zacht starten, draaien, achteruit, remmen), duur van de eerste keer, aantal keer. Motorgedrag ongewijzigd. Klaargezet voor OTA bij de volgende check-in (config hash Device Builder 0x401fc32e) |
| V31 | 2026-12-15 | Eerste geplande voeding (`sunrise+15,1,/3`, 08:54:36 lokaal, buiten, 2.1.0 met de nFAULT-diagnose): 1 portie `ok`, 17,2 s, gemiddeld 57 mA, piek 107 mA, batterij 5,96 V / onder last 5,13 V, bodem 8,5 °C. **Geen** `driver_fout`; "Driver-fout detail" `geen`. Telling tot nu: 13-12 knop 15:16 (1) en 15:18 (2) zonder, vulbeurt 15:48–15:50 3 van 5 met, 15-12 (1) zonder. De drie met fout waren knop-wekbeurten kort na elkaar met een vollopende schroef | Verder volgen via "Driver-fout detail"; volgende voeding 2026-12-18 08:56 |
| V32 | 2026-12-16 | Na de check-in van 08:54:57 (sync, geen voeding) stonden Laatste voeding, Resultaat en Porties laatste voeding op `unknown` (Tom). Oorzaak: de firmware stuurde die alleen in de wekbeurt met een voeding (`last_feed_utc_` in RAM), en HA zet ESPHome-entiteiten na een nieuwe verbinding op `unknown` tot het apparaat een waarde stuurt. Met eens per 3 dagen voeren zijn 2 van de 3 check-ins zonder voeding | Firmware 2.1.1: de laatste voeding (tijd, porties, resultaat, motorstroom, looptijd, batterij onder last, Driver-fout detail) in een eigen NVS-entry en bij elke check-in opnieuw sturen. Een vorst-skip werkt tijd, porties en resultaat bij en houdt de motorwaarden van de laatste echte voeding. Na de update pas gevuld bij de eerste voeding (18-12). Uitgerold op 16-12: gepusht naar main (b1e6f98), Update Manager ziet 2.1.1 voor vis en kat, `input_text.voerautomaat_firmware_versie` op 2.1.1; beide halen hem bij de volgende check-in. Kat: 16-12 18:07 check-in op 2.1.0, update in ~70 s, 18:08:51 terug op 2.1.1 (wekreden reset, HA in 0,09 s). Het eerste record na de update (inhaalvoeding 18:00, `batterij_zwak`, 0 porties, accu ~1,1 V) staat in HA |
| V33 | 2026-12-19 | Kat: het meetrunresultaat kwam in HA als `unknown`. De JSON (met de lijst `edges_ms`) was ruim 300 tekens en HA laat een status boven 255 tekens vallen; de waarden stonden alleen in de HA-log (`is longer than 255, falling back to unknown`) | Firmware 2.2.0: HA krijgt een samenvatting die altijd onder 255 tekens blijft (`sig_mv` [min,max], `gap_ms` [kleinste,gemiddelde,grootste tijd tussen flanken], `first_ms`, getallen afgekapt op 99999; host-test op het slechtste geval). De volledige flanklijst staat in de devicelog (`Calibration edges`) |
| V34 | 2026-12-19 | Kat op vaste 5 V: de rustspanning was bij een deel van de opstarts ~4,38 V tegen 5,06–5,08 V bij andere, en in de meetrun van 17:09 lager dan onder last (4385 tegen 4866 mV). Gemeten met één ADC-meting 2 ms na het aanzetten van SW3V3, alleen bij het opstarten. Oorzaak niet vastgesteld | Firmware 2.2.0: 10 ms wachten, eerste conversie weggooien, mediaan van 7; de rustspanning ook vlak vóór elke voeding en meetrun opnieuw meten, zodat rust en last van hetzelfde moment zijn. Na de update nakijken of rust < last nog voorkomt |
| V35 | 2026-12-19 | De knop deed niets als het bord wakker bleef (wakker blijven, eerste start, OTA): de firmware las hem alleen als wekbron | Firmware 2.2.0: in de wakkerfase wordt de knop gepold (50 ms laag na eerst los gezien, dus de knop die het bord wekte telt niet dubbel) en geeft 1 portie, met de klok- en dagmaximumcontrole van een gewone knopportie |
| V36 | 2026-12-19 | Tom wil "Wakker blijven" ook op de apparaatpagina van de kat, naast de knoppen "Ga slapen" en "Meetrun" | Firmware 2.3.0: schakelaar `switch.<apparaat>_wakker_blijven`. Aan zet de HA-helper aan en houdt het bord meteen wakker (ook als de helperstatus nog niet binnen is); uit werkt als "Ga slapen". Net als de knoppen alleen bereikbaar als het bord wakker en verbonden is; de 30 minuten van `stay_awake_s` gelden ook hier |
| V37 | 2026-12-19 | Sinds 17-12 mislukt elke OTA van 2.1.0 naar 2.1.1/2.3.0: het bord blijft elke ochtend 15 min wakker (`update eerste_start`), de Device Builder uploadt elke ~86 s. Knop-wekbeurt 18:40 (Tom) live gevolgd: upload komt volledig over (936656 bytes, deflate, OTA v2, 6,3 s), daarna op het bord `esp_image: image at 0x3d0000 has invalid magic byte`, `New image failed verification`, `esp_ota_end failed (err=0x1503)`, en "Bootloader too old for OTA rollback". Ook NVS blijft niet bewaard sinds de OTA naar 2.1.0 (14-12 15:51): "Porties totaal" valt elke wekbeurt terug naar 0 (tot dan liep hij op tot 8) en elke wekbeurt is `eerste_start` (`api_seen` niet bewaard). Partitietabel (dump 13-12, factory-bins, Device Builder-build) overal gelijk, 8 MB echt (geen spiegeling boven 4 MB), OTA-wachtwoord gelijk. De kat (zelfde firmware) bewaart NVS en updatet wel | Oorzaak: 2.1.0 zette `flash_mode: qio` (a6e21f8). Op de C6 zet de tweede-traps bootloader QIO aan (QE-bit); de vis heeft nog de DIO-bootloader van de USB-flash van 13-12 (2.0.0), want OTA vervangt de bootloader niet. De app gebruikt daardoor quad-commando's op een flash die daar niet voor is ingesteld: lezen en schrijven via `esp_flash` (NVS, OTA) gaan mis, de app zelf draait wel (cache via de bootloader). De kat kreeg 2.1.0 via USB en heeft wel een QIO-bootloader. Over de lucht niet te herstellen. Bevestigd met de flashdump van 19-12 18:58 (`.esphome/backup/vis-2.1.0-qio-20261219/`, lokaal): bootloader byte-gelijk aan die van 2.0.0 (DIO), en in app1 stond wél een geldige image (`e9…`): het schrijven lukte, het teruglezen door de app ging mis. Opgelost 19-12 18:59: factory-bin 2.3.0 uit de Device Builder via USB geflasht (verified), na RST (Tom) 19:00:12 in HA op 2.3.0 (config hash 0xa91c2411), Wakker voor `nee`, Porties totaal weer 8 (de laatste waarde van 13-12, nu wel gelezen). Les: een wijziging van de bootloader-instellingen (flash_mode, sdkconfig van de bootloader) komt niet mee met een OTA; elk bord dat zo'n release alleen via OTA krijgt, moet één keer via USB. NVS blijft bewaard (nagekeken 21-12, op het reservebord van V38): check-in 20-12 21:38 Porties totaal 3 en Wakker voor `nee`, voeding 21-12 08:58 daarna 4 |
| V38 | 2026-12-19 | Na het terugplaatsen van de batterijen (~19:08, na de USB-flash van V37) werd de vis elke ~1 s wakker met wekreden `knop`: de eerste 3 wekbeurten voerden 1 portie (Porties totaal 9, 10, 11), daarna hield `max_porties_per_dag` het tegen; ~730 wekbeurten tot 21:24. Niet de firmware: de kat draait dezelfde 2.3.0 en wekt per druk één keer, en `knop` volgt alleen uit de ext1-wekoorzaak van de chip. Met Wakker blijven aan (21:16) gaf een druk op de knop geen `Button pressed while awake`: GPIO6 werd nooit hoog gezien. Ook op USB-voeding zonder batterijen. Tom gemeten: J4 pin 2 (BTN_C) naar GND zonder spanning OL (MΩ-bereik), met spanning 0 V, ook met de knopdraad los. Er hoort ~3 V te staan via R25 (1 MΩ naar 3V3) | Oorzaak op het bord: R25 open of D7 (ESD op BTN_C) lekt pas bij spanning; welke van de twee is nog niet gemeten (Ω tussen 3V3 en J4 pin 2 zonder spanning: ~1 MΩ → D7, OL → R25). Om 18:40 werkte de knop nog, dus vermoedelijk ontstaan bij het hanteren voor de USB-flash. Bord gewisseld 19-12 ~21:25 (Tom): reservebord BASE MAC **84:c7:bb:27:9b:fc**, flash gewist en factory-bin 2.3.0 via USB (verified), na RST 21:31 in de lucht; HA pakte het pas op na "Opnieuw configureren" van de ESPHome-integratie (ander MAC, geen melding in HA). 21:36 knopdruk: één wekbeurt, 1 portie, Fout `geen`, weer in slaap, geen lus. NVS begon leeg (Porties totaal vanaf 0). Het oude bord is niet nagemeten en weggegooid (Tom, 19-12; nog 3 reservebordjes), dus R25 of D7 blijft onbeslist. DHCP-reservering op de FortiGate omgezet naar het nieuwe MAC (Tom, 19-12). Overweging: interne pull-up van GPIO6 ook in slaap aanzetten als vangnet tegen een open of te zwakke pull-up (ook V15) |
| V39 | 2026-12-21 | `driver_fout` nu met detail (2.0.2-diagnose), twee keer op twee borden met hetzelfde beeld: 19-12 19:08 (oude bord, eerste voeding na de batterijen) `portie 1, 1 ms, zacht starten, 1 ms laag; 1 keer, 1 metingen` en 21-12 08:58 (reservebord, geplande voeding) `portie 1, 2 ms, zacht starten, 1 ms laag; 1 keer, 1 metingen`. Beide keren opstartmeting hoog, voeding `ok` (21-12: 18,2 s, gem. 55 mA, piek 110 mA, VBAT 5,63 V rust / 4,71 V last). De drie knopvoedingen van 19-12 op het reservebord: `geen` | Geen echte OCP aannemelijk: OCP houdt nFAULT ≥ tRETRY 1,5 ms laag (meer dan één meting), en zacht starten met lage duty bij ~50 mA ligt ver onder IOCP ≥ 0,8 A. `loop_feeding_` leest nFAULT enkele µs na de eerste vooruit-opdracht, terwijl de DRV8213 uit auto-sleep komt (tWAKE ≤ 250 µs, datasheet-notes §3.1); of de lezing vóór of na de eerste PWM-flank (20 kHz) valt, wisselt, wat verklaart dat het niet elke voeding gebeurt. Firmware 2.3.1: na het aanzetten van SW3V3 eerst 1 ms remmen (IN1 = IN2 = 1, motor staat stil) om de driver te wekken, daarna de opstartmeting en pas dan de motor; een echte OCP tijdens zacht starten, draaien of remmen blijft `driver_fout` geven. Te controleren: geen `driver_fout` meer bij de volgende voedingen |
| — | 2026-12-13 | Status oudere bevindingen in de native-API-versie: V5 (SNTP direct na wifi) en V12 (`batterij_laag` bij VBAT in rust onder `low_cell_mv`) ingebouwd; V13: geen voeding en geen voeropdracht zonder geldige klok; V7 vervalt (geen MQTT); V15: de knop voert alleen nog met een geldige klok | Op de hardware nalopen bij de test hierboven |
