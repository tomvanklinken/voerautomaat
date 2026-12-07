# Footprintcontrole (M3 deel 1; schroefklemmen 2026-11-30)

Stand: 2026-11-30. Elke niet-passieve footprint is vergeleken met het aanbevolen land pattern uit de
datasheet van **het exacte LCSC-onderdeel** (PDF via LCSC/JLCPCB of de fabrikant). Vergeleken:
aantal pads en nummering, pitch, padmaat, exposed pad, courtyard, en vooral pin 1 en de
padnummering tegen het symbool. easyeda2kicad is niet opnieuw geprobeerd (de EasyEDA-API gaf eerder
HTTP 403; niet omzeild).

Oordeel: **pass** = klopt (kleine afwijkingen binnen wat IPC-7351 en de tekening toestaan, genoemd);
**gewijzigd** = projectfootprint in `hardware/lib/voerautomaat.pretty`, gegenereerd door
`hardware/scripts/make_footprints.py`; **niet te verifiëren** = staat niet in de datasheet.

| Ref | Onderdeel (LCSC) | Footprint | Bron (pagina) | Bevinding | Oordeel |
|---|---|---|---|---|---|
| U1 | ESP32-C6-WROOM-1-N8 (C5366877) | `voerautomaat:ESP32-C6-WROOM-1` (afgeleid van KiCad `RF_Module:ESP32-S3-WROOM-1`) | WROOM-1-datasheet v1.4 p.44, fig. 11-1 | 28 pads 1,5 × 0,9 mm, pitch 1,27, kolommen 17,5 mm hart-op-hart (pads 0,5 mm buiten de module), pad 1 7,49 mm onder de bovenkant: gelijk aan het S3-frame. Gewijzigd: S3-onderrij (15–26) weg, rechterkolom hernummerd naar 15–28 (onder → boven), EPAD = 3 × 3 vierkantjes 0,8 mm (pitch 1,25) op (−1,255; 0,46) uit de maten 7,495 en 12,29; courtyard = module + pads; geen silkscreen boven de inkeping. Antenne-keep-out ±24 mm, tot 6,75 mm boven het midden. 3D: S3-model (zelfde behuizing) | gewijzigd (nieuw) |
| U2 | TPS7A2633DRVR (C2876256) | `voerautomaat:TI_DRV0006A_WSON-6_2x2mm_EP1x1.6mm` | TPS7A26 p.31 (DRV0006A example board layout) | KiCad-stock: pads 0,375 × 0,4 op ±0,8875; TI: 0,45 × 0,3 op ±0,975 (1,95 mm), pitch 0,65, EP 1,0 × 1,6. Nummering 1–3 links omlaag, 4–6 rechts omhoog: gelijk aan TI | gewijzigd (TI-padmaten) |
| U3 | DRV8213RTER (C31829946) | `voerautomaat:TI_RTE0016C_WQFN-16_3x3mm_EP1.68mm` | DRV8213 SLVSGV9 p.58 (RTE0016C example board layout) | KiCad-stock: pads 0,835 × 0,25 op ±1,4575; TI: 0,6 × 0,24 met padcentra op 2,8 mm (±1,4), pitch 0,5, EP 1,68 × 1,68. Pin 1 linksboven, tegen de klok in: gelijk | gewijzigd (TI-padmaten) |
| U4 | USBLC6-2SC6 (C7519) | `Package_TO_SOT_SMD:SOT-23-6` | ST USBLC6-2 rev. 5 p.12, fig. 22 | ST: pads 0,6 × 1,2, pitch 0,95, rijen 2,3 mm binnen / 3,5 mm buiten. KiCad: 0,6 × 1,325, buitenkant 3,6 mm, binnenkant 0,95 mm (langer naar binnen). Nummering 1–3 links, 4–6 rechts: gelijk | pass |
| U5 | SN74LVC1G17DBVR, UMW (C7394021) | `Package_TO_SOT_SMD:SOT-23-5` | TI SCES351Y p.24 (DBV0005A); UMW-datasheet "Pinning information" | TI: pads 1,1 × 0,6 op ±1,3 (2,6 mm), pitch 0,95. KiCad: 1,325 × 0,6 op ±1,1375 (buitenkant 1,8 vs 1,85). Pinout UMW = TI: 1 NC, 2 A, 3 GND, 4 Y, 5 VCC | pass |
| Q1, Q2, Q4 | AO3401A (C15127) | `Package_TO_SOT_SMD:SOT-23` | AOS AO3401A rev. 3.1 p.1 | Pinout (bovenaanzicht): G en S aan één kant, D aan de andere = pad 1 G, 2 S, 3 D; symbool gebruikt dezelfde nummering. Datasheet geeft geen land pattern; KiCad IPC-7351 SOT-23 gebruikt | pass (pinout); land pattern niet te verifiëren |
| Q5 | 2N7002, Changjiang (C8545) | `Package_TO_SOT_SMD:SOT-23` | CJ 2N7002 p.1 ("1. GATE 2. SOURCE 3. DRAIN") | Pinout gelijk aan pad 1/2/3. Geen land pattern in de datasheet | pass (pinout); land pattern niet te verifiëren |
| D1 | M7, MDD (C95872). Gecontroleerd is het blad van de S1M (C64915: de eerdere keuze, zelfde SMA-behuizing); het M7-blad zelf is niet gelezen | `Diode_SMD:D_SMA` | MDD S1A–S1M rev. 2025A4 p.3 "Suggested Pad Layout" | MDD: pads 1,52 × 1,68, hart-op-hart 3,93 (±1,965). KiCad: 2,5 × 1,8 op ±2,0 (groter, buitenkant 3,25 vs 2,73). Pad 1 = kathode (band) = symboolpin 1 (K) | pass |
| D5 | LBAT54HT1G (C12744) | `voerautomaat:LRC_SOD-323_LBAT54H` | LRC LBAT54HT1G rev. A p.3 "Soldering footprint"; p.1 pin 1 = cathode | KiCad-stock: pads 0,6 × 0,45; LRC: 0,63 × 0,83, binnen 1,60, buiten 2,85 mm (±1,11). Pad 1 = kathode | gewijzigd (LRC-padmaten) |
| D3, D4, D6–D10 | CESD7V0D5 (C2991976) | `Diode_SMD:D_SOD-523` | CJ CESD7V0D5 rev. 2.0 p.1 en p.5 | CJ: pads 0,6 × 0,7, hart-op-hart 1,42. KiCad: 0,6 × 0,7 op ±0,7. **Unidirectioneel** (p.1: "marking bar indicates the cathode"): het schemasymbool is daarom van `D_TVS` (bidirectioneel) naar `D_Zener` gegaan; kathode = pin/pad 1 = signaal, anode = GND. Elektrisch was het al goed | pass (symbool verduidelijkt) |
| Y1 | CM315D32768DZFT (C182057) | `Crystal:Crystal_SMD_3215-2Pin_3.2x1.5mm` | Citizen CM315D p.1 "Solder pad layout" | Citizen: pads 1,1 × 1,9, tussenruimte 1,4 (hart 2,5). KiCad: 1,0 × 1,8 op ±1,25 (hart 2,5). Niet gepolariseerd | pass |
| J1, J2 | Kefa KF350-3.5-2P (C474892) | `voerautomaat:Kefa_KF350-3.5-2P_1x02_P3.50mm_Horizontal` | Kefa-tekening KF350-3.50 rev. A (21.03.13), "PCB LAYOUT" en aanzichten | Zelf getekend (geen stock-footprint): pitch 3,50; gat 1,00 +0,10/0 → boor 1,1 (bovenkant tolerantie, pen Ø 0,8), pad Ø 2,0; lichaam P × 3,5 lang + 0,45 nok aan de kant van klem 1, 6,90 diep, penrij 3,50 van de achterkant en 3,40 van de draadopening; klem 1 = het gat met het kruis in de tekening (links, gezien vanaf de draadopening), vierkant pad. Courtyard = lichaam + nokken + 0,25 mm. 3D-model: Phoenix PT 1,5-3,5-H als benadering | gewijzigd (nieuw) |
| J3, J4 | Kefa KF350-3.5-3P (C474893) | `voerautomaat:Kefa_KF350-3.5-3P_1x03_P3.50mm_Horizontal` | dezelfde tekening (geldt voor 2–24 polen) | als J1/J2, 3 polen | gewijzigd (nieuw) |
| J6 | HRO TYPE-C-31-M-12 (C165948) | `voerautomaat:USB_C_Receptacle_HRO_TYPE-C-31-M-12_NoSilk` (pads = KiCad stock) | HRO TYPE-C-31-M-12, "Recommend PCB layout" (1 pagina) | Signaalpads 0,3 mm, voedingspads 0,6 mm, pitch 0,5; NPTH Ø0,65 op 5,78 mm; schermsleuven op 8,65 mm; A1/B12 links, printrand onder: gelijk. Afwijking: buitenste voedingspads op ±3,25 mm in KiCad, ±3,20 (6,40) in de HRO-tekening; 0,05 mm, gelijk aan de tekeningtolerantie. Projectkopie zonder silkscreen (liep over de printrand) | pass |
| SW1, SW2 | XKB TS-1187A-B-A-B (C318884) | `Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A` | XKB TS-1187A, "P.C.B layout top view" | XKB: pads 1,0 × 0,75 op x 5,0/7,0, y 3,0/4,5. KiCad: 1,0 × 0,75 op ±3,0 / ±1,875. A–B en C–D verbonden = pad 1 boven, pad 2 onder. Gelijk | pass |
| C1 | Samsung CL32A107MPVNNNE (C23742) | `voerautomaat:C_1210_3225Metric_NoSilk` | Samsung MLCC-catalogus (maatcode 32 = 1210/3225) | Datasheet geeft geen land pattern; KiCad IPC-7351 1210 | pass (maat); land pattern niet te verifiëren |
| C5 | Samsung CL31A476MPHNNNE (C96123) | `voerautomaat:C_1206_3216Metric_NoSilk` | idem (31 = 1206/3216) | idem | pass (maat); land pattern niet te verifiëren |

Overige projectfootprints (`*_NoSilk` voor 0603/0805-weerstanden en -condensatoren en de testpunten)
zijn de KiCad-footprints zonder silkscreenomtrek: op deze dichtheid botsten die omtrekken met de
buren. De positie staat op F.Fab.

Niet in de lijst maar wel bekeken: LED D2 (KT-0603R, C2286): padmaat 0,7 × 0,7 volgens Kento, KiCad
0,875 × 0,95; de polariteitsmarkering in de Kento-tekening is niet eenduidig te lezen. **Bij
assemblage nakijken** (KiCad pad 1 = kathode).

Samenvatting: 3 footprints gewijzigd (U2, U3, D5), 1 symbool verduidelijkt (ESD-diodes), geen
pinnummeringsfouten gevonden. Niet te verifiëren: het land pattern van de SOT-23-FET's en de
MLCC's (staat niet in die datasheets) en de LED-polariteit.
