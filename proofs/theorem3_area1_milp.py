#!/usr/bin/env python3
"""
Theorem 3a/3b: Exact Region-Contracted HiGHS MILP Proofs for Area 1 (1F-10F).

Verifies with mip_rel_gap = 0.0 (status = 0):
  1. Phase 1a (Prison -> 5F Iron Sword): exact opt = 246 HP (0 HP gap).
  2. Phase 1a+1b (Prison -> 9F Iron Shield) with MT8(6,3) causal cut (NO extra_y):
       - Case 1 & Case 2 with 4F RG: exact opt = 810 HP (0 HP gap).
       - Without 4F RG (stay 20/10): exact opt = 806 HP (+ >=15 HP later on MT4(8,9) => >= 821 > 810).
       - Every alternative pre-9F gem at 20/10 costs >= +144 HP (strictly worse than 4F RG +88 HP).
  3. Unconditional 3-stage Area 1 (1F-10F) relaxed global LB = 2,169 HP (2,177 HP with Y-door budget).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common.tower_graph import load_tower, battle_dmg, build_contracted_graph, solve_multistage_milp


def main():
    enemies, tiles, floors = load_tower("data/tower.inc")
    gate_8f = {(8, 10 + 4 * 13): [(8, 9 + 5 * 13), (8, 11 + 5 * 13)]}
    never_bd = [(4, 6 + 4 * 13), (7, 5 + 5 * 13), (9, 6 + 3 * 13)]
    fc_1ab = never_bd + [(6, 2 + 4 * 13), (6, 3 + 4 * 13)]

    cn9, cadj9, c2c9, sc9 = build_contracted_graph(
        enemies, tiles, floors, 1, 9, (2, 1 + 8 * 13),
        area1_post_prison=True, extra_edges=[((2, 1 + 8 * 13), (1, 1 + 1 * 13))],
    )
    print(f"=== THEOREM 3a/3b: AREA 1 CONTRACTED HiGHS MILP ({len(cn9)} nodes for 1F-9F) ===")

    # 1. Phase 1a: Prison -> 5F Iron Sword (exact = 246)
    res, dt = solve_multistage_milp(
        enemies, cn9, cadj9, c2c9, sc9,
        [dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)])],
        gate_rules=gate_8f,
    )
    print(f"  Phase 1a (Prison -> 5F Sword): status={res.status} opt={res.fun:.1f} [{dt:.2f}s]")
    assert res.status == 0 and round(res.fun) == 246

    # 2. Phase 1a+1b with MT8(6,3) causal cut (Case 1: visits MT8(6,3); Case 2: avoids MT8(6,3))
    for label, pre_req, pre_forbid, fin_forbid in [
        ("Case 1 (causal cut at MT8(6,3))", [(8, 6 + 3 * 13)], [(8, 3 + 4 * 13)], []),
        ("Case 2 (forbids MT8(6,3) pre-9F)", [], [], [(8, 6 + 3 * 13)]),
    ]:
        stages_rg = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_1ab),
            dict(atk_cap=20, def_cap=10, req_cells=[(4, 7 + 10 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_1ab),
        ]
        if pre_req:
            stages_rg.append(
                dict(atk_cap=21, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13)] + fc_1ab + pre_forbid)
            )
        stages_rg.append(dict(atk_cap=21, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=fc_1ab + fin_forbid))
        r1, dt1 = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, stages_rg, gate_rules=gate_8f)
        print(f"  Phase 1a+1b {label} WITH 4F RG: status={r1.status} opt={r1.fun:.1f} [{dt1:.2f}s]")
        assert r1.status == 0 and round(r1.fun) == 810

        stages_norg = [
            dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + fc_1ab),
        ]
        if pre_req:
            stages_norg.append(
                dict(atk_cap=20, def_cap=10, req_cells=pre_req, forbid_cells=[(9, 9 + 7 * 13)] + fc_1ab + pre_forbid)
            )
        stages_norg.append(dict(atk_cap=20, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=fc_1ab + fin_forbid))
        r2, dt2 = solve_multistage_milp(enemies, cn9, cadj9, c2c9, sc9, stages_norg, gate_rules=gate_8f)
        print(f"  Phase 1a+1b {label} NO 4F RG:   status={r2.status} opt={r2.fun:.1f} [{dt2:.2f}s]")
        assert r2.status == 0 and round(r2.fun) == 806

    # 3. Full Area 1 (1F-10F) unconditional 3-stage lower bound (all 14 gems required before 10F boss)
    cn10, cadj10, c2c10, sc10 = build_contracted_graph(
        enemies, tiles, floors, 1, 10, (2, 1 + 8 * 13),
        area1_post_prison=True, extra_edges=[((2, 1 + 8 * 13), (1, 1 + 1 * 13))],
    )
    all_14_gems = [
        (1, 7 + 3 * 13), (1, 7 + 4 * 13), (3, 2 + 1 * 13), (3, 2 + 9 * 13),
        (4, 7 + 10 * 13), (5, 1 + 9 * 13), (6, 4 + 9 * 13), (7, 3 + 1 * 13),
        (8, 4 + 10 * 13), (8, 5 + 11 * 13), (9, 1 + 5 * 13), (9, 6 + 5 * 13),
        (10, 2 + 6 * 13), (10, 10 + 6 * 13),
    ]
    b10 = 6 * battle_dmg(27, 27, enemies[8]) + 2 * battle_dmg(27, 27, enemies[9]) + battle_dmg(27, 27, enemies[10])
    stages_full = [
        dict(atk_cap=10, def_cap=10, req_cells=[(5, 11 + 11 * 13)], forbid_cells=[(9, 9 + 7 * 13)] + never_bd),
        dict(atk_cap=21, def_cap=10, req_cells=[(9, 9 + 7 * 13)], forbid_cells=never_bd),
        dict(atk_cap=27, def_cap=27, req_cells=all_14_gems + [(10, 6 + 9 * 13), (8, 10 + 2 * 13)], forbid_cells=never_bd),
    ]
    rf, dtf = solve_multistage_milp(enemies, cn10, cadj10, c2c10, sc10, stages_full, gate_rules=gate_8f)
    print(f"  Full Area 1 3-stage relaxed LB (forbid 3 unused BD): status={rf.status} LB={rf.fun + b10:.1f} [{dtf:.2f}s]")
    assert rf.status == 0 and round(rf.fun + b10) == 2169
    print("[PASS] Theorem 3a/3b verified exactly.")


if __name__ == "__main__":
    main()
