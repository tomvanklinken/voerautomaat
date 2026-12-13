# Voerautomaat-controller: plan

Universeel bordje dat de elektronica van een batterijgevoede voerautomaat (kat, vissen) vervangt:
ESPHome, 3 of 4 C-cellen, DC-motor met stroommeting, microswitch voor rotatiecontrole, knop voor
extra voeren. Compleet geassembleerd te bestellen bij JLCPCB.

Status: M0 (verificatie), M1 (schema) en M2 (firmware) gedaan, wacht op review (zie §6). Stand
onderdelen en tooling: 2026-11-28. Correcties uit M0 staan in `docs/datasheet-notes.md` §8 en zijn
hieronder verwerkt.

## 1. Eisen

| # | Eis | Hoe we het halen |
|---|-----|------------------|
| E1 | ESPHome | ESP32-C6-module, ESP-IDF-framework, eigen `feeder`-component |
| E2 | 2 jaar op 3 of 4 C-cellen (kat: 3, vis: 4); batterij 2,7–6,6 V; ESP blijft werken (ook wifi) tot 3,2 V onder ~100 mA | Deep sleep, doel ≤ 20 µA totaal aan de batterij; laag-verlies voedingspad, grens 3,17 V worst case (zie §2.3, §4) |
| E3 | DC-motor aansturen | H-brug, vooruit/achteruit/remmen, PWM |
| E4 | Rotatie verifiëren | Universele sensoringang (DRIVE / SIGNAL / COM): microswitch (kat), IR-spleetsensor met 1 spleet per omwenteling (vis) of hall; omwentelingen per portie, stopflank en nalooptijd instelbaar |
| E5 | Extra voeren | Knop-ingang die het bord uit deep sleep wekt |
| E6 | Vastloper herkennen | Motorstroom meten via de driver (IPROPI) op een ADC-pin |
| E7 | Schema en terugmelding via HA | Schema staat lokaal op het bord, HA duwt het als retained MQTT-bericht |
| E8 | Klok ≤ 1 min/dag afwijking | 32,768 kHz-kristal op de ESP, SNTP bij elke dagelijkse sync |
| E9 | Kat: meerdere voedingen per dag; vis: dagen overslaan | Schema met tijd, porties en dagpatroon (weekdagen of elke N dagen) |
| E10 | Voeren werkt zonder wifi | Voerbeslissing lokaal; wifi alleen voor sync en terugmelding |

Niet in scope: behuizing, tweede motor, weegcel. Wel een uitbreidingsheader (I2C + 2 GPIO).

## 2. Ontwerpkeuzes

### 2.1 Module: ESP32-C6-WROOM-1-N8 (LCSC C5366877, 2098 op voorraad op 2026-11-30)

Besloten 2026-11-30 (kostenronde). Tom, na de offerte van € 154,54 voor 5 borden: "vorige keer was
het 160 euro voor 10 veel complexere PCB's. En daarvan was 50 euro shipping", en op de vraag of het
bord op kosten aangepast mag worden met de andere module en minder toeslag-onderdelen: "Ja, pas
aan". Over de maat: "een paar mm meer voor het bord is geen issue. maar compacter=beter".
De ESP32-C6-MINI-1-N4 (C5736265) is bij JLCPCB "Standard Only" (X-ray "Required") en dwingt
Standard PCBA af; de WROOM-1-N8 staat als "Economic and Standard". De N4-variant (C6034714) had
maar 195 op voorraad.

- Datasheet ESP32-C6-WROOM-1 & WROOM-1U v1.4 (Espressif): 18 × 25,5 × 3,1 mm, 28 pinnen + EPAD,
  8 MB quad-SPI-flash (N8), chip ESP32-C6 in QFN40.
- Deep sleep 7 µA typ (+ ~1 µA met het 32 kHz-kristal), zelfde als de MINI.
- 32,768 kHz-kristal op GPIO0/1 (pinnen 8/9, XTAL_32K_P/N); wekken uit deep sleep kan op GPIO0–7.
- Native USB (GPIO12/13, pinnen 13/14) voor de eerste flash, daarna OTA.
- Heeft ook 802.15.4, dus Thread/Zigbee blijft later mogelijk zonder nieuw bord.
- **GPIO14 is niet uitgevoerd op de WROOM** (de MINI had GPIO10/11 niet). `SW3V3` zit daarom op
  **GPIO10** (pin 11): geen interne pull tijdens en na reset (chip-datasheet v1.6 tabel 2-4,
  QFN40), dus de 100 kΩ pull-down houdt `SW3V3` uit tijdens boot, flashen en slaap, net als GPIO14
  deed. Alle andere GPIO's zijn gelijk gebleven. GPIO18–23 hebben een interne pull-up tijdens reset;
  motor-kritische signalen zitten daarom niet op 18–23.
- Het bord is daarvoor 5 mm hoger geworden: **45 × 60 mm** (was 45 × 55).

### 2.2 Motordriver: DRV8213RTER (gekozen)

- **DRV8213RTER** (C31829946, 251 op voorraad bij de start → beslisregel: ≥ 20, dus deze).
  VM 0–11 V, logica-voeding VCC 1,65–5,5 V apart, stroomspiegel-uitgang IPROPI, stroomregeling,
  slaapstroom 10/20 nA (VM) en 6/12 nA (VCC). **Geen nSLEEP-pin**: auto-sleep ~1 ms na
  IN1 = IN2 = 0.
- Uitwijk (niet gebruikt): DRV8837DSGR (C39159) + INA180A2 (C192764) met een shunt.
- DRV8231A valt af: werkt pas vanaf 4,5 V.
- **VCC van de driver komt uit GPIO10 (`SW3V3`)** met 100 kΩ pull-down: slaapt, boot, flasht of
  crasht de ESP, dan is VCC 0 en zijn de uitgangen Hi-Z. Daarbovenop 100 kΩ pull-downs op IN1/IN2.
- **Meetbereik:** GAINSEL (tri-level) op GPIO15, RIPROPI = 3,6 kΩ, VREF = 1,18 V (deler op `SW3V3`).
  Volle schaal op de ADC (1,1 V): 1,49 A (Low), 291 mA (Hi-Z), 62 mA (High). GAINSEL wijzigt ook de
  OCP-grens (4 A / 0,8 A / 0,16 A). Stroomregeling via IMODE op GPIO18 (10 kΩ pull-up naar `SW3V3`:
  zwevende pin = regeling aan, de veilige standaard); de firmware-instelling `current_limit` kan hem
  uitzetten. Met regeling aan is ITRIP 1,60 A / 312 mA / 67 mA, gelijk aan de bovenkant van het
  meetbereik; een motor met een hoge aanloopstroom in een laag bereik kan dan met `current_limit: off`
  draaien (alleen de OCP-grens geldt). De firmware zet GAINSEL en IMODE vóór `SW3V3` aan gaat en
  verandert ze niet tijdens het lopen (de datasheet zegt niet of ze gelatcht of live zijn). Hardware-stalldetectie uit (nSTALL aan GND); vastlopen detecteert de firmware.
  VREF is laag gekozen omdat VREF ≤ VM − 1,25 V moet blijven bij 3 lege cellen.

### 2.3 Voeding

```
BAT (3 of 4 ×C, 2,7–6,6 V) ─ Q1 P-FET (ompool) ─┬─ VM ─ motordriver
                                                ├─ Q4 P-FET (alleen wakker) ─ deler 100k/47k ─ ADC
                                                └─ Q2 P-FET (gate = VBUS) ─┬─ VSYS ─ TPS7A2633 ─ 3V3
                                     USB-C VBUS ─ M7 ──────────────────────┘
```

- **LDO: TPS7A2633DRVR** (C2876256, WSON-6, 1477 op voorraad): 500 mA, stroomgrens ≥ 525 mA,
  VIN 2,4–18 V, Iq 2/4,5 µA, dropout 92/145 mV bij 100 mA en 355/590 mV bij 500 mA. De TPS7A2533
  (300 mA, grens ≥ 325 mA) viel af: de module vraagt ≥ 0,5 A en TX-pieken tot 382 mA. Wifi-zendvermogen
  is een instelling (`wifi_output_power`, standaard 17 dBm). Een buck levert hier niets op: het verbruik zit in de slaapstroom en de motor.
- **Q2 vervangt de Schottky aan de batterijkant.** Zonder USB trekt 100 kΩ de gate naar GND en
  staat Q2 volledig aan (~0,01 V verlies). Met USB staat de gate op 5 V en is Q2 uit; de body-diode
  laat stroom alleen van de batterij naar VSYS toe, dus **USB laadt de batterijen nooit**.
- USB voedt via een M7 (was S1M, zelfde soort; silicium, lage lekstroom; een Schottky zou in sper µA's lekken via de
  gate-pull-down en Q2 half dichtsturen). De motor draait alleen op batterij (VM hangt vóór Q2).
- **Bereikte grens: de ESP blijft binnen spec (≥ 3,0 V) tot een batterijspanning van 3,17 V worst
  case / 3,11 V typisch bij 100 mA** (1,06 V/cel op 3 cellen). Zie `docs/power-budget.md` §2.
  **Geldt op de bestelde borden pas na een ingreep aan U4:** zolang de ESP wakker is tilt zijn
  USB-D+-pull-up via U4 pin 5 de gate van Q2 op, en ligt de grens naar schatting op 3,8–3,9 V
  (`docs/review-2026-12-07.md` §B1; nog te meten).
- **Motoraanloop op een vermoeide batterij:** zonder de batterij-Schottky is dit niet meer in
  hardware gegarandeerd. Maatregelen: stroomregeling in de driver, zachte aanloop, snelle
  batterijbewaking tijdens het lopen (PWM omlaag, anders stoppen met `batterij_zwak`), geen wifi
  tijdens het lopen, en als vangnet brownout-reset op 2,51 V waarbij de motor gegarandeerd stopt en
  de RTC-tijd blijft staan. Zie `docs/power-budget.md` §3.
- Bulk: 100 µF (MLCC, 10 V) op VM bij de driver, 10 µF op VSYS, 47 + 22 µF op 3V3 (TPS7A26:
  COUT ≤ 100 µF). Geen elco's: die lekken µA's.
- Werkt ook op 4× NiMH of alleen USB (zonder motor).

### 2.4 Details die de slaapstroom en veiligheid bepalen

- Driver-VCC uit `SW3V3` (GPIO10, 100 kΩ pull-down) + 100 kΩ pull-downs op IN1/IN2 (GPIO4/7, geen
  interne pull bij reset): in deep sleep, tijdens boot, flashen of crash kan de motor niet lopen.
- Alles wat alleen wakker stroom mag trekken hangt aan `SW3V3` of aan een GPIO die in slaap zweeft:
  driver-VCC, VREF-deler, nFAULT-pull-up, IMODE, Schmitt-trigger, knopvoeding (via BAT54), de
  schakelaar van de batterijdeler, en van de rotatiesensor DRIVE (GPIO21) en de 47 kΩ-bias (GPIO19).
- Rotatiesensor (J3): DRIVE via 180 Ω (IR-LED ~9 mA; JP1 overbrugt de weerstand voor hall-voeding),
  SIGNAL via 47 kΩ pull-up/pull-down uit GPIO19 en 100 kΩ serieweerstand naar GPIO5 (ADC, voor
  ruwe niveaus in de meetrun) en een SN74LVC1G17 Schmitt-trigger naar GPIO17 (flanken via interrupt).
  COM via soldeerjumper JP2: GND (standaard) of `SW3V3` (gemeenschappelijke anode). Reden voor de
  Schmitt-trigger: een fototransistor geeft trage, niet rail-tot-rail flanken; tellen via ADC zou
  pollen vragen. De Schmitt-trigger hangt aan `SW3V3`, dus 0 µA in slaap.
- Knop "extra voeren": normaal open, 1 MΩ pull-up naar 3V3, wekbron (ext1 ANY_LOW op GPIO6).
- Firmware-grenzen: maximale motor-aantijd per portie, maximaal aantal porties per dag (overvoeren
  van vissen is erger dan een gemiste voeding).

### 2.5 Pinindeling (definitief na M0)

| GPIO | Functie | Opmerking |
|------|---------|-----------|
| 0, 1 | 32,768 kHz-kristal | C182057 (CL 12,5 pF), 2× 18 pF C0G |
| 2 | ADC motorstroom (IPROPI) | ADC1_CH2, RIPROPI 3,6 kΩ, 10 nF bij de driver |
| 3 | ADC batterijspanning | ADC1_CH3, 100 k/47 k achter Q4, 10 nF |
| 4 | Driver IN1 | PWM, 100 kΩ pull-down; MTMS-strap (alleen SDIO, onschuldig) |
| 5 | Rotatiesensor SIGNAL (analoog) | ADC1_CH5; 100 kΩ serie + 220 pF; ruwe niveaus voor de meetrun |
| 6 | Knop extra voeren | wekbron (ext1 ANY_LOW), 1 MΩ pull-up, 100 kΩ serie, ESD |
| 7 | Driver IN2 | PWM, 100 kΩ pull-down; geen interne pull bij reset |
| 8 | Status-LED (actief laag) | 10 kΩ pull-up: strap moet 1 zijn voor download-mode |
| 9 | BOOT-knop | 10 kΩ pull-up |
| EN | RESET-knop | 10 kΩ + 1 µF |
| 12, 13 | USB D−/D+ | 22 Ω serie, USBLC6-2SC6, USB-C met 2× 5,1 kΩ op CC |
| 10 | `SW3V3`: geschakelde 3V3 | 100 kΩ pull-down; voedt driver-VCC, sensoren, delers (≤ 10 mA). Was GPIO14 op de MINI; de WROOM heeft geen GPIO14 |
| 15 | Driver GAINSEL | tri-level: laag / hoog / ingang = Hi-Z |
| 16 | UART0 TX (logs) | testpad en header J5 |
| 17 | Rotatiesensor flanken | uitgang Schmitt-trigger U5, interrupt; RX van UART0 vervalt |
| 18 | Driver IMODE | 10 kΩ pull-up naar `SW3V3`; zwevend = stroomregeling aan, laag = uit |
| 19 | Rotatiesensor bias | 47 kΩ naar SIGNAL: hoog = pull-up, laag = pull-down, zwevend = uit |
| 20 | Driver nFAULT | 10 kΩ pull-up naar `SW3V3` |
| 21 | Rotatiesensor DRIVE | 180 Ω (IR-LED), JP1 overbrugt; alleen aan als de motor loopt |
| 22, 23 | I2C SDA / SCL op header | 4,7 kΩ pull-ups naar 3V3 |

### 2.6 Connectoren en bord

Externe aansluitingen J1–J4: **vaste schroefklemmen Kefa KF350-3.5** (3,5 mm, THT, draad van de
zijkant), aan de printrand met de draadopening naar buiten. Zo verloopt de keuze (alle 2026-11-30):

1. Eerst JST-XH 2,5 mm (plug-and-play); Tom: "Ja, JLCPCB soldeert" (THT laten meesolderen).
2. Daarna schroefklemmen, liefst afneembaar. Tom: "ik wil eigenlijk schroefterminals hebben ipv
   JST bedenk ik mij. liefst zelfs die mooie afneembare. maakt mijn leven met ombouwen veel
   makkelijker", later "niet afneembaar is op zich ook prima", en bij de keuze staand of liggend
   afneembaar 3,5 mm: "Liggend, 3,5 mm" (KF2EDGR-3.5 met losse stekkers KF2EDGK-3.5).
3. Uiteindelijk **vast**: JLCPCB kan de losse stekkers niet in dezelfde order leveren ("cannot be
   shipped separately"), en alles in één JLCPCB-order is voor Tom "dan wel een eis". Tom koos
   "Vaste klemmen"; 3,5 mm op advies, door Tom aanvaard. Het meesolderen (punt 1) geldt ook voor
   de schroefklemmen.

| Ref | Functie | Type | Klem 1 | Klem 2 | Klem 3 |
|---|---|---|---|---|---|
| J1 | Batterij | KF350-3.5-2P (C474892) | BAT+ (`+`) | GND (`-`) | |
| J2 | Motor | KF350-3.5-2P (C474892) | OUT1 (`M1`) | OUT2 (`M2`) | |
| J3 | Rotatiesensor | KF350-3.5-3P (C474893) | DRIVE (`DRV`) | SIGNAL (`SIG`) | COM (`COM`: GND, of `SW3V3` via JP2) |
| J4 | Knop extra voeren | KF350-3.5-3P (C474893) | knopvoeding (`V+`, ≈3,0 V, alleen wakker) | knop (`IN`) | GND (`GND`) |
| J5 | Uitbreiding | 1×5 2,54 mm pinheader (niet gemonteerd) | 3V3 | GND | SDA, SCL, TXD0 |

Klem (Kefa-tekening KF350-3.50 rev. A): gat 1,0 +0,1 mm, pen Ø 0,8, 6,9 mm diep, 8,8 mm hoog,
penrij 3,4 mm van de draadopening; AWG 24–18, strippen 4,5–5 mm, schroef M2 (max. 0,2 N·m).
Pinnummering, elektrische pinout en firmware zijn ongewijzigd ten opzichte van de XH-versie.

- J3 per automaat: kat = microswitch tussen SIGNAL en COM; vis = IR-spleetsensor, groen (TX) =
  DRIVE, bruin (RX) = SIGNAL, zwart = COM. Of COM bij de vis de kathode/emitter (GND) of de
  anode/collector is, is **niet gemeten**; JP2 staat standaard op GND.
- J4 blijft een eenvoudige ingang (zelfde pinout als J3 kost een extra GPIO en onderdelen).
- **Verkeerd aansluiten** (elke draad apart, batterij ≤ 6,6 V als enige bron; tabel in de README):
  - Batterij omgekeerd op J1: Q1 spert. Overleefbaar.
  - Batterij op de motorklem, beide richtingen: de body-diodes van de H-brug voeden VM
    (Vbat − ~1,4 V) en het bord start. Overleefbaar volgens analyse; **niet gegarandeerd** als er
    tegelijk een pakket op J1 zit.
  - Motor op J1: geen bron. Overleefbaar.
  - BAT+ op SIGNAL (J3) of de knop (J4): via 100 kΩ (≤ 27 µA) plus de 47 kΩ-bias (≤ 57 µA) in de
    klemdiodes, samen < 100 µA. BAT+ op de knopvoeding: BAT54 spert. Overleefbaar.
  - BAT+ op **DRIVE** (J3): via 180 Ω tot ~18 mA in de klemdiode van GPIO21; dat kan de 3V3-rail
    niet afvoeren. **Niet gegarandeerd overleefbaar.**
  - BAT+ op **COM** (J3) of op een **GND**-klem met BAT− op GND: kortsluiting van de batterij (via
    JP2 of het GND-vlak). **Niet overleefbaar** voor JP2/draden/cellen.
  - Batterij omgekeerd over sensorklemmen: ESD-diodes in doorlaat, op DRIVE via 180 Ω ~30 mA.
    **Niet gegarandeerd** voor DRIVE.
  - Een andere pinvolgorde helpt niet: bij losse draden kan elke draad elke klem bereiken.
  - Uitbreidingsheader: alleen ESD-bescherming op I2C; bedoeld voor 3,3 V-modules.
- Silkscreen (M3): functienaam en pin 1 / polariteit bij elke connector, aan de connectorzijde.
- **4 lagen**, 1,6 mm, **45 × 60 mm** (oorspronkelijk maximum 45 × 55 mm; +5 mm voor de WROOM-module, zie §2.1), 4× M3-gat (H1–H3 in de hoeken,
  H4 rechts onder de module) met 3,5 mm courtyard (schroefkop) en een koper-keep-out op alle lagen.
  Besloten 2026-11-30 (Tom: "Ja, 4 lagen"): de 2-laagse routering liep vast, en een massief
  GND-vlak is beter voor de motorretourstroom, de wifi-pieken en de ADC-metingen.
  Opbouw: F.Cu onderdelen + signalen + GND-pour; **In1.Cu massief GND-vlak zonder sporen**;
  In2.Cu voedingsvlakken (VBAT onder de batterij/driver-hoek, +3V3 op de rest); B.Cu signalen +
  GND-pour. Alleen doorgaande vias. JLCPCB-standaardopbouw JLC04161H-7628 (binnenkoper 0,5 oz).
- **Antenne:** WROOM rechtsboven, antenne-uiteinde 0,5 mm onder de bovenrand, module 2,5 mm van de
  rechterrand (ruimte om de pinnen 15–28 aan de rechterkant uit te waaieren). Onder en naast de
  antenne (bovenste 6 mm van de module) is de print weggesneden: inkeping van 15 mm links van de
  module tot de rechterrand, 6,6 mm diep. Bron: ESP32-C6 Hardware Design Guidelines §1.4.7, fig. 25
  (antenne aan de rand, ≥ 15 mm vrij naast de antenne, geen print eronder); de footprint draagt
  daarnaast een keep-out (geen koper, geen onderdelen, alle vier lagen) van x ±24 mm tot 6,75 mm
  boven het modulemidden, gelijk aan de inkeping.
- Alle SMD-onderdelen boven (enkelzijdige assemblage), schroefklemmen boven langs de linkerrand
  (J1 batterij, J2 motor, J4 knop) en de onderrand (J3 sensor), draadopening naar buiten, USB-C op
  de rechterrand. De klemmen blijven binnen de print; alleen de draden steken uit.
- Silkscreen: functienaam en pin 1 / polariteit bij elke connector, jumpers met standaardstand,
  "Voerautomaat v1". Referenties staan op F.Fab (te druk voor silkscreen op 45 × 60 mm).
- Ontwerpregels: JLCPCB meerlaags (4 lagen), gelezen op 2026-11-30 van
  jlcpcb.com/capabilities/pcb-capabilities, vastgelegd in `hardware/voerautomaat.kicad_pro` en
  `hardware/voerautomaat.kicad_dru` (bron en datum staan erin).

## 3. Firmware

### 3.1 Communicatie: MQTT in plaats van de native API

Reden: je IoT-VLAN. Volgens je eigen HA-notities bereikt mDNS uit dat VLAN HA niet. Met de native API
moet HA de slapende ESP zelf vinden en opnieuw verbinden; zonder mDNS kan dat tot een minuut duren,
en al die tijd staat de radio aan. Met MQTT belt het bord zelf uit naar Mosquitto (draait al op HA),
krijgt direct de retained berichten en is na ~4 s weer in slaap.

- MQTT discovery maakt de entiteiten in HA aan. Birth/will uit, zodat entiteiten niet op
  `unavailable` springen bij elke slaap; een heartbeat-sensor met `expire_after: 26h` bewaakt of het
  bord nog leeft.
- Klok: SNTP bij de dagelijkse sync, tegen de FortiGate (default gateway van het IoT-VLAN). Adres
  van NTP-server en broker komen uit `secrets.yaml`.

### 3.2 Klaargezette wijzigingen (retained)

Alles wat het bord moet weten of doen, zet HA klaar als retained bericht. Het bord haalt het op bij
de eerstvolgende wifi-sessie (na een voeding of uiterlijk binnen 24 uur) en bevestigt via zijn
eigen state-topics.

| Topic (onder `voerautomaat/<naam>/set/`) | Inhoud | Soort |
|------|--------|-------|
| `schedule` | voerschema, zie hieronder | blijvend |
| `config` | JSON met instelwaarden: PWM, flanken per portie, time-out, stall-drempel, max. porties per dag | blijvend |
| `pause_until` | datum/tijd, bv. vakantie | blijvend |
| `feed_now` | aantal extra porties | eenmalig |
| `calibrate` | meetrun, zie §3.4 | eenmalig |
| `ota` | JSON met firmware-URL en md5 | eenmalig |
| `ota_mode` | ON: wakker blijven voor handmatige OTA | blijvend tot OFF |

- Blijvende waarden slaat het bord op in NVS en meldt het terug met een checksum, zodat HA kan
  tonen of de wijziging is aangekomen.
- Eenmalige opdrachten wist het bord zelf (leeg retained bericht) vóór het uitvoeren, zodat een
  crash halverwege geen herhaling geeft.
- Niet slapen voordat alles binnen is: het bord publiceert na het subscriben een markering op een
  eigen topic en wacht tot die terugkomt. Geen vaste wachttijd.
- Firmware-update: het bord haalt de binary zelf op (ESPHome `ota: platform: http_request`), alleen
  als de md5 afwijkt van de draaiende firmware en de batterijspanning onder last hoog genoeg is.
  Daarna meldt het de nieuwe versie. Let op: de binary bevat wifi- en MQTT-wachtwoord, dus host hem
  op een plek die alleen vanuit het IoT-VLAN bereikbaar is, niet op `/local/` van HA zonder
  nadenken. De URL staat in het retained bericht, niet in de firmware.
- Lang indrukken van de knop houdt het bord 5 minuten wakker (zelfde als `ota_mode`).

Het schema staat in HA als `input_text` (max. 255 tekens); een automation publiceert het retained
bij elke wijziging.

```
kat:  07:00,2;12:30,1;18:00,2;22:30,1        tijd,porties
vis:  09:00,1,/2                             elke 2 dagen
vis:  09:00,1,1356                           ma, wo, vr, za (ISO-weekdagen)
```

Maximaal 8 regels.

### 3.3 Wekcyclus

1. Wek door timer of knop. Wifi staat uit (`enable_on_boot: false`).
2. Timer en voeding gepland, of knop: voersequentie draaien.
3. Wifi aan als er gevoerd is, als er een fout is, of als de laatste sync > 24 uur geleden is.
   Publiceren, retained berichten ophalen, bij dagelijkse sync ook SNTP.
4. Volgende wektijd = eerste van (volgende voeding, volgende sync). Deep sleep.

Geen geldige klok (batterijen gewisseld) en geen wifi: opnieuw proberen met oplopende pauzes
(1, 5, 30 min, dan elk uur), niet voeren. Dit staat als bekend gedrag in de README.

### 3.4 Voersequentie

Per portie: sensor aan (DRIVE/bias) → motor aan met zachte aanloop → sensor negeren tijdens
`sensor_blank_ms` (de trommel verlaat eerst zijn thuispositie) → stroom en flanken volgen → na het
ingestelde aantal omwentelingen (flanken van de gekozen soort: binnenkomen of verlaten van de
spleet/schakelaar, `stop_on_leave`) nog `run_on_ms` doordraaien → remmen. Zo parkeert de trommel
steeds op dezelfde plek.

- Geen flank binnen de time-out (per omwenteling): fout `geen_rotatie`. Bij een encoder met veel
  flanken kan daarnaast `edge_stall_ms` als vastloopdetectie dienen; bij 1 puls per omwenteling is
  de motorstroom het snelle vastloopsignaal.
- Stroom boven de stall-drempel langer dan ~300 ms: stoppen, kort achteruit, opnieuw (max. N keer),
  daarna fout `vastgelopen`.
- Per apparaat instelbaar: sensortype (`switch` / `ir_pair` / `hall`), COM-polariteit, flanken per
  portie, stopflank, nalooptijd, blanking, ontdendertijd, PWM, time-out, stall-drempel, wel/niet
  achteruit, actief niveau, of een tijdgestuurde portie zonder sensor. Standaardwaarden via
  substitutions, daarna bij te stellen via het retained `config`-topic zonder opnieuw te flashen.
- **Meetrun (`calibrate`):** de motorgegevens van beide automaten zijn nog onbekend en worden met
  het bord zelf gemeten. De run laat de motor een ingestelde tijd draaien en meldt gemiddelde en
  piekstroom, aanloopstroom, batterijdip, de ruwe SIGNAL-niveaus (min/max in mV), het aantal
  flanken, de flanksnelheid en de tijden van de flanken. Blokkeerstroom: zelfde
  run met de as met de hand tegengehouden. Uit die waarden volgen stall-drempel en time-out.
- **Batterijbewaking tijdens het lopen:** VBAT wordt tijdens de sequentie snel bemonsterd. Onder
  `motor_vbat_min` (per cel) gaat de PWM omlaag; lukt dat niet, dan stopt de motor met fout
  `batterij_zwak`. Een brownout-reset tijdens het voeren leidt niet tot een herhaling van die
  portie; de fout `brownout` wordt gemeld.
- **Aantal cellen** (`cells`: 3 of 4) is een instelling per apparaat. Batterijpercentage, de
  lage-batterijgrens en de grens voor OTA zijn per cel ingesteld (kat: 3 cellen, vis: 4).

### 3.5 Entiteiten naar HA

Laatste voeding (tijdstip, porties, resultaat), teller porties (total_increasing), foutstatus,
batterijspanning in rust en onder last, gemiddelde en piekstroom van de motor, looptijd per portie,
volgende geplande voeding, actief schema + checksum, wifi-RSSI, wekreden, heartbeat.

### 3.6 Opbouw en tests

- Eén gedeelde package `firmware/common/feeder.yaml`, met `kat.yaml` en `vis.yaml` die alleen
  substitutions zetten.
- Lokale external component `firmware/components/feeder/`. De schema-parser en de berekening van de
  volgende wektijd zijn pure C++ zonder ESPHome-afhankelijkheden, met unit-tests die op de Mac
  draaien (happy path, ongeldige invoer, middernacht, zomertijd, elke-N-dagen, pauze).
- `esphome compile` voor beide configs moet slagen (ESPHome 2026.10.1 staat lokaal).
- `secrets.yaml` niet in git; `secrets.yaml.example` wel.

## 4. Energiebudget (aannames, na te meten)

Volledige berekening in `docs/power-budget.md`. Samenvatting:

- Slaapstroom ≈ 10 µA typisch, ≈ 14 µA plus het (onbekende) maximum van de ESP-module worst case.
- ESP binnen spec tot 3,17 V batterij worst case (3,11 V typisch) bij 100 mA.
- Bruikbaar (aanname): 4,5 Ah uit 3 C-cellen tot 1,06 V/cel, 6 Ah uit 4 cellen tot 0,8 V/cel.
- Per jaar: slaap 88 mAh, dagelijkse sync 50 mAh, zelfontlading ~225 mAh, kat 4 voedingen/dag
  730 mAh, vis 1 voeding/dag 183 mAh.

| Pakket | Kat (≈ 1,09 Ah/jaar) | Vis (≈ 0,55 Ah/jaar) |
|---|---|---|
| 3 × C | 4,1 jaar | houdbaarheid cellen is de grens |
| 4 × C | 5,5 jaar | houdbaarheid cellen is de grens |

De eis van 2 jaar houdt op 3 cellen. Is de kattenmotor twee keer zo zwaar, dan 2,5 jaar op 3 cellen:
binnen de eis, met kleine marge. De motorcijfers zijn een schatting: meet loop- en blokkeerstroom.

## 5. Hardware-toolchain

Een agent kan EasyEDA niet betrouwbaar aansturen, KiCad wel volledig vanaf de commandline. Daarom:

1. KiCad 10 (10.0.8 geïnstalleerd via Homebrew); `kicad-cli` staat in
   `/Applications/KiCad/KiCad.app/Contents/MacOS/`.
2. Symbolen en footprints: `easyeda2kicad` werkte niet (EasyEDA-API gaf HTTP 403). Gebruikt zijn de
   KiCad-standaardbibliotheken, gecontroleerd tegen de land patterns van de exacte LCSC-onderdelen
   (`docs/footprint-check.md`); drie footprints zijn aangepast (`hardware/scripts/make_footprints.py`).
3. Schema als echte `.kicad_sch` (gegenereerd met een Python-script in de repo), ERC met `kicad-cli`.
4. Netlist → bord, plaatsing met een Python-script (`gen_board.py`, pcbnew), motorstroomlus
   voorgerouteerd op 1,0 mm, routering van de rest met Freerouting 2.6.0, **alleen via
   `run_freerouting.sh` in een macOS-sandbox zonder netwerk** (Freerouting belt anders naar huis:
   versiecheck en analytics), 4 lagen met een GND-vlak op In1, nabewerking met `finish_board.py`
   (vias uit pads, stiksel-vias), DRC met de JLCPCB-ontwerpregels.
5. `kicad-cli` exporteert gerbers, boorbestanden, CPL en schema-PDF; BOM-CSV met LCSC-nummers.
6. Bestellen: zip + BOM + CPL uploaden op jlcpcb.com. Wie liever in EasyEDA blijft: EasyEDA Pro
   importeert het KiCad-project.

De bouwer mag van gereedschap wisselen als iets niet werkt, de controles in §6 blijven gelden.

**Wat een agent niet kan:** bewijzen dat het bord werkt. ERC, DRC en een pin-voor-pin-vergelijking
met de datasheets vangen de meeste fouten, maar de layout (antenne, kristal, motorstroomlus) vraagt
een menselijke blik voor je bestelt. Bestel eerst 5 printen met 2 geassembleerd.

## 6. Mijlpalen en controles

De bouw stopt na M2 voor review; een layout maken op een ongecontroleerd schema is weggegooid werk.

**M0 – Verifiëren** (geen ontwerpwerk)
- Datasheets lezen van module, driver, LDO, kristal; pinouts en grenswaarden noteren in
  `docs/datasheet-notes.md` met paginaverwijzing. Niets uit het hoofd.
- Voorraad en LCSC-nummers opnieuw controleren; driverkeuze volgens de beslisregel.
- In de ESPHome-documentatie bevestigen: deep sleep en ext1-wek op de C6, 32 kHz-kristal als
  RTC-klokbron via `sdkconfig_options`, tijd blijft geldig over deep sleep, MQTT op ESP-IDF.
- Klaar als: `docs/datasheet-notes.md` en een definitieve pinindeling bestaan.

**M1 – Schema**
- KiCad-project, schema, ERC zonder fouten, BOM met LCSC-nummers, schema-PDF.
- Klaar als: ERC schoon, elke IC-pin in een tabel naast de datasheet gelegd, BOM-regels allemaal op
  voorraad.

**M2 – Firmware**
- Component, YAML's, unit-tests, HA-packages (`homeassistant/voerautomaat_kat.yaml` en `_vis.yaml`: input_text,
  automation voor retained publish, sync-status, meldingen bij fout en gemiste heartbeat).
- Klaar als: unit-tests groen, beide configs compileren, HA-package valideert als YAML.

**⏸ Review door Tom** (schema-PDF, pinindeling, schema-formaat)

**M3 – Layout en productiebestanden** (gedaan 2026-11-30: footprints, plaatsing, routering op
4 lagen, productiebestanden; zie README "Bord en productiebestanden")
- Plaatsing, routering, DRC, renders (voor- en achterkant als PNG, door de bouwer zelf bekeken).
- Klaar als: DRC schoon tegen JLCPCB-regels, geen ongerouteerde netten, antenne-keepout vrij,
  gerber-zip + BOM + CPL in `hardware/fab/`.

**M4 – Documentatie** (gedaan 2026-11-30: README met aansluiten, flashen, instellingen, bestellen
en bekende beperkingen; `docs/bringup.md`)
- README (wat, aansluiten, flashen, variabelen), `docs/bringup.md` met meetpunten: slaapstroom
  ≤ 20 µA, kristal loopt, motorstroom-kalibratie, drift over 24 uur.

## 7. Repo-indeling

```
PLAN.md  README.md
hardware/    KiCad-project, scripts/, lib/ (LCSC-onderdelen), fab/
firmware/    common/feeder.yaml, kat.yaml, vis.yaml, components/feeder/, tests/, secrets.yaml.example
homeassistant/voerautomaat_kat.yaml, voerautomaat_vis.yaml
docs/        datasheet-notes.md, schematic.pdf, power-budget.md, bringup.md
```

Git: `git init`, branch `feat/controller-v1`, conventional commits. Niet pushen.

## 8. Risico's

| Risico | Maatregel |
|--------|-----------|
| DRV8213 raakt uitverkocht (251 stuks) | Beslisregel in M0 gaf de DRV8213RTER; vóór bestellen voorraad opnieuw checken, uitwijk DRV8837 + INA180 vraagt een schemawijziging |
| Kristal start niet, klok valt terug op de interne RC (procenten drift) | Load-caps volgens Espressif, klokbron als diagnostiek-entiteit, meetpunt in bring-up |
| Brownout bij motoraanloop op bijna lege cellen | Geen batterij-Schottky meer (3 cellen). Stroomregeling driver, zachte aanloop, snelle VBAT-bewaking in firmware, geen wifi tijdens het lopen. Vangnet: brownout-reset, motor stopt (driver-VCC weg), RTC-tijd blijft, portie niet herhaald, fout gemeld. Niet in hardware gegarandeerd; meten bij bring-up |
| Inwendige weerstand van een 3-cels pakket onbekend | Meetrun meldt de batterijdip; drempel `motor_vbat_min` per cel instelbaar |
| Draad in de verkeerde klem | functie naast elke klem in de silkscreen; serie-R + ESD op ingangen; analyse in §2.6 (BAT+ op DRIVE, COM of GND niet overleefbaar) |
| Autorouter levert een matige layout | 4 lagen met GND-vlak, plaatsingsregels in het script, nabewerking (vias uit pads), laagplots bekeken, review door Tom vóór bestellen |
| Wifi weg na batterijwissel: geen klok, dus geen voeding | Oplopende herkansingen, melding in HA via heartbeat, staat in README |

## 9. Besloten (2026-11-28)

1. KiCad via Homebrew: akkoord.
2. MQTT, met retained berichten voor alle wijzigingen en updates (§3.2).
3. Motorgegevens zijn onbekend en worden gemeten met de meetrun van het bord (§3.4). Het ontwerp
   mag er dus niet van afhangen.
4. NTP: de FortiGate, default gateway van het IoT-VLAN.
5. (2026-11-30) 4 lagen (Tom: "Ja, 4 lagen"), zie §2.6.
6. (2026-11-30) JLCPCB soldeert de THT-connectoren mee (Tom: "Ja, JLCPCB soldeert").
7. (2026-11-30) Schroefklemmen in plaats van JST-XH: eerst afneembaar liggend 3,5 mm ("Liggend,
   3,5 mm"), daarna vast, omdat de losse stekkers niet in dezelfde JLCPCB-order kunnen ("dat vind
   ik namelijk dan wel een eis"; "Vaste klemmen"). Kefa KF350-3.5, zie §2.6.
8. (2026-11-30) Via-optie "0.3mm/(0.4/0.45mm)": geen via onder 0,3 mm boor (DRC-regel).
9. (2026-11-30) Kostenronde ("Ja, pas aan"): ESP32-C6-WROOM-1-N8 in plaats van de MINI, zodat
   Economic PCBA kan; `SW3V3` naar GPIO10; bord 45 × 60 mm ("een paar mm meer voor het bord is geen
   issue. maar compacter=beter"); C17 (220 pF) en D1 naar basic onderdelen. Zie §2.1 en
   `docs/datasheet-notes.md` §14–15.

Nog open: de beschikbare ruimte voor het bord in beide automaten. Het bord is 45 × 60 mm (het
oorspronkelijke maximum was 45 × 55 mm; Tom vond "een paar mm meer" geen probleem); controleer vóór
bestellen dat het past, inclusief
de draden die aan de linker- en onderrand uit de schroefklemmen komen (≥ 10 mm), 8,8 mm
klemhoogte plus ruimte voor de schroevendraaier, en ≥ 15 mm vrije ruimte rond de antenne.
