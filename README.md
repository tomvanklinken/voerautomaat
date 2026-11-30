# Voerautomaat-controller

Universeel bordje voor batterijgevoede voerautomaten (kat, vissen): ESP32-C6 met ESPHome, motordriver
met stroommeting, rotatiesensor, knop voor extra voeren, deep sleep van ~10 µA. Ontwerp en keuzes
staan in [PLAN.md](PLAN.md); datasheetcontrole in [docs/datasheet-notes.md](docs/datasheet-notes.md),
energiebudget in [docs/power-budget.md](docs/power-budget.md).

Status: schema (M1) en firmware (M2) klaar; bord 45 × 55 mm geplaatst maar nog niet gerouteerd
(M3 deel 1, renders in `docs/renders/`). Niets besteld.

## Repo

| Map | Inhoud |
|---|---|
| `hardware/` | KiCad-project (`voerautomaat.kicad_sch`, `voerautomaat.kicad_pcb`), `scripts/gen_schematic.py` (schema), `scripts/make_footprints.py` (projectfootprints), `scripts/gen_board.py` (bord en plaatsing, met KiCad-Python), `scripts/make_bom.py` (JLCPCB-BOM + voorraadcheck), `bom.csv`, `lib/` |
| `firmware/` | ESPHome: `kat.yaml`, `vis.yaml`, `common/feeder.yaml`, component `components/feeder/`, host-tests in `tests/` |
| `homeassistant/voerautomaat.yaml` | HA-package: schema/config klaarzetten (retained), sync-status, meldingen |
| `docs/` | `schematic.pdf`, `pin-check.md`, `footprint-check.md`, `datasheet-notes.md`, `power-budget.md`, `bringup.md`, `renders/` |

## Connectoren

Alle externe aansluitingen zijn JST-XH 2,5 mm, verticaal, door de print (THT). De stekkers krimp je
zelf. Onderdelen voor de stekkers (gecontroleerd tegen de JST XH-datasheet, voorraad JLCPCB
2026-11-28):

| Onderdeel | JST-nummer | LCSC | Draad |
|---|---|---|---|
| Behuizing 2-polig | XHP-2 | C144401 | |
| Behuizing 3-polig | XHP-3 | C144402 | |
| Krimpcontact (standaard) | SXH-001T-P0.6 | C140573 | AWG 28–22 (0,08–0,33 mm²), isolatie Ø 0,9–1,9 mm |
| Krimpcontact (dunne draad) | SXH-002T-P0.6 | C495681 | AWG 30–26 (0,05–0,13 mm²), isolatie Ø 0,9–1,3 mm |
| Header op de print 2-polig | B2B-XH-A | C158012 | |
| Header op de print 3-polig | B3B-XH-A | C144394 | |

Per bord: 2× XHP-2, 2× XHP-3, 10 contacten (plus reserve).

| Connector | Pin 1 | Pin 2 | Pin 3 | Opmerking |
|---|---|---|---|---|
| **J1 Batterij** (XH-2) | BAT+ (2,7–6,6 V) | GND | | 3 of 4 C-cellen; ompoolbeveiligd |
| **J2 Motor** (XH-2) | OUT1 | OUT2 | | max. ~1,6 A (stroombegrenzing driver) |
| **J3 Rotatiesensor** (XH-3) | DRIVE | SIGNAL | COM | zie hieronder |
| **J4 Knop extra voeren** (XH-3) | knopvoeding ≈ 3,0 V (alleen als het bord wakker is) | knop | GND | knop tussen pin 2 en 3, normaal open |
| **J5 Uitbreiding** (1×5 2,54 mm, niet gemonteerd) | 3V3 | GND | SDA | pin 4 SCL, pin 5 TXD0 (logs); alleen voor 3,3 V-modules |

J3 per automaat:

| Automaat | DRIVE (pin 1) | SIGNAL (pin 2) | COM (pin 3) | Instelling |
|---|---|---|---|---|
| Kat (microswitch) | niet gebruikt | schakelaar | schakelaar | `sensor_type: switch` |
| Vis (IR-spleetsensor, 1 spleet per omwenteling) | groen (TX) | bruin (RX) | zwart (COM) | `sensor_type: ir_pair` |

Bij de vis wijst zwart = COM op een gemeenschappelijke massa (kathode van de LED + emitter van de
fototransistor). Dat past bij de standaardstand van soldeerjumper **JP2 (COM = GND)**, maar het is
**niet gemeten**. Meet het eerst (zie "Te meten aan de visautomaat"). Blijkt COM de gemeenschappelijke
anode/collector, zet JP2 dan op `SW3V3` en `com_to_vcc: true` in `vis.yaml`.
Soldeerjumper **JP1** overbrugt de 180 Ω in DRIVE: alleen sluiten voor een hall-sensor die DRIVE als
voeding gebruikt, nooit met een IR-LED.

### Pin 1 bij het krimpen

Pin 1 staat op de print aangegeven met een vierkant pad en een "1" in de silkscreen (aan de
connectorkant, wordt in M3 zo vastgelegd). De XHP-behuizing heeft een "Circuit No.1"-markering in het
plastic (JST-datasheet). Werkwijze die altijd klopt: steek de **lege** behuizing in de header, kijk
welke kamer bij de "1" op de print zit, markeer die kamer met een stift, en krimp dan pas de draden.
Voor J1: rood (BAT+) in de gemarkeerde kamer.

### Verkeerd insteken

- Batterij in de motorconnector: het bord start via de body-diodes van de H-brug; niets brandt door
  (analyse, niet getest). Niet doen met een tweede pakket tegelijk op J1.
- Motor in de batterijconnector: er gebeurt niets.
- Batterijspanning op SIGNAL (J3) of de knop (J4): beperkt door serieweerstanden, overleefbaar.
- Batterijspanning op DRIVE (J3, pin 1): **niet gegarandeerd overleefbaar**.

### JLCPCB-assemblage en THT

De XH-headers zijn THT. JLCPCB kan ze meesolderen (THT-assemblage, kost extra per soldeerpunt en
vraagt dat de onderdelen in hun voorraad zitten; ze staan erin), of je laat ze uit de BOM en soldeert
ze zelf. `hardware/bom.csv` markeert ze met "THT".

## Firmware

```sh
cd firmware
cp secrets.yaml.example secrets.yaml   # echte waarden invullen, nooit committen
tests/run_tests.sh                     # host-tests van de pure C++-kern
esphome compile kat.yaml
esphome run kat.yaml                   # eerste keer via USB-C
```

Belangrijkste instellingen (substitutions in `kat.yaml` / `vis.yaml`, later aan te passen via het
retained `config`-topic zonder te flashen):

| Instelling | Kat | Vis | Betekenis |
|---|---|---|---|
| `cells` | 3 | 4 | aantal C-cellen; drempels zijn per cel |
| `sensor_type` | switch | ir_pair | soort rotatiesensor |
| `com_to_vcc` | false | false | moet overeenkomen met JP2 |
| `edges_per_portion` | 1 | 1 | omwentelingen per portie |
| `stop_on_leave` | false | false | omwenteling eindigt bij binnenkomen (false) of verlaten (true) van de spleet/schakelaar |
| `run_on_ms` | 0 | 0 | doordraaien na de laatste flank |
| `sensor_blank_ms` | 300 | 500 | sensor negeren na de start |
| `stall_ma` | 800 | 250 | vastloopdrempel |
| `gain` | low | mid | meetbereik driver: low 1,49 A, mid 291 mA, high 62 mA vol |
| `current_limit` | true | true | stroomregeling van de driver aan (ITRIP = bovenkant meetbereik); `false` als de aanloopstroom boven het gekozen bereik ligt |
| `wifi_output_power` | 17dB | 17dB | maximaal zendvermogen; stroom bij deze stand nog te meten |

Schema-formaat (HA `input_text`): `07:00,2;12:30,1` (tijd,porties), `09:00,1,/2` (elke 2 dagen),
`09:00,1,1356` (ISO-weekdagen). Maximaal 8 regels.

Bekend gedrag: na een batterijwissel kent het bord de tijd niet. Zonder wifi voert het dan niet
(alleen de knop geeft 1 portie) en probeert het opnieuw na 1, 5 en 30 minuten en daarna elk uur.

## Te meten aan de visautomaat (vóór de waarden vastliggen)

1. Polariteit van COM (zwart): is het de kathode van de IR-LED en de emitter van de fototransistor
   (gemeenschappelijke massa), of de anode en collector? Diodetest tussen groen en zwart.
2. Voorwaartse spanning van de IR-LED bij ~10 mA (controle van de 180 Ω).
3. Fototransistor met 47 kΩ belasting: spanning op bruin met de spleet open en dicht (komt uit de
   meetrun als `signal_min_mv` / `signal_max_mv`; moet over 1,9 V en onder 0,9 V komen voor de
   Schmitt-trigger).
4. Breedte van de spleet in ms bij de gekozen PWM (meetrun `edges_ms`) om `sensor_blank_ms`,
   `stop_on_leave` en `run_on_ms` te kiezen.
5. Loop- en blokkeerstroom van de motor (meetrun), voor `gain` en `stall_ma`.

## Contact en licentie

Hobbyproject, voor eigen gebruik.
