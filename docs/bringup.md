# Bring-up en meetpunten

Voor de eerste twee geassembleerde borden. Doel: aantonen wat ERC/DRC niet kunnen (PLAN.md §5, §6 M4).
Elke stap heeft een **pass-criterium**; noteer de meetwaarden in een tabel per bord.

## Testpunten

De testpunten hebben geen opdruk op het bord. Plaats in mm vanaf de linkerbovenhoek, bovenaanzicht
(opdruk leesbaar, USB-C rechts, schroefklemmen links en onder; x naar rechts, y naar beneden):

| TP | Plaats (x; y) | Net | Gebruik |
|---|---|---|---|
| TP1 | 22,8; 47,2 | UART_TX (GPIO16) | bootlog op 115200 Bd (alternatief voor USB) |
| TP2 | 22,5; 28,4 | +3V3 | rail van de LDO |
| TP3 | 24,8; 28,4 | GND | massa voor de scoop |
| TP4 | 22,5; 31,0 | VBAT (na ompoolbeveiliging Q1) | batterijspanning op het bord |
| TP5 | 24,8; 31,0 | SW3V3 (GPIO10) | geschakelde 3,3 V: hoog alleen als de ESP wakker is en de motor/meting nodig heeft |
| TP6 | 34,5; 28,3 | IPROPI | motorstroom: V = I × AIPROPI × 3,6 kΩ (vol 1,1 V) |

Twee meetpunten zonder testpunt: het **VBUS-net** op het linkerpad van R2 (15,1; 15,8) en **VSYS**
op het pad van C3/C4 dat niet aan GND hangt (bij 14,5–16,5; 8,6).

## 0. Voor de eerste spanning

De volledige tabel per onderdeel staat in [review-2026-12-07.md](review-2026-12-07.md) §C1 en §C2.

1. Visueel (loep). Het plaatsingsvoorbeeld van JLCPCB bewijst de richting van de vierkante en
   symmetrische behuizingen niet; alleen het pin-1-punt doet dat:
   - U2 (TPS7A2633, 19,5; 8,6): pin-1-punt **linksboven**.
   - U3 (DRV8213, 12,4; 25,0): pin-1-punt **rechtsboven**, naar de module toe.
   - U4 (USBLC6-2SC6, 33,2; 39,0): pin-1-merk **linksboven**, aan de kant weg van J6. 180° verkeerd
     sluit USB-VBUS kort.
   - Kathodestreep **links** bij D1 (M7), D5 (BAT54) en de ESD-diodes D3, D4, D6, D7, D9, D10.
   - LED D2: polariteit niet eenduidig uit de datasheet (zie footprint-check.md); diodetest met rood
     op het rechterpad en zwart op het linkerpad moet hem zwak laten oplichten.
2. Weerstand meten, bord zonder batterij, zwart op TP3: VBAT–GND > 100 kΩ, +3V3–GND > 10 kΩ (na
   opladen caps), VSYS–GND > 100 kΩ, VBUS-net ≈ 100 kΩ (R2), TP5 SW3V3 ≈ 74 kΩ (R7 ∥ R17 + R18),
   EN (C13) en BOOT (R13) niet 0 Ω zolang SW1 en SW2 los zijn. **Pass:** geen kortsluiting.
3. Diodetest voor de richting van U4: rood op GND, zwart op het VBUS-net geeft ≈ 0,6–0,8 V;
   omgekeerd OL. **Is het andersom, steek dan geen USB in.**
4. JP2 staat op 1-2 (COM = GND), JP1 open.

## 1. Eerste spanning

De module komt met lege flash: de ROM start, vindt geen firmware en blijft herstarten. Dat is normaal.

1. Labvoeding op J1, 4,5 V, stroomgrens 50 mA. **Pass:** stroom na < 1 s onder 30 mA (ESP boot),
   TP2 = 3,30 V ± 2 %, TP4 ≈ 4,5 V, VSYS ≈ 4,5 V, TP5 = 0 V. Noteer ook de spanning op het VBUS-net:
   0 V of ~2,5–2,9 V (zie stap 2).
2. **Vermogenspad bij een lege batterij** (review §B1): voeding naar 3,4 V, VSYS tegen TP4 meten.
   Een paar mV verschil = Q2 staat aan. Zit VSYS 0,5–0,7 V onder TP4 en staat het VBUS-net op
   ~2,5–2,9 V, dan tilt de USB-pull-up van de ESP de gate van Q2 op via U4. Oplossing: pin 5 van U4
   optillen (middelste pootje aan de kant van J6) of U4 verwijderen; daarna deze stap herhalen.
3. Ompolen (stroomgrens 50 mA, kort): **pass:** < 1 mA, geen opwarming (Q1 blokkeert).
4. USB-C zonder batterij, alleen als stap 0.3 de richting van U4 bevestigde: **pass:** TP2 = 3,3 V,
   VSYS ≈ 4,0–4,3 V (5 V min de M7), TP4 ≈ 0 V (USB voedt de motor niet), de pc ziet een
   "USB JTAG/serial debug unit".
5. USB-C plus batterij 4,5 V: **pass:** geen stroom ván USB náár de batterij (stroom door de labvoeding
   is ≥ 0, nooit negatief).
6. Eerste flash via USB: `esphome run kat-local.yaml`.

## 2. Slaapstroom ≤ 20 µA

Methode: stroommeter in serie met de batterijdraad, in het µA-bereik, met een schakelaar of draadbrug
over de meter tijdens het opstarten en de wifi-sessie (de spanningsval van een multimeter in het
µA-bereik is bij 80 mA te groot en reset de ESP). Beter: een stroomprofiler (bijv. Nordic PPK2 of
Joulescope) die het hele wekcyclusprofiel laat zien.

1. Bord geflasht, wifi-gegevens ingevuld, J3/J4/J5 los. Wacht tot "Sleeping …" in de log.
2. Brug over de meter weg, 10 s wachten, aflezen. Herhaal bij 4,5 V (3 cellen) en 6,0 V (4 cellen).
3. Daarna met J3 (microswitch, in beide standen) en J4 (knop) aangesloten.

**Pass:** ≤ 20 µA in elke situatie. Verwachting (docs/power-budget.md): ≈ 10 µA. Is het hoger:
eerst J5 los (I2C-pull-ups), dan SW3V3 (TP5) en het VBUS-net (linkerpad R2) meten: beide moeten
0 V zijn in slaap.

## 3. 32 kHz-kristal loopt

1. Entiteit **Klokbron** in HA: moet `kristal` zijn (de IDF valt anders stil terug op `intern_rc`).
2. Niet met een scoop aan het kristal meten: de probecapaciteit trekt het van frequentie of stopt het.

**Pass:** `kristal` na elke koude start (5 keer batterij los/vast).

## 4. Drift over 24 uur

1. Na een SNTP-sync de dagelijkse sync tijdelijk uitzetten (`timing: sync_interval: 48h`) en het bord
   laten slapen.
2. Na 24 h de knop indrukken; de firmware logt bij de volgende sync het verschil tussen RTC en NTP
   (of vergelijk `Laatste voeding` met de werkelijke tijd van het indrukken).

**Pass:** ≤ 1 min/dag (E8); verwachting ±20 ppm ≈ 2 s/dag. Een afwijking van procenten betekent dat
de interne RC loopt (stap 3).

## 5. Motorstroomkalibratie

0. Vóór de eerste motorrun, zonder motor: TP5 ≈ 3,2–3,3 V zodra de firmware SW3V3 aanzet, nFAULT
   (GPIO20) hoog, TP6 (IPROPI) ≈ 0 V in rust. Eerste run met de labvoeding op 1 A stroomgrens.
1. Motor aan J2, multimeter (A-bereik) in serie met de motor.
2. Meetrun via HA-script `Voerautomaat … meetrun` met `gain: low`, 5 s. Vergelijk `avg_ma` uit de
   entiteit **Meetrun** met de multimeter.
3. Herhaal met de as tegengehouden (blokkeerstroom) en met `gain: mid` als de loopstroom < 300 mA is.

**Pass:** meetrun en multimeter binnen ±10 % (driver ±6 % + ADC). Kies daarna `gain`, `stall_ma`
(≈ halverwege loop- en blokkeerstroom) en `timeout_ms` en zet ze in het `config`-topic. Staat de
aanloopstroom in de gekozen range tegen ITRIP aan (zachte, trage start), probeer `current_limit: false`.

## 6. 3V3-dip bij wifi op een lege batterij

Doe deze stap na de ingreep aan U4 uit stap 1.2. Zonder die ingreep faalt hij al rond 3,3–3,8 V
(review §B1) en meet je het vermogenspad in plaats van de LDO.

1. Labvoeding met een serieweerstand van 1 Ω (inwendige weerstand van vermoeide cellen) op J1.
2. Scoop op TP2 (3V3) en TP4 (VBAT), trigger op 3V3 < 3,1 V, tijdbasis 1 ms/div.
3. Wifi-sessie forceren (knop lang indrukken) bij een voedingsspanning van 3,6 V, 3,4 V en 3,2 V.
4. Herhaal met `wifi_output_power` 17 dBm en 20,5 dBm, en meet ook de piekstroom (stroomprobe of
   spanning over de 1 Ω).

**Pass:** bij 3,2 V geen brownout-reset (wekreden blijft `knop`, geen `brownout`), 3V3 ≥ 3,0 V
gemiddeld over de sessie. Kortstondige dips onder 3,0 V noteren (duur en diepte), niet afkeuren
zolang er geen reset volgt. Noteer de piekstroom bij 17 dBm: dat getal ontbreekt in de datasheet
(docs/power-budget.md §2).

## 7. Motoraanloop op een vermoeide batterij

Zelfde opstelling als stap 6 (1 Ω serie), voeding 3,4 V, voersequentie starten.

**Pass:** geen brownout-reset; zakt VBAT onder de grens, dan meldt het bord `batterij_zwak` in plaats
van te resetten.

## 8. Sensorniveaus van de visautomaat

Vóór het aansluiten, met een multimeter op de stekker van de sensor (groen = TX/DRIVE, bruin =
RX/SIGNAL, zwart = COM):

1. Diodetest groen ↔ zwart in beide richtingen: geleidt het met **rood op groen**, dan is zwart de
   kathode (gemeenschappelijke massa, JP2 op 1-2, `com_to_vcc: false`). Geleidt het met rood op
   zwart, dan is zwart de anode (JP2 op 2-3 = SW3V3, `com_to_vcc: true`).
2. Voorwaartse spanning van de IR-LED (diodetest geeft ≈ VF bij een paar mA; verwacht 1,1–1,5 V).
3. Aansluiten op J3, meetrun met de trommel een volle omwenteling. In **Meetrun**:
   `signal_min_mv` en `signal_max_mv`.

**Pass:** het signaal komt boven 1,9 V en onder 0,9 V (drempels van de Schmitt-trigger bij 3 V),
`edges` = 1 per omwenteling. Komt het niet ver genoeg: R23 (47 kΩ bias) aanpassen; de uitkomst
noteren voor `sensor_blank_ms`, `stop_on_leave` en `run_on_ms` (flanktijden uit de devicelog,
`Calibration edges`; in HA `gap_ms` = kleinste, gemiddelde en grootste tijd tussen flanken).
