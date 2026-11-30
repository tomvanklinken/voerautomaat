#!/usr/bin/env python3
"""Post-routing steps and checks on the routed 4-layer board (KiCad's bundled Python).

1. GND stitching vias on a 2.5 mm grid wherever a via fits (no other-net copper within clearance,
   not in or near a keep-out, not in a courtyard, away from the board edge and the antenna notch).
   They tie the F.Cu and B.Cu GND pours to the In1 GND plane.
2. Zone refill.
3. Report: minimum track width per net class, copper inside the antenna keep-out on all four
   layers, tracks on In1 (must be none), islands and coverage of every pour.

  finish_board.py [--report-only]
"""

from __future__ import annotations

import json
import math
import subprocess
import sys
from pathlib import Path

import pcbnew

ROOT = Path(__file__).resolve().parents[1]
BOARD_FILE = ROOT / "voerautomaat.kicad_pcb"
OX, OY, W, H = 100.0, 100.0, 45.0, 55.0
VIA_D, VIA_DRILL, CLEAR = 0.6, 0.3, 0.3
POWER_NETS = ["/BAT_IN", "/VBAT", "/MOT_A", "/MOT_B", "+3V3", "/VSYS", "/SW3V3", "/VBUS", "GND"]
CU_LAYERS = [("F.Cu", pcbnew.F_Cu), ("In1.Cu", pcbnew.In1_Cu), ("In2.Cu", pcbnew.In2_Cu), ("B.Cu", pcbnew.B_Cu)]


def mm(v: float) -> int:
    return pcbnew.FromMM(v)


# Exposed / ground pads where vias belong in the pad (datasheet layouts): DRV8213 EP, TPS7A26 EP,
# ESP32-C6-MINI-1 ground pads.
VIA_IN_PAD_OK = {("U3", "17"), ("U2", "7"), ("U1", "49"), ("U1", "50"), ("U1", "51"), ("U1", "52"), ("U1", "53")}


def clear_of_smd_pads(board: pcbnew.BOARD, p: pcbnew.VECTOR2I, hole_only: bool = False) -> bool:
    """A new via at p keeps its ring 0.1 mm from every SMD pad (any net) except the via-in-pad
    ones. With hole_only, only the drill hole has to stay 0.1 mm clear (vias are tented, so a ring
    against a same-net pad is harmless; other-net clearance is checked separately)."""
    shape = pcbnew.SHAPE_CIRCLE(p, mm((VIA_DRILL if hole_only else VIA_D) / 2))
    return not any(pad.GetAttribute() == pcbnew.PAD_ATTRIB_SMD and pad.IsOnLayer(pcbnew.F_Cu)
                   and (pad.GetParentFootprint().GetReference(), pad.GetNumber()) not in VIA_IN_PAD_OK
                   and pad.GetEffectiveShape(pcbnew.F_Cu).Collide(shape, mm(0.1)) for pad in board.GetPads())


def pull_vias_out_of_pads(board: pcbnew.BOARD) -> tuple[int, list[str]]:
    """Freerouting puts some vias on or against small SMD pads of the same net. Vias are tented
    (solder mask over the hole), so a via whose ring merely touches a pad is harmless; but where
    the drill hole reaches into (or within 0.05 mm of) the pad, solder wicks into the hole. Each
    such via is moved straight away from the pad until its hole is clear of every SMD pad, and
    joined back with short tracks on the layers it connected (the pad side on F.Cu, the route on
    the other layers).

    Pass 1 keeps the via size, hole 0.1 mm from pads and 0.2 mm to other nets. Pass 2 uses a
    smaller via (0.5/0.3 mm: never a drill under 0.3 mm, see the via rule), hole 0.07 mm from pads and the
    net-class clearance of 0.15 mm."""
    smd = [p for p in board.GetPads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD and p.IsOnLayer(pcbnew.F_Cu)
           and (p.GetParentFootprint().GetReference(), p.GetNumber()) not in VIA_IN_PAD_OK]
    keepouts = [z for z in board.Zones() if z.GetIsRuleArea()]
    for fp in board.GetFootprints():
        keepouts += [z for z in fp.Zones() if z.GetIsRuleArea()]
    all_cu = (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu)
    moved, failed = 0, []
    for via in [t for t in board.GetTracks() if t.GetClass() == "PCB_VIA"]:
        hole = pcbnew.SHAPE_CIRCLE(via.GetPosition(), via.GetDrillValue() // 2)
        hits = [p for p in smd if p.GetEffectiveShape(pcbnew.F_Cu).Collide(hole, mm(0.05))]
        if not hits:
            continue
        net = via.GetNetCode()
        p0 = via.GetPosition()
        pc = hits[0].GetPosition()
        length = math.hypot(p0.x - pc.x, p0.y - pc.y)
        dirs = [((p0.x - pc.x) / length, (p0.y - pc.y) / length)] if length > 0 else []
        dirs += [(math.cos(i * math.pi / 8), math.sin(i * math.pi / 8)) for i in range(16)]
        attached = [t for t in board.GetTracks() if t.GetClass() == "PCB_TRACK" and t.GetNetCode() == net
                    and (via.HitTest(t.GetStart(), 0) or via.HitTest(t.GetEnd(), 0))]
        links = {t.GetLayer(): max(pcbnew.ToMM(t.GetWidth()), 0.25) for t in attached}
        links[pcbnew.F_Cu] = max(links.get(pcbnew.F_Cu, 0.25), 0.25)
        other = [t for t in board.GetTracks() if t.GetNetCode() != net]
        other_pads = [p for p in board.GetPads() if p.GetNetCode() != net]

        def fits(p1: pcbnew.VECTOR2I, vdia: float, vdrill: float, hole_clr: float, clr: float) -> bool:
            ring = pcbnew.SHAPE_CIRCLE(p1, mm(vdia / 2))
            if any(p.GetEffectiveShape(pcbnew.F_Cu).Collide(pcbnew.SHAPE_CIRCLE(p1, mm(vdrill / 2)), mm(hole_clr))
                   for p in smd):
                return False
            for layer, width in links.items():
                seg = pcbnew.SHAPE_SEGMENT(p0, p1, mm(width))
                if any(t.IsOnLayer(layer) and t.GetEffectiveShape(layer).Collide(seg, mm(clr)) for t in other):
                    return False
                if any(p.IsOnLayer(layer) and p.GetEffectiveShape(layer).Collide(seg, mm(clr)) for p in other_pads):
                    return False
            if any(t.IsOnLayer(l) and t.GetEffectiveShape(l).Collide(ring, mm(clr)) for t in other for l in all_cu):
                return False
            if any(p.IsOnLayer(l) and p.GetEffectiveShape(l).Collide(ring, mm(clr)) for p in other_pads
                   for l in (pcbnew.F_Cu, pcbnew.B_Cu)):
                return False
            # drilled holes of any pad (NPTH pegs of J6 included): JLC hole-to-copper 0.2 mm
            if any(p.HasHole() and p.GetEffectiveHoleShape().Collide(ring, mm(0.25)) for p in board.GetPads()):
                return False
            return not any(z.GetDoNotAllowVias() and z.Outline().Collide(p1, mm(vdia / 2)) for z in keepouts)

        spot = None
        for vdia, vdrill, hole_clr, clr in ((pcbnew.ToMM(via.GetWidth(pcbnew.F_Cu)), pcbnew.ToMM(via.GetDrillValue()),
                                             0.1, 0.2), (0.5, 0.3, 0.07, 0.15)):
            for ux, uy in dirs:
                for step in range(1, 41):
                    p1 = pcbnew.VECTOR2I(int(p0.x + ux * mm(step * 0.05)), int(p0.y + uy * mm(step * 0.05)))
                    if fits(p1, vdia, vdrill, hole_clr, clr):
                        spot = (p1, vdia, vdrill)
                        break
                if spot:
                    break
            if spot:
                break
        if not spot:
            failed.append(f"{hits[0].GetParentFootprint().GetReference()}.{hits[0].GetNumber()} ({via.GetNetname()})")
            continue
        p1, vdia, vdrill = spot
        via.SetPosition(p1)
        via.SetWidth(mm(vdia))
        via.SetDrill(mm(vdrill))
        for layer, width in links.items():
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(p0)
            t.SetEnd(p1)
            t.SetWidth(mm(width))
            t.SetLayer(layer)
            t.SetNetCode(net)
            board.Add(t)
        moved += 1
    return moved, failed


def stitch(board: pcbnew.BOARD) -> int:
    gnd = board.GetNetsByName()["GND"]
    others = [t for t in board.GetTracks() if t.GetNetname() != "GND"]
    pads = [p for p in board.GetPads() if p.GetNetname() != "GND"]
    gnd_items = [t for t in board.GetTracks() if t.GetNetname() == "GND"] + \
                [p for p in board.GetPads() if p.GetNetname() == "GND"]
    keepouts = [z for z in board.Zones() if z.GetIsRuleArea()]
    for fp in board.GetFootprints():
        keepouts += [z for z in fp.Zones() if z.GetIsRuleArea()]
    courtyards = [fp.GetCourtyard(pcbnew.F_CrtYd) for fp in board.GetFootprints()]
    edge = board.GetBoardEdgesBoundingBox()
    outline = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(outline, False)
    added = 0
    margin = mm(VIA_D / 2 + CLEAR)
    y = 1.5
    while y < H - 1.0:
        x = 1.5
        while x < W - 1.0:
            p = pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))
            ok = outline.Contains(p) and outline.Outline(0).PointInside(p, mm(1.0))
            if ok and any(z.GetDoNotAllowVias() and z.Outline().Collide(p, margin) for z in keepouts):
                ok = False
            if ok and any(c.Contains(p) for c in courtyards if c.OutlineCount()):
                ok = False
            if ok and any(t.HitTest(p, margin) for t in others):
                ok = False
            if ok and any(pd.HitTest(p, margin) for pd in pads):
                ok = False
            if ok and not clear_of_smd_pads(board, p):
                ok = False
            if ok and any(g.HitTest(p, mm(VIA_D)) for g in gnd_items):
                ok = False  # already GND copper there; no need
            if ok:
                v = pcbnew.PCB_VIA(board)
                v.SetPosition(p)
                v.SetWidth(mm(VIA_D))
                v.SetDrill(mm(VIA_DRILL))
                v.SetNet(gnd)
                board.Add(v)
                added += 1
            x += 2.5
        y += 2.5
    return added


def via_islands(board: pcbnew.BOARD) -> int:
    """Every F.Cu / B.Cu GND pour island that holds no via and no through-hole pad gets one via
    to the In1 plane (where one fits fully inside the island), so no pour piece hangs on a single
    pad or is floating."""
    gnd = board.GetNetsByName()["GND"]
    vias = [t.GetPosition() for t in board.GetTracks() if t.GetClass() == "PCB_VIA" and t.GetNetname() == "GND"]
    tht = [p.GetPosition() for p in board.GetPads() if p.GetNetname() == "GND" and p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
    others = [t for t in board.GetTracks() if t.GetNetname() != "GND"]
    other_pads = [p for p in board.GetPads() if p.GetNetname() != "GND"]
    added = 0
    r = mm(VIA_D / 2)
    for z in board.Zones():
        if z.GetIsRuleArea() or z.GetNetname() != "GND":
            continue
        for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
            if not z.IsOnLayer(layer):
                continue
            polys = z.GetFilledPolysList(layer)
            for i in range(polys.OutlineCount()):
                if any(polys.Contains(v, i) for v in vias + tht):
                    continue
                outline = polys.Outline(i)
                bb = outline.BBox()
                step = mm(0.25)
                found = None
                y = bb.GetTop()
                while y <= bb.GetBottom() and not found:
                    x = bb.GetLeft()
                    while x <= bb.GetRight():
                        p = pcbnew.VECTOR2I(x, y)
                        if polys.Contains(p, i) and outline.PointInside(p) and \
                                outline.SquaredDistance(p, True) >= r * r and \
                                not any(t.HitTest(p, r + mm(0.2)) for t in others) and \
                                not any(op.HitTest(p, r + mm(0.2)) for op in other_pads) and \
                                clear_of_smd_pads(board, p, hole_only=True):
                            found = p
                            break
                        x += step
                    y += step
                if found:
                    v = pcbnew.PCB_VIA(board)
                    v.SetPosition(found)
                    v.SetWidth(mm(VIA_D))
                    v.SetDrill(mm(VIA_DRILL))
                    v.SetNet(gnd)
                    board.Add(v)
                    vias.append(found)
                    added += 1
    return added


KICAD_CLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"


def unconnected_gnd_pads() -> list[tuple[str, str]]:
    """GND pads that DRC lists as unconnected (after zone fill)."""
    out = ROOT / "build" / "drc_finish.json"
    out.parent.mkdir(exist_ok=True)
    subprocess.run([KICAD_CLI, "pcb", "drc", "--refill-zones", "--format", "json", "-o", str(out), str(BOARD_FILE)],
                   check=True, capture_output=True)
    pads = set()
    for u in json.loads(out.read_text())["unconnected_items"]:
        for item in u["items"]:
            d = item["description"]
            if "[GND]" in d and d.startswith(("Pad ", "PTH pad ")):
                # "Pad 2 [GND] of C11 on F.Cu" / "PTH pad SH [GND] of J6"
                words = d.split()
                num = words[2] if words[0] == "PTH" else words[1]
                pads.add((d.split(" of ")[1].split()[0], num))
    return sorted(pads)


def isolated_gnd_pads(board: pcbnew.BOARD) -> list[tuple[str, str]]:
    """GND pads in a GND cluster that is not the main one, by our own union-find over the filled
    pour islands (F.Cu, In1, B.Cu), vias, pads and tracks (DRC reports such a cluster only as
    "zone to zone" without a position)."""
    layers = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.B_Cu]
    parent: dict = {}

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    islands = []
    for z in board.Zones():
        if z.GetIsRuleArea() or z.GetNetname() != "GND":
            continue
        for layer in layers:
            if z.IsOnLayer(layer):
                polys = z.GetFilledPolysList(layer)
                for i in range(polys.OutlineCount()):
                    islands.append((("island", layer, i), layer, polys.UnitSet(i)))
    items = [(("track", t.m_Uuid.AsString()), t) for t in board.GetTracks() if t.GetNetname() == "GND"]
    items += [(("pad", p.GetParentFootprint().GetReference(), p.GetNumber(), p.m_Uuid.AsString()), p)
              for p in board.GetPads() if p.GetNetname() == "GND"]
    for key, *_ in islands:
        parent[key] = key
    for key, _ in items:
        parent[key] = key
    for key, it in items:
        for ikey, layer, shape in islands:
            if not it.IsOnLayer(layer):
                continue
            sh = (pcbnew.SHAPE_SEGMENT(it.GetStart(), it.GetEnd(), it.GetWidth()) if it.GetClass() == "PCB_TRACK"
                  else it.GetEffectiveShape(layer))
            if shape.Collide(sh, 0):
                parent[find(key)] = find(ikey)
    for n, (key, it) in enumerate(items):
        for key2, it2 in items[n + 1:]:
            if not any(it2.IsOnLayer(layer) for layer in it.GetLayerSet().Seq()):
                continue
            a, b = (it, it2) if it.GetClass() == "PCB_TRACK" else (it2, it)
            if a.GetClass() == "PCB_TRACK":
                touch = any(b.HitTest(pt, 0) for pt in (a.GetStart(), a.GetEnd()))
            else:  # via touching a pad, or two pads
                shared = [layer for layer in it.GetLayerSet().Seq() if it2.IsOnLayer(layer) and layer in layers]
                touch = any(it.GetEffectiveShape(layer).Collide(it2.GetEffectiveShape(layer), 0) for layer in shared)
            if touch:
                parent[find(key)] = find(key2)
    groups: dict = {}
    for key in parent:
        groups.setdefault(find(key), []).append(key)
    main = max(groups.values(), key=len)
    return sorted({(k[1], k[2]) for g in groups.values() if g is not main for k in g if k[0] == "pad"})


def ground_orphans(board: pcbnew.BOARD, pads: list[tuple[str, str]]) -> list[str]:
    """For each listed GND pad: a via to the In1 plane right next to it, joined by a short 0.3 mm
    track, at the first spot around the pad that keeps clearance to every other net."""
    gnd = board.GetNetsByName()["GND"]
    others = [t for t in board.GetTracks() if t.GetNetname() != "GND"]
    other_pads = [p for p in board.GetPads() if p.GetNetname() != "GND"]
    keepouts = [z for z in board.Zones() if z.GetIsRuleArea()]
    for fp in board.GetFootprints():
        keepouts += [z for z in fp.Zones() if z.GetIsRuleArea()]
    done = []
    seen = set()
    for ref, num in pads:
        pad = next(p for p in board.FindFootprintByReference(ref).Pads() if p.GetNumber() == num)
        c = pad.GetPosition()
        if (c.x, c.y) in seen:
            continue  # e.g. USB-C A1/B12 share one pad position
        seen.add((c.x, c.y))
        placed = False
        # pass 1: standard 0.6/0.3 via, 0.2 mm to other nets; pass 2: 0.5/0.3 via, 0.15 mm
        for vdia, vdrill, clr in ((VIA_D, VIA_DRILL, 0.2), (0.5, 0.3, 0.15)):
            margin = mm(vdia / 2 + clr)
            for r in (0.6, 0.75, 0.9, 1.1, 1.3, 1.6, 2.0, 2.4, 2.8, 3.2):
                for k in range(32):
                    a = 2 * math.pi * k / 32
                    p = pcbnew.VECTOR2I(int(c.x + mm(r) * math.cos(a)), int(c.y + mm(r) * math.sin(a)))
                    seg = pcbnew.SHAPE_SEGMENT(c, p, mm(0.25))
                    if any(t.HitTest(p, margin) or (t.IsOnLayer(pcbnew.F_Cu)
                           and t.GetEffectiveShape(pcbnew.F_Cu).Collide(seg, mm(clr))) for t in others):
                        continue
                    if any(op.HitTest(p, margin) for op in other_pads):
                        continue
                    if any(op.IsOnLayer(pcbnew.F_Cu) and op.GetEffectiveShape(pcbnew.F_Cu).Collide(seg, mm(clr))
                           for op in other_pads):
                        continue
                    if any(z.GetDoNotAllowVias() and z.Outline().Collide(p, margin) for z in keepouts):
                        continue
                    if not clear_of_smd_pads(board, p, hole_only=True):
                        continue
                    t = pcbnew.PCB_TRACK(board)
                    t.SetStart(c)
                    t.SetEnd(p)
                    t.SetWidth(mm(0.25))
                    t.SetLayer(pcbnew.F_Cu)
                    t.SetNet(gnd)
                    board.Add(t)
                    v = pcbnew.PCB_VIA(board)
                    v.SetPosition(p)
                    v.SetWidth(mm(vdia))
                    v.SetDrill(mm(vdrill))
                    v.SetNet(gnd)
                    board.Add(v)
                    done.append(f"{ref}.{num}" + ("" if vdia == VIA_D else " (0.5 mm via)"))
                    placed = True
                    break
                if placed:
                    break
            if placed:
                break
        if not placed:
            done.append(f"{ref}.{num} (NO SPOT FOUND)")
    return done


def report(board: pcbnew.BOARD) -> None:
    print("Track width per net class (from the board file):")
    by_class: dict[str, list[float]] = {}
    for t in board.GetTracks():
        if t.GetClass() == "PCB_TRACK":
            by_class.setdefault(t.GetNetClassName().split(",")[0], []).append(pcbnew.ToMM(t.GetWidth()))
    for name, ws in sorted(by_class.items()):
        print(f"  class {name:8} min {min(ws):.2f} mm, max {max(ws):.2f} mm, {len(ws)} segments")
    print("Track width per power net (from the board file):")
    for name in POWER_NETS:
        widths = [pcbnew.ToMM(t.GetWidth()) for t in board.GetTracks()
                  if t.GetNetname() == name and t.GetClass() == "PCB_TRACK"]
        if widths:
            print(f"  {name:8} min {min(widths):.2f} mm, max {max(widths):.2f} mm, {len(widths)} segments")
        else:
            print(f"  {name:8} no tracks (pour/pads only)")
    # Antenna keep-out of U1
    fp = board.FindFootprintByReference("U1")
    ko = [z for z in fp.Zones() if z.GetIsRuleArea()][0].Outline()
    hits = []
    for t in board.GetTracks():
        bb = t.GetBoundingBox()
        if ko.Collide(pcbnew.SHAPE_SEGMENT(t.GetStart(), t.GetEnd(), t.GetWidth())) if t.GetClass() == "PCB_TRACK" \
                else ko.Contains(t.GetPosition()):
            hits.append(f"{t.GetClass()} {t.GetNetname()}")
    for z in board.Zones():
        if z.GetIsRuleArea():
            continue
        for _, layer in CU_LAYERS:
            if z.IsOnLayer(layer):
                filled = z.GetFilledPolysList(layer)
                inter = filled.CloneDropTriangulation() if hasattr(filled, "CloneDropTriangulation") else pcbnew.SHAPE_POLY_SET(filled)
                inter.BooleanIntersection(ko)
                if inter.OutlineCount() and inter.Area() > 0:
                    hits.append(f"zone {z.GetZoneName()} on {board.GetLayerName(layer)} ({inter.Area() / 1e12:.4f} mm2)")
    for pad in board.GetPads():
        if pad.GetParentFootprint().GetReference() != "U1" and ko.Contains(pad.GetPosition()):
            hits.append(f"pad {pad.GetParentFootprint().GetReference()}.{pad.GetNumber()}")
    print("Antenna keep-out copper:", "none" if not hits else hits)
    in1_tracks = [t for t in board.GetTracks() if t.GetClass() == "PCB_TRACK" and t.GetLayer() == pcbnew.In1_Cu]
    in2_tracks = [t for t in board.GetTracks() if t.GetClass() == "PCB_TRACK" and t.GetLayer() == pcbnew.In2_Cu]
    print(f"Tracks on In1.Cu (GND plane): {len(in1_tracks)}; on In2.Cu: {len(in2_tracks)}")
    outline = pcbnew.SHAPE_POLY_SET()
    board.GetBoardPolygonOutlines(outline, False)
    board_area = outline.Area() / 1e12
    for z in board.Zones():
        if z.GetIsRuleArea():
            continue
        for lname, layer in CU_LAYERS:
            if z.IsOnLayer(layer):
                polys = z.GetFilledPolysList(layer)
                areas = sorted((polys.Outline(i).Area() / 1e12 for i in range(polys.OutlineCount())), reverse=True)
                print(f"Pour {z.GetZoneName():14} {z.GetNetname():6} on {lname}: {polys.OutlineCount()} island(s), "
                      f"filled {polys.Area() / 1e12:.0f} mm2 (board {board_area:.0f} mm2), "
                      f"largest {[round(a, 1) for a in areas[:4]]}")


def main() -> None:
    board = pcbnew.LoadBoard(str(BOARD_FILE))
    if "--report-only" not in sys.argv:
        moved, failed = pull_vias_out_of_pads(board)
        print(f"vias moved off SMD pads: {moved}; could not move: {failed}")
        print(f"stitching vias added: {stitch(board)}")
        pcbnew.ZONE_FILLER(board).Fill(board.Zones())
        board.Save(str(BOARD_FILE))
        board = pcbnew.LoadBoard(str(BOARD_FILE))
        print(f"vias added to pour islands without one: {via_islands(board)}")
        pcbnew.ZONE_FILLER(board).Fill(board.Zones())
        board.Save(str(BOARD_FILE))
        board = pcbnew.LoadBoard(str(BOARD_FILE))
        pcbnew.ZONE_FILLER(board).Fill(board.Zones())
        orphans = sorted(set(unconnected_gnd_pads()) | set(isolated_gnd_pads(board)))
        if orphans:
            board = pcbnew.LoadBoard(str(BOARD_FILE))
            print(f"GND pads without a connection after fill, given a via: {ground_orphans(board, orphans)}")
            pcbnew.ZONE_FILLER(board).Fill(board.Zones())
            board.Save(str(BOARD_FILE))
    report(board)


if __name__ == "__main__":
    main()
