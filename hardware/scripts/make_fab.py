#!/usr/bin/env python3
"""JLCPCB fabrication outputs from the routed board, into hardware/fab/.

  python3 hardware/scripts/make_fab.py

Writes:
  fab/voerautomaat-gerbers.zip   Gerber (RS-274X) + Excellon drill, as JLCPCB accepts them
  fab/voerautomaat-bom.csv       JLCPCB BOM columns: Comment, Designator, Footprint, LCSC Part #
  fab/voerautomaat-cpl.csv       JLCPCB CPL columns: Designator, Mid X, Mid Y, Rotation, Layer (top only)
  fab/rotation-corrections.csv   what was applied to each part and why

Rotation corrections (KiCad -> JLCPCB) come from two sources, see ROTATION_TABLE:
  - the table that JLCPCB's own KiCad help article points to (Fabrication Toolkit "automatic
    component translations", plugins/transformations.csv, commit 038cd1d, 2024-02-27), and
  - JLCPCB's placement preview of this board, looked at on 2026-11-30 (pin-1 dot of JLCPCB's part
    model against the pin-1 mark in the silkscreen). The preview wins where the two disagree.
Footprints listed in PREVIEW_OK were seen correct in that preview without a correction. Anything
else keeps KiCad's rotation and is marked UNVERIFIED: check it in the preview before ordering.

The BOM gets one line per LCSC part number. JLCPCB's import refuses to place parts when two lines
match the same part ("Multiple lines in the BOM have been matched to the same part"), and it does
not expand designator ranges such as "R12-R14" (make_bom.py writes every reference out).
"""

from __future__ import annotations

import csv
import io
import re
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FAB = ROOT / "fab"
BOARD = ROOT / "voerautomaat.kicad_pcb"
KICAD_CLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"

PREVIEW = "JLCPCB placement preview 2026-11-30"
# (pattern on the footprint name, degrees added, basis). First match wins, so the specific
# entries come before the generic one.
ROTATION_TABLE = [
    # With the generic +180 the USBLC6-2SC6 model (C7519) lay a quarter turn off, leads on the
    # sides without pads. +270 is derived from that picture and has not been seen in a preview yet.
    (r"^SOT-23-6$", 270, f"{PREVIEW}: +180 was a quarter turn off; +270 derived, RE-CHECK"),
    # DRV8213RTER model (C31829946): pin-1 dot was a quarter turn from the silkscreen mark.
    (r"^TI_RTE0016C_WQFN-16", 270, f"{PREVIEW}: +0 was a quarter turn off; +270 derived, RE-CHECK"),
    # SOT-23 (AO3401A, 2N7002) and SOT-23-5 (SN74LVC1G17): table value, seen correct in the preview.
    (r"^SOT-23", 180, f"Fabrication Toolkit table '^SOT-23' +180, confirmed in {PREVIEW}"),
]
# Footprints whose KiCad rotation was seen correct in the preview without a correction (pin-1 dot
# or cathode mark on the right pad; two-terminal passives lying along their pads). The THT screw
# terminals J1-J4 (Kefa KF350) are deliberately not here: not yet seen in a preview (the JST XH
# headers they replace sat rotated and shifted there).
# After the preview U1 became the ESP32-C6-WROOM-1 and D1 (D_SMA) became the M7 (C95872): both
# are different JLCPCB part models, so they are UNVERIFIED again.
PREVIEW_OK = [
    r"^ESP32-C6-MINI-1", r"^TI_DRV0006A_WSON-6", r"^D_SOD-523$", r"^LRC_SOD-323",
    r"^LED_0603", r"^USB_C_Receptacle_HRO_TYPE-C-31-M-12", r"^Crystal_SMD_3215", r"^SW_Push_1P1T_XKB_TS-1187A",
    r"^[RC]_(0603|0805|1206|1210)_",
]
GERBER_LAYERS = "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts"


def run(*args: str) -> str:
    return subprocess.run([KICAD_CLI, *args], check=True, capture_output=True, text=True).stdout


def gerbers() -> Path:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        # Settings as in JLCPCB's article "How to Generate Gerber and Drill Files From KiCad 9"
        # (read 2026-11-30): Protel extensions, zone fills checked, Excellon / absolute origin /
        # mm / decimal zeros / alternate drill mode for oval holes, PTH and NPTH in separate
        # files, Gerber drill map.
        run("pcb", "export", "gerbers", "--layers", GERBER_LAYERS, "--subtract-soldermask",
            "--check-zones", "-o", str(out) + "/", str(BOARD))
        run("pcb", "export", "drill", "--format", "excellon", "--drill-origin", "absolute",
            "--excellon-units", "mm", "--excellon-zeros-format", "decimal", "--excellon-oval-format", "alternate",
            "--excellon-separate-th", "--generate-map", "--map-format", "gerberx2", "-o", str(out) + "/", str(BOARD))
        zpath = FAB / "voerautomaat-gerbers.zip"
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
            for f in sorted(out.iterdir()):
                z.write(f, f.name)
        return zpath


def footprint_info() -> dict[str, dict[str, str]]:
    """Reference -> footprint name, LCSC, DNP / exclude flags, from the board file."""
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import sexpr
    tree = sexpr.parse(BOARD.read_text())
    info: dict[str, dict[str, str]] = {}
    for fp in sexpr.find_all(tree, "footprint"):
        props = {p[1]: p[2] for p in sexpr.find_all(fp, "property")}
        attr = sexpr.find(fp, "attr")
        flags = [str(x) for x in attr[1:]] if attr else []
        info[props.get("Reference", "")] = {
            "footprint": str(fp[1]).split(":")[-1], "lcsc": props.get("LCSC", ""), "value": props.get("Value", ""),
            "dnp": "dnp" in flags, "exclude": "exclude_from_bom" in flags or "exclude_from_pos_files" in flags,
        }
    return info


def correction(footprint: str) -> tuple[int, str]:
    for pattern, deg, basis in ROTATION_TABLE:
        if re.search(pattern, footprint):
            return deg, basis
    if any(re.search(pattern, footprint) for pattern in PREVIEW_OK):
        return 0, f"KiCad rotation, confirmed in {PREVIEW}"
    return 0, "no correction known: KiCad rotation used, UNVERIFIED"


def cpl(info: dict[str, dict[str, str]]) -> tuple[Path, Path]:
    raw = run("pcb", "export", "pos", "--side", "front", "--format", "csv", "--units", "mm",
              "--exclude-dnp", "-o", "/dev/stdout", str(BOARD))
    rows = list(csv.DictReader(io.StringIO(raw[raw.index("Ref"):])))
    out, rot_out = FAB / "voerautomaat-cpl.csv", FAB / "rotation-corrections.csv"
    with out.open("w", newline="") as f, rot_out.open("w", newline="") as g:
        w = csv.writer(f)
        w.writerow(["Designator", "Mid X", "Mid Y", "Rotation", "Layer"])
        r = csv.writer(g)
        r.writerow(["Designator", "Footprint", "KiCad rotation", "Correction", "JLCPCB rotation", "Basis"])
        for row in rows:
            ref = row["Ref"]
            fp = info.get(ref, {})
            if not fp.get("lcsc"):
                continue  # not assembled (test points, jumpers, holes, J5)
            deg, basis = correction(fp["footprint"])
            kicad_rot = float(row["Rot"])
            rot = (kicad_rot + deg) % 360
            w.writerow([ref, f"{float(row['PosX']):.4f}mm", f"{float(row['PosY']):.4f}mm", f"{rot:g}", "Top"])
            r.writerow([ref, fp["footprint"], f"{kicad_rot:g}", f"{deg:+d}", f"{rot:g}", basis])
    return out, rot_out


def bom() -> Path:
    src = ROOT / "bom.csv"  # written by make_bom.py (with stock check)
    out = FAB / "voerautomaat-bom.csv"
    # One line per LCSC part number (see the module docstring), in order of first appearance.
    merged: dict[str, dict[str, list[str]]] = {}
    with src.open() as f:
        for row in csv.DictReader(f):
            part = merged.setdefault(row["LCSC Part #"], {"Comment": [], "Designator": [], "Footprint": []})
            for key in part:
                if row[key] not in part[key]:
                    part[key].append(row[key])
    with out.open("w", newline="") as g:
        w = csv.writer(g)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for lcsc, part in merged.items():
            w.writerow(["/".join(part["Comment"]), ",".join(part["Designator"]), "/".join(part["Footprint"]), lcsc])
    return out


def main() -> None:
    FAB.mkdir(exist_ok=True)
    for old in FAB.iterdir():
        if old.is_file():
            old.unlink()
        else:
            shutil.rmtree(old)
    info = footprint_info()
    for p in (gerbers(), *cpl(info), bom()):
        print("wrote", p.relative_to(ROOT.parent))


if __name__ == "__main__":
    main()
