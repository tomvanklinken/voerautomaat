#!/usr/bin/env python3
"""Routes the placed 4-layer board with Freerouting (sandboxed, no network) and imports the result.

Run with KiCad's bundled Python, after gen_board.py:
  .../Python.framework/Versions/Current/bin/python3 hardware/scripts/route_board.py [passes]

Steps: export Specctra DSN (pre-routed motor loop and pours included) -> add Freerouting settings
-> run_freerouting.sh (the only way Freerouting is started) -> import the SES session -> zone fill
-> save. finish_board.py runs afterwards (stitching vias, checks).

Layers: In1.Cu (GND plane) and In2.Cu (+3V3 / VBAT pours) are "power" layers in the board file,
which KiCad exports as Specctra power layers; Freerouting only connects to their planes with vias
and never routes tracks on them. Signals go on F.Cu and B.Cu. The .kicad_dru also forbids tracks
on In1 so DRC would catch any.
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

import pcbnew

ROOT = Path(__file__).resolve().parents[1]
BOARD_FILE = ROOT / "voerautomaat.kicad_pcb"
BUILD = ROOT / "build"

# Freerouting reads these from the DSN "structure" scope (its own extension of Specctra); they
# must come after the layer definitions. Vias are cheap enough to drop to the GND plane freely.
AUTOROUTE_SETTINGS = """    (autoroute_settings
      (fanout off) (autoroute on) (postroute on) (vias on)
      (via_costs 60) (plane_via_costs 5) (start_ripup_costs 100)
      (layer_rule F.Cu (active on) (preferred_direction horizontal)
        (preferred_direction_trace_costs 1.0) (against_preferred_direction_trace_costs 1.6))
      (layer_rule B.Cu (active on) (preferred_direction vertical)
        (preferred_direction_trace_costs 1.1) (against_preferred_direction_trace_costs 1.7))
    )
"""

# Analog and crystal nets are routed first (wrapper: priority_net_classes=Analog) so they get the
# shortest paths; the crystal nets stay on F.Cu, next to the module.
ANALOG_NETS = ["/IPROPI", "/VBAT_ADC", "/SENS_SIG"]
CRYSTAL_NETS = ["/XTAL_P", "/XTAL_N"]


def inject_autoroute_settings(dsn: Path) -> None:
    text = dsn.read_text()
    text = text.replace("    (boundary", AUTOROUTE_SETTINGS + "    (boundary", 1)
    dsn.write_text(text)


def _class_block(name: str, nets: list[str], layers: str) -> str:
    return (f"    (class {name} {' '.join(nets)}\n"
            "      (circuit\n"
            "        (use_via \"Via[0-3]_600:300_um\")\n"
            f"        (use_layer {layers})\n"
            "      )\n"
            "      (rule\n"
            "        (width 200)\n"
            "        (clearance 200)\n"
            "      )\n"
            "    )\n")


def analog_classes(dsn: Path) -> None:
    """Moves the analog nets into class Analog (outer layers, routed first) and the crystal nets
    into class Analog_xtal (top layer only)."""
    text = dsn.read_text()
    start = text.index("    (class kicad_default")
    head_end = text.index("(circuit", start)
    head = text[start:head_end]
    for n in ANALOG_NETS + CRYSTAL_NETS:
        head = head.replace(f" {n}\n", "\n").replace(f" {n} ", " ")
    blocks = _class_block("Analog", ANALOG_NETS, "F.Cu B.Cu") + _class_block("Analog_xtal", CRYSTAL_NETS, "F.Cu")
    dsn.write_text(text[:start] + blocks + head + text[head_end:])


def drop_outer_gnd_planes(dsn: Path) -> None:
    """Removes the F.Cu and B.Cu GND pours from the DSN. Otherwise Freerouting treats them as
    planes that already connect every GND pad and routes nothing for GND, and after the real fill
    some pads end up on islands. Without them every GND pad gets its own short track and via to
    the In1 plane (the per-pad no-via zones keep those vias off the pads)."""
    text = dsn.read_text()
    out, i = [], 0
    while True:
        j = min((k for k in (text.find("(plane GND (polygon F.Cu", i), text.find("(plane GND (polygon B.Cu", i)) if k >= 0),
                default=-1)
        if j < 0:
            out.append(text[i:])
            break
        depth, k = 0, j
        while True:  # skip to the matching close paren
            if text[k] == "(":
                depth += 1
            elif text[k] == ")":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        out.append(text[i:j])
        i = k + 1
    dsn.write_text("".join(out))


def main() -> None:
    passes = sys.argv[1] if len(sys.argv) > 1 else "60"
    BUILD.mkdir(exist_ok=True)
    dsn, ses = BUILD / "voerautomaat.dsn", BUILD / "voerautomaat.ses"
    board = pcbnew.LoadBoard(str(BOARD_FILE))
    if not pcbnew.ExportSpecctraDSN(board, str(dsn)):
        raise SystemExit("DSN export failed")
    drop_outer_gnd_planes(dsn)
    inject_autoroute_settings(dsn)
    analog_classes(dsn)
    ses.unlink(missing_ok=True)
    subprocess.run([str(ROOT / "scripts" / "run_freerouting.sh"), str(dsn), str(ses), passes], check=True)
    if not ses.exists():
        raise SystemExit("Freerouting did not write a session file")
    board = pcbnew.LoadBoard(str(BOARD_FILE))
    if not pcbnew.ImportSpecctraSES(board, str(ses)):
        raise SystemExit("SES import failed")
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    board.Save(str(BOARD_FILE))
    print(f"routed board saved: {BOARD_FILE}")


if __name__ == "__main__":
    main()
