# Bring-up en meetpunten

Voor de eerste twee geassembleerde borden. Doel: aantonen wat ERC/DRC niet kunnen (PLAN.md §5, §6 M4).
Elke stap heeft een **pass-criterium**; noteer de meetwaarden in een tabel per bord.

## Testpunten

| TP | Net | Gebruik |
|---|---|---|
| TP1 | UART_TX (GPIO16) | bootlog op 115200 Bd (alternatief voor USB) |
| TP2 | +3V3 | rail van de LDO |
| TP3 | GND | massa voor de scoop |
| TP4 | VBAT (na ompoolbeveiliging Q1) | batterijspanning op het bord |
| TP5 | SW3V3 (GPIO14) | geschakelde 3,3 V: hoog alleen als de ESP wakker is en de motor/meting nodig heeft |
| TP6 | IPROPI | motorstroom: V = I × AIPROPI × 3,6 kΩ (vol 1,1 V) |

## 0. Voor de eerste spanning

1. Visueel: U3 (DRV8213), U2 (TPS7A2633) en de ESD-diodes D3–D10 in de juiste richting (kathodestreep
   aan de signaalkant), LED D2 (polariteit niet eenduidig uit de datasheet, zie footprint-check.md).
2. Weerstand meten, bord zonder batterij: VBAT–GND > 100 kΩ, +3V3–GND > 10 kΩ (na opladen caps),
   VSYS–GND > 100 kΩ. **Pass:** geen kortsluiting.
3. JP2 staat op 1-2 (COM = GND), JP1 open.
4. Doorgang U1 pin 28 (I2C_SDA) naar J5 pin 3: op die module-pad zit een via (zie README,
   "Bekende beperkingen"). Pas nodig als J5 gebruikt wordt. **Pass:** < 1 Ω.

## 1. Eerste spanning

1. Labvoeding op J1, 4,5 V, stroomgrens 50 mA. **Pass:** stroom na < 1 s onder 30 mA (ESP boot),
   TP2 = 3,30 V ± 2 %.
2. Ompolen (stroomgrens 50 mA, kort): **pass:** < 1 mA, geen opwarming (Q1 en Q2 blokkeren).
3. USB-C zonder batterij: **pass:** TP2 = 3,3 V, TP4 ≈ 0 V (USB voedt de motor niet), de pc ziet een
   "USB JTAG/serial debug unit".
4. USB-C plus batterij 4,5 V: **pass:** geen stroom ván USB náár de batterij (stroom door de labvoeding
   is ≥ 0, nooit negatief).
5. Eerste flash via USB: `esphome run kat.yaml`.

## 2. Slaapstroom ≤ 20 µA

Methode: stroommeter in serie met de batterijdraad, in het µA-bereik, met een schakelaar of draadbrug
over de meter tijdens het opstarten en de wifi-sessie (de spanningsval van een multimeter in het
µA-bereik is bij 80 mA te groot en reset de ESP). Beter: een stroomprofiler (bijv. Nordic PPK2 of
Joulescope) die het hele wekcyclusprofiel laat zien.

1. Bord geflasht, wifi-gegevens ingevuld, J3/J4/J5 los. Wacht tot "Sleeping …" in de log.
2. Brug over de meter weg, 10 s wachten, aflezen. Herhaal bij 4,5 V (3 cellen) en 6,0 V (4 cellen).
3. Daarna met J3 (microswitch, in beide standen) en J4 (knop) aangesloten.

**Pass:** ≤ 20 µA in elke situatie. Verwachting (docs/power-budget.md): ≈ 10 µA. Is het hoger:
eerst J5 los (I2C-pull-ups), dan SW3V3 (TP5) meten — moet 0 V zijn in slaap.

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

1. Motor aan J2, multimeter (A-bereik) in serie met de motor.
2. Meetrun via HA-script `Voerautomaat … meetrun` met `gain: low`, 5 s. Vergelijk `avg_ma` uit de
   entiteit **Meetrun** met de multimeter.
3. Herhaal met de as tegengehouden (blokkeerstroom) en met `gain: mid` als de loopstroom < 300 mA is.

**Pass:** meetrun en multimeter binnen ±10 % (driver ±6 % + ADC). Kies daarna `gain`, `stall_ma`
(≈ halverwege loop- en blokkeerstroom) en `timeout_ms` en zet ze in het `config`-topic. Staat de
aanloopstroom in de gekozen range tegen ITRIP aan (zachte, trage start), probeer `current_limit: false`.

## 6. 3V3-dip bij wifi op een lege batterij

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
noteren voor `sensor_blank_ms`, `stop_on_leave` en `run_on_ms` (uit `edges_ms`).
