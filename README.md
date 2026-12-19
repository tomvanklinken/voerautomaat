# Voerautomaat-controller

Universeel bordje voor batterijgevoede voerautomaten (kat, vissen): ESP32-C6 met ESPHome, motordriver
met stroommeting, rotatiesensor, knop voor extra voeren, deep sleep van ~10 µA. Ontwerp en keuzes
staan in [PLAN.md](PLAN.md); datasheetcontrole in [docs/datasheet-notes.md](docs/datasheet-notes.md),
energiebudget in [docs/power-budget.md](docs/power-budget.md).

Status: schema (M1), firmware (M2) en bord (M3: 4 lagen, 45 × 60 mm, gerouteerd, DRC schoon,
productiebestanden in `hardware/fab/`) klaar. Besteld bij JLCPCB op 2026-11-30 door Tom: 5 stuks, Economic PCBA, uit commit `6036bb7`.
De borden zijn nog niet binnen; er heeft nog niets op hardware gedraaid (zie docs/bringup.md).

Na de bestelling vroeg JLCPCB op 2026-12-01 om bevestiging van de richting van de schroefklemmen
J1–J4; hun tekening klopte (draadopening naar de printrand) en is bevestigd. Oorzaak: de klem past
in beide richtingen in de gaten en de opdruk gaf de draadkant niet aan. Sinds die datum heeft de
footprint per pool een pijl naar de draadkant. De bestelde borden (commit `6036bb7`) hebben die
pijlen nog niet; `hardware/fab/` in deze repo wel. Verder is het bord gelijk: alleen de opdruk van
J1–J4 is gewijzigd, de routering niet.

Onafhankelijke review van het bestelde bord op 2026-12-07:
[docs/review-2026-12-07.md](docs/review-2026-12-07.md). Geen fout waardoor het bord niet werkt;
wel één ontwerpfout (§B1): wakker tilt de USB-D+-pull-up van de ESP via U4 de gate van Q2 op,
waardoor het bord bij een leger wordende batterij te vroeg uitvalt (geschat rond 3,8–3,9 V in
plaats van 3,17 V; nog te meten). Ingreep: pin 5 van U4 optillen of U4 verwijderen, vooral voor het
kattenbord op 3 cellen. De controles bij aankomst staan in [docs/bringup.md](docs/bringup.md).

## Repo

| Map | Inhoud |
|---|---|
| `hardware/` | KiCad-project (`voerautomaat.kicad_sch`, `voerautomaat.kicad_pcb`), `scripts/` (schema, footprints, bord, routering, controle, BOM, productiebestanden), `bom.csv`, `lib/`, `fab/` (bestanden voor JLCPCB) |
| `firmware/` | ESPHome: `kat.yaml`, `vis.yaml`, `common/feeder.yaml`, component `components/feeder/`, host-tests in `tests/` |
| `homeassistant/voerautomaat_vis.yaml`, `_kat.yaml` | HA-package per automaat (native API, nog niet in gebruik): helpers voor schema, config, pauze, voer nu en wakker blijven; instellingen toegepast; meldingen bij fout, gemist contact en niet toegepaste instellingen |
| `homeassistant/voerautomaat_algemeen.yaml` | gedeelde helper `input_text.voerautomaat_firmware_versie` voor updates via de ESPHome Update Manager |
| `docs/` | `schematic.pdf`, `pin-check.md`, `footprint-check.md`, `datasheet-notes.md`, `power-budget.md`, `bringup.md`, `renders/` (3D-renders en een plot per koperlaag) |

## Connectoren

J1–J4 zijn vaste schroefklemmen **Kefa KF350-3.5** (rastermaat 3,5 mm, door de print, draad komt
van de zijkant), langs de rand met de draadopening naar buiten. JLCPCB soldeert ze mee. Gegevens uit
de Kefa-tekening KF350-3.50 rev. A (LCSC-datasheet van C474892/C474893):

| Onderdeel | LCSC | Per bord |
|---|---|---|
| KF350-3.5-2P (J1 batterij, J2 motor) | C474892 | 2 |
| KF350-3.5-3P (J3 sensor, J4 knop) | C474893 | 2 |

| Gegeven | Waarde |
|---|---|
| Draad | AWG 24–18 (massief of soepel), max. 0,75 mm² |
| Striplengte | 4,5–5,0 mm |
| Schroef | M2,0, aanhaalmoment max. 0,2 N·m (kleine platte schroevendraaier, ~2 mm) |
| Hoogte boven de print | 8,8 mm (plus de schroevendraaier: houd de bovenkant bereikbaar) |
| Diepte | 6,9 mm vanaf de printrand naar binnen; de draden steken aan de rand naar buiten (reken op ≥ 10 mm voor de bocht in de draad) |
| Stroom | 10 A (IEC) |

**Dunne draad:** AWG 24 (0,2 mm²) is het minimum. Dunnere draden (motor- en sensordraadjes in
zulke automaten zijn vaak AWG 26–28) klemmen niet betrouwbaar: gebruik een adereindhuls
(0,25 mm²) of strip 10 mm en vouw het blanke eind dubbel tot 5 mm. Vertin de draad niet onder een
schroef (tin vloeit weg en de klem gaat los zitten).

| Klem | 1 | 2 | 3 | Opmerking |
|---|---|---|---|---|
| **J1 BAT** | `+` BAT+ (2,7–6,6 V) | `-` GND | | kat 3 D-cellen, vis 4 C-cellen, of een externe 5 V; ompoolbeveiligd |
| **J2 MOTOR** | `M1` OUT1 | `M2` OUT2 | | max. ~1,6 A (stroombegrenzing driver) |
| **J3 SENSOR** | `DRV` DRIVE | `SIG` SIGNAL | `COM` COM | zie hieronder |
| **J4 KNOP** | `V+` knopvoeding ≈ 3,0 V (alleen als het bord wakker is) | `IN` knop | `GND` | knop tussen IN en GND, normaal open |
| **J5 Uitbreiding** (1×5 2,54 mm, niet gemonteerd) | 3V3 | GND | SDA | pin 4 SCL, pin 5 TXD0 (logs); alleen voor 3,3 V-modules |

Naast elke klem staat de functie in de silkscreen (de codes in de tabel), achter de klem op de
print, zodat hij met de draden erin leesbaar blijft; boven J1, J2 en J4 staat bovendien BAT, MOTOR
en KNOP. J1, J2 en J4 zitten aan de linkerrand (klem 1 boven), J3 aan de
onderrand (klem 1 links). Bij de motor bepaalt de volgorde alleen de draairichting: draait de
automaat de verkeerde kant op, wissel dan M1 en M2 om (de firmware heeft daar geen instelling voor).

J3 per automaat:

| Automaat | DRV | SIG | COM | Instelling |
|---|---|---|---|---|
| Kat (microswitch) | niet gebruikt | blauw | leeg: de min van de schakelaar is geel, die op J1 `-` gaat | `sensor_type: switch` |
| Vis (IR-spleetsensor, 1 spleet per omwenteling) | groen (TX) | bruin (RX) | zwart (COM) | `sensor_type: ir_pair` |

De volledige bedrading per automaat, met de oorspronkelijke draadkleuren: kat in
[docs/original-kat/README.md](docs/original-kat/README.md) (8 aders, ook de externe 5 V-ingang en
hoe die op J1 kan), vis in [docs/original-vis/README.md](docs/original-vis/README.md).

Bij de vis wijst zwart = COM op een gemeenschappelijke massa (kathode van de LED + emitter van de
fototransistor). Dat past bij de standaardstand van soldeerjumper **JP2 (COM = GND, silkscreen
"JP2=GND")**, maar het is **niet gemeten**. Meet het eerst (zie "Te meten aan de visautomaat").
Blijkt COM de gemeenschappelijke anode/collector, zet JP2 dan op `SW3V3` en `com_to_vcc: true` in
`vis.yaml`. Soldeerjumper **JP1** overbrugt de 180 Ω in DRIVE: alleen sluiten voor een hall-sensor
die DRIVE als voeding gebruikt, nooit met een IR-LED.

### Verkeerd aansluiten

Bij schroefklemmen gaat elke draad apart; de gevallen hieronder gaan uit van de batterij als enige
bron (≤ 6,6 V), JP1 open en JP2 op GND. Analyse, niets ervan is getest.

| Fout | Gevolg | Overleefbaar? |
|---|---|---|
| Batterij omgekeerd op J1 | Q1 (P-FET-ompoolbeveiliging) spert, bord blijft uit | ja |
| Batterij op J2 (MOTOR), in welke richting ook | de body-diodes van de H-brug werken als bruggelijkrichter: VM ≈ Vbat − 1,4 V, het bord start | ja; **niet** als er tegelijk een pakket op J1 zit |
| Motor op J1 | geen bron, bord blijft uit | ja |
| BAT+ op SIG (J3) of IN (J4), BAT− op een GND | via 100 kΩ en de 47 kΩ-bias < 100 µA in de klemdiodes | ja |
| BAT+ op V+ (J4) | BAT54 spert, ESD-diode (7 V) geleidt niet | ja |
| BAT+ op **DRV** (J3) | via 180 Ω tot ~18 mA in de klemdiode van GPIO21; de 3V3-rail kan dat niet afvoeren | **nee, niet gegarandeerd** |
| BAT+ op **COM** (J3) met BAT− op een GND | COM ligt via JP2 aan GND: de batterij staat kortgesloten over JP2 en het GND-vlak | **nee** (JP2/spoor en draden worden heet; met JP2 op SW3V3 krijgt de 3V3-rail de batterijspanning) |
| BAT+ op een **GND**-klem (J1 `-`, J4 `GND`) met BAT− op een andere GND | batterij kortgesloten via het GND-vlak | **nee** (bord waarschijnlijk heel, maar draden en cellen worden heet) |
| Batterij omgekeerd over sensor- of knopklemmen (BAT− op DRV/SIG/IN, BAT+ op COM/GND) | het bord-GND komt boven de ingang te liggen; de ESD-diodes geleiden in doorlaat, op DRV via 180 Ω (~30 mA) | **niet gegarandeerd** voor DRV; SIG en IN via 100 kΩ wel |

Wat helpt: de functie staat naast elke klem, en batterij (rood/zwart) en motor zijn de enige
2-polige klemmen. Een andere pinvolgorde lost bij losse draden niets op: elke draad kan elke klem
bereiken.

## Firmware

```sh
cd firmware
cp secrets.yaml.example secrets.yaml   # echte waarden invullen, nooit committen
tests/run_tests.sh                     # host-tests van de pure C++-kern
esphome run kat-local.yaml             # via USB-C, met de component uit deze checkout
```

`kat.yaml` en `vis.yaml` zijn de apparaatbestanden van de ESPHome Device Builder, net als bij de
DBH's: alles wat per automaat verschilt (IP, voorkeurs-AP, schema, motor- en sensorinstellingen, bij
de vis locatie en vorst) staat erin; het gedeelde deel (`common/feeder.yaml`, `common/ha_dial.yaml`)
en de `feeder`-component halen ze van GitHub (`main`). `deploy-device-builder.sh` zet ze neer als
`voerautomaat-kat.yaml` / `voerautomaat-vis.yaml`; pas je daar iets aan, kopieer het dan terug. Voor
een USB-build met de component uit deze checkout zijn er `kat-local.yaml` en `vis-local.yaml` (de
gedeelde YAML komt dan nog steeds van GitHub).

Secrets sinds de native API (zie `secrets.yaml.example`), met het voorvoegsel `voerautomaat_` omdat
de Device Builder één `secrets.yaml` deelt met andere apparaten: `voerautomaat_api_encryption_key`
(`openssl rand -base64 32`), `voerautomaat_ota_password`, `voerautomaat_ntp_server`,
`voerautomaat_latitude` en `voerautomaat_longitude` (alleen vis, voor zonsopgang) en
`voerautomaat_ha_host` (HA op het IoT-VLAN, voor `common/ha_dial.yaml`) en `voerautomaat_wifi_bssid`
(het voorkeurs-AP). `mqtt_*` vervalt.

Belangrijkste instellingen (substitutions in `kat.yaml` / `vis.yaml`, later aan te passen via de
config-helper in HA zonder te flashen):

| Instelling | Kat | Vis | Betekenis |
|---|---|---|---|
| `cells` | 3 | 4 | aantal cellen (kat D, vis C); drempels zijn per cel |
| `sensor_type` | switch | ir_pair | soort rotatiesensor |
| `com_to_vcc` | false | false | moet overeenkomen met JP2 |
| `edges_per_portion` | 1 | 1 | omwentelingen per portie |
| `stop_on_leave` | false | false | omwenteling eindigt bij binnenkomen (false) of verlaten (true) van de spleet/schakelaar |
| `run_on_ms` | 0 | 0 | doordraaien na de laatste flank |
| `sensor_blank_ms` | 300 | 500 | sensor negeren na de start |
| `stall_ma` | 800 | 175 | vastloopdrempel |
| `gain` | low | mid | meetbereik driver: low 1,49 A, mid 291 mA, high 62 mA vol |
| `current_limit` | true | true | stroomregeling van de driver aan (ITRIP = bovenkant meetbereik); `false` als de aanloopstroom boven het gekozen bereik ligt |
| `wifi_output_power` | 17dB | 17dB | maximaal zendvermogen; stroom bij deze stand nog te meten |
| `wifi_during_motor` | false | true | wifi aan laten tijdens het voeren (vis is al verbonden voor de vorstcheck) |
| `default_schedule` | `08:00,1;10:00,1;12:00,1;16:00,1;18:00,1;20:00,1` | `sunrise+15,1,/3` | schema tot HA er een stuurt |

Schema-formaat (HA `input_text`): `07:00,2;12:30,1` (tijd,porties), `09:00,1,/2` (elke 2 dagen),
`09:00,1,1356` (ISO-weekdagen), `sunrise+15,1,/3` en `sunset-30,2` (zon op/onder ± minuten, max.
180). Maximaal 8 regels. Zie PLAN.md §3.2 voor alle helpers en §3.6 voor firmware-updates.

### In gebruik nemen met HA (native API)

Stappen voor Tom; niets hiervan is al gedaan.

1. FortiGate: DHCP-reservering voor het bord (vis: MAC 84:c7:bb:27:9b:fc, sinds de bordwissel van 19-12, zie V38 in docs/bringup-log-vis.md) en een policy HA → IoT
   TCP 6053 (API) en 3232 (OTA). Het bord belt HA zelf op TCP 6054 (`common/ha_dial.yaml`); HA zit
   op hetzelfde VLAN, dus daar is geen regel voor nodig. Het IP van de reservering staat ook vast in
   de firmware (`static_ip`), zie `docs/boot-time.md`.
2. `secrets.yaml` aanvullen (zie hierboven), ook in `/config/esphome/secrets.yaml` van de Device
   Builder; daar staan ook de secrets van je andere apparaten, dus aanvullen, niet overschrijven.
3. Oude MQTT-apparaat "Voerautomaat vis" in HA verwijderen vóór het eerste verbinden, anders krijgen
   de nieuwe entiteiten een `_2`-achtervoegsel. Oude package (MQTT-versie) vervangen door de drie
   nieuwe packages; template-sensor `sensor.voerautomaat_vis_bodemtemperatuur` maken (zie de kop
   van `voerautomaat_vis.yaml`).
4. Flashen via USB. Het bord blijft 10 minuten wakker: in HA ESPHome toevoegen op IP met de API-key,
   daarna in de opties van het apparaat "acties uitvoeren" toestaan.
5. Firmware (`firmware/` met `common/` en `components/`) naar `/config/esphome/` kopiëren en in de
   Update Manager auto-update met scope "project" aanzetten.

Bekend gedrag: na een batterijwissel kent het bord de tijd niet. Zonder wifi voert het dan niet
en probeert het opnieuw na 1, 5 en 30 minuten en daarna elk uur. Opdrachten (voer nu) wachten tot
de klok geldig is.


## Te meten aan de visautomaat (vóór de waarden vastliggen)

1. Polariteit van COM (zwart): is het de kathode van de IR-LED en de emitter van de fototransistor
   (gemeenschappelijke massa), of de anode en collector? Diodetest tussen groen en zwart.
2. Voorwaartse spanning van de IR-LED bij ~10 mA (controle van de 180 Ω).
3. Fototransistor met 47 kΩ belasting: spanning op bruin met de spleet open en dicht (komt uit de
   meetrun als `signal_min_mv` / `signal_max_mv`; moet over 1,9 V en onder 0,9 V komen voor de
   Schmitt-trigger).
4. Breedte van de spleet in ms bij de gekozen PWM (de flanktijden staan sinds 2.2.0 in de devicelog,
   regel `Calibration edges`; in HA alleen `gap_ms` en `first_ms`) om `sensor_blank_ms`,
   `stop_on_leave` en `run_on_ms` te kiezen.
5. Loop- en blokkeerstroom van de motor (meetrun), voor `gain` en `stall_ma`.

## Bord en productiebestanden

**4 lagen, 1,6 mm, 45 × 60 mm**, ESP32-C6-WROOM-1-N8, alle onderdelen aan de bovenkant.

| Laag | Inhoud |
|---|---|
| F.Cu (boven) | onderdelen, signalen, motorstroomlus (1,0 mm, kort), GND-pour |
| In1.Cu | **massief GND-vlak**, geen enkel spoor (DRC-regel in `voerautomaat.kicad_dru`) |
| In2.Cu | voedingsvlakken: VBAT links onder de batterij/driver-hoek, +3V3 op de rest |
| B.Cu (onder) | signalen, GND-pour |

Plots per laag: `docs/renders/layer-1-top.png` … `layer-4-bottom.png`, silkscreen
`layer-silk-top.png`; 3D: `board-top.png`, `board-bottom.png`, `board-iso.png` (de schroefklemmen
daarin zijn het Phoenix PT 1,5-3,5-model als benadering; de echte Kefa-klem is 8,8 mm hoog).

Voor de behuizing: hoogste onderdeel zijn de schroefklemmen (8,8 mm boven de print, schroeven
bovenop, dus van boven bereikbaar houden); de draden komen aan de linker- en onderrand naar buiten.
Vias: nergens een boor onder 0,3 mm of een pad onder 0,45 mm (DRC-regel), en geen via op een
SMD-pad behalve in de thermische pads (een kleine no-via-zone over elk pad, die ook de autorouter
respecteert).

Alles is reproduceerbaar met scripts in `hardware/scripts/` (KiCad 10; `KICAD_PY` =
`/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3`):

```sh
cd hardware
python3 scripts/make_footprints.py        # projectfootprints (TI/LRC land patterns, zonder silk)
python3 scripts/gen_schematic.py          # schema + pin-check
$KICAD_PY scripts/gen_board.py            # bord, opbouw, plaatsing, voorgerouteerde motorlus, vlakken
$KICAD_PY scripts/route_board.py          # Freerouting in de sandbox, import, zones vullen (~8 min)
$KICAD_PY scripts/finish_board.py         # GND-stiksel-vias, vias voor losse GND-pads, controle en breedtetabel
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

### Bestellen bij JLCPCB (besteld op 2026-11-30)

Bestanden in `hardware/fab/`: `voerautomaat-gerbers.zip` (4 koperlagen + masker, pasta,
silkscreen, omtrek, boorbestanden), `voerautomaat-bom.csv`, `voerautomaat-cpl.csv`.

Keuzes op de bestelpagina. Bron: de proefupload van 2026-11-30 (gerbers, BOM en CPL één keer
geüpload, offerte en plaatsingsvoorbeeld bekeken, niets in de winkelwagen) en JLCPCB's pagina's,
gelezen op 2026-11-30.

| Keuze | Waarde | Bron / status |
|---|---|---|
| Layers | **4** | ontwerp |
| Dimensions | **45 × 60 mm** (inkeping voor de antenne zit in de omtrek) | ontwerp (5 mm hoger dan eerst, voor de WROOM-module) |
| PCB Thickness | **1,6 mm** | ontwerp |
| Impedance Control / stack-up | **geen eisen; standaardopbouw** (JLC04161H-7628: 7628-prepreg 0,21 mm, kern 1,065 mm, binnenkoper 0,5 oz) | impedance-pagina; het ontwerp gebruikt geen gecontroleerde impedantie |
| Outer / Inner Copper Weight | 1 oz / 0,5 oz (standaard) | ontwerpregels gaan uit van 1 oz buiten; capabilities-pagina: 0,5 oz binnen standaard |
| Via Covering | **Plugged** (bij 4 lagen de standaard; "Tented" is niet te kiezen) | proefupload (met Standard PCBA; met Economic nog niet gezien) |
| Min. via hole / diameter | **0.3mm/(0.4/0.45mm)** (standaardoptie) | proefupload; de optie eronder kost ruim € 30 extra op 5 stuks (kleinere via, verplichte 4-Wire Kelvin Test en TG155). Het bord heeft geen via met een boor onder 0,3 mm of een pad onder 0,45 mm; een DRC-regel in `voerautomaat.kicad_dru` bewaakt dat |
| Surface Finish | **LeadFree HASL** (standaard staat "HASL(with lead)" aan) | proefupload (met Standard); welke afwerking Economic bij 4 lagen toestaat, zegt de capabilities-pagina niet ("limited by specific options"): **niet geverifieerd**, kijk op de bestelpagina |
| Assemblage | **Economic PCBA, alleen bovenkant** | Kan sinds de overstap op de ESP32-C6-WROOM-1-N8 (C5366877): volgens JLCPCB's onderdelenpagina "Economic and Standard" (gezien bij de kostenronde; de MINI was "Standard Only", proefupload). In de onderdelen-API heeft elke BOM-regel `componentProductType` = 0, de MINI had 2 (één datapunt, dus alleen ondersteunend). Economic-grenzen (PCBA-capabilities, 2026-11-30): 2/4/6 lagen, 0,8–1,6 mm dik, enkelzijdig, standaardopbouw, kleinste onderdeel 0402, IC-pitch ≥ 0,4 mm (wij: 0,5 mm DRV8213), paneel 10 × 10 tot 250 × 250 mm (wij: 45 × 60) |
| Randen, fiducials, tooling holes | **niets toevoegen** | PCBA-capabilities: bij Economic "Not necessary" |
| THT-klemmen J1–J4 (KF350) | **laten meesolderen** (Tom: "Ja, JLCPCB soldeert", gold voor de XH-headers; overgenomen voor de schroefklemmen) | PCBA-capabilities: THT ook in Economic ("Single sided placement (SMT/Thru-hole)"); prijs per soldeerpunt pas in de offerte |
| Extended parts | 12 regels: C1, ESD-diodes, D5, J1/J2, J3/J4, J6, U1, U2, U3, U4, U5, Y1. R17 en R22 zijn "Preferred Extended": volgens JLCPCB's PCBA-FAQ geen laadtoeslag in Economic | prijzenpagina (bijgewerkt 22-10-2026): Economic "Feeder Loading $3.07 Extend"; zie de onderdelentabel in het verslag van de kostenronde (`docs/datasheet-notes.md` §15) |
| Röntgen | DRV8213 (WQFN) en TPS7A2633 (WSON) zijn leadless | |

Offerte van de proefupload (5 stuks, MINI-module, XH-headers, Standard PCBA, zonder verzending en
invoerkosten): € 154,54 (print € 7,32, assemblage € 147,22, waarvan onderdelen € 53,27, "feeders
loading" € 48,22 voor 16 extended regels, setup € 23,56, stencil € 7,57, röntgen € 7,55). 

Offerte van de tweede upload op 2026-11-30 (5 stuks, WROOM-module, schroefklemmen, Economic PCBA,
zonder verzending en invoerkosten): **€ 105,70** (print € 7,32, assemblage € 98,38, waarvan
onderdelen € 54,33, "extended components fee" € 28,27, setup € 7,54, stencil € 1,42,
handsoldeerwerk € 3,30, SMT € 1,89, manual assembly € 0,79, nitrogen reflow € 0,83). Alle 36
BOM-regels werden zonder waarschuwing geselecteerd. Kortingsbonnen zijn hier niet in verwerkt.

BOM-import: JLCPCB leest geen reeksen ("R12-R14") en plaatst niets als twee regels hetzelfde
LCSC-nummer hebben; `make_bom.py` en `make_fab.py` schrijven daarom losse aanduidingen en één
regel per LCSC-nummer.

**Verplichte stap vóór betalen:** controleer in het plaatsingsvoorbeeld (DFM/"component
placement" preview) op de bestelpagina van JLCPCB de oriëntatie van: U1 (ESP32-C6-module: antenne
naar de inkeping), U3 (DRV8213, pin 1), U2 (TPS7A2633, pin 1), U4 en U5 (SOT-23-6/-5), Q1, Q2, Q4,
Q5 (SOT-23), D1 (M7, kathodestreep), D5 (BAT54), D3/D4/D6–D10 (ESD, kathode naar het signaal),
D2 (LED), Y1 (kristal), J6 (USB-C, opening naar de rand) en de schroefklemmen J1–J4 (draadopening
naar de printrand). In de tweede upload van 2026-11-30 klopte dat alles: U1 met de antenne boven
de inkeping, U3 en U4 met de correctie van +270°, D1 (M7) met de kathode op pad 1, en de klemmen
met de draadopening naar de rand. Wel lagen de klemmen, de module (3 mm) en de USB-C-connector (1,5 mm) daar verschoven: KiCad
geeft het ankerpunt van de footprint door en JLCPCB plaatst op het midden van de pads.
`make_fab.py` schrijft daarom voor elk onderdeel het midden van de pads in de CPL. In een derde
upload dezelfde dag, bekeken in de 2D-weergave, lag alles op zijn pads. In
`hardware/fab/rotation-corrections.csv` staat per onderdeel welke rotatiecorrectie is toegepast
en welke niet geverifieerd is.

## Bekende beperkingen

- **Motoraanloop op een vermoeide batterij** is niet in hardware afgedekt (geen batterij-Schottky
  meer). De firmware verlaagt de PWM of stopt met `batterij_zwak`; als vangnet volgt een
  brownout-reset waarbij de motor stopt en de klok blijft lopen. Zie docs/power-budget.md §3.
- **Verkeerd aansluiten** (zie "Verkeerd aansluiten"): batterijplus op DRV of COM van J3, of op
  een GND-klem, is niet overleefbaar of niet gegarandeerd; de rest wel volgens analyse (niet getest).
- **Antenne:** het antennedeel van de module hangt over een uitsparing in de print. Houd in de
  behuizing ≥ 15 mm vrij rond de antenne, geen metaal; het overhangende deel is het kwetsbaarste
  stuk van het bord.
- **Layout (autorouter + nabewerking), bekijk dit bij de review:**
  - De motorstroomlus is kort en op de bovenlaag, maar bij de DRV8213 (0,5 mm pitch) loopt hij
    over ~1,5 mm (VBAT) en ~1,9 mm (OUT1/OUT2) met 0,3 mm; breder past niet tussen de pinnen.
  - Vias in de thermische pads van DRV8213, TPS7A2633 en de module zijn open (zoals de datasheets
    tonen); JLCPCB vult ze niet tenzij je dat apart bestelt.
  - Enkele signalen maken een omweg: NFAULT ~72 mm, I2C_SDA ~68 mm, SENS_DRIVE ~57 mm (module
    rechtsboven naar driver, J5 en J3 links en onder). Langzame signalen boven een ononderbroken
    GND-vlak; niet mooi, wel onschuldig. De GND-pours op F.Cu en B.Cu zijn daardoor in stukken; ze
    zijn allemaal met vias aan In1 verbonden (DRC: 0 onverbonden).
  - Een paar sporen van de rechterkolom van de module lopen op F.Cu onder de module door naar
    links (de module heeft daar alleen soldeermasker, en In1 eronder is massief GND).
  - Het VBAT-vlak op In2 hangt maar aan twee vias; de motorstroom loopt in de 1,0 mm-sporen boven.
- **Niet geverifieerd:** LED-polariteit (Kento-tekening), land pattern van de SOT-23-FET's en
  MLCC's (staat niet in die datasheets), rotaties zonder bron (zie rotation-corrections.csv),
  wifi-piekstroom bij 17 dBm, slaapstroom, kristal-startgedrag, antenneprestaties. Alles hiervan
  staat als meetpunt in docs/bringup.md.

## Contact en licentie

Hobbyproject, voor eigen gebruik.
