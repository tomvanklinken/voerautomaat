#!/usr/bin/env python3
"""JLCPCB fabrication outputs from the routed board, into hardware/fab/.

  python3 hardware/scripts/make_fab.py

Writes:
  fab/voerautomaat-gerbers.zip   Gerber (RS-274X) + Excellon drill, as JLCPCB accepts them
  fab/voerautomaat-bom.csv       JLCPCB BOM columns: Comment, Designator, Footprint, LCSC Part #
  fab/voerautomaat-cpl.csv       JLCPCB CPL columns: Designator, Mid X, Mid Y, Rotation, Layer (top only)
  fab/rotation-corrections.csv   what was applied to each part and why

Rotation corrections (KiCad -> JLCPCB) come from the table that JLCPCB's own KiCad help article
points to (Fabrication Toolkit "automatic component translations", plugins/transformations.csv,
commit 038cd1d, 2024-02-27). Only parts whose footprint name matches a pattern in that table get
a correction; every other rotation is KiCad's and must be checked in JLCPCB's placement preview.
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

# (pattern on the footprint name, degrees added) from Fabrication Toolkit transformations.csv,
# restricted to the patterns that occur on this board.
ROTATION_TABLE = [
    (r"^SOT-23", 180),  # matches SOT-23, SOT-23-5, SOT-23-6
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
    for pattern, deg in ROTATION_TABLE:
        if re.search(pattern, footprint):
            return deg, f"Fabrication Toolkit table '{pattern}' {deg:+d}"
    return 0, "no entry in the table: KiCad rotation used, UNVERIFIED"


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
    with src.open() as f, out.open("w", newline="") as g:
        w = csv.writer(g)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for row in csv.DictReader(f):
            w.writerow([row["Comment"], row["Designator"], row["Footprint"], row["LCSC Part #"]])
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
