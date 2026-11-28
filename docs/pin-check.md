# Pincontrole schema tegen datasheet (M1)

Gegenereerd door `hardware/scripts/gen_schematic.py` uit dezelfde netlist als het schema.
Kolom *Net* is wat er in het schema aan de pin hangt; *Datasheet* is de functie volgens de
aangegeven bron. Gecontroleerd: elke regel klopt met de keuzes in `docs/datasheet-notes.md`.

## U1 ESP32-C6-MINI-1-N4

Bron: ESP32-C6-MINI-1 datasheet v1.5, tabel 3-1 (p.10-11)

| Pin | Datasheet | Net |
|---|---|---|
| 1 | GND | GND |
| 2 | GND | GND |
| 3 | 3V3 voeding | +3V3 |
| 4 | NC | niet aangesloten (NC-markering) |
| 5 | IO2 / ADC1_CH2 / LP_GPIO2 | IPROPI |
| 6 | IO3 / ADC1_CH3 / LP_GPIO3 | VBAT_ADC |
| 7 | NC | niet aangesloten (NC-markering) |
| 8 | EN (hoog = aan, niet zweven) | EN |
| 9 | IO4 / MTMS (strap) / ADC1_CH4 | MOT_IN1 |
| 10 | IO5 / MTDI (strap) / ADC1_CH5 | SENS_SIG |
| 11 | GND | GND |
| 12 | IO0 / XTAL_32K_P / ADC1_CH0 | XTAL_P |
| 13 | IO1 / XTAL_32K_N / ADC1_CH1 | XTAL_N |
| 14 | GND | GND |
| 15 | IO6 / MTCK / ADC1_CH6 / LP_GPIO6 | BTN |
| 16 | IO7 / MTDO / LP_GPIO7 | MOT_IN2 |
| 17 | IO12 / USB_D- | USB_DN |
| 18 | IO13 / USB_D+ | USB_DP |
| 19 | IO14 | SW3V3 |
| 20 | IO15 (strap JTAG-bron) | GAINSEL |
| 21 | NC | niet aangesloten (NC-markering) |
| 22 | IO8 (strap, moet 1 voor download) | LED_N |
| 23 | IO9 (strap BOOT, interne pull-up) | BOOT |
| 24 | IO18 (pull-up tijdens reset) | AUX1 |
| 25 | IO19 (pull-up tijdens reset) | SENS_BIAS |
| 26 | IO20 (pull-up tijdens reset) | NFAULT |
| 27 | IO21 (pull-up tijdens reset) | SENS_DRIVE |
| 28 | IO22 (pull-up tijdens reset) | I2C_SDA |
| 29 | IO23 (pull-up tijdens reset) | I2C_SCL |
| 30 | RXD0 / GPIO17 | SENS_EDGE |
| 31 | TXD0 / GPIO16 | UART_TX |
| 32 | NC | niet aangesloten (NC-markering) |
| 33 | NC | niet aangesloten (NC-markering) |
| 34 | NC | niet aangesloten (NC-markering) |
| 35 | NC | niet aangesloten (NC-markering) |
| 36 | GND | GND |
| 37 | GND | GND |
| 38 | GND | GND |
| 39 | GND | GND |
| 40 | GND | GND |
| 41 | GND | GND |
| 42 | GND | GND |
| 43 | GND | GND |
| 44 | GND | GND |
| 45 | GND | GND |
| 46 | GND | GND |
| 47 | GND | GND |
| 48 | GND | GND |
| 49 | GND | GND |
| 50 | GND | GND |
| 51 | GND | GND |
| 52 | GND | GND |
| 53 | GND | GND |

## U3 DRV8213RTER

Bron: DRV8213 SLVSGV9, tabel 6-1 (p.3-4)

| Pin | Datasheet | Net |
|---|---|---|
| 1 | IPROPI stroomuitgang | IPROPI |
| 2 | VCC logica 1,65-5,5 V, 0,1 uF | SW3V3 |
| 3 | nSTALL OD; GND = stall uit | GND |
| 4 | nFAULT OD, pull-up | NFAULT |
| 5 | VM 0-11 V, 0,1 uF + bulk | VBAT |
| 6 | OUT1 | MOT_A |
| 7 | PGND | GND |
| 8 | OUT2 | MOT_B |
| 9 | GND | GND |
| 10 | TINRUSH (open als stall uit) | niet aangesloten (NC-markering) |
| 11 | SMODE tri-level (open = intern 510 mV!) | GND |
| 12 | IN2 (200k pull-down intern) | MOT_IN2 |
| 13 | IN1 (200k pull-down intern) | MOT_IN1 |
| 14 | GAINSEL tri-level | GAINSEL |
| 15 | IMODE tri-level | SW3V3 |
| 16 | VREF <= min(3,3 V, VM-1,25 V) | VREF |
| 17 | thermal pad naar GND | GND |

## U2 TPS7A2533DRVR

Bron: TPS7A25 SBVS372C, tabel 5-1 (p.3), vaste versie

| Pin | Datasheet | Net |
|---|---|---|
| 1 | OUT, COUT 1-100 uF | +3V3 |
| 2 | NC | niet aangesloten (NC-markering) |
| 3 | PG open drain (mag open) | niet aangesloten (NC-markering) |
| 4 | EN (niet zweven) | VSYS |
| 5 | GND | GND |
| 6 | IN 2,4-18 V, CIN >= 1 uF | VSYS |
| 7 | thermal pad naar GND | GND |

## U4 USBLC6-2SC6

Bron: USBLC6-2SC6 (ST), pinout SOT-23-6

| Pin | Datasheet | Net |
|---|---|---|
| 1 | I/O1 | USB_DP_C |
| 2 | GND | GND |
| 3 | I/O2 | USB_DN_C |
| 4 | I/O2 | USB_DN_C |
| 5 | VBUS | VBUS |
| 6 | I/O1 | USB_DP_C |

## U5 SN74LVC1G17DBVR

Bron: SN74LVC1G17 SCES351Y, DBV-pinout (p.3)

| Pin | Datasheet | Net |
|---|---|---|
| 1 | NC | niet aangesloten (NC-markering) |
| 2 | A ingang (5,5 V tolerant, Ioff) | SENS_SIG |
| 3 | GND | GND |
| 4 | Y uitgang | SENS_EDGE |
| 5 | VCC | SW3V3 |

## Netten

| Net | Aansluitingen |
|---|---|
| +3V3 | C5.1, C6.1, C7.1, J5.1, R12.1, R13.1, R14.1, R15.1, R25.1, R27.1, R28.1, TP2.1, U1.3, U2.1 |
| AUX1 | R29.1, U1.24 |
| AUX1_C | D8.1, J5.5, R29.2 |
| BAT_IN | J1.1, Q1.3 |
| BOOT | R13.2, SW2.1, U1.23 |
| BTN | C19.1, R26.2, U1.15 |
| BTN_C | D7.1, J4.2, R25.2, R26.1 |
| BTN_PWR | D5.1, D6.1, J4.1 |
| CC1 | J6.A5, R8.1 |
| CC2 | J6.B5, R9.1 |
| EN | C13.1, R12.2, SW1.1, U1.8 |
| GAINSEL | U1.20, U3.14 |
| GND | #FLG01.1, C1.2, C11.2, C12.2, C13.2, C14.2, C16.2, C17.2, C18.2, C19.2, C2.2, C3.2, C4.2, C5.2, C6.2, C7.2, C9.2, D10.2, D3.2, D4.2, D6.2, D7.2, D8.2, D9.2, J1.2, J4.3, J5.2, J6.A1, J6.A12, J6.B1, J6.B12, J6.SH, JP2.1, Q5.2, R1.2, R16.2, R18.2, R19.2, R2.2, R20.2, R6.2, R7.2, R8.2, R9.2, SW1.2, SW2.2, TP3.1, U1.1, U1.11, U1.14, U1.2, U1.36, U1.37, U1.38, U1.39, U1.40, U1.41, U1.42, U1.43, U1.44, U1.45, U1.46, U1.47, U1.48, U1.49, U1.50, U1.51, U1.52, U1.53, U2.5, U2.7, U3.11, U3.17, U3.3, U3.7, U3.9, U4.2, U5.3 |
| I2C_SCL | D10.1, J5.4, R28.2, U1.29 |
| I2C_SDA | D9.1, J5.3, R27.2, U1.28 |
| IPROPI | C14.1, R16.1, TP6.1, U1.5, U3.1 |
| LED_A | D2.2, R15.2 |
| LED_N | D2.1, R14.2, U1.22 |
| MOT_A | J2.1, U3.6 |
| MOT_B | J2.2, U3.8 |
| MOT_IN1 | R19.1, U1.9, U3.13 |
| MOT_IN2 | R20.1, U1.16, U3.12 |
| NFAULT | R21.1, U1.26, U3.4 |
| Q1_G | Q1.1, R1.1 |
| SENS_BIAS | R23.1, U1.25 |
| SENS_DRIVE | JP1.1, R22.1, U1.27 |
| SENS_EDGE | U1.30, U5.4 |
| SENS_SIG | C17.1, R24.2, U1.10, U5.2 |
| SW3V3 | #FLG05.1, C16.1, C18.1, D5.2, JP2.3, Q5.1, R17.1, R21.2, R7.1, TP5.1, U1.19, U3.15, U3.2, U5.5 |
| S_COM | J3.3, JP2.2 |
| S_DRIVE_C | D3.1, J3.1, JP1.2, R22.2 |
| S_SIG_C | D4.1, J3.2, R23.2, R24.1 |
| UART_TX | J5.6, TP1.1, U1.31 |
| USB_DN | R11.2, U1.17 |
| USB_DN_C | J6.A7, J6.B7, R11.1, U4.3, U4.4 |
| USB_DP | R10.2, U1.18 |
| USB_DP_C | J6.A6, J6.B6, R10.1, U4.1, U4.6 |
| VBAT | #FLG02.1, C1.1, C2.1, Q1.2, Q2.3, Q4.2, R4.1, TP4.1, U3.5 |
| VBAT_ADC | C9.1, R5.2, R6.1, U1.6 |
| VBAT_G | Q4.1, Q5.3, R4.2 |
| VBAT_SW | Q4.3, R5.1 |
| VBUS | #FLG04.1, D1.2, J6.A4, J6.A9, J6.B4, J6.B9, Q2.1, R2.1, U4.5 |
| VREF | R17.2, R18.1, U3.16 |
| VSYS | #FLG03.1, C3.1, C4.1, D1.1, Q2.2, U2.4, U2.6 |
| XTAL_N | C12.1, U1.13, Y1.2 |
| XTAL_P | C11.1, U1.12, Y1.1 |
