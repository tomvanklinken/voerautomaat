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
# Module 3.0 mm from the right edge (was 0.5 mm): the module's right-side pins 25-31 need a
# fan-out channel on the top layer, otherwise every one of them drops to the bottom layer and
# cuts the GND plane. The antenna still sits over the notch, which runs to the board edge.
MOD_X, MOD_Y = W - 3.0 - 6.6, 0.5 + 11.0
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
    "Y1": (30.1, 20.0, 180),     # pad 1 (XTAL_P) on the left, under module pin 12
    "C11": (28.7, 23.2, 270),   # pin 1 (XTAL_P) towards the crystal
    "C12": (31.5, 23.2, 270),
    "C7": (26.9, 9.1, 90),       # at module pin 3 (3V3)
    "C6": (26.7, 12.8, 90),
    "C5": (24.1, 9.0, 90),
    "R12": (26.9, 16.6, 0),      # EN RC next to module pin 8
    "C13": (23.5, 16.6, 0),
    "D2": (39.4, 45.4, 0),      # status LED next to the BOOT button (IO8 also straps boot)
    "R14": (41.6, 41.0, 90),
    "R15": (43.4, 41.0, 90),
    # --- LDO and power path (between the motor section and the module) ---
    "C4": (15.1, 8.0, 90),
    "C3": (17.1, 8.0, 90),
    "U2": (20.1, 8.0, 0),
    "Q2": (15.9, 12.6, 0),
    "R2": (15.9, 15.8, 0),
    "D1": (21.7, 13.6, 0),
    # --- Battery in -> Q1 -> C1 -> DRV8213 -> motor: one short loop, top left ---
    "J1": (3.4, 12.7, 270),
    "Q1": (10.0, 13.2, 180),
    "R1": (8.2, 16.6, 90),
    "C1": (12.6, 17.8, 270),
    "C2": (8.6, 21.6, 90),
    "U3": (12.4, 25.0, 270),
    "J2": (3.4, 24.85, 270),
    "C16": (12.9, 21.6, 0),     # VCC decoupling at the driver
    "R30": (16.2, 24.8, 0),
    "R17": (16.2, 26.4, 0),
    "R18": (16.2, 28.0, 0),
    "R21": (19.6, 28.0, 0),
    "R19": (19.6, 24.8, 0),
    "R20": (19.6, 26.4, 0),
    "R16": (15.6, 21.8, 90),       # RIPROPI and filter at the IPROPI pin
    "C14": (17.2, 21.8, 90),
    # --- Battery voltage measurement ---
    "Q4": (22.0, 30.6, 0),
    "R4": (22.0, 33.7, 0),
    "Q5": (18.2, 31.6, 90),
    "R5": (25.6, 30.6, 90),
    "R6": (27.2, 30.6, 90),
    "C9": (29.0, 30.8, 90),
    "R7": (27.0, 33.7, 0),
    # --- Feed button J4 (left edge) ---
    "J4": (3.4, 36.0, 270),
    "D5": (9.6, 30.4, 0),
    "D6": (9.6, 32.6, 0),
    "D7": (9.6, 34.6, 0),
    "R25": (12.8, 32.6, 90),
    "R26": (14.4, 32.6, 90),
    "C19": (14.8, 35.6, 0),
    # --- Expansion header (not fitted) and I2C ---
    "J5": (10.5, 39.0, 90),
    "R27": (18.0, 35.4, 0),
    "R28": (21.4, 35.4, 0),
    "D9": (24.6, 35.4, 0),
    "D10": (27.8, 35.4, 0),
    # --- Rotation sensor J3 (bottom edge) ---
    "J3": (9.6, 51.6, 0),
    "D3": (10.4, 45.2, 0),
    "D4": (13.6, 45.2, 0),
    "R22": (19.0, 44.9, 0),
    "JP1": (20.0, 42.6, 0),
    "R23": (22.6, 46.0, 90),
    "R24": (24.2, 46.0, 90),
    "C17": (25.8, 46.0, 90),
    "U5": (31.8, 51.4, 0),
    "C18": (35.2, 51.4, 90),
    "JP2": (21.6, 52.0, 0),
    # --- USB-C (right edge) ---
    "J6": (41.4, 31.6, 90),
    "U4": (33.2, 31.6, 0),
    "R10": (34.0, 27.6, 0),
    "R11": (34.0, 35.4, 0),
    "R8": (31.6, 27.4, 90),
    "R9": (30.0, 35.0, 90),
    # --- Buttons ---
    "SW1": (28.0, 41.0, 0),
    "SW2": (36.0, 41.0, 0),
    "R13": (36.0, 45.4, 0),
    # --- Test points ---
    "TP1": (22.8, 42.2, 0),
    "TP2": (22.0, 19.5, 0),
    "TP3": (25.0, 19.5, 0),
    "TP4": (24.0, 26.0, 0),
    "TP5": (22.0, 22.6, 0),
    "TP6": (25.0, 22.6, 0),
}
for i, (hx, hy) in enumerate(HOLES):
    PLACEMENT[f"H{i + 1}"] = (hx, hy, 0)

# Connector silkscreen: (text, x, y, size, justify) relative to board origin
SILK_TEXTS = [
    # Screw terminals: the function of every terminal right behind it (readable with the wires
    # in), and a name in the free strip above each terminal block. Left edge: pin 1 at the top;
    # J3 (bottom edge): pin 1 on the left.
    ("BAT", 0.6, 8.6, 1.0, "left"),
    ("+", 7.35, 12.7, 1.0, "left"),
    ("-", 7.35, 16.2, 1.0, "left"),
    ("MOTOR", 0.6, 20.6, 1.0, "left"),
    ("M1", 7.35, 24.85, 1.0, "left"),
    ("M2", 7.35, 28.35, 1.0, "left"),
    ("KNOP", 0.6, 32.2, 1.0, "left"),
    ("V+", 7.35, 36.0, 1.0, "left"),
    ("IN", 7.35, 39.5, 1.0, "left"),
    ("GND", 7.35, 43.0, 1.0, "left"),
    ("DRV", 9.6, 47.0, 1.0, "center"),
    ("SIG", 13.1, 47.0, 1.0, "center"),
    ("COM", 16.6, 47.0, 1.0, "center"),
    ("J5 1:3V3", 10.0, 41.6, 1.0, "left"),
    # Jumpers and their default state
    ("JP1 open", 10.8, 43.2, 1.0, "left"),
    ("JP2=GND", 19.6, 49.0, 1.0, "left"),  # default: 1-2 closed, COM to GND
    # Buttons, USB, board name
    ("RST", 26.8, 37.2, 1.0, "left"),
    ("BOOT", 34.4, 37.2, 1.0, "left"),
    ("USB", 38.2, 37.8, 1.0, "left"),
    ("Voerautomaat v1", 31.9, 47.6, 1.0, "left"),
]

# JLCPCB multilayer (4-layer, 1 oz outer) capabilities, read from
# https://jlcpcb.com/capabilities/pcb-capabilities on 2026-11-30 (page shows "(c) 2026 JLCPCB.COM",
# no update date). Values in mm. The page lists no separate inner-layer track/space; this board
# has no tracks on the inner layers (In1 GND plane, In2 power pours), so that value is not needed.
# Vias: JLC's minimum is 0.15/0.25 mm, but the quote's default via option is "0.3mm/(0.4/0.45mm)";
# anything smaller costs extra (4-wire Kelvin test, TG155; trial upload 2026-11-30). So the
# rules here allow no via drill under 0.3 mm and no via pad under 0.45 mm.
JLC = {
    "min_track": 0.09, "min_clearance": 0.09, "min_via_drill": 0.30, "min_via_diameter": 0.45,
    "min_annular": 0.15, "min_pth_drill": 0.15, "min_npth": 0.50, "hole_to_hole": 0.20,
    "edge_clearance": 0.20, "via_hole_to_track": 0.20, "inner_via_hole_to_copper": 0.20,
    "inner_pth_hole_to_copper": 0.30, "silk_line": 0.15, "silk_text_height": 1.0, "silk_to_pad": 0.15,
    "mask_bridge": 0.10,
}
# Stackup "JLC04161H-7628" (identical to "No requirement" on https://jlcpcb.com/impedance, read
# 2026-11-30): 35 um Cu / 7628 prepreg 0.2104 mm / core 1.065 mm with 15.2 um (HOZ) Cu each side /
# 7628 prepreg 0.2104 mm / 35 um Cu, about 1.59 mm total.
STACKUP = {"outer_cu": 0.035, "inner_cu": 0.0152, "prepreg": 0.2104, "core": 1.065}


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
        "min_hole_clearance": JLC["via_hole_to_track"],
        "min_hole_to_hole": JLC["hole_to_hole"],
        "min_microvia_diameter": 0.2,
        "min_microvia_drill": 0.1,
        "min_resolved_spokes": 1,
        "min_silk_clearance": 0.0,           # silk-to-silk; JLC has no such rule
        "min_text_height": JLC["silk_text_height"],
        "min_text_thickness": JLC["silk_line"],
        "min_through_hole_diameter": JLC["min_pth_drill"],
        "min_track_width": JLC["min_track"],
        # JLC via minimum 0.25/0.15 mm = 0.05 mm ring; the 0.15 mm ring applies to plated
        # component holes and is a custom rule in the .kicad_dru.
        "min_via_annular_width": 0.05,
        "min_via_diameter": JLC["min_via_diameter"],
        "solder_mask_to_copper_clearance": 0.0,
        "use_height_for_length_calcs": True,
    }
    ds.setdefault("defaults", {})["silk_text_size_h"] = 1.0
    ds["defaults"]["silk_text_size_v"] = 1.0
    ds["defaults"]["silk_text_thickness"] = 0.15
    ds["defaults"]["silk_line_width"] = 0.15
    # Net classes (JLC minimums are only the DRC floor):
    #  Default 0.2 mm signals. Power 0.45 mm (+3V3 up to ~0.4 A Wi-Fi peaks, VSYS, VBUS, SW3V3).
    #  Supply 0.6 mm: the VBAT branches that carry mA (power path, divider, test point); the
    #  motor-current path itself (BAT_IN, VBAT trunk, MOT_A, MOT_B) is pre-routed at 1.0 mm on
    #  F.Cu by prerouted_motor_loop(), necked to 0.3 mm only in the last 0.7 mm at the 0.5 mm pitch
    #  DRV8213 pins. GND is not routed: In1 is a solid GND plane, F.Cu and B.Cu carry GND pours,
    #  all tied together with vias. In2 carries +3V3 and VBAT pours.
    pro["net_settings"] = {
        "classes": [
            {"name": "Default", "clearance": 0.15, "track_width": 0.2, "via_diameter": 0.6, "via_drill": 0.3,
             "priority": 2147483647},
            {"name": "Power", "clearance": 0.15, "track_width": 0.45, "via_diameter": 0.6, "via_drill": 0.3,
             "priority": 1},
            {"name": "Supply", "clearance": 0.2, "track_width": 0.6, "via_diameter": 0.8, "via_drill": 0.4,
             "priority": 0},
            {"name": "Motor", "clearance": 0.2, "track_width": 1.0, "via_diameter": 0.8, "via_drill": 0.4,
             "priority": 0},
        ],
        "meta": {"version": 4},
        "netclass_patterns": (
            [{"netclass": "Power", "pattern": n} for n in ("+3V3", "/VSYS", "/VBUS", "/SW3V3")]
            + [{"netclass": "Supply", "pattern": "/VBAT"}]
            + [{"netclass": "Motor", "pattern": n} for n in ("/BAT_IN", "/MOT_A", "/MOT_B")]
        ),
    }
    pro_path.write_text(json.dumps(pro, indent=2) + "\n")
    (ROOT / "voerautomaat.kicad_dru").write_text(
        "(version 1)\n"
        "# JLCPCB multilayer (4-layer) process, from https://jlcpcb.com/capabilities/pcb-capabilities\n"
        "# read 2026-11-30 (page: (c) 2026 JLCPCB.COM, no update date). Generated by gen_board.py.\n"
        "# Global minimums (track/space 0.09, via 0.25/0.15, hole to track 0.2, copper to edge 0.2,\n"
        "# via hole to hole 0.2) are in voerautomaat.kicad_pro. Not on that page: a separate inner-layer\n"
        "# track/space value (no tracks on the inner layers here).\n"
        "(rule \"Via drill >= 0.3 mm, pad >= 0.45 mm (JLCPCB quote default 0.3mm/(0.4/0.45mm))\"\n"
        "  (condition \"A.Type == 'Via'\")\n"
        "  (constraint hole_size (min 0.3mm))\n"
        "  (constraint via_diameter (min 0.45mm)))\n"
        "(rule \"JLC PTH pad hole to hole 0.45 mm\"\n"
        "  (condition \"A.Type == 'Pad' && B.Type == 'Pad' && A.Pad_Type == 'Through-hole' && B.Pad_Type == 'Through-hole'\")\n"
        "  (constraint hole_to_hole (min 0.45mm)))\n"
        "(rule \"JLC PTH annular ring 0.15 mm (multilayer, 1 oz; 0.20 recommended)\"\n"
        "  (condition \"A.Type == 'Pad' && A.Pad_Type == 'Through-hole'\")\n"
        "  (constraint annular_width (min 0.15mm)))\n"
        "(rule \"JLC NPTH minimum 0.5 mm\"\n"
        "  (condition \"A.Pad_Type == 'NPTH, mechanical'\")\n"
        "  (constraint hole_size (min 0.5mm)))\n"
        "(rule \"JLC inner layer: via hole to copper 0.2 mm\"\n"
        "  (layer inner)\n"
        "  (condition \"A.Type == 'Via'\")\n"
        "  (constraint hole_clearance (min 0.2mm)))\n"
        "(rule \"JLC inner layer: PTH pad hole to copper 0.3 mm\"\n"
        "  (layer inner)\n"
        "  (condition \"A.Type == 'Pad' && A.Pad_Type == 'Through-hole'\")\n"
        "  (constraint hole_clearance (min 0.3mm)))\n"
        "(rule \"In1 is the GND plane: no tracks\"\n"
        "  (layer In1.Cu)\n"
        "  (condition \"A.Type == 'Track'\")\n"
        "  (constraint disallow track))\n"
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
    zone.SetLayerSet(pcbnew.LSET.AllCuMask(4))
    outline = zone.Outline()
    outline.NewOutline()
    for i in range(32):
        a = 2 * math.pi * i / 32
        outline.Append(mm(OX + x + r * math.cos(a)), mm(OY + y + r * math.sin(a)))
    board.Add(zone)


def design_rules(board: pcbnew.BOARD) -> None:
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(4)
    board.SetCopperLayerCount(4)
    board.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)   # GND plane (Specctra: not routable)
    board.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_POWER)   # +3V3 / VBAT pours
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


def stackup_sexpr() -> str:
    """JLC04161H-7628 stackup as KiCad (setup (stackup ...)) text. The pcbnew Python binding does
    not expose BOARD_STACKUP usably, so it is written into the saved file by add_stackup()."""
    c = STACKUP
    rows = [
        '(layer "F.SilkS" (type "Top Silk Screen"))',
        '(layer "F.Paste" (type "Top Solder Paste"))',
        '(layer "F.Mask" (type "Top Solder Mask") (thickness 0.01))',
        f'(layer "F.Cu" (type "copper") (thickness {c["outer_cu"]}))',
        f'(layer "dielectric 1" (type "prepreg") (color "FR4 natural") (thickness {c["prepreg"]}) '
        '(material "7628") (epsilon_r 4.4) (loss_tangent 0.02))',
        f'(layer "In1.Cu" (type "copper") (thickness {c["inner_cu"]}))',
        f'(layer "dielectric 2" (type "core") (color "FR4 natural") (thickness {c["core"]}) '
        '(material "FR4") (epsilon_r 4.6) (loss_tangent 0.02))',
        f'(layer "In2.Cu" (type "copper") (thickness {c["inner_cu"]}))',
        f'(layer "dielectric 3" (type "prepreg") (color "FR4 natural") (thickness {c["prepreg"]}) '
        '(material "7628") (epsilon_r 4.4) (loss_tangent 0.02))',
        f'(layer "B.Cu" (type "copper") (thickness {c["outer_cu"]}))',
        '(layer "B.Mask" (type "Bottom Solder Mask") (thickness 0.01))',
        '(layer "B.Paste" (type "Bottom Solder Paste"))',
        '(layer "B.SilkS" (type "Bottom Silk Screen"))',
        '(copper_finish "HAL lead-free")',
        '(dielectric_constraints no)',
    ]
    return "\t\t(stackup\n" + "".join(f"\t\t\t{r}\n" for r in rows) + "\t\t)\n"


def add_stackup(path: Path) -> None:
    text = path.read_text()
    if "(stackup" in text:
        return
    i = text.index("(setup")
    j = text.index("\n", i) + 1
    path.write_text(text[:j] + stackup_sexpr() + text[j:])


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
    prerouted_motor_loop(board)
    thermal_and_ground_vias(board)
    crystal_keepout(board)
    pad_via_keepouts(board)
    add_ground_pours(board)
    return board


def add_track(board: pcbnew.BOARD, net: pcbnew.NETINFO_ITEM, pts: list, width: float, layer=None) -> None:
    layer = pcbnew.F_Cu if layer is None else layer
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(pt(x1, y1))
        t.SetEnd(pt(x2, y2))
        t.SetWidth(mm(width))
        t.SetLayer(layer)
        t.SetNet(net)
        t.SetLocked(True)
        board.Add(t)


def add_via(board: pcbnew.BOARD, net: pcbnew.NETINFO_ITEM, x: float, y: float, dia: float = 0.6,
            drill: float = 0.3, locked: bool = True) -> pcbnew.PCB_VIA:
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pt(x, y))
    v.SetWidth(mm(dia))
    v.SetDrill(mm(drill))
    v.SetNet(net)
    v.SetLocked(locked)
    board.Add(v)
    return v


def pad_xy(board: pcbnew.BOARD, ref: str, num: str) -> tuple[float, float]:
    fp = board.FindFootprintByReference(ref)
    pad = next(p for p in fp.Pads() if p.GetNumber() == num)
    pos = pad.GetPosition()
    return round(pcbnew.ToMM(pos.x) - OX, 4), round(pcbnew.ToMM(pos.y) - OY, 4)


def vbat_plane_via_points(q1_s: tuple, c1_v: tuple, trunk_x: float) -> list[tuple[float, float]]:
    """One via on the Q1 -> C1 track (vertical part, clear of both pads); the autorouter adds its
    own VBAT vias where it needs them."""
    return [(c1_v[0], (q1_s[1] + c1_v[1]) / 2)]


def prerouted_motor_loop(board: pcbnew.BOARD) -> None:
    """Battery -> Q1 -> C1 -> DRV8213 VM, and OUT1/OUT2 -> J2, as 1.0 mm F.Cu tracks.

    Fan-out at the DRV8213: its left-side pins VM, OUT1, PGND, OUT2 are 0.5 mm apart, so each
    leaves the pad with a 0.3 mm neck (0.24 mm for PGND to the exposed pad) and widens to
    1.0 mm about 0.7-1.2 mm from the package."""
    n = board.GetNetsByName()
    gnd, vbat, bat_in = n["GND"], n["/VBAT"], n["/BAT_IN"]
    mot_a, mot_b = n["/MOT_A"], n["/MOT_B"]
    j1 = pad_xy(board, "J1", "1")
    q1_d, q1_s = pad_xy(board, "Q1", "3"), pad_xy(board, "Q1", "2")
    c1_v = pad_xy(board, "C1", "1")
    c2_v = pad_xy(board, "C2", "1")
    vm, out1 = pad_xy(board, "U3", "5"), pad_xy(board, "U3", "6")
    pgnd, out2 = pad_xy(board, "U3", "7"), pad_xy(board, "U3", "8")
    j2a, j2b = pad_xy(board, "J2", "1"), pad_xy(board, "J2", "2")
    ep = pad_xy(board, "U3", "17")
    # BAT_IN: J1 pin 1 straight to the drain of Q1
    add_track(board, bat_in, [j1, q1_d], 1.0)
    # VBAT: Q1 source -> C1 (bulk) -> down the left of the driver -> VM
    trunk_x = 10.0
    add_track(board, vbat, [q1_s, (c1_v[0], q1_s[1]), c1_v], 1.0)
    add_track(board, vbat, [c1_v, (trunk_x, c1_v[1]), (trunk_x, vm[1] - 0.85)], 1.0)
    add_track(board, vbat, [(trunk_x, vm[1] - 0.85), (vm[0] - 0.6, vm[1]), vm], 0.3)
    add_track(board, vbat, [c2_v, (trunk_x, c2_v[1])], 0.6)
    # Vias along the VBAT path into the In2 VBAT pour, which then runs in parallel with the top
    # tracks from Q1 to the driver (no change of layer for the current itself: the tracks stay).
    for x, y in vbat_plane_via_points(q1_s, c1_v, trunk_x):
        add_via(board, vbat, x, y, 0.8, 0.4)
    # MOT_A: OUT1 -> J2 pin 1
    add_track(board, mot_a, [out1, (out1[0] - 0.7, out1[1]), (out1[0] - 1.6, j2a[1])], 0.3)
    add_track(board, mot_a, [(out1[0] - 1.6, j2a[1]), j2a], 1.0)
    # MOT_B: OUT2 -> J2 pin 2
    add_track(board, mot_b, [out2, (out2[0] - 0.6, out2[1]), (out2[0] - 0.9, out2[1] + 1.15)], 0.3)
    add_track(board, mot_b, [(out2[0] - 0.9, out2[1] + 1.15), (out2[0] - 0.9, j2b[1]), j2b], 1.0)
    # PGND -> exposed pad (GND), short and on top
    add_track(board, gnd, [pgnd, (ep[0] - 0.5, pgnd[1])], 0.24)
    # GND, SMODE (tied low) and nSTALL (tied low) -> exposed pad, same way
    for num in ("9", "11", "3"):
        px, py = pad_xy(board, "U3", num)
        add_track(board, gnd, [(px, py), (px, py + (0.8 if py < ep[1] else -0.8))], 0.24)


# Pads where vias belong in the pad (datasheet layouts): DRV8213 EP, TPS7A26 EP, module GND pads.
VIA_IN_PAD_OK = {("U3", "17"), ("U2", "7"), ("U1", "49"), ("U1", "50"), ("U1", "51"), ("U1", "52"), ("U1", "53")}


def pad_via_keepouts(board: pcbnew.BOARD) -> None:
    """A small no-via rule area over every SMD pad (except the exposed/ground pads above). The
    autorouter otherwise drops vias on or against pads (an open via in a solder pad wicks solder
    away; a via in a module pad can leave the joint open). Freerouting reads these as via
    keep-outs, and DRC checks them."""
    for fp in board.GetFootprints():
        for pad in fp.Pads():
            if pad.GetAttribute() != pcbnew.PAD_ATTRIB_SMD or not pad.IsOnLayer(pcbnew.F_Cu):
                continue
            if (fp.GetReference(), pad.GetNumber()) in VIA_IN_PAD_OK:
                continue
            bb = pad.GetBoundingBox()
            zone = pcbnew.ZONE(board)
            zone.SetIsRuleArea(True)
            zone.SetDoNotAllowTracks(False)
            zone.SetDoNotAllowVias(True)
            zone.SetDoNotAllowPads(False)
            zone.SetDoNotAllowZoneFills(False)
            zone.SetDoNotAllowFootprints(False)
            zone.SetLayer(pcbnew.F_Cu)
            zone.SetZoneName(f"no via on {fp.GetReference()}.{pad.GetNumber()}")
            ol = zone.Outline()
            ol.NewOutline()
            for x, y in ((bb.GetLeft(), bb.GetTop()), (bb.GetRight(), bb.GetTop()),
                         (bb.GetRight(), bb.GetBottom()), (bb.GetLeft(), bb.GetBottom())):
                ol.Append(x, y)
            board.Add(zone)


def thermal_and_ground_vias(board: pcbnew.BOARD) -> None:
    """Vias in the exposed pads, following the datasheet layout examples, plus vias at the GND
    pads of the motor loop so its return current reaches the bottom plane right there."""
    gnd = board.GetNetsByName()["GND"]
    ux, uy = pad_xy(board, "U3", "17")          # DRV8213 RTE0016C: vias in the 1.68 mm pad
    for dx in (-0.42, 0.42):
        for dy in (-0.42, 0.42):
            add_via(board, gnd, ux + dx, uy + dy, 0.6, 0.3)
    lx, ly = pad_xy(board, "U2", "7")           # TPS7A26 DRV0006A: two vias in the 1.0 x 1.6 pad
    for dy in (-0.45, 0.45):
        add_via(board, gnd, lx, ly + dy, 0.6, 0.3)
    # ESP32-C6-MINI-1 ground pad (3 x 3 sub-pads, 1.975 mm pitch): one via per sub-pad
    fp = board.FindFootprintByReference("U1")
    for pad in fp.Pads():
        if pad.GetNumber() == "49":
            pos = pad.GetPosition()
            add_via(board, gnd, pcbnew.ToMM(pos.x) - OX, pcbnew.ToMM(pos.y) - OY, 0.6, 0.3)
    # Motor loop returns: next to C1, C2 and J1 GND, and R1
    for ref, num, dx, dy in (("C1", "2", 0.0, 1.2), ("C2", "2", 0.0, -0.9), ("R1", "2", -1.0, 0.0),
                             ("J1", "2", 2.2, 0.0)):
        x, y = pad_xy(board, ref, num)
        add_via(board, gnd, x + dx, y + dy, 0.8, 0.4)


def crystal_keepout(board: pcbnew.BOARD) -> None:
    """No tracks on the bottom layer under the 32 kHz crystal and its load capacitors, so
    nothing but the crystal's own short top-layer tracks runs near it; the In1 GND plane directly
    below stays whole (ESP32-C6 HDG crystal layout)."""
    x1, y1, x2, y2 = 27.5, 16.9, 34.3, 25.2  # from the module edge (pins 12/13) to below C11/C12
    zone = pcbnew.ZONE(board)
    zone.SetIsRuleArea(True)
    zone.SetDoNotAllowTracks(True)
    zone.SetDoNotAllowVias(False)  # GND vias of the load capacitors to the In1 plane are wanted
    zone.SetDoNotAllowPads(False)
    zone.SetDoNotAllowZoneFills(False)
    zone.SetDoNotAllowFootprints(False)
    zone.SetZoneName("crystal: no bottom tracks")
    zone.SetLayer(pcbnew.B_Cu)
    ol = zone.Outline()
    ol.NewOutline()
    for x, y in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
        ol.Append(mm(OX + x), mm(OY + y))
    board.Add(zone)


# In2: VBAT pour under the battery / driver corner (left, where the motor current flows), +3V3 pour
# everywhere else. The two outlines do not overlap, so the autorouter (which sees them as planes)
# never drops a via of one net into the other's area.
VBAT_AREA = (0.0, 9.0, 14.6, 29.6)
POUR_GAP = 0.6


def _zone(board: pcbnew.BOARD, net: str, layer: int, pts: list, name: str, clearance: float,
          prio: int = 0) -> pcbnew.ZONE:
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(board.GetNetsByName()[net])
    z.SetAssignedPriority(prio)
    z.SetLocalClearance(mm(clearance))
    z.SetMinThickness(mm(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(mm(0.3))
    z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    z.SetZoneName(name)
    ol = z.Outline()
    ol.NewOutline()
    for x, y in pts:
        ol.Append(mm(OX + x), mm(OY + y))
    board.Add(z)
    return z


def add_ground_pours(board: pcbnew.BOARD) -> None:
    outline = [(0, 0), (NOTCH_X, 0), (NOTCH_X, NOTCH_Y), (W, NOTCH_Y), (W, H), (0, H)]
    # Inner layers: clearance 0.3 mm = JLC inner PTH hole to copper (vias need 0.2).
    _zone(board, "GND", pcbnew.In1_Cu, outline, "GND plane In1", 0.3)
    _zone(board, "GND", pcbnew.F_Cu, outline, "GND top", 0.25)
    _zone(board, "GND", pcbnew.B_Cu, outline, "GND bottom", 0.25)
    x1, y1, x2, y2 = VBAT_AREA
    _zone(board, "/VBAT", pcbnew.In2_Cu, [(x1, y1), (x2, y1), (x2, y2), (x1, y2)], "VBAT In2", 0.3, 1)
    g = POUR_GAP
    v33 = [(0, 0), (NOTCH_X, 0), (NOTCH_X, NOTCH_Y), (W, NOTCH_Y), (W, H), (0, H),
           (0, y2 + g), (x2 + g, y2 + g), (x2 + g, y1 - g), (0, y1 - g)]
    _zone(board, "+3V3", pcbnew.In2_Cu, v33, "+3V3 In2", 0.3)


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
    add_stackup(BOARD_FILE)
    print(f"wrote {BOARD_FILE} ({len(board.GetFootprints())} footprints, {board.GetNetCount()} nets)")


if __name__ == "__main__":
    main()
