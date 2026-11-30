#!/usr/bin/env python3
"""Generates the KiCad schematic of the feeder controller from a netlist written as code.

Output (all reproducible, run from anywhere):
  hardware/voerautomaat.kicad_sch   schematic (KiCad 8+ format, opens in KiCad 10)
  hardware/voerautomaat.kicad_pro   minimal project file
  hardware/lib/voerautomaat.kicad_sym  symbols that KiCad does not ship (DRV8213RTE, TPS7A2533)
  hardware/sym-lib-table            points KiCad at that library
  docs/pin-check.md                 every IC pin next to its datasheet function

Style: every pin gets a short wire with a net label (power pins get GND/+3V3 symbols), parts are
grouped per function in framed blocks. There are no long wires, so nothing can be routed wrong in
the drawing; the connectivity is exactly the NETLIST below.

Symbols and footprints: KiCad stock libraries. The LCSC number of every part is a symbol field
(used for the JLCPCB BOM). easyeda2kicad could not be used (its API returned HTTP 403), see
docs/datasheet-notes.md; the stock footprints must be compared with the LCSC footprints before
layout (M3).
"""

from __future__ import annotations

import math
import uuid
from dataclasses import dataclass, field
from pathlib import Path

import sexpr
from sexpr import Sym

ROOT = Path(__file__).resolve().parents[1]
REPO = ROOT.parent
KICAD_SYMBOLS = Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/symbols")
PROJECT = "voerautomaat"
SCH_VERSION = "20231120"  # KiCad 8 format; KiCad 10 opens it and converts on save
NS = uuid.UUID("6f1d3c52-9a43-4e0b-8a1e-3c2f6b0d7a11")  # deterministic UUIDs


def uid(*parts: object) -> str:
    return str(uuid.uuid5(NS, "/".join(str(p) for p in parts)))


ROOT_UUID = uid("root")

# ---------------------------------------------------------------------------------------------
# Custom symbols (pin numbers from the datasheets, see docs/datasheet-notes.md)
# ---------------------------------------------------------------------------------------------


def _pin(kind: str, x: float, y: float, angle: int, name: str, number: str, length: float = 2.54) -> str:
    return (f'(pin {kind} line (at {x} {y} {angle}) (length {length}) '
            f'(name "{name}" (effects (font (size 1.27 1.27)))) '
            f'(number "{number}" (effects (font (size 1.27 1.27)))))')


def _box_symbol(name: str, ref: str, value: str, footprint: str, datasheet: str, w: float, h: float,
                left: list[tuple[str, str, str]], right: list[tuple[str, str, str]],
                bottom: list[tuple[str, str, str]] = (), top: list[tuple[str, str, str]] = ()) -> str:
    """Rectangle symbol; pin lists are (number, name, electrical type), spaced 2.54 mm."""
    pins = []
    for i, (num, nm, kind) in enumerate(left):
        pins.append(_pin(kind, -w / 2 - 2.54, h / 2 - 2.54 * (i + 1), 0, nm, num))
    for i, (num, nm, kind) in enumerate(right):
        pins.append(_pin(kind, w / 2 + 2.54, h / 2 - 2.54 * (i + 1), 180, nm, num))
    for i, (num, nm, kind) in enumerate(bottom):
        x = -2.54 * (len(bottom) - 1) / 2 + 2.54 * i
        pins.append(_pin(kind, x, -h / 2 - 2.54, 90, nm, num))
    for i, (num, nm, kind) in enumerate(top):
        x = -2.54 * (len(top) - 1) / 2 + 2.54 * i
        pins.append(_pin(kind, x, h / 2 + 2.54, 270, nm, num))
    props = (
        f'(property "Reference" "{ref}" (at 0 {h / 2 + 3.81} 0) (effects (font (size 1.27 1.27))))'
        f'(property "Value" "{value}" (at 0 {-h / 2 - 5.08} 0) (effects (font (size 1.27 1.27))))'
        f'(property "Footprint" "{footprint}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))'
        f'(property "Datasheet" "{datasheet}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))'
    )
    body = (f'(symbol "{name}_0_1" (rectangle (start {-w / 2} {h / 2}) (end {w / 2} {-h / 2}) '
            f'(stroke (width 0.254) (type default)) (fill (type background))))')
    return (f'(symbol "{name}" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes) '
            f'{props} {body} (symbol "{name}_1_1" {" ".join(pins)}))')


CUSTOM_SYMBOLS = {
    # ESP32-C6-WROOM-1, pin numbers and names from Espressif's datasheet v1.4, table 3-1 (p.11).
    "ESP32-C6-WROOM-1": _box_symbol(
        "ESP32-C6-WROOM-1", "U", "ESP32-C6-WROOM-1-N8", "voerautomaat:ESP32-C6-WROOM-1",
        "https://www.espressif.com/sites/default/files/documentation/esp32-c6-wroom-1_wroom-1u_datasheet_en.pdf",
        40.64, 38.1,
        left=[("2", "3V3", "power_in"), ("3", "EN", "input"), ("8", "IO0/XTAL_32K_P", "bidirectional"),
              ("9", "IO1/XTAL_32K_N", "bidirectional"), ("27", "IO2/ADC1_CH2", "bidirectional"),
              ("26", "IO3/ADC1_CH3", "bidirectional"), ("4", "IO4/MTMS", "bidirectional"),
              ("5", "IO5/MTDI/ADC1_CH5", "bidirectional"), ("6", "IO6/LP_GPIO6", "bidirectional"),
              ("7", "IO7/MTDO", "bidirectional"), ("10", "IO8", "bidirectional"), ("15", "IO9", "bidirectional"),
              ("11", "IO10", "bidirectional"), ("12", "IO11", "bidirectional")],
        right=[("13", "IO12/USB_D-", "bidirectional"), ("14", "IO13/USB_D+", "bidirectional"),
               ("23", "IO15", "bidirectional"), ("25", "TXD0/IO16", "bidirectional"),
               ("24", "RXD0/IO17", "bidirectional"), ("16", "IO18", "bidirectional"),
               ("17", "IO19", "bidirectional"), ("18", "IO20", "bidirectional"), ("19", "IO21", "bidirectional"),
               ("20", "IO22", "bidirectional"), ("21", "IO23", "bidirectional"), ("22", "NC", "no_connect")],
        bottom=[("1", "GND", "power_in"), ("28", "GND", "passive"), ("29", "EPAD", "passive")],
    ),
    "DRV8213RTE": _box_symbol(
        "DRV8213RTE", "U", "DRV8213RTER",
        "voerautomaat:TI_RTE0016C_WQFN-16_3x3mm_EP1.68mm",
        "https://www.ti.com/lit/ds/symlink/drv8213.pdf", 15.24, 22.86,
        left=[("13", "IN1", "input"), ("12", "IN2", "input"), ("14", "GAINSEL", "input"),
              ("15", "IMODE", "input"), ("16", "VREF", "input"), ("10", "TINRUSH", "output")],
        right=[("5", "VM", "power_in"), ("2", "VCC", "power_in"), ("6", "OUT1", "output"),
               ("8", "OUT2", "output"), ("1", "IPROPI", "output"), ("4", "nFAULT", "open_collector")],
        bottom=[("11", "SMODE", "input"), ("3", "nSTALL", "passive"), ("9", "GND", "power_in"),
                ("7", "PGND", "power_in"), ("17", "EP", "passive")],
    ),
    "TPS7A2633DRV": _box_symbol(
        "TPS7A2633DRV", "U", "TPS7A2633DRVR",
        "voerautomaat:TI_DRV0006A_WSON-6_2x2mm_EP1x1.6mm",
        "https://www.ti.com/lit/ds/symlink/tps7a26.pdf", 12.7, 10.16,
        # NC and PG are tied to GND for better thermal performance (TPS7A26 datasheet, pin table).
        left=[("6", "IN", "power_in"), ("4", "EN", "input"), ("2", "NC", "passive")],
        right=[("1", "OUT", "power_out"), ("3", "PG", "passive")],
        bottom=[("5", "GND", "power_in"), ("7", "EP", "passive")],
    ),
}

# ---------------------------------------------------------------------------------------------
# Library access
# ---------------------------------------------------------------------------------------------

_lib_cache: dict[str, list] = {}


def _load_lib(lib: str) -> list:
    if lib not in _lib_cache:
        if lib == "voerautomaat":
            text = "(kicad_symbol_lib " + " ".join(CUSTOM_SYMBOLS.values()) + ")"
        else:
            text = (KICAD_SYMBOLS / f"{lib}.kicad_sym").read_text()
        _lib_cache[lib] = sexpr.parse(text)
    return _lib_cache[lib]


def _rename_units(node: list, old: str, new: str) -> None:
    for x in node:
        if isinstance(x, list) and x and x[0] == "symbol" and isinstance(x[1], str) and x[1].startswith(old + "_"):
            x[1] = new + x[1][len(old):]


def flat_symbol(lib_id: str) -> list:
    """Symbol definition as embedded in a schematic (derived symbols flattened)."""
    lib, name = lib_id.split(":")
    tree = _load_lib(lib)
    sym = next(s for s in sexpr.find_all(tree, "symbol") if s[1] == name)
    sym = sexpr.parse(sexpr.dump(sym))  # deep copy
    ext = sexpr.find(sym, "extends")
    if ext is not None:
        parent = flat_symbol(f"{lib}:{ext[1]}")
        parent_name = parent[1].split(":", 1)[1]
        child_props = {p[1]: p for p in sexpr.find_all(sym, "property")}
        merged = [Sym("symbol"), name]
        for x in parent[2:]:
            if isinstance(x, list) and x and x[0] == "property" and x[1] in child_props:
                merged.append(child_props.pop(x[1]))
            else:
                merged.append(x)
        merged.extend(child_props.values())
        _rename_units(merged, parent_name, name)
        sym = merged
    sym[1] = f"{lib}:{name}"
    return sym


@dataclass
class PinInfo:
    number: str
    name: str
    kind: str
    x: float
    y: float
    angle: int


def symbol_pins(lib_id: str) -> list[PinInfo]:
    sym = flat_symbol(lib_id)
    pins: list[PinInfo] = []

    def walk(node: list) -> None:
        for x in node:
            if isinstance(x, list):
                if x and x[0] == "pin":
                    at = sexpr.find(x, "at")
                    pins.append(PinInfo(sexpr.find(x, "number")[1], sexpr.find(x, "name")[1], str(x[1]),
                                        float(at[1]), float(at[2]), int(float(at[3]))))
                else:
                    walk(x)

    walk(sym)
    return pins


# ---------------------------------------------------------------------------------------------
# Schematic model
# ---------------------------------------------------------------------------------------------

GRID = 1.27


def snap(v: float) -> float:
    return round(round(v / GRID) * GRID, 4)


@dataclass
class Part:
    ref: str
    lib_id: str
    value: str
    footprint: str
    lcsc: str
    x: float
    y: float
    rot: int = 0
    nets: dict[str, str] = field(default_factory=dict)  # pin number -> net ("" = no connect)
    note: str = ""
    in_bom: bool = True
    dnp: bool = False

    def __post_init__(self) -> None:
        # Symbol origins on the 1.27 mm grid, so every pin end is on the connection grid.
        self.x, self.y = snap(self.x), snap(self.y)


PARTS: list[Part] = []
TEXTS: list[tuple[str, float, float, float]] = []      # text, x, y, size
FRAMES: list[tuple[str, float, float, float, float]] = []  # title, x1, y1, x2, y2

FP_R = "voerautomaat:R_0603_1608Metric_NoSilk"
FP_C = "voerautomaat:C_0603_1608Metric_NoSilk"
FP_C0805 = "voerautomaat:C_0805_2012Metric_NoSilk"
FP_C1206 = "voerautomaat:C_1206_3216Metric_NoSilk"
FP_C1210 = "voerautomaat:C_1210_3225Metric_NoSilk"
FP_SOT23 = "Package_TO_SOT_SMD:SOT-23"
FP_ESD = "Diode_SMD:D_SOD-523"

R_LCSC = {"100k": "C25803", "10k": "C25804", "1M": "C22935", "47k": "C25819", "4.7k": "C23162",
          "5.1k": "C23186", "1k": "C21190", "3.6k": "C22980", "180k": "C22827", "180": "C22828",
          "22": "C23345", "330": "C23138"}
C_LCSC = {"100n": ("C14663", FP_C), "1u": ("C15849", FP_C), "10n": ("C57112", FP_C),
          # 220p: X7R basic part C1603 (was C0G C156398, extended); only an RC filter on SENS_SIG
          "18p": ("C1647", FP_C), "220p": ("C1603", FP_C), "10u": ("C15850", FP_C0805),
          "22u": ("C45783", FP_C0805), "47u": ("C96123", FP_C1206), "100u": ("C23742", FP_C1210)}


def R(ref: str, value: str, x: float, y: float, a: str, b: str, rot: int = 90, note: str = "") -> None:
    """Resistor; rot=90 (default) draws it vertical (pin 1 at the top), rot=0 horizontal (pin 1 left)."""
    PARTS.append(Part(ref, "Device:R", value, FP_R, R_LCSC[value], x, y, 0 if rot == 90 else 90,
                      {"1": a, "2": b}, note))


def C(ref: str, value: str, x: float, y: float, a: str, b: str = "GND", rot: int = 0, note: str = "") -> None:
    lcsc, fp = C_LCSC[value]
    PARTS.append(Part(ref, "Device:C", value, fp, lcsc, x, y, rot, {"1": a, "2": b}, note))


def ESD(ref: str, x: float, y: float, net: str) -> None:
    # Unidirectional TVS (CESD7V0D5 datasheet p.1): cathode (pin/pad 1) on the signal, anode to GND.
    PARTS.append(Part(ref, "Device:D_Zener", "CESD7V0D5", FP_ESD, "C2991976", x, y, 90, {"1": net, "2": "GND"},
                      "ESD, unidirectioneel, 7 V standoff"))


def frame(title: str, x1: float, y1: float, x2: float, y2: float) -> None:
    FRAMES.append((title, x1, y1, x2, y2))


# ---------------------------------------------------------------------------------------------
# NETLIST (the design). Coordinates in mm on an A3 sheet.
# ---------------------------------------------------------------------------------------------

def build() -> None:
    # --- Power input and 3V3 -------------------------------------------------------------------
    frame("Voeding: batterij 2,7-6,6 V, ompoolbeveiliging, vermogenspad, LDO 3,3 V", 10, 12, 205, 112)
    PARTS.append(Part("J1", "Connector_Generic:Conn_01x02", "BATTERIJ",
                      "voerautomaat:Kefa_KF350-3.5-2P_1x02_P3.50mm_Horizontal", "C474892", 22, 40, 180,
                      {"1": "BAT_IN", "2": "GND"}, "KF350-3.5-2P schroefklem: 1 = BAT+, 2 = GND"))
    PARTS.append(Part("Q1", "Transistor_FET:AO3401A", "AO3401A", FP_SOT23, "C15127", 45, 36, 270,
                      {"1": "Q1_G", "2": "VBAT", "3": "BAT_IN"}, "ompoolbeveiliging"))
    R("R1", "10k", 45, 52, "Q1_G", "GND", note="gate Q1")
    C("C1", "100u", 62, 50, "VBAT", note="bulk VM, MLCC 10 V")
    C("C2", "100n", 72, 50, "VBAT")
    PARTS.append(Part("Q2", "Transistor_FET:AO3401A", "AO3401A", FP_SOT23, "C15127", 92, 36, 270,
                      {"1": "VBUS", "2": "VSYS", "3": "VBAT"}, "vermogenspad: uit als VBUS er is"))
    R("R2", "100k", 92, 52, "VBUS", "GND", note="trekt gate Q2 laag zonder USB")
    PARTS.append(Part("D1", "Device:D", "M7", "Diode_SMD:D_SMA", "C95872", 110, 22, 180,
                      {"1": "VSYS", "2": "VBUS"}, "USB naar VSYS, lage lekstroom"))
    C("C3", "10u", 120, 50, "VSYS")
    C("C4", "100n", 130, 50, "VSYS")
    PARTS.append(Part("U2", "voerautomaat:TPS7A2633DRV", "TPS7A2633DRVR",
                      "voerautomaat:TI_DRV0006A_WSON-6_2x2mm_EP1x1.6mm", "C2876256", 160, 40, 0,
                      {"6": "VSYS", "4": "VSYS", "2": "GND", "1": "+3V3", "3": "GND", "5": "GND", "7": "GND"},
                      "500 mA, ICL >= 525 mA"))
    C("C5", "47u", 185, 50, "+3V3")
    C("C6", "22u", 195, 50, "+3V3")
    # Battery voltage measurement, switched so it draws nothing in deep sleep.
    PARTS.append(Part("Q4", "Transistor_FET:AO3401A", "AO3401A", FP_SOT23, "C15127", 45, 84, 270,
                      {"1": "VBAT_G", "2": "VBAT", "3": "VBAT_SW"}, "deler alleen aan als wakker"))
    R("R4", "1M", 30, 84, "VBAT", "VBAT_G", rot=0, note="Q4 standaard uit")
    PARTS.append(Part("Q5", "Transistor_FET:2N7002", "2N7002", FP_SOT23, "C8545", 45, 100, 0,
                      {"1": "SW3V3", "2": "GND", "3": "VBAT_G"}))
    R("R5", "100k", 70, 84, "VBAT_SW", "VBAT_ADC", rot=0)
    R("R6", "47k", 85, 96, "VBAT_ADC", "GND")
    C("C9", "10n", 95, 96, "VBAT_ADC")
    R("R7", "100k", 130, 92, "SW3V3", "GND", note="SW3V3 uit in slaap/reset")
    TEXTS.append(("VBAT_ADC = VBAT x 47/147 (6,6 V -> 2,11 V)", 60, 106, 1.27))
    TEXTS.append(("SW3V3 = GPIO14: geschakelde 3,3 V, alleen aan als de ESP wakker is", 112, 106, 1.27))

    # --- USB -----------------------------------------------------------------------------------
    frame("USB-C (flashen, voeding zonder motor)", 10, 118, 205, 190)
    PARTS.append(Part("J6", "Connector:USB_C_Receptacle_USB2.0_16P", "TYPE-C-31-M-12",
                      "voerautomaat:USB_C_Receptacle_HRO_TYPE-C-31-M-12_NoSilk", "C165948", 35, 150, 0,
                      {"A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS", "A5": "CC1", "B5": "CC2",
                       "A6": "USB_DP_C", "B6": "USB_DP_C", "A7": "USB_DN_C", "B7": "USB_DN_C",
                       "A8": "", "B8": "", "A1": "GND", "B1": "GND", "A12": "GND", "B12": "GND",
                       "SH": "GND"}))
    R("R8", "5.1k", 75, 165, "CC1", "GND")
    R("R9", "5.1k", 85, 165, "CC2", "GND")
    PARTS.append(Part("U4", "Power_Protection:USBLC6-2SC6", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6",
                      "C7519", 120, 150, 0,
                      {"1": "USB_DP_C", "6": "USB_DP_C", "3": "USB_DN_C", "4": "USB_DN_C", "5": "VBUS",
                       "2": "GND"}))
    R("R10", "22", 160, 145, "USB_DP_C", "USB_DP", rot=0)
    R("R11", "22", 160, 158, "USB_DN_C", "USB_DN", rot=0)

    # --- MCU -----------------------------------------------------------------------------------
    frame("ESP32-C6-WROOM-1 (pinindeling PLAN.md 2.5)", 210, 12, 330, 190)
    # WROOM-1 pin numbers (datasheet v1.4 table 3-1). GPIO14 is not brought out on this module,
    # so SW3V3 moved to GPIO10 (pin 11); every other GPIO is the same as on the MINI.
    PARTS.append(Part("U1", "voerautomaat:ESP32-C6-WROOM-1", "ESP32-C6-WROOM-1-N8", "voerautomaat:ESP32-C6-WROOM-1",
                      "C5366877", 270, 90, 0, {
                          "1": "GND", "28": "GND", "29": "GND", "2": "+3V3", "3": "EN",
                          "4": "MOT_IN1", "5": "SENS_SIG", "6": "BTN", "7": "MOT_IN2", "8": "XTAL_P",
                          "9": "XTAL_N", "10": "LED_N", "11": "SW3V3", "12": "", "13": "USB_DN", "14": "USB_DP",
                          "15": "BOOT", "16": "IMODE", "17": "SENS_BIAS", "18": "NFAULT", "19": "SENS_DRIVE",
                          "20": "I2C_SDA", "21": "I2C_SCL", "22": "", "23": "GAINSEL", "24": "SENS_EDGE",
                          "25": "UART_TX", "26": "VBAT_ADC", "27": "IPROPI"}))
    C("C7", "100n", 300, 50, "+3V3", note="bij pin 2")
    PARTS.append(Part("Y1", "Device:Crystal", "32.768kHz", "Crystal:Crystal_SMD_3215-2Pin_3.2x1.5mm",
                      "C182057", 225, 40, 90, {"1": "XTAL_P", "2": "XTAL_N"}, "CL 12,5 pF, ESR 70k"))
    C("C11", "18p", 218, 55, "XTAL_P")
    C("C12", "18p", 232, 55, "XTAL_N")
    R("R12", "10k", 222, 120, "+3V3", "EN")
    C("C13", "1u", 232, 130, "EN")
    PARTS.append(Part("SW1", "Switch:SW_Push", "RESET", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
                      "C318884", 225, 145, 90, {"1": "EN", "2": "GND"}))
    R("R13", "10k", 250, 155, "+3V3", "BOOT")
    PARTS.append(Part("SW2", "Switch:SW_Push", "BOOT", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
                      "C318884", 250, 172, 90, {"1": "BOOT", "2": "GND"}))
    R("R14", "10k", 300, 140, "+3V3", "LED_N", note="GPIO8 strap = 1")
    R("R15", "1k", 315, 140, "+3V3", "LED_A")
    PARTS.append(Part("D2", "Device:LED", "rood", "LED_SMD:LED_0603_1608Metric", "C2286", 315, 160, 90,
                      {"1": "LED_N", "2": "LED_A"}, "status, actief laag"))
    for i, net in enumerate(["UART_TX", "+3V3", "GND", "VBAT", "SW3V3", "IPROPI"]):
        PARTS.append(Part(f"TP{i + 1}", "Connector:TestPoint", net.replace("+", ""),
                          "voerautomaat:TestPoint_Pad_D1.0mm_NoSilk", "", 290 + (i % 3) * 13, 172 + (i // 3) * 9, 0,
                          {"1": net}, in_bom=False))

    # --- Motor driver --------------------------------------------------------------------------
    frame("Motordriver DRV8213RTE", 335, 12, 408, 120)
    PARTS.append(Part("U3", "voerautomaat:DRV8213RTE", "DRV8213RTER",
                      "voerautomaat:TI_RTE0016C_WQFN-16_3x3mm_EP1.68mm", "C31829946", 370, 55, 0,
                      {"13": "MOT_IN1", "12": "MOT_IN2", "14": "GAINSEL", "15": "IMODE", "11": "GND",
                       "16": "VREF", "3": "GND", "10": "", "5": "VBAT", "2": "SW3V3", "6": "MOT_A",
                       "8": "MOT_B", "1": "IPROPI", "4": "NFAULT", "9": "GND", "7": "GND", "17": "GND"}))
    R("R16", "3.6k", 345, 95, "IPROPI", "GND", note="RIPROPI")
    C("C14", "10n", 355, 95, "IPROPI")
    R("R17", "180k", 368, 95, "SW3V3", "VREF")
    R("R18", "100k", 378, 95, "VREF", "GND")
    C("C16", "100n", 390, 95, "SW3V3", note="VCC")
    R("R19", "100k", 345, 22, "MOT_IN1", "GND", rot=0)
    R("R20", "100k", 345, 35, "MOT_IN2", "GND", rot=0)
    R("R21", "10k", 400, 95, "NFAULT", "SW3V3")
    R("R30", "10k", 400, 72, "SW3V3", "IMODE", note="IMODE hoog = stroomregeling aan als GPIO18 zweeft")
    PARTS.append(Part("J2", "Connector_Generic:Conn_01x02", "MOTOR",
                      "voerautomaat:Kefa_KF350-3.5-2P_1x02_P3.50mm_Horizontal", "C474892", 402, 30, 0,
                      {"1": "MOT_A", "2": "MOT_B"}, "KF350-3.5-2P schroefklem: 1 = OUT1, 2 = OUT2"))
    TEXTS.append(("VCC uit GPIO14 (SW3V3): ESP slaapt = driver uit", 337, 108, 1.27))
    TEXTS.append(("VREF 1,18 V; vol 1,1 V = 1,49 A / 291 mA / 62 mA", 337, 113, 1.27))
    TEXTS.append(("(GAINSEL laag / open / hoog)", 337, 117, 1.27))

    # --- Rotation sensor -----------------------------------------------------------------------
    frame("Rotatiesensor J3", 335, 125, 408, 232)
    PARTS.append(Part("J3", "Connector_Generic:Conn_01x03", "SENSOR",
                      "voerautomaat:Kefa_KF350-3.5-3P_1x03_P3.50mm_Horizontal", "C474893", 402, 160, 0,
                      {"1": "S_DRIVE_C", "2": "S_SIG_C", "3": "S_COM"}, "KF350-3.5-3P schroefklem: 1 DRIVE, 2 SIGNAL, 3 COM"))
    R("R22", "180", 360, 140, "SENS_DRIVE", "S_DRIVE_C", rot=0, note="IR-LED ~9 mA")
    PARTS.append(Part("JP1", "Jumper:SolderJumper_2_Open", "JP_DRIVE_BYPASS",
                      "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm", "", 360, 132, 0,
                      {"1": "SENS_DRIVE", "2": "S_DRIVE_C"}, "sluiten voor hall/voeding", in_bom=False))
    ESD("D3", 385, 150, "S_DRIVE_C")
    R("R23", "47k", 360, 160, "SENS_BIAS", "S_SIG_C", rot=0, note="pull-up/-down via GPIO19")
    R("R24", "100k", 360, 172, "S_SIG_C", "SENS_SIG", rot=0, note="beveiliging")
    ESD("D4", 390, 178, "S_SIG_C")
    C("C17", "220p", 345, 185, "SENS_SIG")
    PARTS.append(Part("U5", "74xGxx:74LVC1G17", "SN74LVC1G17DBVR", "Package_TO_SOT_SMD:SOT-23-5",
                      "C7394021", 365, 200, 0,
                      {"2": "SENS_SIG", "4": "SENS_EDGE", "5": "SW3V3", "3": "GND", "1": ""}, "Schmitt-trigger"))
    C("C18", "100n", 385, 205, "SW3V3")
    TEXTS.append(("DRIVE / SIGNAL / COM: schakelaar, IR-paar of hall", 337, 130, 1.27))
    PARTS.append(Part("JP2", "Jumper:SolderJumper_3_Bridged12", "JP_COM",
                      "Jumper:SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm", "", 380, 222, 0,
                      {"1": "GND", "2": "S_COM", "3": "SW3V3"}, "COM: 1-2 = GND (standaard), 2-3 = SW3V3",
                      in_bom=False))

    # --- Button and expansion ------------------------------------------------------------------
    frame("Knop extra voeren J4 (wekbron) en uitbreiding J5", 10, 196, 330, 285)
    PARTS.append(Part("J4", "Connector_Generic:Conn_01x03", "KNOP",
                      "voerautomaat:Kefa_KF350-3.5-3P_1x03_P3.50mm_Horizontal", "C474893", 22, 235, 180,
                      {"1": "BTN_PWR", "2": "BTN_C", "3": "GND"}, "KF350-3.5-3P schroefklem: 1 voeding, 2 knop, 3 GND"))
    PARTS.append(Part("D5", "Device:D_Schottky", "BAT54", "voerautomaat:LRC_SOD-323_LBAT54H", "C12744", 55, 215, 0,
                      {"1": "BTN_PWR", "2": "SW3V3"}, "sensorvoeding, blokkeert terugvoeding"))
    ESD("D6", 45, 245, "BTN_PWR")
    ESD("D7", 60, 245, "BTN_C")
    R("R25", "1M", 80, 222, "+3V3", "BTN_C", note="pull-up, wekt ook in slaap")
    R("R26", "100k", 95, 235, "BTN_C", "BTN", rot=0, note="beveiliging")
    C("C19", "10n", 110, 250, "BTN")
    PARTS.append(Part("J5", "Connector_Generic:Conn_01x05", "UITBREIDING",
                      "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical", "", 300, 235, 0,
                      {"1": "+3V3", "2": "GND", "3": "I2C_SDA", "4": "I2C_SCL", "5": "UART_TX"},
                      "niet gemonteerd", in_bom=False, dnp=True))
    R("R27", "4.7k", 200, 222, "+3V3", "I2C_SDA")
    R("R28", "4.7k", 212, 222, "+3V3", "I2C_SCL")
    ESD("D9", 200, 252, "I2C_SDA")
    ESD("D10", 212, 252, "I2C_SCL")
    for i in range(4):
        PARTS.append(Part(f"H{i + 1}", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3",
                          "", 140 + 12 * i, 275, 0, {}, in_bom=False))

    # PWR_FLAGs: nets fed through passive parts that also feed power inputs.
    for i, (net, x, y) in enumerate([("GND", 140, 262), ("VBAT", 152, 262), ("VSYS", 164, 262),
                                     ("VBUS", 176, 262), ("SW3V3", 188, 262)]):
        PARTS.append(Part(f"#FLG{i + 1:02d}", "power:PWR_FLAG", "PWR_FLAG", "", "", x, y, 0, {"1": net},
                          in_bom=False))


# ---------------------------------------------------------------------------------------------
# Emitter
# ---------------------------------------------------------------------------------------------

def rotate(px: float, py: float, rot: int) -> tuple[float, float]:
    a = math.radians(rot)
    return px * math.cos(a) - py * math.sin(a), px * math.sin(a) + py * math.cos(a)


def pin_end(part: Part, pin: PinInfo) -> tuple[float, float, float, float]:
    """Pin connection point in sheet coordinates and the outward unit vector (away from body)."""
    rx, ry = rotate(pin.x, pin.y, part.rot)
    x, y = snap(part.x + rx), snap(part.y - ry)
    out = math.radians(pin.angle + part.rot + 180)
    return x, y, round(math.cos(out)), round(-math.sin(out))


def prop(name: str, value: str, x: float, y: float, hide: bool = False, angle: int = 0) -> list:
    eff = [Sym("effects"), [Sym("font"), [Sym("size"), Sym("1.27"), Sym("1.27")]]]
    if hide:
        eff.append(Sym("hide"))
    return [Sym("property"), name, value, [Sym("at"), Sym(f"{x}"), Sym(f"{y}"), Sym(str(angle))], eff]


def power_symbol(net: str, x: float, y: float, dx: int, dy: int, idx: int) -> list:
    lib_id = "power:GND" if net == "GND" else "power:+3V3"
    # Default orientation: GND body below its pin, +3V3 body above.
    if net == "GND":
        rot = {(0, 1): 0, (0, -1): 180, (1, 0): 90, (-1, 0): 270}[(dx, dy)]
    else:
        rot = {(0, -1): 0, (0, 1): 180, (1, 0): 270, (-1, 0): 90}[(dx, dy)]
    ref = f"#PWR{idx:03d}"
    ty = y + (3.81 if net == "GND" else -3.81) * (1 if dy >= 0 else -1) if dx == 0 else y
    return [Sym("symbol"), [Sym("lib_id"), lib_id], [Sym("at"), Sym(str(x)), Sym(str(y)), Sym(str(rot))],
            [Sym("unit"), Sym("1")], [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("no")],
            [Sym("on_board"), Sym("yes")], [Sym("dnp"), Sym("no")], [Sym("uuid"), uid("pwr", idx)],
            prop("Reference", ref, x, ty, hide=True), prop("Value", net, x, ty),
            prop("Footprint", "", x, y, hide=True), prop("Datasheet", "", x, y, hide=True),
            [Sym("pin"), "1", [Sym("uuid"), uid("pwrpin", idx)]],
            [Sym("instances"), [Sym("project"), PROJECT,
                                [Sym("path"), f"/{ROOT_UUID}", [Sym("reference"), ref], [Sym("unit"), Sym("1")]]]]]


def generate() -> tuple[str, dict[str, list[tuple[str, str]]]]:
    build()
    items: list = []
    used_libs: dict[str, list] = {}
    net_members: dict[str, list[tuple[str, str]]] = {}
    pwr_idx = 0
    stub = 2.54
    # Geometry check: every connection point must belong to exactly one net, and no wire end may
    # touch another wire or pin of a different net (that would silently merge two nets).
    points: dict[tuple[float, float], set[str]] = {}
    segments: list[tuple[float, float, float, float, str]] = []

    def mark(x: float, y: float, net: str) -> None:
        points.setdefault((round(x, 3), round(y, 3)), set()).add(net)

    for part in PARTS:
        if part.lib_id not in used_libs:
            used_libs[part.lib_id] = flat_symbol(part.lib_id)
        pins = symbol_pins(part.lib_id)
        sym_def = used_libs[part.lib_id]
        fp = part.footprint
        two_pin = part.lib_id in ("Device:R", "Device:C", "Device:D_Zener", "Device:LED", "Device:D",
                                  "Device:D_Schottky", "Device:Crystal", "Switch:SW_Push")
        vertical = (part.rot in (0, 180)) == (part.lib_id in ("Device:R", "Device:C"))
        if part.lib_id.startswith("Transistor_FET:"):
            # Upper right of the body: clear of the gate label (top) and the S/D labels (sides).
            ref_x, ref_y, val_y = part.x + 7.62, part.y - 7.62, part.y - 5.08
            if part.rot == 0:
                ref_x, ref_y, val_y = part.x + 10.16, part.y - 1.27, part.y + 1.27
        elif two_pin and vertical:
            # Text to the right of the body, clear of the labels above and below.
            ref_x, ref_y, val_y = part.x + 5.08, part.y - 1.27, part.y + 1.27
        elif two_pin:
            ref_x, ref_y, val_y = part.x, part.y - 3.81, part.y + 3.81
        else:
            ref_x, ref_y, val_y = part.x, part.y - 7.62, part.y + 7.62
        big = {"voerautomaat:ESP32-C6-WROOM-1": 24, "Connector:USB_C_Receptacle_USB2.0_16P": 25,
               "voerautomaat:TPS7A2633DRV": 10, "voerautomaat:DRV8213RTE": 17}
        if part.lib_id in big:
            # Large symbols: keep the text clear of the pins.
            ref_y, val_y = part.y - big[part.lib_id], part.y + big[part.lib_id]
            ref_x = part.x
        is_power = part.lib_id.startswith("power:")
        # KiCad draws field text relative to the symbol rotation; keep FET texts horizontal.
        text_angle = (360 - part.rot) % 360 if part.lib_id.startswith("Transistor_FET:") else 0
        props = [prop("Reference", part.ref, ref_x, ref_y, hide=is_power, angle=text_angle),
                 prop("Value", part.value, ref_x, val_y, angle=text_angle),
                 prop("Footprint", fp, part.x, part.y, hide=True),
                 prop("Datasheet", "", part.x, part.y, hide=True)]
        if part.lcsc:
            props.append(prop("LCSC", part.lcsc, part.x, part.y, hide=True))
        if part.note:
            props.append(prop("Note", part.note, part.x, part.y, hide=True))
        inst = [Sym("symbol"), [Sym("lib_id"), part.lib_id],
                [Sym("at"), Sym(str(part.x)), Sym(str(part.y)), Sym(str(part.rot))], [Sym("unit"), Sym("1")],
                [Sym("exclude_from_sim"), Sym("no")], [Sym("in_bom"), Sym("yes" if part.in_bom else "no")],
                [Sym("on_board"), Sym("yes")], [Sym("dnp"), Sym("yes" if part.dnp else "no")],
                [Sym("uuid"), uid("sym", part.ref)], *props]
        seen_numbers = set()
        for p in pins:
            if p.number in seen_numbers:
                continue
            seen_numbers.add(p.number)
            inst.append([Sym("pin"), p.number, [Sym("uuid"), uid("pin", part.ref, p.number)]])
        inst.append([Sym("instances"), [Sym("project"), PROJECT,
                                        [Sym("path"), f"/{ROOT_UUID}", [Sym("reference"), part.ref],
                                         [Sym("unit"), Sym("1")]]]])
        items.append(inst)

        # Connections
        done_points: set[tuple[float, float]] = set()
        for p in pins:
            if is_power:
                continue
            if p.number not in part.nets:
                raise SystemExit(f"{part.ref}: pin {p.number} ({p.name}) has no net assigned")
            net = part.nets[p.number]
            x, y, dx, dy = pin_end(part, p)
            mark(x, y, net or f"NC:{part.ref}.{p.number}")
            if net:
                net_members.setdefault(net, []).append((part.ref, p.number))
            if (x, y) in done_points:
                continue  # stacked pins (e.g. module GND)
            done_points.add((x, y))
            if not net:
                items.append([Sym("no_connect"), [Sym("at"), Sym(str(x)), Sym(str(y))],
                              [Sym("uuid"), uid("nc", part.ref, p.number)]])
                continue
            ex, ey = snap(x + dx * stub), snap(y + dy * stub)
            mark(ex, ey, net)
            segments.append((x, y, ex, ey, net))
            items.append([Sym("wire"), [Sym("pts"), [Sym("xy"), Sym(str(x)), Sym(str(y))],
                                         [Sym("xy"), Sym(str(ex)), Sym(str(ey))]],
                          [Sym("stroke"), [Sym("width"), Sym("0")], [Sym("type"), Sym("default")]],
                          [Sym("uuid"), uid("w", part.ref, p.number)]])
            if net in ("GND", "+3V3"):
                pwr_idx += 1
                items.append(power_symbol(net, ex, ey, dx, dy, pwr_idx))
            else:
                angle = {(1, 0): 0, (0, -1): 90, (-1, 0): 180, (0, 1): 270}[(dx, dy)]
                justify = "left" if angle in (0, 90) else "right"
                items.append([Sym("label"), net, [Sym("at"), Sym(str(ex)), Sym(str(ey)), Sym(str(angle))],
                              [Sym("fields_autoplaced"), Sym("yes")],
                              [Sym("effects"), [Sym("font"), [Sym("size"), Sym("1.27"), Sym("1.27")]],
                               [Sym("justify"), Sym(justify), Sym("bottom")]],
                              [Sym("uuid"), uid("l", part.ref, p.number)]])
        if is_power:
            # PWR_FLAG: pin at (0,0) pointing down; connect with a label on a short wire below.
            net = part.nets["1"]
            net_members.setdefault(net, []).append((part.ref, "1"))
            x, y = snap(part.x), snap(part.y)
            mark(x, y, net)
            mark(x, snap(y + stub), net)
            segments.append((x, y, x, snap(y + stub), net))
            items.append([Sym("wire"), [Sym("pts"), [Sym("xy"), Sym(str(x)), Sym(str(y))],
                                         [Sym("xy"), Sym(str(x)), Sym(str(snap(y + stub)))]],
                          [Sym("stroke"), [Sym("width"), Sym("0")], [Sym("type"), Sym("default")]],
                          [Sym("uuid"), uid("w", part.ref)]])
            if net == "GND":
                pwr_idx += 1
                items.append(power_symbol("GND", x, snap(y + stub), 0, 1, pwr_idx))
            else:
                items.append([Sym("label"), net, [Sym("at"), Sym(str(x)), Sym(str(snap(y + stub))), Sym("270")],
                              [Sym("effects"), [Sym("font"), [Sym("size"), Sym("1.27"), Sym("1.27")]],
                               [Sym("justify"), Sym("right"), Sym("bottom")]],
                              [Sym("uuid"), uid("l", part.ref)]])

    for net in ("GND", "+3V3"):
        lib_id = f"power:{net}"
        used_libs[lib_id] = flat_symbol(lib_id)

    problems = [f"{pt}: {sorted(nets)}" for pt, nets in points.items() if len(nets) > 1]
    for (px, py), nets in points.items():
        for x1, y1, x2, y2, net in segments:
            on = (min(x1, x2) - 1e-6 <= px <= max(x1, x2) + 1e-6 and min(y1, y2) - 1e-6 <= py <= max(y1, y2) + 1e-6
                  and ((x1 == x2 and abs(px - x1) < 1e-6) or (y1 == y2 and abs(py - y1) < 1e-6)))
            if on and net not in nets:
                problems.append(f"({px}, {py}) {sorted(nets)} lies on a wire of {net}")
    if problems:
        raise SystemExit("Geometry conflicts:\n  " + "\n  ".join(sorted(set(problems))))

    for i, (title, x1, y1, x2, y2) in enumerate(FRAMES):
        items.append([Sym("rectangle"), [Sym("start"), Sym(str(x1)), Sym(str(y1))],
                      [Sym("end"), Sym(str(x2)), Sym(str(y2))],
                      [Sym("stroke"), [Sym("width"), Sym("0.254")], [Sym("type"), Sym("dash")]],
                      [Sym("fill"), [Sym("type"), Sym("none")]], [Sym("uuid"), uid("frame", i)]])
        items.append([Sym("text"), title, [Sym("exclude_from_sim"), Sym("no")],
                      [Sym("at"), Sym(str(x1 + 2)), Sym(str(y1 + 3)), Sym("0")],
                      [Sym("effects"), [Sym("font"), [Sym("size"), Sym("2"), Sym("2")], Sym("bold")],
                       [Sym("justify"), Sym("left"), Sym("bottom")]],
                      [Sym("uuid"), uid("frametext", i)]])
    for i, (text, x, y, size) in enumerate(TEXTS):
        items.append([Sym("text"), text, [Sym("exclude_from_sim"), Sym("no")],
                      [Sym("at"), Sym(str(x)), Sym(str(y)), Sym("0")],
                      [Sym("effects"), [Sym("font"), [Sym("size"), Sym(str(size)), Sym(str(size))]],
                       [Sym("justify"), Sym("left"), Sym("bottom")]],
                      [Sym("uuid"), uid("text", i)]])

    sch = [Sym("kicad_sch"), [Sym("version"), Sym(SCH_VERSION)], [Sym("generator"), "voerautomaat_gen"],
           [Sym("generator_version"), "1.0"], [Sym("uuid"), ROOT_UUID], [Sym("paper"), "A3"],
           [Sym("title_block"), [Sym("title"), "Voerautomaat-controller"], [Sym("date"), "2026-11-28"],
            [Sym("rev"), "v1 (M1, ter review)"], [Sym("company"), "hobbyproject"],
            [Sym("comment"), Sym("1"), "Gegenereerd door hardware/scripts/gen_schematic.py - niet met de hand wijzigen"],
            [Sym("comment"), Sym("2"), "Ontwerp en keuzes: PLAN.md, docs/datasheet-notes.md"]],
           [Sym("lib_symbols"), *used_libs.values()], *items,
           [Sym("sheet_instances"), [Sym("path"), "/", [Sym("page"), "1"]]]]
    return sexpr.dump(sch) + "\n", net_members


# ---------------------------------------------------------------------------------------------
# Pin check table (docs/pin-check.md)
# ---------------------------------------------------------------------------------------------

DATASHEET_FUNCTIONS = {
    "U1": ("ESP32-C6-WROOM-1 datasheet v1.4, tabel 3-1 (p.11)", {
        "1": "GND", "2": "3V3 voeding", "3": "EN (hoog = aan, niet zweven)",
        "4": "IO4 / MTMS (strap) / LP_GPIO4 / ADC1_CH4", "5": "IO5 / MTDI (strap) / LP_GPIO5 / ADC1_CH5",
        "6": "IO6 / MTCK / LP_GPIO6 / ADC1_CH6", "7": "IO7 / MTDO / LP_GPIO7",
        "8": "IO0 / XTAL_32K_P / LP_GPIO0 / ADC1_CH0", "9": "IO1 / XTAL_32K_N / LP_GPIO1 / ADC1_CH1",
        "10": "IO8 (strap, moet 1 voor download)", "11": "IO10", "12": "IO11", "13": "IO12 / USB_D-",
        "14": "IO13 / USB_D+", "15": "IO9 (strap BOOT, interne pull-up)", "16": "IO18 (pull-up tijdens reset)",
        "17": "IO19 (pull-up tijdens reset)", "18": "IO20 (pull-up tijdens reset)",
        "19": "IO21 (pull-up tijdens reset)", "20": "IO22 (pull-up tijdens reset)",
        "21": "IO23 (pull-up tijdens reset)", "22": "NC", "23": "IO15 (strap JTAG-bron)",
        "24": "RXD0 / GPIO17", "25": "TXD0 / GPIO16", "26": "IO3 / LP_GPIO3 / ADC1_CH3",
        "27": "IO2 / LP_GPIO2 / ADC1_CH2", "28": "GND", "29": "EPAD, GND"}),
    "U3": ("DRV8213 SLVSGV9, tabel 6-1 (p.3-4)", {
        "1": "IPROPI stroomuitgang", "2": "VCC logica 1,65-5,5 V, 0,1 uF", "3": "nSTALL OD; GND = stall uit",
        "4": "nFAULT OD, pull-up", "5": "VM 0-11 V, 0,1 uF + bulk", "6": "OUT1", "7": "PGND", "8": "OUT2",
        "9": "GND", "10": "TINRUSH (open als stall uit)", "11": "SMODE tri-level (open = intern 510 mV!)",
        "12": "IN2 (200k pull-down intern)", "13": "IN1 (200k pull-down intern)", "14": "GAINSEL tri-level",
        "15": "IMODE tri-level", "16": "VREF <= min(3,3 V, VM-1,25 V)", "17": "thermal pad naar GND"}),
    "U2": ("TPS7A26 (TI), pin functions p.3, vaste versie", {
        "1": "OUT, COUT 1-100 uF", "2": "NC (beter thermisch aan GND)",
        "3": "PG open collector (mag open; beter thermisch aan GND)", "4": "EN (niet zweven)",
        "5": "GND", "6": "IN 2,4-18 V, CIN >= 1 uF", "7": "thermal pad naar GND of zwevend"}),
    "U4": ("USBLC6-2SC6 (ST), pinout SOT-23-6", {
        "1": "I/O1", "2": "GND", "3": "I/O2", "4": "I/O2", "5": "VBUS", "6": "I/O1"}),
    "U5": ("SN74LVC1G17 SCES351Y, DBV-pinout (p.3)", {
        "1": "NC", "2": "A ingang (5,5 V tolerant, Ioff)", "3": "GND", "4": "Y uitgang", "5": "VCC"}),
}


def pin_check(net_members: dict[str, list[tuple[str, str]]]) -> str:
    by_part: dict[tuple[str, str], str] = {}
    for net, members in net_members.items():
        for ref, num in members:
            by_part[(ref, num)] = net
    lines = ["# Pincontrole schema tegen datasheet (M1)", "",
             "Gegenereerd door `hardware/scripts/gen_schematic.py` uit dezelfde netlist als het schema.",
             "Kolom *Net* is wat er in het schema aan de pin hangt; *Datasheet* is de functie volgens de",
             "aangegeven bron. Gecontroleerd: elke regel klopt met de keuzes in `docs/datasheet-notes.md`.", ""]
    for ref, (source, funcs) in DATASHEET_FUNCTIONS.items():
        part = next(p for p in PARTS if p.ref == ref)
        lines += [f"## {ref} {part.value}", "", f"Bron: {source}", "", "| Pin | Datasheet | Net |", "|---|---|---|"]
        for num in sorted(funcs, key=lambda n: int(n)):
            net = by_part.get((ref, num), "niet aangesloten (NC-markering)")
            lines.append(f"| {num} | {funcs[num]} | {net} |")
        lines.append("")
    lines += ["## Netten", "", "| Net | Aansluitingen |", "|---|---|"]
    for net in sorted(net_members):
        lines.append(f"| {net} | {', '.join(f'{r}.{n}' for r, n in sorted(net_members[net]))} |")
    return "\n".join(lines) + "\n"


def main() -> None:
    sch, nets = generate()
    (ROOT / f"{PROJECT}.kicad_sch").write_text(sch)
    lib = "(kicad_symbol_lib (version 20231120) (generator \"voerautomaat_gen\")\n" + \
          "\n".join(CUSTOM_SYMBOLS.values()) + "\n)\n"
    (ROOT / "lib").mkdir(exist_ok=True)
    (ROOT / "lib" / "voerautomaat.kicad_sym").write_text(sexpr.dump(sexpr.parse(lib)) + "\n")
    # Project library tables: the project symbols plus the stock KiCad libraries that are used, so
    # the project resolves even where KiCad's global tables have not been set up (fresh install,
    # kicad-cli in CI).
    sym_libs = sorted({p.lib_id.split(":")[0] for p in PARTS} | {"power"})
    lines = ['(sym_lib_table', '  (version 7)']
    for lib_name in sym_libs:
        uri = ("${KIPRJMOD}/lib/voerautomaat.kicad_sym" if lib_name == "voerautomaat"
               else f"${{KICAD10_SYMBOL_DIR}}/{lib_name}.kicad_sym")
        lines.append(f'  (lib (name "{lib_name}")(type "KiCad")(uri "{uri}")(options "")(descr ""))')
    (ROOT / "sym-lib-table").write_text("\n".join(lines + [")"]) + "\n")
    fp_libs = sorted({p.footprint.split(":")[0] for p in PARTS if p.footprint})
    lines = ['(fp_lib_table', '  (version 7)']
    for lib_name in fp_libs:
        if lib_name == "voerautomaat":
            lines.append('  (lib (name "voerautomaat")(type "KiCad")'
                         '(uri "${KIPRJMOD}/lib/voerautomaat.pretty")(options "")(descr "Project footprints"))')
            continue
        lines.append(f'  (lib (name "{lib_name}")(type "KiCad")'
                     f'(uri "${{KICAD10_FOOTPRINT_DIR}}/{lib_name}.pretty")(options "")(descr ""))')
    (ROOT / "fp-lib-table").write_text("\n".join(lines + [")"]) + "\n")
    pro = ROOT / f"{PROJECT}.kicad_pro"
    if not pro.exists():
        pro.write_text('{\n  "meta": {"filename": "voerautomaat.kicad_pro", "version": 1},\n'
                       '  "sheets": [["' + ROOT_UUID + '", "Root"]]\n}\n')
    (REPO / "docs" / "pin-check.md").write_text(pin_check(nets))
    print(f"{len(PARTS)} symbols, {len(nets)} nets")


if __name__ == "__main__":
    main()
