# Pincontrole schema tegen datasheet (M1)

Gegenereerd door `hardware/scripts/gen_schematic.py` uit dezelfde netlist als het schema.
Kolom *Net* is wat er in het schema aan de pin hangt; *Datasheet* is de functie volgens de
aangegeven bron. Gecontroleerd: elke regel klopt met de keuzes in `docs/datasheet-notes.md`.

## U1 ESP32-C6-WROOM-1-N8

Bron: ESP32-C6-WROOM-1 datasheet v1.4, tabel 3-1 (p.11)

| Pin | Datasheet | Net |
|---|---|---|
| 1 | GND | GND |
| 2 | 3V3 voeding | +3V3 |
| 3 | EN (hoog = aan, niet zweven) | EN |
| 4 | IO4 / MTMS (strap) / LP_GPIO4 / ADC1_CH4 | MOT_IN1 |
| 5 | IO5 / MTDI (strap) / LP_GPIO5 / ADC1_CH5 | SENS_SIG |
| 6 | IO6 / MTCK / LP_GPIO6 / ADC1_CH6 | BTN |
| 7 | IO7 / MTDO / LP_GPIO7 | MOT_IN2 |
| 8 | IO0 / XTAL_32K_P / LP_GPIO0 / ADC1_CH0 | XTAL_P |
| 9 | IO1 / XTAL_32K_N / LP_GPIO1 / ADC1_CH1 | XTAL_N |
| 10 | IO8 (strap, moet 1 voor download) | LED_N |
| 11 | IO10 | SW3V3 |
| 12 | IO11 | niet aangesloten (NC-markering) |
| 13 | IO12 / USB_D- | USB_DN |
| 14 | IO13 / USB_D+ | USB_DP |
| 15 | IO9 (strap BOOT, interne pull-up) | BOOT |
| 16 | IO18 (pull-up tijdens reset) | IMODE |
| 17 | IO19 (pull-up tijdens reset) | SENS_BIAS |
| 18 | IO20 (pull-up tijdens reset) | NFAULT |
| 19 | IO21 (pull-up tijdens reset) | SENS_DRIVE |
| 20 | IO22 (pull-up tijdens reset) | I2C_SDA |
| 21 | IO23 (pull-up tijdens reset) | I2C_SCL |
| 22 | NC | niet aangesloten (NC-markering) |
| 23 | IO15 (strap JTAG-bron) | GAINSEL |
| 24 | RXD0 / GPIO17 | SENS_EDGE |
| 25 | TXD0 / GPIO16 | UART_TX |
| 26 | IO3 / LP_GPIO3 / ADC1_CH3 | VBAT_ADC |
| 27 | IO2 / LP_GPIO2 / ADC1_CH2 | IPROPI |
| 28 | GND | GND |
| 29 | EPAD, GND | GND |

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
| 15 | IMODE tri-level | IMODE |
| 16 | VREF <= min(3,3 V, VM-1,25 V) | VREF |
| 17 | thermal pad naar GND | GND |

## U2 TPS7A2633DRVR

Bron: TPS7A26 (TI), pin functions p.3, vaste versie

| Pin | Datasheet | Net |
|---|---|---|
| 1 | OUT, COUT 1-100 uF | +3V3 |
| 2 | NC (beter thermisch aan GND) | GND |
| 3 | PG open collector (mag open; beter thermisch aan GND) | GND |
| 4 | EN (niet zweven) | VSYS |
| 5 | GND | GND |
| 6 | IN 2,4-18 V, CIN >= 1 uF | VSYS |
| 7 | thermal pad naar GND of zwevend | GND |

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
| +3V3 | C5.1, C6.1, C7.1, J5.1, R12.1, R13.1, R14.1, R15.1, R25.1, R27.1, R28.1, TP2.1, U1.2, U2.1 |
| BAT_IN | J1.1, Q1.3 |
| BOOT | R13.2, SW2.1, U1.15 |
| BTN | C19.1, R26.2, U1.6 |
| BTN_C | D7.1, J4.2, R25.2, R26.1 |
| BTN_PWR | D5.1, D6.1, J4.1 |
| CC1 | J6.A5, R8.1 |
| CC2 | J6.B5, R9.1 |
| EN | C13.1, R12.2, SW1.1, U1.3 |
| GAINSEL | U1.23, U3.14 |
| GND | #FLG01.1, C1.2, C11.2, C12.2, C13.2, C14.2, C16.2, C17.2, C18.2, C19.2, C2.2, C3.2, C4.2, C5.2, C6.2, C7.2, C9.2, D10.2, D3.2, D4.2, D6.2, D7.2, D9.2, J1.2, J4.3, J5.2, J6.A1, J6.A12, J6.B1, J6.B12, J6.SH, JP2.1, Q5.2, R1.2, R16.2, R18.2, R19.2, R2.2, R20.2, R6.2, R7.2, R8.2, R9.2, SW1.2, SW2.2, TP3.1, U1.1, U1.28, U1.29, U2.2, U2.3, U2.5, U2.7, U3.11, U3.17, U3.3, U3.7, U3.9, U4.2, U5.3 |
| I2C_SCL | D10.1, J5.4, R28.2, U1.21 |
| I2C_SDA | D9.1, J5.3, R27.2, U1.20 |
| IMODE | R30.2, U1.16, U3.15 |
| IPROPI | C14.1, R16.1, TP6.1, U1.27, U3.1 |
| LED_A | D2.2, R15.2 |
| LED_N | D2.1, R14.2, U1.10 |
| MOT_A | J2.1, U3.6 |
| MOT_B | J2.2, U3.8 |
| MOT_IN1 | R19.1, U1.4, U3.13 |
| MOT_IN2 | R20.1, U1.7, U3.12 |
| NFAULT | R21.1, U1.18, U3.4 |
| Q1_G | Q1.1, R1.1 |
| SENS_BIAS | R23.1, U1.17 |
| SENS_DRIVE | JP1.1, R22.1, U1.19 |
| SENS_EDGE | U1.24, U5.4 |
| SENS_SIG | C17.1, R24.2, U1.5, U5.2 |
| SW3V3 | #FLG05.1, C16.1, C18.1, D5.2, JP2.3, Q5.1, R17.1, R21.2, R30.1, R7.1, TP5.1, U1.11, U3.2, U5.5 |
| S_COM | J3.3, JP2.2 |
| S_DRIVE_C | D3.1, J3.1, JP1.2, R22.2 |
| S_SIG_C | D4.1, J3.2, R23.2, R24.1 |
| UART_TX | J5.5, TP1.1, U1.25 |
| USB_DN | R11.2, U1.13 |
| USB_DN_C | J6.A7, J6.B7, R11.1, U4.3, U4.4 |
| USB_DP | R10.2, U1.14 |
| USB_DP_C | J6.A6, J6.B6, R10.1, U4.1, U4.6 |
| VBAT | #FLG02.1, C1.1, C2.1, Q1.2, Q2.3, Q4.2, R4.1, TP4.1, U3.5 |
| VBAT_ADC | C9.1, R5.2, R6.1, U1.26 |
| VBAT_G | Q4.1, Q5.3, R4.2 |
| VBAT_SW | Q4.3, R5.1 |
| VBUS | #FLG04.1, D1.2, J6.A4, J6.A9, J6.B4, J6.B9, Q2.1, R2.1, U4.5 |
| VREF | R17.2, R18.1, U3.16 |
| VSYS | #FLG03.1, C3.1, C4.1, D1.1, Q2.2, U2.4, U2.6 |
| XTAL_N | C12.1, U1.9, Y1.2 |
| XTAL_P | C11.1, U1.8, Y1.1 |
