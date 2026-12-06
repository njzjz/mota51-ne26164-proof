#!/usr/bin/env python3
"""
Theorem T3a/T3b: Exact Region-Contracted HiGHS MILP Proofs for TE Area 1 (1F-10F).

Verifies with mip_rel_gap = 0.0 (status = 0):
  1. Phase 1a (Prison -> 5F Iron Sword): exact opt = 246 HP (0 HP gap).
  2. Phase 1a+1b WITHOUT the 2 Y-doors F7(1,7), F7(3,7) (TE 2-YK saving topology),
     under the complete mutually exclusive MT8(6,3) causal cut:
       - 4F RG + 7F RG -> 9F Shield: exact opt = 984 HP (0 HP gap vs te41477).
       - 4F RG only -> 9F Shield (21/20): opt = 970 HP (+1,718 Phase 1cd = 2,688 > 2,675).
       - 7F RG only -> 9F Shield (21/20): opt = 994 HP (+ >=15 on 4F => >= 1,009 > 984).
       - Neither RG -> 9F Shield (20/20): opt = 958 HP (+ >=15 + 1,718 => >= 2,691 > 2,675).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common.tower_graph import load_tower, build_contracted_graph, solve_multistage_milp


def main():
    enemies, tiles, floors = load_tower("data/tower.inc")
    gate_8f = {(8, 10 + 4 * 13): [(8, 9 + 5 * 13), (8, 11 + 5 * 13)]}
    never_bd = [(4, 6 + 4 * 13), (7, 5 + 5 * 13), (9, 6 + 3 * 13)]
    f7_skip = [(7, 1 + 7 * 13), (7, 3 + 7 * 13)]
    fc_te = never_bd + [(6, 2 + 4 * 13), (6, 3 + 4 * 13)] + f7_skip

    cn9, cadj9, c2c9, sc9 = build_contracted_graph(
        enemies, tiles, floors, 1, 9, (2, 1 + 8 * 13),
        area1_post_prison=True, extra_edges=[((2, 1 + 8 * 13), (1, 1 + 1 * 13))],
    )
    print(f"=== THEOREM T3a/T3b: TE AREA 1 CONTRACTED HiGHS MILP ({len(cn9)} nodes for 1F-9F) ===")

    r1a, dt1a = solve_multistage_milp(
        enemies, cn9, cadj9, c2c9, sc9,
        [dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)])],
        gate_rules=gate_8f,
    )
    print(f"  Phase 1a (Prison -> 5F Sword): status={r1a.status} opt={r1a.fun:.1f} [{dt1a:.2f}s]")
    assert r1a.status == 0 and round(r1a.fun) == 246

    for label, pre_req, pre_forbid, fin_forbid in [
        ("Case 1 (causal cut at MT8(6,3))", [(8, 6 + 3 * 13)], [(8, 3 + 4 * 13)], []),
        ("Case 2 (forbids MT8(6,3) pre-9F)", [], [], [(8, 6 + 3 * 13)]),
    ]:
        st_both = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
            dict(atk_cap=20, def_cap=10, req_cells=[(4, 7 + 10 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
            dict(atk_cap=21, def_cap=10, req_cells=[(7, 3 + 1 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
        ]
        if pre_req:
            st_both.append(
                dict(atk_cap=22, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13)] + fc_te + pre_forbid)
            )
        st_both.append(dict(atk_cap=22, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=fc_te + fin_forbid))
        rb, dtb = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, st_both, gate_rules=gate_8f)
        print(f"  TE 1a+1b {label} (4F+7F RG): status={rb.status} opt={rb.fun:.1f} [{dtb:.2f}s]")
        assert rb.status == 0 and round(rb.fun) == 984

        st_4f = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
            dict(atk_cap=20, def_cap=10, req_cells=[(4, 7 + 10 * 13)], forbid_cells=[(9, 9 + 7 * 13), (7, 3 + 1 * 13)] + fc_te),
        ]
        if pre_req:
            st_4f.append(
                dict(atk_cap=21, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13), (7, 3 + 1 * 13)] + fc_te + pre_forbid)
            )
        st_4f.append(dict(atk_cap=21, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=[(7, 3 + 1 * 13)] + fc_te + fin_forbid))
        r4, dt4 = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, st_4f, gate_rules=gate_8f)
        print(f"  TE 1a+1b {label} (4F RG only): status={r4.status} opt={r4.fun:.1f} (+1718 Phase 1cd => {r4.fun+1718:.0f} > 2675) [{dt4:.2f}s]")
        assert r4.status == 0 and round(r4.fun) + 1718 > 984 + 1691

        st_7f = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
            dict(atk_cap=20, def_cap=10, req_cells=[(7, 3 + 1 * 13)], forbid_cells=[(9, 9 + 7 * 13), (4, 7 + 10 * 13)] + fc_te),
        ]
        if pre_req:
            st_7f.append(
                dict(atk_cap=21, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13), (4, 7 + 10 * 13)] + fc_te + pre_forbid)
            )
        st_7f.append(dict(atk_cap=21, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=[(4, 7 + 10 * 13)] + fc_te + fin_forbid))
        r7, dt7 = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, st_7f, gate_rules=gate_8f)
        print(f"  TE 1a+1b {label} (7F RG only): status={r7.status} opt={r7.fun:.1f} (+ >=15 on 4F => >= {r7.fun+15:.0f}) [{dt7:.2f}s]")
        assert r7.status == 0 and round(r7.fun) + 15 > 984

        st_none = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_te),
        ]
        if pre_req:
            st_none.append(
                dict(atk_cap=20, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13), (4, 7 + 10 * 13), (7, 3 + 1 * 13)] + fc_te + pre_forbid)
            )
        st_none.append(
            dict(atk_cap=20, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=[(4, 7 + 10 * 13), (7, 3 + 1 * 13)] + fc_te + fin_forbid)
        )
        rn, dtn = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, st_none, gate_rules=gate_8f)
        print(f"  TE 1a+1b {label} (no RG pre-9F): status={rn.status} opt={rn.fun:.1f} (+ >=15 + 1718 => >= {rn.fun+1733:.0f} > 2675) [{dtn:.2f}s]")
        assert rn.status == 0 and round(rn.fun) + 1733 > 984 + 1691

    print("[PASS] Theorem T3a/T3b verified with 0 HP gap (984 HP exact).")


if __name__ == "__main__":
    main()
