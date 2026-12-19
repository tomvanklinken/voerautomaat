# Energiebudget

Stand: 2026-11-28 (na de eis "ook 3 C-cellen"); 2026-12-19 aangevuld met 3 D-cellen, want de
kattenautomaat neemt D-cellen (`docs/original-kat/README.md`). Getallen uit de datasheets, zie
`docs/datasheet-notes.md`. Alles wat niet gemeten is, is een aanname en staat zo vermeld. De
bring-up (`docs/bringup.md`, M4) moet de slaapstroom meten.

## 1. Slaapstroom (doel ≤ 20 µA aan de batterij)

Toestand: ESP32-C6 in deep sleep met RTC-timer en 32 kHz-kristal, wekbron knop (ext1), `SW3V3`
(GPIO10) laag via 100 kΩ, dus driver-VCC, sensorvoeding, VREF-deler, batterijdeler en pull-ups
voor microswitch en nFAULT zonder spanning. Met een LDO is batterijstroom ≈ laststroom + Iq.

| Onderdeel | Net | Typ (µA) | Max (µA) | Bron / opmerking |
|---|---|---|---|---|
| ESP32-C6-WROOM-1 deep sleep | 3V3 | 7 | **ONBEKEND** | WROOM-1-datasheet v1.4 tabel 6-8, alleen typ (MINI: ook 7 typ) |
| idem, extra voor 32 kHz-kristal | 3V3 | 1 | **ONBEKEND** | IDF `system_time.rst` "by 1 µA" |
| TPS7A2633 IGND (IOUT ≈ 10 µA) | VSYS | 2 | 4,5 | TI TPS7A26 p.5 (bij 0 mA; bij 1 mA al 15 µA typ — tussenwaarde niet gegeven) |
| DRV8213 VM-slaapstroom, VCC = 0 | VBAT | 0,01 | 0,02 | TI p.6 gemeten met VCC = 3,3 V in sleep; met VCC = 0 **niet gespecificeerd** |
| DRV8213 VCC | `SW3V3` = 0 V | 0 | 0 | uitgeschakeld |
| P-FET batterijdeler (Q4) uit | VBAT | ~0 | 1 | IDSS ≤ 1 µA, gespecificeerd bij −30 V; bij 6,6 V veel minder, getal **niet gegeven** |
| 2N7002 (Q5) uit, 1 MΩ gate-pull-up | VBAT | ~0 | 0,08 | IDSS ≤ 80 nA bij 60 V |
| Q1, Q2 (aan, in serie) | VBAT | 0 | 0 | geen eigen verbruik |
| M7 (USB-diode, was S1M: zelfde specificatie) in sper, via 100 kΩ gate-pull-down | VSYS | ~0 | **ONBEKEND** | IR ≤ 5 µA alleen bij 1000 V opgegeven; bij ≤ 6,6 V verwaarloosbaar, niet gespecificeerd |
| CESD7V0D5 op knop-signaal (3,3 V) | 3V3 | ~0 | 0,03 | IR ≤ 30 nA @ 7 V |
| overige CESD7V0D5 (op 0 V) | — | 0 | 0 | |
| Knop: 1 MΩ pull-up | 3V3 | 0 | 0 | knop open (ingedrukt: 3 µA) |
| BAT54 knopvoeding | — | 0 | 0 | 0 V over de diode |
| Rotatiesensor DRIVE (GPIO21) | — | 0 | 0 | zwevend in slaap, in elke JP1/JP2-stand |
| Rotatiesensor bias 47 kΩ (GPIO19) | — | 0 | 0 | zwevend in slaap |
| COM via JP2 | — | 0 | 0 | GND of `SW3V3` (= 0 V in slaap), nooit de permanente 3V3 |
| SN74LVC1G17 | `SW3V3` = 0 V | 0 | 0 | ongevoed; ingang op ~0 V, Ioff alleen bij spanning op de pin |
| IN1/IN2 100 kΩ pull-down | — | 0 | 0 | pinnen laag |
| GAINSEL, nFAULT, VREF-deler, IMODE-pull-up 10 kΩ | `SW3V3` | 0 | 0 | uitgeschakeld; GPIO18 zwevend in slaap |
| Status-LED + 10 kΩ pull-up GPIO8 | 3V3 | 0 | 0 | pin zweeft hoog, LED uit |
| BOOT 10 kΩ, EN 10 kΩ + 1 µF | 3V3 | 0 | ~0 | lekstroom C |
| I2C 4,7 kΩ pull-ups | 3V3 | 0 | 0 | zolang een aangesloten module de lijn niet laag houdt |
| USBLC6-2SC6 | VBUS = 0 | 0 | 0 | niet gevoed in deep sleep (USB-PHY uit, D+ niet opgetrokken). Wakker voedt de D+-pull-up van de ESP het VBUS-net via U4: zie §2 |
| MLCC-lekstroom (≈ 300 µF totaal) | | ~0,01 | ~0,1 | geen elco's gebruikt, die zouden µA's lekken |
| **Totaal** | | **≈ 10** | **≈ 14 + ESP-max** | |

Doel ≤ 20 µA: gehaald op typische waarden met een marge van ~10 µA. **Niet bewezen:** de ESP-module
heeft geen maximum in de datasheet, en de LDO-IGND bij ~10 µA last staat er niet in. Meten bij de
bring-up.

Aandachtspunten die het budget kunnen breken (alle firmware of montage):

- Een aangesloten I2C-module of AUX-belasting op de header telt volledig mee.
- Knop vastgeklemd ingedrukt: +3 µA (1 MΩ). Microswitch: geen invloed.
- Als de firmware vergeet `SW3V3` laag te zetten, houdt de 100 kΩ hem toch laag zodra de pin
  zweeft; in deep sleep zijn de digitale pads geïsoleerd.

## 2. Batterij-afsnijspanning

Pad: batterij → Q1 (ompool, AO3401A) → Q2 (vermogenspad, AO3401A) → VSYS → TPS7A2633 → 3V3.
ESP32-C6 heeft ≥ 3,0 V nodig (module tabel 6-2).

> **Voorbehoud (review 2026-12-07, §B1).** De berekening hieronder neemt aan dat de gate van Q2 op
> 0 V staat. Op de bestelde borden klopt dat niet zolang de ESP wakker is: zijn USB-D+-pull-up voedt
> via R10 en de diode in U4 (pin 1/6 naar pin 5) het VBUS-net, dat de gate van Q2 is en alleen R2
> (100 kΩ) als last heeft. De gate staat dan op naar schatting 2,7–2,9 V, Q2 gaat pas open boven
> ~3,7 V batterij en daaronder loopt VSYS via de body-diode (−0,7 V). De grens ligt dan op ongeveer
> **3,8–3,9 V** (1,3 V/cel op 3 cellen) in plaats van 3,17 V. Schatting, nog te meten
> (bringup.md stap 1.2). Na het optillen van pin 5 van U4, of het verwijderen van U4, geldt de
> berekening hieronder weer.

Bij 100 mA (wifi-sessie, gemiddeld):

| Post | Typ | Worst case (datasheet-max) |
|---|---|---|
| ESP minimaal | 3,000 V | 3,000 V |
| LDO-dropout @ 100 mA (TPS7A26 p.5, direct opgegeven) | 0,092 V | 0,145 V |
| Q1 + Q2 @ VGS ≈ −3,1 V (spec bij −2,5 V gebruikt) | 0,012 V | 0,017 V |
| Connector + koper (aanname) | 0,005 V | 0,010 V |
| **Batterij minimaal** | **3,11 V** | **3,17 V** |

**Bereikte grens: 3,17 V worst case (3,172 V), 3,11 V typisch, bij 100 mA.** Op 3 cellen is dat
1,06 V/cel (eis: 3,2 V = 1,07 V/cel). Op 4 cellen 0,79 V/cel; daar is de batterij leeg voordat de
elektronica het opgeeft.

Kanttekeningen:

- Wifi-TX-pieken: module tabel 6-4 geeft 382 mA (802.11b @ 20,5 dBm), 316 mA (11g @ 19 dBm),
  295 mA (11n @ 18 dBm), 251 mA (11ax @ 15,5 dBm), bij 100 % duty. De TPS7A2633 levert 500 mA met
  een stroomgrens van minimaal 525 mA, dus ook de 382 mA-piek valt binnen zijn garantie (73 % van de
  minimale grens). De TPS7A2533 (grens ≥ 325 mA) haalde dat niet en is daarom vervangen.
- Bij 382 mA is de dropout (lineair tussen 250 en 500 mA) ≈ 0,27 V typ / 0,44 V max, plus 2 × 85 mΩ
  × 0,38 A = 0,065 V voor de FET's: voor 3,0 V aan de module tijdens zo'n piek moet de batterij
  (onder die last) ≥ **3,53 V worst case / 3,34 V typisch** zijn. Tussen 3,17 V en 3,53 V hangt het
  van de 47 + 22 µF op 3V3 en de korte duur van de pieken af; brownout staat op 2,51 V. Niet gemeten.
- Daarom is het zendvermogen een instelling (`wifi: output_power`, standaard **17 dBm**). De
  datasheet geeft geen stroom-tegen-vermogen-curve, alleen de waarden hierboven bij het maximale
  vermogen per modus; de stroom bij 17 dBm is dus **te meten**. Aanname: lager vermogen geeft een
  lagere piek.
- De firmware rekent met **per-cel**-drempels (`cells` = 3 of 4): lage batterij en "OTA toegestaan"
  zijn per cel ingesteld, zie `firmware/common/feeder.yaml`.

## 3. Motoraanloop op een vermoeide batterij

Het plan gebruikte een Schottky aan de batterijkant zodat de motor de buffer van de ESP niet kan
leegtrekken. Die diode kost ~0,3 V en is vervallen. Wat er nu voor in de plaats komt:

1. **Stroombegrenzing in de driver** (`current_limit`, standaard aan): ITRIP = 1,60 A / 312 mA / 67 mA per GAINSEL-stand.
2. **Zachte aanloop** (PWM-ramp, instelbaar).
3. **Batterijbewaking tijdens het lopen**: de batterijdeler is nu laagohmig (100 k/47 k, τ ≈ 0,3 ms
   met 10 nF) en wordt tijdens de voersequentie snel bemonsterd. Zakt VBAT onder `motor_vbat_min`
   (standaard 1,0 V/cel, minimaal 3,05 V absoluut), dan verlaagt de firmware de PWM; lukt dat niet
   binnen de time-out, dan stopt de motor met fout `batterij_zwak`.
4. **Geen wifi tijdens het lopen**: wifi gaat pas aan na de voersequentie, de ESP trekt tijdens het
   lopen ~20–30 mA.
5. **Vangnet**: brownout-reset op 2,51 V. De motor stopt dan door de 100 kΩ pull-downs en omdat
   `SW3V3` (driver-VCC) wegvalt. De RTC-tijd overleeft een brownout-reset (alleen power-on reset
   wist hem). Na een brownout-reset tijdens het voeren voert de firmware die portie niet opnieuw uit
   (overvoeren is erger dan missen) en meldt `brownout`.

**Dit is niet in hardware gegarandeerd.** Punt 3 werkt alleen zolang de firmware loopt, en de dip
hangt af van de inwendige weerstand van het pakket, die onbekend is. Tot de meting bij de bring-up is
de garantie: de motor stopt altijd veilig, de klok blijft staan, en een gemiste voeding wordt gemeld.

## 4. Levensduur

Aannames (niet gemeten):

- Alkaline C, nominaal ~7,5 Ah tot 0,8 V/cel bij lage belasting.
- Alkaline D, nominaal ~15 Ah tot 0,8 V/cel bij lage belasting; **3 D-cellen tot 1,06 V/cel: 9 Ah
  bruikbaar** (zelfde verhouding als bij C, na te meten). Zelfontlading ~3 %/jaar ≈ 450 mAh/jaar,
  dus de kat komt op ≈ 1320 mAh/jaar (worst sleep 1355). Net als bij C geldt dit pas na de ingreep
  aan U4 (voorbehoud in §2).
- **3 C-cellen tot 1,06 V/cel: 4,5 Ah bruikbaar** (het deel van de ontlaadcurve boven ~1,1 V; een
  conservatieve schatting, na te meten).
- **4 cellen tot 0,8 V/cel: 6 Ah bruikbaar** (zoals in het oorspronkelijke plan).
- Motor 0,3 A × 5 s per portie + melding ≈ 0,5 mAh per voeding.
- Dagelijkse sync 4–6 s × 80 mA ≈ 50 mAh/jaar.
- Zelfontlading ~3 %/jaar van 7,5 Ah ≈ 225 mAh/jaar.

| Post (mAh/jaar) | Kat (4 voedingen/dag) | Vis (1 voeding/dag) |
|---|---|---|
| Slaap 10 µA (worst 14 µA) | 88 (123) | 88 (123) |
| Dagelijkse sync | 50 | 50 |
| Zelfontlading | 225 | 225 |
| Voedingen | 730 | 183 |
| **Totaal** | **≈ 1090 (1130)** | **≈ 550 (580)** |

| Pakket | Kat | Vis |
|---|---|---|
| 3 × D (9 Ah), kat | **6,8 jaar** (worst sleep 6,7) → houdbaarheid cellen is de grens | – |
| 3 × C (4,5 Ah) | **4,1 jaar** (worst sleep 4,0) | 8 jaar theoretisch → houdbaarheid cellen is de grens |
| 4 × C (6 Ah) | 5,5 jaar | 11 jaar theoretisch → houdbaarheid cellen is de grens |

De eis van 2 jaar houdt op 3 cellen voor de kat met een factor 2. Blijkt de kattenmotor twee keer
zo zwaar (1 mAh per voeding), dan wordt het 1820 mAh/jaar → **2,5 jaar** op 3 cellen: nog binnen de
eis, maar de marge is dan klein. Op 3 D-cellen wordt dat ≈ 2050 mAh/jaar → **4,4 jaar**. De
meetrun (§3.4 van het plan) levert het echte getal.
