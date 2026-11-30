# Voerautomaat-controller

Universeel bordje voor batterijgevoede voerautomaten (kat, vissen): ESP32-C6 met ESPHome, motordriver
met stroommeting, rotatiesensor, knop voor extra voeren, deep sleep van ~10 µA. Ontwerp en keuzes
staan in [PLAN.md](PLAN.md); datasheetcontrole in [docs/datasheet-notes.md](docs/datasheet-notes.md),
energiebudget in [docs/power-budget.md](docs/power-budget.md).

Status: schema (M1), firmware (M2) en bord (M3: 4 lagen, 45 × 55 mm, gerouteerd, DRC schoon,
productiebestanden in `hardware/fab/`) klaar. Niets besteld; eerst review van de layout door Tom.

## Repo

| Map | Inhoud |
|---|---|
| `hardware/` | KiCad-project (`voerautomaat.kicad_sch`, `voerautomaat.kicad_pcb`), `scripts/` (schema, footprints, bord, routering, controle, BOM, productiebestanden), `bom.csv`, `lib/`, `fab/` (bestanden voor JLCPCB) |
| `firmware/` | ESPHome: `kat.yaml`, `vis.yaml`, `common/feeder.yaml`, component `components/feeder/`, host-tests in `tests/` |
| `homeassistant/voerautomaat.yaml` | HA-package: schema/config klaarzetten (retained), sync-status, meldingen |
| `docs/` | `schematic.pdf`, `pin-check.md`, `footprint-check.md`, `datasheet-notes.md`, `power-budget.md`, `bringup.md`, `renders/` (3D-renders en een plot per koperlaag) |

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

Pin 1 staat op de print aangegeven met een vierkant pad en een "1" in de silkscreen boven de
connector ("1:+ BAT", "1:V KNOP", "1DRV 2SIG 3COM", "J5 1:3V3"; bij MOTOR bepaalt de volgorde
alleen de draairichting: draait de automaat de verkeerde kant op, wissel dan de twee draden in de
stekker; de firmware heeft daar geen instelling voor). De XHP-behuizing heeft een "Circuit No.1"-markering in het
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

De XH-headers zijn THT. Besloten op 2026-11-30: JLCPCB soldeert ze mee (THT-assemblage, kost extra
per soldeerpunt en vraagt dat de onderdelen in hun voorraad zitten; ze staan erin). J1–J4 staan
daarom in `hardware/fab/voerautomaat-bom.csv` en `voerautomaat-cpl.csv`; `hardware/bom.csv`
markeert ze met "THT". Wie ze toch zelf wil solderen, haalt die vier regels uit beide bestanden.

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

## Bord en productiebestanden

**4 lagen, 1,6 mm, 45 × 55 mm**, alle onderdelen aan de bovenkant.

| Laag | Inhoud |
|---|---|
| F.Cu (boven) | onderdelen, signalen, motorstroomlus (1,0 mm, kort), GND-pour |
| In1.Cu | **massief GND-vlak**, geen enkel spoor (DRC-regel in `voerautomaat.kicad_dru`) |
| In2.Cu | voedingsvlakken: VBAT links onder de batterij/driver-hoek, +3V3 op de rest |
| B.Cu (onder) | signalen, GND-pour |

Plots per laag: `docs/renders/layer-1-top.png` … `layer-4-bottom.png`, silkscreen
`layer-silk-top.png`; 3D: `board-top.png`, `board-bottom.png`, `board-iso.png`.

Alles is reproduceerbaar met scripts in `hardware/scripts/` (KiCad 10; `KICAD_PY` =
`/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3`):

```sh
cd hardware
python3 scripts/make_footprints.py        # projectfootprints (TI/LRC land patterns, zonder silk)
python3 scripts/gen_schematic.py          # schema + pin-check
$KICAD_PY scripts/gen_board.py            # bord, opbouw, plaatsing, voorgerouteerde motorlus, vlakken
$KICAD_PY scripts/route_board.py          # Freerouting in de sandbox, import, zones vullen (~8 min)
$KICAD_PY scripts/finish_board.py         # vias uit pads, GND-stiksel-vias, controle en breedtetabel
pipenv run python scripts/make_bom.py     # BOM + voorraadcheck JLCPCB
python3 scripts/make_fab.py               # gerbers/drill-zip, BOM, CPL in hardware/fab/
/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb drc --severity-all --refill-zones \
    --schematic-parity voerautomaat.kicad_pcb
```

Freerouting is niet deterministisch: een nieuwe run geeft een ander (maar weer te controleren)
bord. Het bord in git is het gecontroleerde resultaat. Draai DRC altijd vanuit `hardware/` in deze
repo: buiten het project ontbreekt de projectbibliotheek `voerautomaat` en meldt KiCad 55
`lib_footprint_issues` (één per footprint uit die bibliotheek); dat zegt niets over het ontwerp.

### Freerouting: alleen via de wrapper

**Freerouting 2.6.0 belt naar huis.** Bij elke start doet het een versiecheck naar
`api.github.com` (niet uit te zetten) en het heeft analytics naar `api.freerouting.app` en
`api.segment.io` (standaard aan). Daarom is `hardware/scripts/run_freerouting.sh` de enige
ondersteunde manier om het te starten: het controleert eerst dat het macOS-sandboxprofiel
`hardware/scripts/no-network.sb` alle netwerkverkeer blokkeert (ook localhost), zet analytics en
telemetrie uit, en houdt instellingen en log binnen `hardware/tools/freerouting/userdata/`. Start
Freerouting nooit rechtstreeks met `java -jar`. De jar zelf staat niet in git
(`hardware/tools/` is uitgesloten).

### Bestellen bij JLCPCB (nog niets besteld)

Bestanden in `hardware/fab/`: `voerautomaat-gerbers.zip` (4 koperlagen + masker, pasta,
silkscreen, omtrek, boorbestanden), `voerautomaat-bom.csv`, `voerautomaat-cpl.csv`.

#### Proefupload bij JLCPCB op 2026-11-30 (niets in de winkelwagen gezet)

De gerbers, BOM en CPL zijn één keer geüpload om de offerte en het plaatsingsvoorbeeld te bekijken.
Wat daar anders bleek dan de tabel hieronder zegt (de tabel wordt bij de volgende layoutronde
bijgewerkt):

- **Standard PCBA is verplicht, Economic kan niet.** De ESP32-C6-MINI-1-N4 (C5736265) staat als
  "Standard Only". Standard rekent een setup fee van $25 per zijde en JLCPCB vergroot het bord met
  randen tot 71 × 71 mm. Offerte voor 5 stuks, zonder verzending en invoerkosten: € 154,54
  (print € 7,32, assemblage € 147,22, waarvan onderdelen € 53,27 en "feeders loading" € 48,22).
- **Via Covering:** bij 4 lagen is "Plugged" de standaard en is "Tented" niet te kiezen.
- **Surface Finish:** standaard staat "HASL(with lead)" aan; "LeadFree HASL" is een keuze.
- **Twee via's van 0,2 mm boor** (GND, door `finish_board.py` verkleind) vallen buiten de
  standaardoptie "0.3mm/(0.4/0.45mm)". De optie eronder kost ruim € 30 extra (kleinere via,
  verplichte 4-Wire Kelvin Test en TG155). Nog te doen: die twee via's naar 0,3 mm boor.
- **BOM-import:** JLCPCB leest geen reeksen ("R12-R14") en plaatst niets als twee regels hetzelfde
  LCSC-nummer hebben. `make_bom.py` en `make_fab.py` schrijven nu losse aanduidingen en één regel
  per LCSC-nummer.
- **Rotaties:** in het voorbeeld klopten U1, U2, U5, Q1, Q2, Q4, Q5, D1–D10, J6, Y1 en de passieve
  onderdelen. U3 (DRV8213) en U4 (USBLC6) lagen een kwartslag verkeerd; de correctie staat in
  `make_fab.py`, maar is nog niet opnieuw in het voorbeeld bekeken. De JST-XH-modellen lagen
  gedraaid en verschoven; die connectoren worden vervangen door schroefklemmen.

Keuzes op de bestelpagina (bronnen gelezen op 2026-11-30):

| Keuze | Waarde | Bron / status |
|---|---|---|
| Layers | **4** | ontwerp |
| Dimensions | 45 × 55 mm (inkeping voor de antenne zit in de omtrek) | ontwerp |
| PCB Thickness | **1,6 mm** | ontwerp |
| Impedance Control / stack-up | **geen eisen; standaardopbouw** (JLC04161H-7628: 7628-prepreg 0,21 mm, kern 1,065 mm, binnenkoper 0,5 oz) | impedance-pagina; het ontwerp gebruikt geen gecontroleerde impedantie. Economic PCBA accepteert alleen de standaardopbouw ("Standard stack-up only") |
| Outer Copper Weight | 1 oz | ontwerpregels gaan uit van 1 oz buiten |
| Inner Copper Weight | 0,5 oz (standaard) | capabilities-pagina: 0,5 oz standaard |
| Via Covering | Tented (standaard) | in het bord ingesteld; zie "vias in pads" hieronder |
| Assemblage | **Economic PCBA, alleen bovenkant** (geen onderdelen aan de onderkant) | PCBA-capabilities: Economic 2/4/6 lagen, 0,8–1,6 mm, enkelzijdig, THT mogelijk, min. IC-pitch 0,4 mm (wij: 0,5 mm), geen randen/fiducials |
| THT-headers J1–J4 (XH) | **laten meesolderen** (besloten 2026-11-30); kan ook in Economic (FAQ), kost per soldeerpunt plus handwerk per order | prijzenpagina 22-10-2026; exacte prijs pas in de offerte |
| Extended parts | alle regels met `expand` in `hardware/bom.csv` (o.a. module, DRV8213, TPS7A2633, USB-C, ESD-diodes, kristal, XH-headers, 100 µF, 220 pF); Economic rekent per extended onderdeel een laadtoeslag | prijzenpagina 22-10-2026 |
| Röntgen | DRV8213 (WQFN) en TPS7A2633 (WSON) zijn leadless; de prijzenpagina noemt röntgeninspectie voor QFN | |

**Niet geverifieerd op JLCPCB's eigen pagina's:** welke oppervlakteafwerking en maskerkleur
Economic bij 4 lagen toestaat (de pagina zegt alleen "limited by specific options"; het bord gaat
uit van HASL loodvrij en groen, beide niet kritisch), en de prijs van 4 lagen (alleen de offerte
geeft die).

**Verplichte stap vóór betalen:** controleer in het plaatsingsvoorbeeld (DFM/"component
placement" preview) op de bestelpagina van JLCPCB de oriëntatie van: U1 (ESP32-C6-module: antenne
naar de inkeping), U3 (DRV8213, pin 1), U2 (TPS7A2633, pin 1), U4 en U5 (SOT-23-6/-5), Q1, Q2, Q4,
Q5 (SOT-23), D1 (S1M, kathodestreep), D5 (BAT54), D3/D4/D6–D10 (ESD, kathode naar het signaal),
D2 (LED), Y1 (kristal) en J6 (USB-C, opening naar de rand). In
`hardware/fab/rotation-corrections.csv` staat per onderdeel welke rotatiecorrectie is toegepast
en welke niet geverifieerd is.

## Bekende beperkingen

- **Motoraanloop op een vermoeide batterij** is niet in hardware afgedekt (geen batterij-Schottky
  meer). De firmware verlaagt de PWM of stopt met `batterij_zwak`; als vangnet volgt een
  brownout-reset waarbij de motor stopt en de klok blijft lopen. Zie docs/power-budget.md §3.
- **Verkeerd insteken:** batterij op DRIVE (J3 pin 1) is niet gegarandeerd overleefbaar; de rest wel
  volgens analyse (niet getest).
- **Antenne:** het antennedeel van de module hangt over een uitsparing in de print. Houd in de
  behuizing ≥ 15 mm vrij rond de antenne, geen metaal; het overhangende deel is het kwetsbaarste
  stuk van het bord.
- **Layout (autorouter + nabewerking), bekijk dit bij de review:**
  - Eén via zit midden in een module-pad: U1 pin 28 (I2C_SDA, alleen naar de niet gemonteerde
    header J5). De via is afgedekt, maar soldeer kan in het gat lopen; in het slechtste geval een
    open verbinding op die pin. Het script vond geen vrije plek ernaast (te druk onder de module).
  - De motorstroomlus is kort en op de bovenlaag, maar bij de DRV8213 (0,5 mm pitch) loopt hij
    over ~1,5 mm (VBAT) en ~1,9 mm (OUT1/OUT2) met 0,3 mm; breder past niet tussen de pinnen.
  - Vias in de thermische pads van DRV8213, TPS7A2633 en de module zijn open (zoals de datasheets
    tonen); JLCPCB vult ze niet tenzij je dat apart bestelt.
  - Enkele signalen maken een omweg, vooral op B.Cu: I2C_SCL/SDA ~80 mm en SENS_DRIVE ~79 mm
    (module rechtsboven naar J5/J3 linksonder, met een lus langs de linkerkant). Langzame
    signalen boven een ononderbroken GND-vlak; niet mooi, wel onschuldig. De GND-pours op F.Cu en
    B.Cu zijn daardoor in stukken; ze zijn allemaal met vias aan In1 verbonden (DRC: 0 onverbonden).
  - Het VBAT-vlak op In2 hangt maar aan twee vias; de motorstroom loopt in de 1,0 mm-sporen boven.
- **Niet geverifieerd:** LED-polariteit (Kento-tekening), land pattern van de SOT-23-FET's en
  MLCC's (staat niet in die datasheets), rotaties zonder bron (zie rotation-corrections.csv),
  wifi-piekstroom bij 17 dBm, slaapstroom, kristal-startgedrag, antenneprestaties. Alles hiervan
  staat als meetpunt in docs/bringup.md.

## Contact en licentie

Hobbyproject, voor eigen gebruik.
