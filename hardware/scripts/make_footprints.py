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


def kf350(poles: int) -> list:
    """Kefa KF350-3.5-<n>P screw terminal (drawing KF350-3.50 rev A, 21.03.13, from the LCSC
    datasheet of C474892/C474893). Written from the drawing, not from a stock footprint:
      pitch 3.50; hole 1.00 +0.10/-0 (pin 0.80 round) -> drill 1.1 (top of the tolerance, so the
      plated hole is never under 1.0), pad 2.0 mm; body P x 3.5 long (+0.45 interlock tab at the
      pin-1 end), 6.90 deep, 8.80 high; pin row 3.50 from the back and 3.40 from the wire-entry
      face; screws on top. Pin 1 is the hole marked with a cross in the drawing's PCB layout: the
      left one, looking at the wire entries.
    Origin at pin 1, wire entry towards +y (the board edge). The courtyard covers the body and
    the interlock tabs; wires leave past the board edge."""
    name = f"Kefa_KF350-3.5-{poles}P_1x{poles:02d}_P3.50mm_Horizontal"
    last = (poles - 1) * 3.5
    x0, x1 = -1.75 - 0.45, last + 1.75        # body incl. the tab at the pin-1 end
    y0, y1 = -3.50, 3.40                      # back face, wire-entry face
    items = [
        f'(footprint "{name}" (version 20260206) (generator "voerautomaat") (layer "F.Cu")',
        f'(descr "Kefa KF350-3.5-{poles}P screw terminal, pitch 3.5 mm, wire entry +y (Kefa drawing KF350-3.50 rev A)")',
        '(tags "screw terminal Kefa KF350 3.5mm")',
        '(property "Reference" "REF**" (at 0 -4.6 0) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))',
        f'(property "Value" "{name}" (at {last / 2:g} 5.2 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))',
        '(attr through_hole)',
        # body and screw heads on the assembly layer
        f'(fp_rect (start {x0:g} {y0:g}) (end {x1:g} {y1:g}) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))',
    ]
    for i in range(poles):
        items.append(f'(fp_circle (center {i * 3.5:g} 0) (end {i * 3.5 + 1.3:g} 0) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))')
    # silkscreen: back edge and sides (the wire-entry face is the board edge), pin-1 mark behind pin 1
    items += [
        f'(fp_line (start {x0 - 0.12:g} {y0 - 0.12:g}) (end {x1 + 0.12:g} {y0 - 0.12:g}) (stroke (width 0.15) (type solid)) (layer "F.SilkS"))',
        f'(fp_line (start {x0 - 0.12:g} {y0 - 0.12:g}) (end {x0 - 0.12:g} {y1 - 0.4:g}) (stroke (width 0.15) (type solid)) (layer "F.SilkS"))',
        f'(fp_line (start {x1 + 0.12:g} {y0 - 0.12:g}) (end {x1 + 0.12:g} {y1 - 0.4:g}) (stroke (width 0.15) (type solid)) (layer "F.SilkS"))',
        f'(fp_poly (pts (xy -0.5 {y0 - 0.5:g}) (xy 0.5 {y0 - 0.5:g}) (xy 0 {y0 - 0.15:g})) (stroke (width 0.1) (type solid)) (fill yes) (layer "F.SilkS"))',
        f'(fp_rect (start {x0 - 0.25:g} {y0 - 0.25:g}) (end {last + 1.75 + 0.45 + 0.25:g} {y1 + 0.25:g}) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd"))',
    ]
    # One filled arrow per pole, between the pin and the wire-entry face, pointing at that face.
    # The terminal fits its holes both ways round (pin row 3.5 / 3.4 mm from back / front) and
    # the outline alone does not say which side the wire enters: JLCPCB asked for confirmation
    # on the first order (2026-12-01). The arrows end up under the body; they are for the
    # assembler. Base 0.5 mm clear of the pad, tip 0.4 mm inside the wire-entry face.
    for i in range(poles):
        cx = i * 3.5
        items.append(f'(fp_poly (pts (xy {cx - 0.7:g} 1.5) (xy {cx + 0.7:g} 1.5) (xy {cx:g} {y1 - 0.4:g})) (stroke (width 0.1) (type solid)) (fill yes) (layer "F.SilkS"))')
    for i in range(poles):
        shape = "roundrect" if i == 0 else "circle"
        extra = " (roundrect_rratio 0.15)" if i == 0 else ""
        items.append(f'(pad "{i + 1}" thru_hole {shape} (at {i * 3.5:g} 0) (size 2 2) (drill 1.1) (layers "*.Cu" "*.Mask"){extra})')
    # 3D: no Kefa model; Phoenix PT 1,5/x-3,5-H (same pitch, similar body: -3.1..4.5 deep, 3D only)
    items.append(f'(model "${{KICAD10_3DMODEL_DIR}}/TerminalBlock_Phoenix.3dshapes/TerminalBlock_Phoenix_PT-1,5-{poles}-3.5-H_1x{poles:02d}_P3.50mm_Horizontal.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))')
    return sexpr.parse("\n".join(items) + ")")


def esp32_c6_wroom1() -> list:
    """ESP32-C6-WROOM-1 (Espressif datasheet v1.4, fig. 11-1 land pattern and table 3-1). KiCad 10
    has no C6-WROOM footprint; the ESP32-S3-WROOM-1 footprint has the same frame (18 x 25.5 mm,
    side pads 1.5 x 0.9 at x = +-8.75, pitch 1.27, pin 1 at y = -5.26, antenna keep-out x +-24,
    y up to -6.75), which matches fig. 11-1 dimension by dimension (pad 1 is 7.49 below the
    module top, pads 0.5 beyond the module edge, columns 17.5 apart). Changes against it:
      - the S3 bottom row (pads 15-26) does not exist on the C6: removed;
      - S3 right column 27..40 (bottom to top) becomes C6 15..28;
      - EPAD: the C6 has a 3.3 x 3.3 ground pad made of 3 x 3 squares of 0.8 mm (pitch 1.25),
        centre 7.495 right of the left pad column and 12.29 above the module bottom, i.e. at
        (-1.255, 0.46); the S3 exposed pad and its via holes are replaced by those nine pads
        "29" (vias are added on the board, in the gaps the datasheet marks).
    The 3D model is the S3-WROOM-1 (same body), so renders are approximate."""
    fp = load("RF_Module", "ESP32-S3-WROOM-1")
    retitle(fp, "ESP32-C6-WROOM-1", "ESP32-C6-WROOM-1 (Espressif datasheet v1.4 fig. 11-1), 28 pads + EPAD")
    out = []
    for item in fp:
        if isinstance(item, list) and item and item[0] == "pad":
            num = str(item[1])
            if num.isdigit() and 15 <= int(num) <= 26:
                continue
            if num in ("41", ""):  # S3 exposed pad, its vias and its paste windows
                continue
            if num.isdigit() and 27 <= int(num) <= 40:
                item[1] = str(int(num) - 12)
        out.append(item)
    fp[:] = out
    for i in range(3):
        for j in range(3):
            x, y = -1.255 + (i - 1) * 1.25, 0.46 + (j - 1) * 1.25
            fp.append(sexpr.parse(f'(pad "29" smd rect (at {x:g} {y:g}) (size 0.8 0.8) (layers "F.Cu" "F.Paste" "F.Mask"))'))
    # courtyard = module body + side pads (the S3 courtyard also covered its bottom pad row and
    # the antenna keep-out, which is a rule area of its own); no silkscreen over the antenna area,
    # which lies over the board-edge notch
    courtyard(fp, 9.75, 13.0)

    def keep(item: list) -> bool:
        ys = [float(sexpr.find(item, k)[2]) for k in ("start", "end") if sexpr.find(item, k)]
        return not ys or min(ys) > -6.4
    strip_silk(fp, keep)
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
        kf350(2),
        kf350(3),
        esp32_c6_wroom1(),
    ]
    for fp in (drv8213_rte(), tps7a26_drv(), lbat54h_sod323(), *copies):
        (OUT / f"{fp[1]}.kicad_mod").write_text(sexpr.dump(fp) + "\n")
        print("wrote", fp[1])


if __name__ == "__main__":
    main()
