#!/usr/bin/env python3
"""Creates the PCB (outline, footprints, nets, placement, silkscreen, rules) from the schematic.

Run with KiCad's bundled Python (pcbnew):
  /Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 \
      hardware/scripts/gen_board.py

The netlist comes from `kicad-cli sch export netlist`, so the board always matches the schematic.
Placement is written below as code (PLACEMENT), so it is reproducible and reviewable. No routing:
routing is a later step (M3 part 2).
"""

from __future__ import annotations

import math
import subprocess
import sys
import tempfile
from pathlib import Path

import pcbnew

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sexpr  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
KICAD_CLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
STOCK_FP = Path("/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints")
PROJECT_FP = ROOT / "lib" / "voerautomaat.pretty"
BOARD_FILE = ROOT / "voerautomaat.kicad_pcb"

# Board origin on the KiCad page; all coordinates below are relative to the top-left board corner.
OX, OY = 100.0, 100.0
W, H = 45.0, 55.0

# ESP32-C6-MINI-1 position. Antenna end flush with the top edge (0.5 mm inset), module 0.5 mm from
# the right edge. Footprint origin = centre of the pad field; module body x +-6.6, y -11.0..+5.6,
# antenna area y -11.0..-5.6 (KiCad footprint F.Fab, module datasheet fig. 11-1).
MOD_X, MOD_Y = W - 0.5 - 6.6, 0.5 + 11.0
# Antenna clearance (ESP32-C6 Hardware Design Guidelines §1.4.7, fig. 25): no board under and next
# to the antenna; clearance area >= 15 mm to the side of the antenna, 6 mm deep, antenna at the
# board edge. Implemented as a notch in the outline: from 15 mm left of the module to the right
# edge, down to 0.1 mm below the antenna/pad boundary (keeps 0.4 mm board edge clearance to the
# top row of module pads). This equals the KiCad footprint's own antenna keep-out (x +-21.6 mm).
NOTCH_X = MOD_X - 6.6 - 15.0
NOTCH_Y = MOD_Y - 5.7

HOLES = [(3.5, 3.5), (3.5, H - 3.5), (W - 3.5, H - 3.5), (W - 3.5, 22.5)]
HOLE_KEEPOUT_R = 3.5  # M3 pan head (5.5 mm) plus margin; no parts and no copper on either side

# ref: (x, y, rotation_deg). KiCad rotation is counter-clockwise as seen from the top.
PLACEMENT: dict[str, tuple[float, float, float]] = {
    # --- MCU, crystal, decoupling (top right) ---
    "U1": (MOD_X, MOD_Y, 0),
    "Y1": (32.6, 20.0, 180),     # pad 1 (XTAL_P) on the left, under module pin 12
    "C11": (31.2, 23.2, 90),
    "C12": (34.0, 23.2, 90),
    "C7": (29.4, 9.1, 90),       # at module pin 3 (3V3)
    "C6": (29.2, 12.8, 90),
    "C5": (26.6, 9.0, 90),
    "R12": (29.4, 16.6, 0),      # EN RC next to module pin 8
    "C13": (26.0, 16.6, 0),
    "D2": (39.4, 45.4, 0),      # status LED next to the BOOT button (IO8 also straps boot)
    "R14": (41.6, 41.0, 90),
    "R15": (43.4, 41.0, 90),
    # --- LDO and power path (between the motor section and the module) ---
    "C4": (17.6, 8.0, 90),
    "C3": (19.6, 8.0, 90),
    "U2": (22.6, 8.0, 0),
    "Q2": (18.4, 12.6, 0),
    "R2": (18.4, 15.8, 0),
    "D1": (24.2, 13.6, 0),
    # --- Battery in -> Q1 -> C1 -> DRV8213 -> motor: one short loop, top left ---
    "J1": (4.0, 11.8, 270),
    "Q1": (10.0, 9.5, 0),
    "R1": (10.0, 12.6, 0),
    "C1": (10.0, 15.6, 0),
    "C2": (13.6, 15.6, 90),
    "U3": (11.0, 21.0, 0),
    "J2": (4.0, 22.0, 270),
    "C16": (14.8, 19.4, 90),     # VCC decoupling at the driver
    "R30": (14.8, 22.6, 90),
    "R17": (16.4, 19.4, 90),
    "R18": (16.4, 22.6, 90),
    "R21": (18.0, 19.4, 90),
    "R19": (19.6, 19.4, 90),
    "R20": (19.6, 22.6, 90),
    "R16": (9.0, 24.6, 0),       # RIPROPI and filter at the IPROPI pin
    "C14": (12.2, 24.6, 0),
    # --- Battery voltage measurement ---
    "Q4": (21.0, 27.0, 0),
    "R4": (21.0, 30.2, 0),
    "Q5": (17.2, 29.0, 90),
    "R5": (24.6, 27.0, 90),
    "R6": (26.2, 27.0, 90),
    "C9": (27.8, 27.0, 90),
    "R7": (25.4, 30.6, 0),
    # --- Feed button J4 (left edge) ---
    "J4": (4.0, 32.2, 270),
    "D5": (9.6, 30.4, 0),
    "D6": (9.6, 32.6, 0),
    "D7": (9.6, 34.6, 0),
    "R25": (12.8, 32.6, 90),
    "R26": (14.4, 32.6, 90),
    "C19": (16.2, 32.9, 90),
    # --- Expansion header (not fitted) and I2C ---
    "J5": (9.0, 39.0, 90),
    "R27": (18.0, 35.4, 0),
    "R28": (21.4, 35.4, 0),
    "D9": (24.6, 35.4, 0),
    "D10": (27.8, 35.4, 0),
    # --- Rotation sensor J3 (bottom edge) ---
    "J3": (10.4, 51.0, 0),
    "D3": (10.4, 45.2, 0),
    "D4": (13.6, 45.2, 0),
    "R22": (19.0, 44.9, 0),
    "JP1": (19.0, 42.6, 0),
    "R23": (22.6, 46.0, 90),
    "R24": (24.2, 46.0, 90),
    "C17": (25.8, 46.0, 90),
    "U5": (27.0, 51.4, 0),
    "C18": (30.6, 51.4, 90),
    "JP2": (21.0, 52.0, 0),
    # --- USB-C (right edge) ---
    "J6": (41.4, 31.6, 90),
    "U4": (33.2, 31.6, 0),
    "R10": (34.0, 27.6, 0),
    "R11": (34.0, 35.4, 0),
    "R8": (30.0, 28.0, 90),
    "R9": (30.0, 35.0, 90),
    # --- Buttons ---
    "SW1": (28.0, 41.0, 0),
    "SW2": (36.0, 41.0, 0),
    "R13": (36.0, 45.4, 0),
    # --- Test points ---
    "TP1": (21.0, 33.0, 0),
    "TP2": (22.0, 19.5, 0),
    "TP3": (25.0, 19.5, 0),
    "TP4": (28.0, 19.5, 0),
    "TP5": (22.0, 22.6, 0),
    "TP6": (25.0, 22.6, 0),
}
for i, (hx, hy) in enumerate(HOLES):
    PLACEMENT[f"H{i + 1}"] = (hx, hy, 0)

# Connector silkscreen: (text, x, y, size, justify) relative to board origin
SILK_TEXTS = [
    # Connector function names with pin 1 / polarity, in the free strip above each connector
    # (left-edge connectors have pin 1 at the top, J3 has pin 1 on the left).
    ("1:+ BAT", 0.6, 8.0, 1.0, "left"),
    ("MOTOR", 0.6, 18.2, 1.0, "left"),
    ("1:V KNOP", 0.6, 28.4, 1.0, "left"),
    ("1DRV 2SIG 3COM", 7.6, 47.3, 1.0, "left"),
    ("J5 1:3V3", 7.6, 36.4, 1.0, "left"),
    # Jumpers and their default state
    ("JP1 open", 7.6, 42.6, 1.0, "left"),
    ("JP2 1-2=GND", 18.6, 49.0, 1.0, "left"),
    # Buttons, USB, board name
    ("RST", 26.8, 37.2, 1.0, "left"),
    ("BOOT", 34.4, 37.2, 1.0, "left"),
    ("USB", 38.2, 37.8, 1.0, "left"),
    ("Voerautomaat v1", 31.9, 47.6, 1.0, "left"),
]

# JLCPCB 2-layer standard capabilities, read from https://jlcpcb.com/capabilities/pcb-capabilities
# on 2026-11-30 (page shows "(c) 2026 JLCPCB.COM", no update date). Values in mm.
JLC = {
    "min_track": 0.10, "min_clearance": 0.10, "min_via_drill": 0.15, "min_via_diameter": 0.25,
    "min_annular": 0.18, "min_pth_drill": 0.15, "min_npth": 0.50, "hole_to_hole": 0.20,
    "edge_clearance": 0.20, "silk_line": 0.15, "silk_text_height": 1.0, "silk_to_pad": 0.15,
    "mask_bridge": 0.10,
}


def write_project_rules() -> None:
    """Design rules into voerautomaat.kicad_pro (kicad-cli DRC reads them from there) and the
    JLCPCB-specific custom rules into voerautomaat.kicad_dru."""
    import json
    pro_path = ROOT / "voerautomaat.kicad_pro"
    pro = json.loads(pro_path.read_text())
    board = pro.setdefault("board", {})
    ds = board.setdefault("design_settings", {})
    ds["rules"] = {
        "min_clearance": JLC["min_clearance"],
        "min_copper_edge_clearance": JLC["edge_clearance"],
        "min_hole_clearance": 0.25,          # not on the JLC page read; conservative
        "min_hole_to_hole": JLC["hole_to_hole"],
        "min_microvia_diameter": 0.2,
        "min_microvia_drill": 0.1,
        "min_resolved_spokes": 2,
        "min_silk_clearance": 0.0,           # silk-to-silk; JLC has no such rule
        "min_text_height": JLC["silk_text_height"],
        "min_text_thickness": JLC["silk_line"],
        "min_through_hole_diameter": JLC["min_pth_drill"],
        "min_track_width": JLC["min_track"],
        "min_via_annular_width": JLC["min_annular"],
        "min_via_diameter": JLC["min_via_diameter"],
        "solder_mask_to_copper_clearance": 0.0,
        "use_height_for_length_calcs": True,
    }
    ds.setdefault("defaults", {})["silk_text_size_h"] = 1.0
    ds["defaults"]["silk_text_size_v"] = 1.0
    ds["defaults"]["silk_text_thickness"] = 0.15
    ds["defaults"]["silk_line_width"] = 0.15
    pro["net_settings"] = {"classes": [
        {"name": "Default", "clearance": 0.15, "track_width": 0.2, "via_diameter": 0.6, "via_drill": 0.3},
    ], "meta": {"version": 3}}
    pro_path.write_text(json.dumps(pro, indent=2) + "\n")
    (ROOT / "voerautomaat.kicad_dru").write_text(
        "(version 1)\n"
        "# JLCPCB 2-layer standard process, from https://jlcpcb.com/capabilities/pcb-capabilities\n"
        "# read 2026-11-30 (page: (c) 2026 JLCPCB.COM, no update date). Generated by gen_board.py.\n"
        "(rule \"JLC PTH pad hole to hole 0.45 mm\"\n"
        "  (condition \"A.Type == 'Pad' && B.Type == 'Pad' && A.Pad_Type == 'Through-hole' && B.Pad_Type == 'Through-hole'\")\n"
        "  (constraint hole_to_hole (min 0.45mm)))\n"
        "(rule \"JLC NPTH minimum 0.5 mm\"\n"
        "  (condition \"A.Pad_Type == 'NPTH, mechanical'\")\n"
        "  (constraint hole_size (min 0.5mm)))\n"
        "# Silkscreen to pad (JLC 0.15 mm) is checked by KiCad's silk_over_copper test, using\n"
        "# the solder mask openings; silk is clipped at the mask by the fab anyway.\n")


def mm(v: float) -> int:
    return pcbnew.FromMM(v)


def pt(x: float, y: float) -> pcbnew.VECTOR2I:
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


def export_netlist() -> list:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "net.net"
        subprocess.run([KICAD_CLI, "sch", "export", "netlist", "-o", str(out), str(ROOT / "voerautomaat.kicad_sch")],
                       check=True, capture_output=True)
        return sexpr.parse(out.read_text())


def load_footprint(fp_id: str) -> pcbnew.FOOTPRINT:
    lib, name = fp_id.split(":")
    path = PROJECT_FP if lib == "voerautomaat" else STOCK_FP / f"{lib}.pretty"
    fp = pcbnew.FootprintLoad(str(path), name)
    if fp is None:
        raise SystemExit(f"footprint not found: {fp_id}")
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


def add_line(board: pcbnew.BOARD, layer: int, x1: float, y1: float, x2: float, y2: float, width: float) -> None:
    seg = pcbnew.PCB_SHAPE(board)
    seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
    seg.SetStart(pt(x1, y1))
    seg.SetEnd(pt(x2, y2))
    seg.SetLayer(layer)
    seg.SetWidth(mm(width))
    board.Add(seg)


def add_text(board: pcbnew.BOARD, text: str, x: float, y: float, size: float, layer: int, justify: str = "left") -> None:
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(pt(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(max(0.15, size * 0.15)))
    t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT if justify == "left" else pcbnew.GR_TEXT_H_ALIGN_CENTER)
    board.Add(t)


def add_keepout_circle(board: pcbnew.BOARD, x: float, y: float, r: float, name: str) -> None:
    zone = pcbnew.ZONE(board)
    zone.SetIsRuleArea(True)
    zone.SetDoNotAllowTracks(True)
    zone.SetDoNotAllowVias(True)
    zone.SetDoNotAllowPads(False)
    zone.SetDoNotAllowZoneFills(True)
    zone.SetDoNotAllowFootprints(False)  # parts are kept out by the hole's 3.5 mm courtyard
    zone.SetZoneName(name)
    lset = pcbnew.LSET()
    lset.AddLayer(pcbnew.F_Cu)
    lset.AddLayer(pcbnew.B_Cu)
    zone.SetLayerSet(lset)
    outline = zone.Outline()
    outline.NewOutline()
    for i in range(32):
        a = 2 * math.pi * i / 32
        outline.Append(mm(OX + x + r * math.cos(a)), mm(OY + y + r * math.sin(a)))
    board.Add(zone)


def design_rules(board: pcbnew.BOARD) -> None:
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    ds.SetBoardThickness(mm(1.6))
    ds.m_MinClearance = mm(JLC["min_clearance"])
    ds.m_TrackMinWidth = mm(JLC["min_track"])
    ds.m_ViasMinSize = mm(JLC["min_via_diameter"])
    ds.m_MinThroughDrill = mm(JLC["min_via_drill"])
    ds.m_ViasMinAnnularWidth = mm(JLC["min_annular"])
    ds.m_HoleToHoleMin = mm(JLC["hole_to_hole"])
    ds.m_CopperEdgeClearance = mm(JLC["edge_clearance"])
    ds.m_SilkClearance = mm(JLC["silk_to_pad"])
    ds.m_SolderMaskMinWidth = mm(JLC["mask_bridge"])
    ds.m_MinSilkTextHeight = mm(JLC["silk_text_height"]) if hasattr(ds, "m_MinSilkTextHeight") else None


def build() -> pcbnew.BOARD:
    net_tree = export_netlist()
    comps = sexpr.find(net_tree, "components")
    nets = sexpr.find(net_tree, "nets")

    board = pcbnew.BOARD()
    design_rules(board)

    # Outline with antenna notch (clockwise from top-left).
    outline = [(0, 0), (NOTCH_X, 0), (NOTCH_X, NOTCH_Y), (W, NOTCH_Y), (W, H), (0, H)]
    for (x1, y1), (x2, y2) in zip(outline, outline[1:] + outline[:1]):
        add_line(board, pcbnew.Edge_Cuts, x1, y1, x2, y2, 0.1)

    # Nets
    net_items: dict[str, pcbnew.NETINFO_ITEM] = {}
    pad_net: dict[tuple[str, str], str] = {}
    for net in sexpr.find_all(nets, "net"):
        name = sexpr.find(net, "name")[1]
        item = pcbnew.NETINFO_ITEM(board, name)
        board.Add(item)
        net_items[name] = item
        for node in sexpr.find_all(net, "node"):
            pad_net[(sexpr.find(node, "ref")[1], sexpr.find(node, "pin")[1])] = name

    placed = []
    for comp in sexpr.find_all(comps, "comp"):
        ref = sexpr.find(comp, "ref")[1]
        fp_id = sexpr.find(comp, "footprint")[1]
        if not fp_id:
            continue
        fp = load_footprint(fp_id)
        fp.SetReference(ref)
        fp.SetValue(sexpr.find(comp, "value")[1])
        # Reference designators go to the assembly layer (F.Fab, also in the assembly drawing);
        # the silkscreen is kept for function names, pin 1 and polarity, which the owner needs.
        fp.Reference().SetLayer(pcbnew.F_Fab)
        fp.Value().SetVisible(False)

        tstamp = sexpr.find(comp, "tstamps")[1]
        fp.SetPath(pcbnew.KIID_PATH(f"/{tstamp}"))
        fields = sexpr.find(comp, "fields")
        for f in sexpr.find_all(fields, "field") if fields else []:
            name = sexpr.find(f, "name")[1]
            if name in ("Footprint", "Datasheet", "Description") or len(f) < 3:
                continue
            # Copy symbol fields (LCSC, Note) so the board matches the schematic (parity check).
            fp.SetField(name, f[2])
            field = next(f2 for f2 in fp.GetFields() if f2.GetName() == name)
            field.SetVisible(False)
            field.SetLayer(pcbnew.F_Fab)
        props = {sexpr.find(pr, "name")[1] for pr in sexpr.find_all(comp, "property")}
        if "dnp" in props:
            fp.SetDNP(True)
        if "exclude_from_bom" in props:
            fp.SetExcludedFromBOM(True)
        if ref not in PLACEMENT:
            raise SystemExit(f"no placement for {ref}")
        x, y, rot = PLACEMENT[ref]
        board.Add(fp)
        fp.SetPosition(pt(x, y))
        fp.SetOrientationDegrees(rot)
        for pad in fp.Pads():
            num = pad.GetNumber()
            name = pad_net.get((ref, num))
            if name:
                pad.SetNet(net_items[name])
        placed.append(fp)

    for i, (hx, hy) in enumerate(HOLES):
        add_keepout_circle(board, hx, hy, HOLE_KEEPOUT_R, f"screw head H{i + 1}")

    for text, x, y, size, just in SILK_TEXTS:
        add_text(board, text, x, y, size, pcbnew.F_SilkS, just)
    return board


def report_overlaps(board: pcbnew.BOARD) -> None:
    """Quick courtyard bounding-box check, to iterate on PLACEMENT before running DRC."""
    boxes = []
    for fp in board.GetFootprints():
        cy = fp.GetCourtyard(pcbnew.F_CrtYd)
        if cy.OutlineCount() == 0:
            continue
        bb = cy.BBox()
        boxes.append((fp.GetReference(), pcbnew.ToMM(bb.GetLeft()) - OX, pcbnew.ToMM(bb.GetTop()) - OY,
                      pcbnew.ToMM(bb.GetRight()) - OX, pcbnew.ToMM(bb.GetBottom()) - OY))
    for ref, x1, y1, x2, y2 in boxes:
        if ref == "U1":
            continue  # its courtyard includes the antenna keep-out; checked by DRC
        if x1 < -0.01 or y1 < -0.01 or x2 > W + 0.01 or y2 > H + 0.01:
            print(f"  outside board: {ref} ({x1:.2f},{y1:.2f})-({x2:.2f},{y2:.2f})")


def main() -> None:
    write_project_rules()
    board = build()
    report_overlaps(board)
    board.Save(str(BOARD_FILE))
    print(f"wrote {BOARD_FILE} ({len(board.GetFootprints())} footprints, {board.GetNetCount()} nets)")


if __name__ == "__main__":
    main()
