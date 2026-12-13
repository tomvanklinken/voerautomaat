# Datasheet-notities (M0)

Stand: 2026-11-28. Alles hieronder is uit de datasheet zelf gehaald (pdftotext van de PDF, paginanummers
zijn PDF-pagina's), niet uit het hoofd. Waar de datasheet zwijgt staat **ONBEKEND**.

Gebruikte documenten:

| Onderdeel | Document | Bron |
|---|---|---|
| ESP32-C6-MINI-1 | *ESP32-C6-MINI-1 & MINI-1U Datasheet* v1.5 | espressif.com |
| ESP32-C6 (chip) | *ESP32-C6 Series Datasheet* v1.6 | espressif.com |
| ESP32-C6 ontwerp | *ESP32-C6 Hardware Design Guidelines* (release master) | docs.espressif.com |
| DRV8213 | TI SLVSGV9 (augustus 2023) | ti.com |
| TPS7A25 (vervallen) | TI SBVS372C (december 2022) | ti.com |
| TPS7A26 | TI TPS7A26 datasheet (rev. A) | ti.com |
| HT7833 (vervallen) | Holtek *HT78XX Series* Rev. 1.00 + LCSC-attributen C50936 | datasheets.com, LCSC |
| Kristal | Citizen CM315D | LCSC C182057 |
| AO3401A | AOS AO3401A | LCSC C15127 |
| 2N7002 | CJ 2N7002 | LCSC C8545 |
| CESD7V0D5 | CJ CESD7V0D5 | LCSC C2991976 |
| LBAT54HT1G | LRC LBAT54HT1G | LCSC C12744 |
| S1M | MDD S1M | LCSC C64915 |
| ESPHome | broncode ESPHome 2026.10.1 (lokaal geïnstalleerd) + esphome.io | |
| ESP-IDF | ESP-IDF 5.5.6 (de versie die ESPHome 2026.10.1 standaard gebruikt) | lokale checkout |

## 1. ESP32-C6-MINI-1-N4

| Wat | Waarde | Bron |
|---|---|---|
| Voeding VDD33 | 3,0–3,6 V (typ 3,3), abs. max 3,6 V | module p.26, tabel 6-1/6-2 |
| Stroom die de voeding moet kunnen leveren | ≥ 0,5 A | module p.26, tabel 6-2 |
| Deep sleep | 7 µA typ ("RTC timer and LP memory are powered on"), geen max opgegeven | module p.28, tabel 6-8 |
| Extra slaapstroom met 32 kHz-kristal | ~1 µA ("slightly higher (by 1 µA)") | ESP-IDF docs `system_time.rst` |
| EN | hoog = aan, niet laten zweven | module p.11, tabel 3-1 |
| EN-RC | 10 kΩ + 1 µF aanbevolen | HDG §Power-up/CHIP_PU |
| Wekken uit deep sleep | alleen LP-GPIO 0–7 (`SOC_GPIO_DEEP_SLEEP_WAKE_VALID_GPIO_MASK` = BIT0..BIT7) | IDF `soc_caps.h` (esp32c6) |
| ADC | ADC1_CH0..CH6 = GPIO0..GPIO6. **GPIO7 heeft geen ADC.** | module p.11, HDG tabel 7 |
| ADC-bereik | ATTEN0 0–1,0 V ±12 mV; ATTEN1 0–1,3 V; ATTEN2 0–1,9 V ±23 mV; ATTEN3 0–3,3 V ±40 mV | HDG §ADC |
| Strapping | GPIO8, GPIO9, GPIO15, MTMS (GPIO4), MTDI (GPIO5) | module p.12, tabel 4-1 |
| Bootmode | GPIO9 = 1 → SPI-boot; GPIO8 = 1 en GPIO9 = 0 → download; GPIO8 = 0 en GPIO9 = 0 ongeldig. GPIO8 zweeft standaard, dus externe pull-up nodig | module p.13, tabel 4-3; HDG tabel 4 |
| GPIO15 | alleen JTAG-bronkeuze, en alleen als eFuse `JTAG_SEL_ENABLE` gebrand is (standaard niet) | module p.15, tabel 4-7 |
| MTMS/MTDI | alleen SDIO-klokflank, irrelevant zonder SDIO-slave | module p.14, tabel 4-4 |
| 32 kHz-kristal | GPIO0 = XTAL_32K_P, GPIO1 = XTAL_32K_N | module p.11, tabel 3-1 |
| USB | GPIO12 = D−, GPIO13 = D+; serie-R 22/33 Ω reserveren | module p.11; HDG §USB |
| **Pinnen op de module** | IO0–9, IO12–15, IO18–23, TXD0 (GPIO16), RXD0 (GPIO17). **GPIO10 en GPIO11 zijn niet uitgevoerd** (pinnen 4, 7, 21, 32–35 zijn NC) | module p.10–11, fig. 3-1, tabel 3-1 |
| **Pull-ups bij reset** | GPIO18–23 (SDIO-pinnen) hebben een **interne pull-up tijdens reset**; GPIO9 pull-up; GPIO6 (MTCK) en GPIO16/17 pull-up ná reset. GPIO2–5, 7, 8, 14, 15 hebben geen pull | chip p.80, tabel 7-2 (QFN32); HDG tabel 6 |
| Deep-sleep-besturing van pinnen | alleen VDDPST1-pinnen (GPIO0–7); hold van losse digitale pinnen in deep sleep wordt wel ondersteund (`SOC_GPIO_SUPPORT_HOLD_SINGLE_IO_IN_DSLP = 1`) | HDG §GPIO; IDF `soc_caps.h` |
| Brownout | niveaus 2,51 / 2,64 / 2,76 / 2,92 / 3,10 / 3,27 V, standaard 2,51 V (`ESP_BROWNOUT_DET_LVL_SEL_7`), "estimates" | IDF `esp_hw_support/power_supply/port/esp32c6/Kconfig.power` |

Gevolgen voor het ontwerp (zie §8):

- **GPIO10 bestaat niet op de module.** Het plan gebruikte GPIO10 voor de geschakelde pull-up.
- **GPIO18/19/20 krijgen bij reset een interne pull-up.** Met 100 kΩ pull-down komt IN1/IN2 dan op
  ~2,2 V, boven VIH = 1,45 V van de driver. IN1/IN2 en de driver-voeding mogen dus niet op GPIO18–23.
- GPIO8 krijgt 10 kΩ pull-up (anders is download-mode niet betrouwbaar), de status-LED hangt
  actief-laag aan dezelfde pin.

## 2. 32,768 kHz-kristal Citizen CM315D32768DZFT (C182057)

| Wat | Waarde | Bron |
|---|---|---|
| Codering | D = ±20 ppm, Z = standaard, F = CL 12,5 pF, T = tape | datasheet p.1 "Part numbering" |
| ESR | 70 kΩ max | datasheet p.1 |
| Drive level | 1 µW max | datasheet p.1 |
| Eis Espressif | ESR ≤ 70 kΩ, load-caps volgens kristalspec, parallel-R 5–10 MΩ meestal niet nodig | HDG §RTC Clock Source (PDF p.12) |

Load-caps: C = 2 × (CL − Cstray) = 2 × (12,5 − ~3) ≈ 19 pF → **18 pF C0G** (C1647). Cstray is een
aanname; bij bring-up de frequentie meten (§8 risico's). ±20 ppm = 1,7 s/dag, ruim binnen E8.

ESP-IDF 5.5.6: Kconfig-keuze `RTC_CLK_SRC` met optie **`CONFIG_RTC_CLK_SRC_EXT_CRYS`**
(`esp_hw_support/port/esp32c6/Kconfig.rtc`), `RTC_CLK_CAL_CYCLES` dan standaard 3000. Start het kristal
niet, dan valt de IDF terug op de interne RC ("If the crystal could not start, it will be switched to
internal RC"). De firmware meldt de actieve klokbron als diagnostiek.

## 3. DRV8213 (TI SLVSGV9)

Het plan klopte op meerdere punten niet:

| Plan zei | Datasheet zegt | Bron |
|---|---|---|
| nSLEEP-pin, pull-down erop | **Er is geen nSLEEP-pin** op RTE of DSG. Auto-sleep na tAUTOSLEEP = 0,75–1,05 ms (RTE) met IN1 = IN2 = 0 | p.3–4 tabel 6-1; p.6 |
| "slaapstroom in de nA's" | RTE: IVMQ 10/20 nA (typ/max), IVCCQ 6/12 nA, bij VM = 5 V, VCC = 3,3 V, 27 °C | p.6 |
| 1,65–11 V | DSG: VM 1,65–11 V. **RTE: VM 0–11 V, aparte VCC 1,65–5,5 V** (UVLO op VCC) | p.5 §7.3 |
| GAINSEL: alleen versterking | GAINSEL verandert ook **RDS(on) van de low-side FET en de OCP-grens** | p.15 tabel 8-3 |
| 0–2 V op de ADC | IPROPI is nauwkeurig tot min(VM − 1,25 V, 3,3 V); VREF ≤ min(3,3 V, VM − 1,25 V) | p.6 §7.3; p.16 |

Pinnen RTE (WQFN-16, 3×3): 1 IPROPI, 2 VCC, 3 nSTALL, 4 nFAULT, 5 VM, 6 OUT1, 7 PGND, 8 OUT2, 9 GND,
10 TINRUSH, 11 SMODE, 12 IN2, 13 IN1, 14 GAINSEL, 15 IMODE, 16 VREF, + thermal pad (p.3, fig. 6-2).
DSG (WSON-8): VM, OUT1, OUT2, GND, IN2, IN1, GAINSEL, IPROPI. DSG heeft geen VCC, nFAULT, nSTALL,
VREF (intern 510 mV), IMODE, SMODE, TINRUSH.

| Parameter | Waarde | Bron |
|---|---|---|
| GAINSEL Low | AIPROPI 205 µA/A, bereik 350 mA–2 A, RDS(on) LS 120 mΩ, OCP ≥ 4 A | p.15 tabel 8-3 |
| GAINSEL Hi-Z | 1050 µA/A, 60–350 mA, 460 mΩ, OCP ≥ 0,8 A | idem |
| GAINSEL High | 4900 µA/A, 10–60 mA, 2100 mΩ, OCP ≥ 0,16 A | idem |
| Nauwkeurigheid | ±6 % in elk bereik | p.7 |
| Tri-level-ingang | laag ≤ 0,4 V, Hi-Z 0,75–1,05 V, hoog ≥ 1,45 V; intern 83 kΩ naar GND en 10,5 µA naar VCC | p.7 |
| IN1/IN2 | interne pull-down 200 kΩ, VIH 1,45 V, VIL 0,4 V | p.6–7 |
| Brugtabel | 00 coast (→ sleep), 01 achteruit, 10 vooruit, 11 rem | p.14 tabel 8-2 |
| Stroomregeling | ITRIP × AIPROPI = VREF / RIPROPI; tOFF 20 µs; IMODE Low = uit, High = altijd aan, Hi-Z = alleen tijdens tINRUSH | p.17 vgl. 3, tabel 8-4 |
| VREF | intern 510 mV bij DSG, of bij RTE met **SMODE open** | p.17 |
| Stall-detectie (alleen RTE) | nSTALL naar GND = uit (TINRUSH dan laten zweven); nSTALL-stand wordt bij power-up gelatcht | p.18 tabel 8-5 |
| VCC-bypass | 0,1 µF | p.13 tabel 8-1 |
| VM-bypass | 0,1 µF + bulk | p.13 |
| Ingangen vóór voeding | "The input pins can be powered before VM or VCC are applied." | p.14 |

Keuzes in dit ontwerp (RTE):

- **VCC uit een GPIO** (geschakelde 3V3, `SW3V3`, GPIO14 op de MINI, GPIO10 op de WROOM (§14), + 100 kΩ pull-down). In deep sleep, tijdens
  reset en bij een crash is VCC = 0 → UVLO → uitgangen Hi-Z. De tri-level-biasstromen (10,5 µA
  pull-up, 83 kΩ pull-down) zitten aan VCC; de datasheet zegt niet of die in sleep uit zijn. Met VCC
  uit doet dat er niet meer toe. Dit vervangt de "nSLEEP-pull-down" uit het plan.
- **IMODE op GPIO18** met 10 kΩ pull-up naar `SW3V3` (na review; eerst vast aan `SW3V3`). Zwevende
  pin = High = stroomregeling altijd aan; laag = uit. Ook Hi-Z zou met nSTALL = GND "regulation at
  all times" geven (tabel 8-4), de pull-up maakt het eenduidig. 10 kΩ tegen de interne 83 kΩ geeft
  ≈ 2,9 V (> 1,45 V). In slaap zweeft GPIO18 en is `SW3V3` 0 V: 0 µA.
- **Gelatcht of live?** De datasheet zegt alleen van nSTALL dat de stand "is latched at power-up"
  (p.18). Over GAINSEL en IMODE staat er niets; ook niet of ze tijdens bedrijf mogen wisselen.
  **ONBEKEND.** De firmware zet beide vóór `SW3V3` (driver-VCC) aan gaat en verandert ze niet terwijl
  de motor loopt; dan werkt het in beide gevallen. **SMODE aan GND**, zodat de VREF-pin gebruikt wordt (open zou 510 mV intern kiezen).
- **nSTALL aan GND**: hardware-stalldetectie uit, TINRUSH open. De firmware detecteert vastlopen op de
  IPROPI-meting met een per apparaat instelbare drempel; de hardwaredrempel zou aan dezelfde VREF
  hangen als de klem en de stroomregeling.
- **nFAULT**: 10 kΩ pull-up naar `SW3V3`, naar GPIO20 (pull-up bij reset is daar onschuldig).
- **VREF = 1,18 V** uit 180 k/100 k op `SW3V3`. Reden: bij 3 lege cellen is VM ~2,7 V en dan mag VREF
  ≤ 1,45 V. **RIPROPI = 3,6 kΩ**: volle schaal (1,1 V op de ADC):
  - Low: 1,1 V / (3,6 kΩ × 205 µA/A) = **1,49 A**; ITRIP = 1,18 / (3,6 k × 205 µ) = 1,60 A
  - Hi-Z: **291 mA**; ITRIP 312 mA
  - High: **62 mA**; ITRIP 67 mA

  De volle schaal valt in elke stand op de bovenkant van het aanbevolen bereik van TI. ADC met
  ATTEN1/2 (0–1,3 / 1,9 V). 10 nF op IPROPI bij de driver (p.17).
- **GAINSEL op GPIO15**: laag, hoog, of ingang (= Hi-Z). Firmware kiest het bereik; een meetrun begint
  op Low (OCP 4 A).

### 3.1 nFAULT (nagelezen 2026-12-13 voor V30, SLVSGV9)

- **nFAULT gaat laag bij precies drie condities**: OCP, TSD en VCC-UVLO. Alle drie herstellen vanzelf,
  er wordt niets gelatcht (§8.4.4 p.22, tabel 8-9 p.24). Na OCP gaan alle FET's uit en probeert de chip
  het opnieuw na tRETRY 1,5 ms typ (p.8, fig. 8-11).
- **Stroomregeling (ITRIP-choppen) en stall zijn geen nFAULT-condities.** Choppen is een remperiode van
  tOFF 20 µs (§8.4.2.2 p.17); stall gaat via nSTALL (bij ons aan GND, dus uit). OCP gebruikt de
  stroommeting niet (§8.4.4.1) en staat dus los van VREF/IPROPI.
- **De RTE heeft geen VM-UVLO** (§8.1 p.11, §8.4.4.3 p.22, tabel 8-7 p.23): een zakkende batterij
  (6,0 → 5,1 V onder last) geeft geen nFAULT. VCC-UVLO: stijgend ≤ 1,65 V, dalend ≥ 1,30 V,
  hysterese 150 mV, deglitch 10 µs (p.8).
- **OCP**: per FET (hoog en laag), ook bij remmen en bij schakelflanken; deglitch tOCP 4,2 µs typ.
  IOCP alleen als minimum: Hi-Z ≥ 0,8 A (p.8, tabel 8-3).
- **Stil in de datasheet**: hoe nFAULT zich gedraagt terwijl VCC opkomt (onder UVLO hoort hij laag te
  zijn; wanneer hij precies loslaat staat er niet), en of OCP door korte pieken bij remmen of PWM-flanken
  kan afgaan. tWAKE is ≤ 250 µs na de eerste IN-flank (p.6, §8.5.1).
- Facts ook in `~/Dev/pcb-toolkit/parts/C31829946.json` (draft).

Gevolg voor V30: `driver_fout` is óf een echte OCP door een korte piek (> 0,8 A, > 4 µs; de ADC ziet die
niet), óf de firmware leest nFAULT terwijl de driver nog opstart (eerste lus, 2 ms na `SW3V3`), óf
een dip van `SW3V3` onder 1,3 V (onwaarschijnlijk). Nog niet uitgezocht welke.

## 4. LDO: HT7833 vervalt, eerst TPS7A2533, na review TPS7A2633

**Na review vervangen door de TPS7A2633DRVR** (C2876256, 1477 op voorraad). Reden: de module vraagt
een voeding van ≥ 0,5 A (tabel 6-2) en zendt pieken tot 382 mA (tabel 6-4, 802.11b @ 20,5 dBm);
de TPS7A25 begrenst al vanaf 325 mA. Gecontroleerd in de TPS7A26-datasheet:

| Wat | TPS7A2633 | Bron |
|---|---|---|
| IOUT | 0–500 mA | p.4, aanbevolen bedrijf |
| Stroomgrens ICL (VOUT = 0,9 × nom) | 525 min / 717 typ / 970 max mA | p.5 |
| Dropout | 92/145 mV @ 100 mA; 173/280 mV @ 250 mA; 355/590 mV @ 500 mA (typ/max) | p.5 |
| IGND | 2 typ / 4,5 max µA @ 0 mA; 15 µA typ @ 1 mA | p.5 |
| Shutdown | 325/600 nA | p.5 |
| VIN | 2,4–18 V (abs. max 20 V) | p.4 |
| UVLO vallend | 2,09 V typ | p.5 |
| CIN / COUT | ≥ 1 µF / 1–100 µF | p.4 |
| Overshoot-pulldown | 100 µA in serie met 5,5 kΩ, > 60 mV boven nominaal | p.15 |
| Pinnen (vast) | 1 OUT, 2 NC, 3 PG, 4 EN, 5 GND, pad; NC en PG mogen zweven, "better thermal performance" aan GND | p.3 |
| Behuizing | DRV0006A, WSON-6 2 × 2 mm, pad 1 × 1,6 mm (zelfde footprint als TPS7A25) | pakkettekening |
| RθJA | 73,3 °C/W | p.4 |

Wat ervoor is ingeleverd: niets wezenlijks; dropout bij 100 mA is gelijk, Iq gelijk. Bij 382 mA en
3,6 V in dissipeert hij ≈ 0,1 W (≈ 7 °C stijging), kortstondig.

Oorspronkelijke keuze (blijft ter referentie):

HT7833 volgens Holtek Rev. 1.00 (p.2–3): abs. max 8,5 V, bedrijf VIN ≤ 8 V, Iq 5 µA typ / 7 µA max
(in de PDF staat door een fontfout "mA"; LCSC noemt 7 µA standby), dropout 360/500 mV bij 500 mA,
caps 1 µF in / 2,2 µF uit. Het plan zei 8,5 V max (dat is de abs. max) en Iq ~4 µA (fout, 5–7 µA).
Hij valt af door de nieuwe eis (3 cellen, zie §8): met een Schottky ervoor lag de grens rond 3,55 V.

TPS7A2533DRVR (C2867820, WSON-6 2×2, 3470 op voorraad):

| Wat | Waarde | Bron |
|---|---|---|
| VIN | 2,4–18 V (abs. max 20 V); vaste versie VOUT abs. max 5,5 V | p.5 §6.1, §6.3 |
| Iq (IGND, IOUT = 0) | 2 µA typ, 4,5 µA max; 15 µA typ bij 1 mA | p.6 |
| Shutdown | 325/600 nA | p.6 |
| Dropout (VIN = 0,97 × VOUT) | 64/105 mV @ 50 mA; 120/180 mV @ 150 mA; 210/340 mV @ 300 mA (typ/max) | p.6 |
| Stroomgrens | 325 mA min, 510 typ | p.6 |
| UVLO | 2,09 V vallend typ | p.6 |
| Caps | CIN ≥ 1 µF; COUT 1–100 µF (2,2 typ) | p.5 §6.3 |
| Overshoot-pulldown | 100 µA sink zodra VOUT > nominaal + 60 mV | p.16 §8.3.7 |
| Terugstroom | via body-diode, niet begrensd; externe bescherming bij terugvoeding | p.18 §9.1.4 |
| Pinnen (vast) | 1 OUT, 2 NC, 3 PG, 4 EN, 5 GND, 6 IN, + pad | p.3 |

EN aan IN (niet laten zweven), PG niet aangesloten (zou een pull-up kosten). COUT totaal ≤ 100 µF:
het plan wilde 100 + 22 µF op 3V3, dat mag niet. Nu 47 + 22 + 0,1 µF.

## 5. Vermogenspad-onderdelen

| Onderdeel | Gegeven | Bron |
|---|---|---|
| AO3401A | RDS(on) < 85 mΩ @ VGS −2,5 V (60 typ), < 60 mΩ @ −4,5 V; VGS(th) −0,5…−1,3 V; VGS ±12 V; IDSS ≤ 1 µA @ −30 V | LCSC C15127 p.1–2 |
| 2N7002 | VGS(th) 1–2,5 V; IDSS ≤ 80 nA @ 60 V | LCSC C8545 |
| S1M | IR ≤ 5 µA @ 1000 V (25 °C); VF ≤ 1,1 V @ 1 A | LCSC C64915 |
| LBAT54HT1G | IR 0,5/2 µA @ 25 V | LCSC C12744 |
| CESD7V0D5 | VRWM 7 V, IR ≤ 30 nA @ 7 V, VC 15,1 V @ 10 A, IEC 61000-4-2 niveau 4 | LCSC C2991976 |

## 6. ESPHome 2026.10.1 / ESP-IDF 5.5.6

Gecontroleerd in de geïnstalleerde broncode (`/opt/homebrew/Cellar/esphome/2026.10.1`) en de
IDF-checkout die ESPHome downloadt (IDF 5.5.6, platform 55.3.312).

| Vraag | Antwoord | Bron |
|---|---|---|
| Deep sleep op C6 | ja; timer, `wakeup_pin` (via `esp_deep_sleep_enable_gpio_wakeup`) en `esp32_ext1_wakeup` | `deep_sleep_esp32.cpp`, featuretabel bovenin |
| Geldige wekpinnen C6 | 0–7 | `deep_sleep/__init__.py`, `WAKEUP_PINS[VARIANT_ESP32C6]` |
| ext1-modes op C6 | `ANY_LOW` en `ANY_HIGH` (`ALL_LOW` alleen ESP32) | idem, `_validate_ex1_wakeup_mode`; esphome.io |
| 32 kHz-kristal | `esp32: framework: sdkconfig_options: CONFIG_RTC_CLK_SRC_EXT_CRYS: y` | IDF Kconfig.rtc |
| Tijd over deep sleep | ja: de IDF houdt de systeemtijd bij met de RTC-timer "across any resets (with the exception of power-on resets)"; standaard `LIBC_TIME_SYSCALL_USE_RTC_HRT`. ESPHome leest `::time()`, dus geen nieuwe sync nodig. Na batterijwissel (power-on reset) is de tijd weg | IDF `system_time.rst`, `newlib/Kconfig` |
| SNTP | ESPHome-`sntp` start `esp_sntp_init()` in `setup()`, los van wifi. De firmware gebruikt daarom niet het `sntp`-platform maar start SNTP zelf zodra wifi verbonden is | `sntp_component.cpp` |
| MQTT op ESP-IDF | ja (`esp-mqtt` via `add_idf_component`) | `mqtt/__init__.py` |
| `ota: platform: http_request` | ja; actie `ota.http_request.flash` met `url`, `md5` of `md5_url`, optioneel `username`/`password` | `http_request/ota/__init__.py` |
| `wifi: enable_on_boot` | ja, standaard true | `wifi/__init__.py` r.552 |
| Brownout-niveau | standaard 2,51 V | IDF Kconfig.power |

## 7. JLCPCB-voorraad (2026-11-28, API `selectSmtComponentList`)

Zie `hardware/bom.csv` voor de volledige lijst; kerncijfers: ESP32-C6-MINI-1-N4 5843,
DRV8213RTER 251 (≥ 20 → beslisregel kiest de DRV8213RTER), TPS7A2533DRVR 3470, kristal 8194,
AO3401A 855 491, B2B-XH-A 423 067, B3B-XH-A (C144394) 67 568.

## 8. Correcties op het plan (samenvatting)

| # | Was | Wordt | Waarom |
|---|---|---|---|
| 1 | nSLEEP op GPIO20 met pull-down | geen nSLEEP; driver-VCC uit GPIO14 (`SW3V3`) met 100 kΩ pull-down | DRV8213 heeft geen nSLEEP; VCC uit = driver gegarandeerd uit |
| 2 | IN1/IN2 op GPIO18/19 | GPIO4/7 | GPIO18–23 hebben een pull-up tijdens reset; GPIO5 is nodig als ADC voor de sensor |
| 3 | Geschakelde pull-up op GPIO10 | GPIO14 | GPIO10 niet uitgevoerd op de module |
| 4 | nSTALL/nFAULT op GPIO21 | nFAULT op GPIO20, nSTALL naar GND | stall in firmware; nSTALL apart zou een permanente pull-up vragen |
| 5 | Status-LED op GPIO14 | GPIO8, actief laag + 10 kΩ pull-up | GPIO8 heeft een pull-up nodig voor download-mode |
| 6 | AUX1/AUX2 op GPIO4/5 | geen AUX meer; GPIO18 = IMODE, GPIO19 = sensorbias, GPIO21 = DRIVE, GPIO17 = sensorflanken | universele rotatiesensoringang, IMODE op GPIO |
| 7 | HT7833 + 2 Schottky's | P-FET-ompoolbeveiliging + P-FET-vermogenspad (gate aan VBUS) + TPS7A2533; USB via S1M | eis 3 cellen; HT7833-cijfers waren ook fout |
| 8 | Deler ≤ 1 µA permanent | laagohmige deler (100 k/47 k) achter een P-FET-schakelaar | snelle meting voor de batterijbewaking tijdens het motorlopen, 0 µA in slaap |
| 9 | IPROPI 0–2 V | 0–1,1 V, VREF 1,18 V | VREF ≤ VM − 1,25 V bij 3 lege cellen |
| 10 | 100 + 22 µF op 3V3 | 47 + 22 µF | TPS7A25/26 COUT ≤ 100 µF |
| 15 | TPS7A2533 (300 mA) | TPS7A2633 (500 mA, ICL ≥ 525 mA) | module vraagt ≥ 0,5 A, TX-pieken 382 mA (review) |
| 16 | IMODE vast aan `SW3V3` | IMODE op GPIO18 + 10 kΩ pull-up, firmware `current_limit` | regeling niet aan het meetbereik vastknopen (review); AUX1 vervalt |
| 11 | Kristal-caps "volgens HDG" | 18 pF C0G | CL 12,5 pF van C182057 |
| 12 | 2-polige ingangen | XH-3 met serie-R en ESD-diode | wens eigenaar, verwisselbestendig |
| 13 | Microswitch-ingang | universele sensoringang DRIVE / SIGNAL / COM met Schmitt-trigger | vis heeft een IR-spleetsensor |
| 14 | USB-C SHOU HAN C2765186 | HRO TYPE-C-31-M-12 (C165948, 391 044 op voorraad) | KiCad heeft daar een geverifieerde footprint voor |

## 9. Rotatiesensor en connectoren (na M0 toegevoegd)

| Onderdeel | Gegeven | Bron |
|---|---|---|
| ESP32-C6 GPIO-stroom | IOH 40 mA (VOH ≥ 2,64 V, drive 3), IOL 28 mA | chip p.65, DC-karakteristiek |
| SN74LVC1G17 (C7394021, UMW) | VT+ 1,48–1,92 V, VT− 0,89–1,2 V, hysterese 0,51–0,83 V bij VCC 3 V; ingang tot 6,5 V abs. max, ook zonder VCC (Ioff ≤ ±10 µA); ICC ≤ 10 µA; DBV: 1 NC, 2 A, 3 GND, 4 Y, 5 VCC | TI SCES351Y p.3, 4, 6 |
| JST XH header B2B/B3B-XH-A | 2,5 mm, 3 A (AWG 22), draad AWG 30–22 | JST XH (LCSC C158012) |
| Behuizing XHP-2 / XHP-3 | LCSC C144401 / C144402 | JST XH |
| Contact SXH-001T-P0.6 | AWG 28–22 (0,08–0,33 mm²), isolatie Ø 0,9–1,9 mm; LCSC C140573 | JST XH |
| Contact SXH-002T-P0.6 | AWG 30–26 (0,05–0,13 mm²), isolatie Ø 0,9–1,3 mm; LCSC C495681 | JST XH |

DRIVE-weerstand: IR-LED VF ≈ 1,2–1,5 V (aanname, niet gemeten): (3,3 − ~0,3 − 1,3) V / 180 Ω ≈
9 mA, ruim onder IOH/IOL. Met JP1 gesloten levert DRIVE direct de GPIO-spanning (hall-sensor ≤ ~10 mA).

## 10. Gereedschap

- **easyeda2kicad werkte niet**: de EasyEDA-API (`easyeda.com/api/products/<LCSC>/components`)
  antwoordt met HTTP 403 (CloudFront). Er is niet geprobeerd dat te omzeilen. Symbolen en
  footprints komen daarom uit de KiCad 10-standaardbibliotheken (footprints gekozen op de
  TI-pakkettekeningen: DRV8213 RTE0016C met pad 1,68 × 1,68 mm, TPS7A25/26 DRV0006A met pad 1 × 1,6 mm),
  plus twee eigen symbolen (DRV8213RTE, TPS7A2633DRV) die het script genereert. **Vóór de layout (M3)
  moeten de footprints naast de LCSC-footprints gelegd worden**, of easyeda2kicad opnieuw proberen.
- De host-tests draaien met Apple clang 21; de Command Line Tools op deze Mac hebben een onvolledige
  `usr/include/c++/v1`. `firmware/tests/run_tests.sh` gebruikt dan de libc++-headers uit de SDK.

## 11. Freerouting 2.6.0 en netwerkverkeer (2026-11-30)

Uit de bytecode van `freerouting-2.6.0.jar` (javap, `app.freerouting.Freerouting.main`):

- Bij elke start, vóór het verwerken van `--help`, worden de instellingen geladen,
  `AnalyticsBootstrap.initialize` aangeroepen (bij standaardinstellingen: `identify` en
  "Application Started" naar `api.freerouting.app/v1/analytics/*` of `api.segment.io/v1/*`) en een
  `version-checker`-thread gestart (`GET https://api.github.com/repos/freerouting/freerouting/releases/latest`).
- Analytics staat uit met `usage_and_diagnostic_data.disable_analytics = true` of
  `profile.allow_telemetry = false`. De versiecheck heeft **geen** instelling.
- Daarom draait Freerouting alleen via `hardware/scripts/run_freerouting.sh`, in de macOS-sandbox
  `hardware/scripts/no-network.sb` (`(deny network*)`, ook localhost). Het script controleert de
  blokkade eerst met curl naar `api.github.com` en `1.1.1.1` en weigert anders te starten.
- Eén `--help`-aanroep is vóór deze maatregel gedaan (2026-11-30 14:34) en heeft vermoedelijk de
  analytics-gebeurtenissen en de versiecheck verstuurd (geen ontwerpdata).

## 12. JLCPCB-regels voor 4 lagen (gelezen 2026-11-30)

Bron: jlcpcb.com/capabilities/pcb-capabilities (geen updatedatum, alleen "© 2026"), kolom
meerlaags, 1 oz buitenkoper. Vastgelegd in `hardware/voerautomaat.kicad_pro` en
`hardware/voerautomaat.kicad_dru` (gegenereerd door `gen_board.py`).

| Regel | Waarde | In het bord |
|---|---|---|
| Spoor/afstand buitenlagen | 0,09 / 0,09 mm (2-laags: 0,10) | DRC-minimum 0,09; net classes 0,2 / 0,15 mm en breder |
| Spoor/afstand binnenlagen | **niet apart vermeld** | niet nodig: geen sporen op In1/In2 |
| Via | boor ≥ 0,15 mm, diameter ≥ 0,25 mm (0,2 mm boor aanbevolen) | **eigen grens 0,3 mm boor / 0,45 mm pad** (DRC-regel): de standaardoptie in de offerte is "0.3mm/(0.4/0.45mm)", kleiner kost extra (proefupload 2026-11-30). 0,6/0,3 standaard, 0,8/0,4 in de motorlus, 0,5/0,3 waar een via uit een pad moest |
| PTH-ring (1 oz) | ≥ 0,15 mm, 0,20 aanbevolen (2-laags: 0,18) | custom regel 0,15 |
| Koper tot freesrand | ≥ 0,2 mm | 0,2 |
| Gat tot gat | via 0,2 mm, padgat 0,45 mm | 0,2 / custom regel 0,45 |
| Viagat tot spoor | 0,2 mm | `min_hole_clearance` 0,2 |
| Binnenlaag: viagat tot koper | 0,2 mm | custom regel |
| Binnenlaag: PTH-gat tot koper | 0,3 mm | custom regel; vlakken op In1/In2 hebben 0,3 mm clearance |
| Binnenkoper | 0,5 / 1 / 2 oz, standaard 0,5 oz | 0,5 oz (15,2 µm in de opbouw) |

Opbouw (jlcpcb.com/impedance, "No requirement" = JLC04161H-7628, zelfde lagen): 35 µm Cu /
7628-prepreg 0,2104 mm (εr 4,4) / kern 1,065 mm (εr 4,6) met 15,2 µm Cu aan beide kanten /
7628-prepreg 0,2104 mm / 35 µm Cu, samen ≈ 1,59 mm. De pagina zegt niet welke opbouw standaard
of gratis is; de PCBA-pagina zegt voor Economic "Standard stack-up only".

PCBA: de ESP32-C6-MINI-1-N4 is "Standard Only" (proefupload), dus Standard PCBA; Standard vereist
randen en fiducials, die JLCPCB zelf op de randen zet (zie README). Ter vergelijking, de
capabilities-pagina (jlcpcb.com/capabilities/pcb-assembly-capabilities): Economic 2/4/6 lagen, 0,8–1,6 mm,
enkelzijdig, THT mogelijk, min. 0402, min. IC-pitch 0,4 mm, geen randen of fiducials nodig;
afwerking en kleur "limited by specific options" (niet per laagaantal uitgesplitst).

## 13. Schroefklemmen Kefa KF350-3.5 (gelezen 2026-11-30)

Bron: Kefa-tekening KF350-3.50 rev. A (21.03.13), de LCSC-datasheet van C474892 (2P) en C474893
(3P); beide verwijzen naar dezelfde PDF. Voorraad JLCPCB 2026-11-30: 16 875 (2P), 8 327 (3P).

| Gegeven | Waarde |
|---|---|
| Pitch | 3,50 ± 0,03 mm |
| PCB-gat | Ø 1,00 +0,10/0 mm (tabel: 1,0); pen Ø 0,80, 3,4 mm lang |
| Lichaam | P × 3,5 mm lang (+0,45 mm nok), 6,90 mm diep, 8,80 mm hoog |
| Penrij | 3,50 mm van de achterkant, dus 3,40 mm van de draadopening |
| Draadopening / schroef | draad van de zijkant (vooraanzicht toont de openingen), schroeven bovenop |
| Draad | AWG 24–18, max. 0,75 mm² (massief/soepel); striplengte 4,5–5,0 mm |
| Schroef | M2,0, max. 0,2 N·m |
| Stroom / spanning | UL 300 V / 7 A (groep B); IEC 160–320 V / 10 A |
| Pin 1 | niet genummerd in de tekening; het gat met het kruis in "PCB LAYOUT" (links, gezien vanaf de draadopening) is als klem 1 genomen |

Eerder bekeken en verworpen: KF2EDGR-3.5 (afneembaar, liggend; gat Ø 1,40, 9,20 diep, 7,00 hoog,
stekker KF2EDGK-3.5 steekt 9,05 mm uit, AWG 28–16, schroef M2/0,2 N·m), omdat de losse stekkers niet
in dezelfde JLCPCB-order kunnen.

## 14. ESP32-C6-WROOM-1-N8 (kostenronde, 2026-11-30)

Bron: *ESP32-C6-WROOM-1 & WROOM-1U Datasheet* v1.4 (Espressif, PDF van 2025-12-10), en voor de
reset-toestand van de pinnen *ESP32-C6 Series Datasheet* v1.6 tabel 2-4 (QFN40; de WROOM bevat
de ESP32-C6 in QFN40, zie het moduleschema in hoofdstuk 8). Voorraad JLCPCB 2026-11-30: 2098.

| Wat | Waarde | Bron |
|---|---|---|
| Afmeting | 18,0 × 25,5 × 3,1 mm; antennegebied = bovenste 6 mm | p.3 tabel 1-1; fig. 11-1 |
| Flash | N8 = 8 MB quad-SPI (ESPHome `flash_size: 8MB`) | p.3 tabel 1-1 |
| Voeding | VDD33 3,0–3,6 V, abs. max 3,6 V | tabel 6-1/6-2 |
| Deep sleep | 7 µA typ (zelfde als de MINI) | tabel 6-8 |
| Pinnen | 1 GND, 2 3V3, 3 EN, 4 IO4, 5 IO5, 6 IO6, 7 IO7, 8 IO0/XTAL_32K_P, 9 IO1/XTAL_32K_N, 10 IO8, 11 IO10, 12 IO11, 13 IO12/USB_D−, 14 IO13/USB_D+, 15 IO9, 16–21 IO18–23, 22 NC, 23 IO15, 24 RXD0/GPIO17, 25 TXD0/GPIO16, 26 IO3, 27 IO2, 28 GND, 29 EPAD | tabel 3-1 |
| **Niet uitgevoerd** | **GPIO14** (de MINI miste GPIO10/11) | tabel 3-1 |
| Strapping | GPIO8, GPIO9, GPIO15, MTMS (GPIO4), MTDI (GPIO5); zelfde chip, zelfde regels als §1 | hoofdstuk 4 |
| GPIO10 bij reset | geen pull ("At Reset" leeg, "After Reset" alleen IE), VDDPST2 | chip v1.6 tabel 2-4, rij 16 |
| Land pattern | zie `docs/footprint-check.md` (U1) | fig. 11-1 |

Controles voor de functies die moesten blijven werken:

- **32 kHz-kristal:** GPIO0/1 = pinnen 8/9 met XTAL_32K_P/N in tabel 3-1; de `sdkconfig`-optie
  blijft gelijk. Y1 en C11/C12 staan naast pinnen 8/9.
- **USB:** GPIO12/13 = pinnen 13/14 met USB_D−/D+ in tabel 3-1.
- **ext1-wek op de knop (GPIO6):** pin 6 is IO6 = LP_GPIO6 (tabel 3-1), dus nog steeds een LP-GPIO
  binnen GPIO0–7.
- **ADC:** IPROPI op GPIO2 (pin 27, ADC1_CH2), VBAT op GPIO3 (pin 26, ADC1_CH3), SENS_SIG op GPIO5
  (pin 5, ADC1_CH5): alle drie staan zo in tabel 3-1.
- **SW3V3:** GPIO14 bestaat niet op de WROOM → GPIO10 (pin 11). Geen interne pull tijdens of na
  reset, dus de 100 kΩ pull-down houdt de driver uit, zoals met GPIO14. Veranderd in het schema,
  `docs/pin-check.md` (gegenereerd), PLAN.md §2.1/§2.4/§2.5 en `firmware/common/feeder.yaml`.
  GPIO10 is geen LP-GPIO; dat hoeft niet: in deep sleep zweeft hij en trekt de pull-down `SW3V3`
  laag.
- Alle andere GPIO-nummers zijn ongewijzigd.

## 15. Extended onderdelen (kostenronde, 2026-11-30)

Bron: JLCPCB-onderdelen-API (`componentLibraryType`, `preferredComponentFlag`, voorraad) op
2026-11-30; prijzenpagina (bijgewerkt 22-10-2026): Economic "Feeder Loading $3.07 Extend";
PCBA-FAQ: "Preferred Extended" onderdelen zijn in Economic vrij van de laadtoeslag.

| Onderdeel | Oud | Nieuw | Basic/ext. | Waarom gelijkwaardig | Gecontroleerd |
|---|---|---|---|---|---|
| U1 module | C5736265 MINI-1-N4 (ext., Standard Only) | C5366877 WROOM-1-N8 | extended, Economic mogelijk | zelfde chip, zie §14 | pinnen, strapping, flash, slaapstroom, land pattern |
| C17 220 pF (RC-filter op SENS_SIG, 100 kΩ) | C156398 C0G (ext.) | C1603 X7R 50 V 0603 | basic | filtertijd 22 µs; ±15 % temperatuur en ±10 % tolerantie veranderen niets aan een filter tegen stoorpieken; bij 220 pF / 50 V geen DC-bias-effect van belang | API-specificatie, zelfde footprint |
| D1 USB → VSYS | C64915 S1M (ext.) | C95872 M7 | basic | zelfde soort 1 A / 1000 V-gelijkrichter: VF 1,1 V @ 1 A, IR 5 µA @ 1 kV, IFSM 30 A, SMA (DO-214AC); in sper bij ~4,5 V ligt de lekstroom ver onder die 5 µA, net als bij de S1M | API-specificaties van beide naast elkaar, zelfde SMA-footprint, kathode-markering |

Gelaten (en waarom):

| Onderdeel | LCSC | Reden |
|---|---|---|
| C1 100 µF 1210 | C23742 (10 V) | de enige basic 100 µF (C15008, 1206) is 6,3 V; de batterij is tot 6,6 V (4 verse cellen) |
| D3/D4/D6/D7/D9/D10 ESD | C2991976 CESD7V0D5 | geen basic ESD-diode in SOD-523 gevonden; de lekstroom (30 nA) zit in het slaapbudget |
| D5 BAT54 | C12744 | basic Schottky's (1N5819WS C191023, SS14 C2480, B5819W C8598) lekken 0,3–0,5 mA bij hun sperspanning; D5 zit in het slaapstroompad (knopvoeding) |
| U4 USBLC6-2SC6 | C7519 | geen basic USB-ESD in SOT-23-6 gevonden |
| U5 SN74LVC1G17 | C7394021 | geen basic Schmitt-buffer gevonden |
| R17 180 kΩ, R22 180 Ω | C22827, C22828 | "Preferred Extended": geen laadtoeslag in Economic, dus wisselen levert niets op en verandert de VREF-deler / LED-stroom |
| U2, U3, Y1, J6, J1–J4 | — | op verzoek ongemoeid |

Gevolg: 16 extended regels in de proefupload → 12 (waarvan geen enkele "Standard Only").
