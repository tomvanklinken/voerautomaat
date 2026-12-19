# Originele bedrading van de kattenvoerautomaat

Bedrading van de kattenautomaat zoals Tom die op 2026-12-19 vastlegde, vóór het eigen bord erin ging,
zodat de automaat terug te bouwen is naar de oorspronkelijke staat (ook de Tuya-situatie).

![Briefje met de acht aders en hun functie](bedrading-briefje.jpg)

## Aders

Nummering en functie zoals op het briefje. Bij zwart stond eerst "Bat− / USB− / SW−"; dat is
doorgestreept en bij geel gezet. Waar elke ader op de originele print zat, is niet vastgelegd.

| # | Ader | Functie | Klem op het eigen bord |
|---|---|---|---|
| 1 | rood | USB+ (5 V van de externe ingang, zie hieronder) | los; alleen bij netvoeding op J1 `+` |
| 2 | oranje | batterij + | J1 `+` (niet samen met rood, zie hieronder) |
| 3 | geel | gemeenschappelijke min: batterij −, USB −, microswitch − | J1 `−` |
| 4 | blauw | microswitch | J3 `SIG` |
| 5 | grijs | motor | J2 `M1` |
| 6 | zwart | motor | J2 `M2` |
| 7 | bruin | luidspreker | los, geïsoleerd (het eigen bord heeft geen luidspreker) |
| 8 | wit | luidspreker | los, geïsoleerd |

- **Microswitch:** de schakelaar heeft geen eigen retourader maar deelt geel met de batterij. Met
  JP2 in de standaardstand (COM = GND) sluit geel op J1 `−` de schakelaar af; J3 `COM` blijft leeg.
  `sensor_type: switch` en `com_to_vcc: false` blijven zoals in `kat.yaml`.
- **Motor:** de volgorde van grijs en zwart bepaalt alleen de draairichting. Draait de trommel de
  verkeerde kant op, wissel dan grijs en zwart op J2.
- **Batterij:** de automaat neemt **3 D-cellen** (niet C, zoals het plan eerst aannam).

## Voeding: batterij of extern 5 V

De automaat heeft naast de batterijhouder een vaste voedingsingang: een DC-bus 5,5 × 2,1 mm voor
5 V uit een USB-adapter. Die staat los van de batterij (rood = +, geel = −). De originele
Tuya-versie draaide bedraad op die ingang.

De USB-C op het eigen bord is daar **niet** geschikt voor: VBUS voedt via de M7 alleen VSYS (de
ESP), de motor (VM) hangt alleen aan de batterijkant (PLAN.md §2.3). De 5 V moet dus op J1. J1
neemt 2,7–6,6 V aan; meet de adapter eerst onbelast, een ongeregelde "5 V" kan er boven komen.

| Variant | Aansluiting | Onderdelen | Opmerking |
|---|---|---|---|
| Alleen batterij | oranje → J1 `+`, rood los | geen | standaard |
| Alleen netvoeding | rood → J1 `+`, oranje los, geen cellen | geen | Q1 beschermt tegen ompolen |
| Net met batterij als back-up | rood en oranje via een voedingsschakeling naar J1 `+` | zie hieronder | **nooit** rood en oranje direct samen: dan gaat er stroom de alkalinecellen in |

Voor de back-upvariant (niet gebouwd, niet getest):

- **Eenvoudig:** een Schottky per bron, de kathodes samen op J1 `+`. Kost ~0,3 V aan de
  batterijkant, dus capaciteit op 3 cellen.
- **Zoals Q2 op het bord:** P-FET in de oranje lijn (bron naar de batterij, afvoer naar J1 `+`),
  gate aan rood met 100 kΩ naar GND, en een Schottky in de rode lijn. Zonder net staat de FET vol
  aan (bijna geen verlies), met net staat hij uit en wordt er niets geladen.

Op 5 V ziet de firmware ~1,67 V per cel: boven `full_cell_mv` (1,55 V), dus de batterijsensor staat
op 100 % (`battery_percent` kapt af) en de bewakingen voor leeg, bijna leeg, OTA en motor gaan niet
af. Ze zeggen dan ook niets over de cellen. Deep sleep en check-ins werken zoals op batterij. De
motor krijgt 5 V in plaats van 3–4,5 V: iets sneller, de stroombegrenzing van de driver blijft.

## Stand 2026-12-19

Voorlopig op **5 V via de DC-ingang, zonder cellen** (er waren alleen C-cellen in huis): rood op
J1 `+`, geel op J1 `−`, oranje, bruin en wit los en geïsoleerd.

Te meten vóór de eerste spanning (nog niet gedaan):

1. Adapter onbelast: rood ten opzichte van geel ≈ 5 V, plus op rood, en niet boven 6,6 V.
2. Blauw–geel: doorgang wisselt als de microswitch wordt ingedrukt of de trommel draait.
3. Zwart–geel: géén doorgang (controle van de doorstreping op het briefje).

## In bedrijf (2026-12-19)

Het eigen bord zit erin en draait **vast op 5 V** via de DC-ingang (rood op J1 `+`); geen cellen.

- **Knop:** de draden zitten aan K1 op de originele print (DUW22-WIFI-M-V0.1, met de Tuya-module
  WBR3); de knop is niet losgemaakt. Los van ons bord meet de diodestand 0,54 V en 1,65 V (door de
  ingang van de onbevoede WBR3; K2 en K3 geven hetzelfde), ingedrukt 0. Toch wekt K1 het bord en
  geeft hij een portie. Werkt hij later onbetrouwbaar (spontaan wekken, niet reageren), til dan de
  signaalkant van K1 los van de print. Zolang het bord wakker is, doet de knop niets: de firmware
  leest hem alleen als wekbron.
- **Connector van de originele print:** de opdruk noemt onder meer SPK, MO, SW, SW−, GND, BAT en
  VBUS. SW− is daar een aparte pin; of die op de print aan GND zit, is niet gemeten.
- **Draairichting:** tegen de klok in met + op M1. Of dat de goede kant is, is nog niet bevestigd.
- **Meetrun** (2×, 20 s, `gain: low`): 12 flanken per run, heel regelmatig elke 1,5–1,8 s, signaal
  netjes 0 / 3290 mV; motorstroom gemiddeld 41–46 mA, aanloop ~375 mA. Het rad heeft meerdere
  nokken per omwenteling: **1 klik = 1 portie** (`edges_per_portion: 1`, zoals ingesteld).
  `stall_ma` 800 ligt ver boven de loopstroom; een drempel van 200–250 mA ligt meer voor de hand.
- **Maximaal 20 porties per dag** (was 10): via de config-helper in HA
  (`{"max_portions_per_day":20}`, toegepast) en als standaard in `firmware/kat.yaml`.

Firmwarepunten uit deze test, opgelost in firmware 2.2.0 (gecommit, nog niet uitgerold; zie
`docs/bringup-log-vis.md` V33–V35):

1. Het meetrunresultaat is langer dan 255 tekens; HA zet de sensor dan op `unknown`. De waarden
   staan alleen in de HA-log (`... is longer than 255, falling back to unknown`).
2. De rustspanning (`vbat_rest_mv`) is soms lager dan de spanning onder last (4385 mV tegen
   4866 mV); waarschijnlijk wordt hij op een verkeerd moment gemeten.
3. De knop werkt alleen als wekbron, niet als het bord wakker is.

## Voeding en schema (2026-12-19, avond)

- **Voeding:** op de laptoplader viel de spanning meerdere keren weg (wekreden steeds `aan`, het bord
  reageerde dan niet op de knop). Terug op de vaste USB-voeding van de automaat werkt de knop uit
  deep sleep en was de voeding van 18:00 een gewone `timer`-wekbeurt. Gebruik een gewone 5 V-
  netadapter; **geen powerbank**: die schakelt uit bij de µA's van deep sleep, en dan kan het bord
  niet meer wakker worden. De Tuya-print had daar geen last van, die stond altijd met wifi aan.
- **Schema:** gelijk aan de oude HA-automatisering "Mio Voeren" (Tuya): 08:00, 10:00, 12:00,
  16:00, 18:00 en 20:00, elk 1 portie (`08:00,1;10:00,1;12:00,1;16:00,1;18:00,1;20:00,1`), in
  `input_text.voerautomaat_kat_schema` en als `default_schedule` in `firmware/kat.yaml`. "Mio
  Voeren" staat uit (niet verwijderd). Of 1 Tuya-portie even groot was als 1 klik nu, is niet
  vergeleken.
