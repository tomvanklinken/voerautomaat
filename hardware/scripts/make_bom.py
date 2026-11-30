#!/usr/bin/env python3
"""Builds the JLCPCB BOM from the schematic and checks JLCPCB stock for every LCSC number.

  pipenv run python scripts/make_bom.py            # writes hardware/bom.csv (JLCPCB format)
  pipenv run python scripts/make_bom.py --no-stock # skip the online stock check

Uses kicad-cli to export the BOM fields, so the schematic is the single source.
"""

from __future__ import annotations

import argparse
import csv
import io
import json
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KICAD_CLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
STOCK_URL = "https://jlcpcb.com/api/overseas-pcb-order/v1/shoppingCart/smtGood/selectSmtComponentList"
THT = {"C474892", "C474893"}  # Kefa KF350 screw terminals: through-hole
BOARDS = 5  # stock must cover at least this many boards' worth (order of 5, 2 assembled)


def export_rows() -> list[dict[str, str]]:
    with tempfile.TemporaryDirectory() as tmp:
        out_file = Path(tmp) / "bom.csv"
        _export(out_file)
        return list(csv.DictReader(io.StringIO(out_file.read_text())))


def _export(out_file: Path) -> None:
    subprocess.run(
        [KICAD_CLI, "sch", "export", "bom", "--output", str(out_file),
         "--fields", "Reference,Value,Footprint,LCSC,${QUANTITY},${DNP}",
         "--labels", "Reference,Value,Footprint,LCSC,Qty,DNP",
         "--group-by", "Value,Footprint,LCSC", "--exclude-dnp",
         # JLCPCB's BOM import does not expand ranges such as "R12-R14" (it reports those
         # designators as missing), so write every reference out.
         "--ref-range-delimiter", "",
         str(ROOT / "voerautomaat.kicad_sch")],
        check=True, capture_output=True, text=True)


def stock(lcsc: str) -> tuple[int, str]:
    body = json.dumps({"keyword": lcsc, "currentPage": 1, "pageSize": 8}).encode()
    req = urllib.request.Request(STOCK_URL, data=body,
                                 headers={"User-Agent": "Mozilla/5.0", "Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        rows = json.load(resp)["data"]["componentPageInfo"]["list"] or []
    for row in rows:
        if row["componentCode"] == lcsc:
            return int(row.get("stockCount") or 0), row.get("componentLibraryType", "")
    return 0, "not found"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-stock", action="store_true")
    args = ap.parse_args()
    all_rows = export_rows()
    rows = [r for r in all_rows if r["LCSC"]]
    missing = [r for r in all_rows if not r["LCSC"]]
    out_path = ROOT / "bom.csv"
    problems = 0
    with out_path.open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "Qty", "Assembly", "JLC stock", "Library"])
        for r in rows:
            qty = int(r["Qty"])
            assembly = "THT (handsoldeerwerk JLC of zelf)" if r["LCSC"] in THT else "SMT"
            count, lib = ("", "")
            if not args.no_stock:
                n, lib = stock(r["LCSC"])
                count = str(n)
                if n < qty * BOARDS:
                    problems += 1
                    print(f"LOW STOCK {r['LCSC']} {r['Value']}: {n} < {qty * BOARDS}", file=sys.stderr)
                time.sleep(0.3)
            w.writerow([r["Value"], r["Reference"], r["Footprint"].split(":")[-1], r["LCSC"], qty, assembly, count, lib])
    print(f"Wrote {out_path} ({len(rows)} lines)")
    for r in missing:
        print(f"  not in BOM (no LCSC, not assembled): {r['Reference']} {r['Value']}")
    if problems:
        print(f"{problems} line(s) with too little stock", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
