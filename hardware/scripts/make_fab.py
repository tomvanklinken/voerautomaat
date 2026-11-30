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
import json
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
    (r"^SOT-23-6$", 270, f"{PREVIEW}: +180 was a quarter turn off; +270 confirmed in the second preview that day"),
    # DRV8213RTER model (C31829946): pin-1 dot was a quarter turn from the silkscreen mark.
    (r"^TI_RTE0016C_WQFN-16", 270, f"{PREVIEW}: +0 was a quarter turn off; +270 confirmed in the second preview that day"),
    # Second preview (WROOM board): KF350 terminals lay with the wire entry toward the board edge,
    # the WROOM with its antenna over the notch, the M7 with its cathode band on pad 1.
    (r"^Kefa_KF350-3\.5-", 0, f"KiCad rotation, wire entry seen facing the board edge in {PREVIEW} (second upload)"),
    (r"^ESP32-C6-WROOM-1", 0, f"KiCad rotation, antenna seen over the notch in {PREVIEW} (second upload)"),
    (r"^D_SMA$", 0, f"KiCad rotation, cathode band seen on pad 1 in {PREVIEW} (second upload, M7)"),
    # SOT-23 (AO3401A, 2N7002) and SOT-23-5 (SN74LVC1G17): table value, seen correct in the preview.
    (r"^SOT-23", 180, f"Fabrication Toolkit table '^SOT-23' +180, confirmed in {PREVIEW}"),
]
# Footprints whose KiCad rotation was seen correct in the preview without a correction (pin-1 dot
# or cathode mark on the right pad; two-terminal passives lying along their pads). Parts that
# changed after the first preview (screw terminals, WROOM module, M7) have their own entry in
# ROTATION_TABLE, checked in the second upload.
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


KICAD_PY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3"
PAD_CENTRES = """
import json, sys, pcbnew
board = pcbnew.LoadBoard(sys.argv[1])
out = {}
for fp in board.GetFootprints():
    xs, ys = [], []
    for pad in fp.Pads():
        bb = pad.GetBoundingBox()
        xs += [bb.GetLeft(), bb.GetRight()]
        ys += [bb.GetTop(), bb.GetBottom()]
    if xs:
        out[fp.GetReference()] = [pcbnew.ToMM((min(xs) + max(xs)) // 2), pcbnew.ToMM((min(ys) + max(ys)) // 2)]
print("PADCENTRES" + json.dumps(out))
"""


def pad_centres() -> dict[str, tuple[float, float]]:
    """Reference -> centre of the bounding box of all pads, board coordinates in mm (Y down).

    JLCPCB places a part by the centre of its pads; KiCad's position file gives the footprint
    anchor. For most parts the two coincide, but in the previews of 2026-11-30 the screw terminals
    (anchor on pin 1), the WROOM module (anchor at the body centre, 3 mm from the pad centre) and
    the USB-C receptacle (1.46 mm) sat shifted by exactly that difference.
    """
    res = subprocess.run([KICAD_PY, "-c", PAD_CENTRES, str(BOARD)], check=True, capture_output=True, text=True)
    line = next(ln for ln in res.stdout.splitlines() if ln.startswith("PADCENTRES"))
    return {ref: (xy[0], xy[1]) for ref, xy in json.loads(line[len("PADCENTRES"):]).items()}


def cpl(info: dict[str, dict[str, str]]) -> tuple[Path, Path]:
    raw = run("pcb", "export", "pos", "--side", "front", "--format", "csv", "--units", "mm",
              "--exclude-dnp", "-o", "/dev/stdout", str(BOARD))
    rows = list(csv.DictReader(io.StringIO(raw[raw.index("Ref"):])))
    out, rot_out = FAB / "voerautomaat-cpl.csv", FAB / "rotation-corrections.csv"
    centres = pad_centres()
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
            x, y_down = centres[ref]  # kicad-cli exports Y pointing up, so negate
            w.writerow([ref, f"{x:.4f}mm", f"{-y_down:.4f}mm", f"{rot:g}", "Top"])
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
