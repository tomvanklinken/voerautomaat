#!/usr/bin/env python3
"""Project footprints whose land pattern differs from the KiCad stock footprint.

Each one starts from the KiCad stock footprint and gets the pad geometry of the manufacturer's
recommended land pattern (sources in docs/footprint-check.md). Output: hardware/lib/voerautomaat.pretty/
"""

from __future__ import annotations

from pathlib import Path

import sexpr
from sexpr import Sym

ROOT = Path(__file__).resolve().parents[1]
STOCK = Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints")
OUT = ROOT / "lib" / "voerautomaat.pretty"


def load(lib: str, name: str) -> list:
    return sexpr.parse((STOCK / f"{lib}.pretty" / f"{name}.kicad_mod").read_text())


def set_xy(node: list, key: str, x: float, y: float) -> None:
    item = sexpr.find(node, key)
    item[1], item[2] = Sym(f"{x:g}"), Sym(f"{y:g}")


def courtyard(fp: list, half_w: float, half_h: float) -> None:
    """Replaces the front courtyard with a rectangle of the given half sizes."""
    fp[:] = [x for x in fp if not (isinstance(x, list) and x and x[0] in ("fp_line", "fp_rect")
                                   and sexpr.find(x, "layer") and sexpr.find(x, "layer")[1] == "F.CrtYd")]
    fp.append(sexpr.parse(f'(fp_rect (start {-half_w} {-half_h}) (end {half_w} {half_h}) '
                          f'(stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd"))'))


def retitle(fp: list, name: str, descr: str) -> None:
    fp[1] = name
    d = sexpr.find(fp, "descr")
    if d:
        d[1] = descr
    for prop in sexpr.find_all(fp, "property"):
        if prop[1] == "Value":
            prop[2] = name
    model = sexpr.find(fp, "model")
    # keep the stock 3D model reference (same package)
    _ = model


def drv8213_rte() -> list:
    """TI RTE0016C example board layout (DRV8213 datasheet p.58): 16 x 0.6 x 0.24 mm pads,
    pitch 0.5 mm, pad centres on a 2.8 mm square, exposed pad 1.68 x 1.68 mm."""
    fp = load("Package_DFN_QFN", "WQFN-16-1EP_3x3mm_P0.5mm_EP1.68x1.68mm")
    retitle(fp, "TI_RTE0016C_WQFN-16_3x3mm_EP1.68mm",
            "TI RTE0016C land pattern (DRV8213 SLVSGV9 p.58): pads 0.6x0.24, pitch 0.5, EP 1.68")
    for pad in sexpr.find_all(fp, "pad"):
        num = pad[1]
        if not num or num == "17":
            continue
        n = int(num)
        at = sexpr.find(pad, "at")
        size = sexpr.find(pad, "size")
        x, y = float(at[1]), float(at[2])
        if n in (1, 2, 3, 4, 9, 10, 11, 12):        # left/right rows: long side along x
            x = 1.4 if x > 0 else -1.4
            size[1], size[2] = Sym("0.6"), Sym("0.24")
        else:                                       # top/bottom rows
            y = 1.4 if y > 0 else -1.4
            size[1], size[2] = Sym("0.24"), Sym("0.6")
        at[1], at[2] = Sym(f"{x:g}"), Sym(f"{y:g}")
    courtyard(fp, 2.0, 2.0)
    return fp


def tps7a26_drv() -> list:
    """TI DRV0006A example board layout (TPS7A26 datasheet p.31): 6 x 0.45 x 0.3 mm pads,
    pitch 0.65 mm, pad centres 1.95 mm apart, exposed pad 1.0 x 1.6 mm."""
    fp = load("Package_SON", "WSON-6-1EP_2x2mm_P0.65mm_EP1x1.6mm")
    retitle(fp, "TI_DRV0006A_WSON-6_2x2mm_EP1x1.6mm",
            "TI DRV0006A land pattern (TPS7A26 p.31): pads 0.45x0.3, pitch 0.65, EP 1.0x1.6")
    for pad in sexpr.find_all(fp, "pad"):
        num = pad[1]
        if not num or num == "7":
            continue
        at = sexpr.find(pad, "at")
        size = sexpr.find(pad, "size")
        at[1] = Sym("0.975" if float(at[1]) > 0 else "-0.975")
        size[1], size[2] = Sym("0.45"), Sym("0.3")
    courtyard(fp, 1.45, 1.25)
    return fp


def lbat54h_sod323() -> list:
    """LRC LBAT54HT1G soldering footprint (datasheet p.3): 0.63 x 0.83 mm pads, 1.60 mm gap,
    2.85 mm overall. Pad 1 = cathode."""
    fp = load("Diode_SMD", "D_SOD-323")
    retitle(fp, "LRC_SOD-323_LBAT54H", "LRC SOD-323 soldering footprint (LBAT54HT1G p.3): pads 0.63x0.83")
    for pad in sexpr.find_all(fp, "pad"):
        at = sexpr.find(pad, "at")
        size = sexpr.find(pad, "size")
        at[1] = Sym("1.11" if float(at[1]) > 0 else "-1.11")
        size[1], size[2] = Sym("0.63"), Sym("0.83")
    courtyard(fp, 1.75, 0.95)
    return fp


def strip_silk(fp: list, keep=lambda item: False) -> None:
    """Removes F.SilkS graphics (not text fields) unless keep(item) is true."""
    def is_silk(x: list) -> bool:
        layer = sexpr.find(x, "layer")
        return bool(layer) and layer[1] == "F.SilkS" and x[0] in ("fp_line", "fp_rect", "fp_poly", "fp_arc", "fp_circle")
    fp[:] = [x for x in fp if not (isinstance(x, list) and x and is_silk(x) and not keep(x))]


def no_silk_copy(lib: str, name: str, new_name: str) -> list:
    """Passives and test points: same land pattern, no silkscreen outline (on a board this dense
    the outlines only collide with the neighbours; the position is on F.Fab)."""
    fp = load(lib, name)
    retitle(fp, new_name, f"{lib}:{name} without silkscreen outline (same pads)")
    strip_silk(fp)
    return fp


def esp32_c6_edge() -> list:
    """ESP32-C6-MINI-1 with the antenna at the board edge: silkscreen lines in the antenna area
    (y < -5.4, which is outside the board) removed. Pads, keep-out zone and courtyard unchanged."""
    fp = load("RF_Module", "ESP32-C6-MINI-1")
    retitle(fp, "ESP32-C6-MINI-1_AntennaEdge", "ESP32-C6-MINI-1, antenna over a board-edge notch; stock pads")

    def keep(item: list) -> bool:
        ys = [float(sexpr.find(item, k)[2]) for k in ("start", "end") if sexpr.find(item, k)]
        return not ys or min(ys) > -5.4
    strip_silk(fp, keep)
    return fp


def usb_c_hro() -> list:
    """HRO TYPE-C-31-M-12 without silkscreen (the shell outline runs over the board edge)."""
    fp = load("Connector_USB", "USB_C_Receptacle_HRO_TYPE-C-31-M-12")
    retitle(fp, "USB_C_Receptacle_HRO_TYPE-C-31-M-12_NoSilk", "HRO TYPE-C-31-M-12, stock pads, no silkscreen")
    strip_silk(fp)
    return fp


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    copies = [
        no_silk_copy("Resistor_SMD", "R_0603_1608Metric", "R_0603_1608Metric_NoSilk"),
        no_silk_copy("Capacitor_SMD", "C_0603_1608Metric", "C_0603_1608Metric_NoSilk"),
        no_silk_copy("Capacitor_SMD", "C_0805_2012Metric", "C_0805_2012Metric_NoSilk"),
        no_silk_copy("Capacitor_SMD", "C_1206_3216Metric", "C_1206_3216Metric_NoSilk"),
        no_silk_copy("Capacitor_SMD", "C_1210_3225Metric", "C_1210_3225Metric_NoSilk"),
        no_silk_copy("TestPoint", "TestPoint_Pad_D1.0mm", "TestPoint_Pad_D1.0mm_NoSilk"),
        esp32_c6_edge(),
        usb_c_hro(),
    ]
    for fp in (drv8213_rte(), tps7a26_drv(), lbat54h_sod323(), *copies):
        (OUT / f"{fp[1]}.kicad_mod").write_text(sexpr.dump(fp) + "\n")
        print("wrote", fp[1])


if __name__ == "__main__":
    main()
