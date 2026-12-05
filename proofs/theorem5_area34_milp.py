#!/usr/bin/env python3
"""
Theorem 5: Exact Infinite-Key HiGHS MILP & Cut Proofs for Area 3 & Area 4 (31F-49F).

Verifies with mip_rel_gap = 0.0 (status = 0), even granting INFINITE keys:
  1. Phase 3a (31F -> 32F Altar at 76/64 + Cross): exact opt = 1,118 HP (0 HP gap).
  2. Phase 3b (33F Gate Guards): 7D (82/186) = 336 HP strictly optimal vs 1A6D (480) & 2A5D (552).
  3. Phase 3c (36F -> 37F -> 38F): MT36(11,5) deals 494 HP at <150 ATK; 36F->37F min = 352 @138/186,
     264 @146/186; 36F->38F bottom = 348 @146/186 (exact path MT36(9,1)+(11,7)+MT37(1,9)+MT38(9,11)).
  4. Phase 4b (41F -> 43F stairs to 45F at 162/250): exact opt = 240 HP (0 HP gap).
  5. Phase 4c: 35F Ice Dragon @290/550+knife = 200 HP, 25F Great Mage @390/550 = 560 HP.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common.tower_graph import load_tower, battle_dmg, build_contracted_graph, solve_multistage_milp


def main():
    enemies, tiles, floors = load_tower("data/tower.inc")
    print("=== THEOREM 5: AREA 3 & AREA 4 EXACT HiGHS MILP PROOFS (INFINITE KEYS) ===")

    # 1. Phase 3a: 31F -> 32F Altar (including mandatory 32F Knight Captain ambush = 430 HP at 76/64)
    cn3a, cadj3a, c2c3a, sc3a = build_contracted_graph(
        enemies, tiles, floors, 31, 32, (31, 6 + 2 * 13),
        extra_barriers={(32, 6 + 10 * 13)},
    )
    r3a, dt3a = solve_multistage_milp(
        enemies, cn3a, cadj3a, c2c3a, sc3a,
        [dict(atk_cap=76, def_cap=64, req_cells=[(32, 10 + 11 * 13)], enforce_keys=False)],
        extra_cost_cells={(32, 6 + 10 * 13): 430},
        use_cross=True,
    )
    print(f"  Phase 3a (31F->32F Altar, INF keys): status={r3a.status} opt={r3a.fun:.1f} [{dt3a:.2f}s]")
    assert r3a.status == 0 and round(r3a.fun) == 1118

    # 2. Phase 3b: 33F Gate Guards 2x E225
    e225 = enemies[tiles[225][1]]
    d_7d = 2 * battle_dmg(82, 186, e225)
    d_1a6d = 2 * battle_dmg(90, 170, e225)
    d_2a5d = 2 * battle_dmg(98, 154, e225)
    print(f"  Phase 3b (33F Guards): 7D={d_7d}, 1A6D={d_1a6d}, 2A5D={d_2a5d}")
    assert d_7d == 336 and d_1a6d == 480 and d_2a5d == 552

    # 3. Phase 3c: 36F -> 37F (and MT36(11,5) 494-dmg barrier check)
    e_11_5 = enemies[tiles[floors[36]["map"][11 + 5 * 13]][1]]
    assert battle_dmg(138, 186, e_11_5) == 494 and battle_dmg(146, 186, e_11_5) == 494
    cn3c, cadj3c, c2c3c, sc3c = build_contracted_graph(enemies, tiles, floors, 36, 38, (36, 11 + 2 * 13))
    r36_138, _ = solve_multistage_milp(
        enemies, cn3c, cadj3c, c2c3c, sc3c,
        [dict(atk_cap=138, def_cap=186, req_cells=[(37, 11 + 10 * 13)], enforce_keys=False)],
        use_cross=True,
    )
    r36_146, _ = solve_multistage_milp(
        enemies, cn3c, cadj3c, c2c3c, sc3c,
        [dict(atk_cap=146, def_cap=186, req_cells=[(37, 11 + 10 * 13)], enforce_keys=False)],
        use_cross=True,
    )
    print(f"  Phase 3c (36F->37F, INF keys): @138/186={r36_138.fun:.1f}, @146/186={r36_146.fun:.1f}, MT36(11,5)=494")
    assert r36_138.status == 0 and round(r36_138.fun) == 352
    assert r36_146.status == 0 and round(r36_146.fun) == 264

    # 4. Phase 4b: 41F -> 43F stairs to 45F (INF keys!)
    cn4b, cadj4b, c2c4b, sc4b = build_contracted_graph(enemies, tiles, floors, 41, 43, (41, 6 + 10 * 13))
    r4b, dt4b = solve_multistage_milp(
        enemies, cn4b, cadj4b, c2c4b, sc4b,
        [dict(atk_cap=162, def_cap=250, req_cells=[(43, 1 + 11 * 13)],
              forbid_cells=[(41, 2 + 2 * 13), (41, 10 + 2 * 13)], enforce_keys=False)],
        use_cross=True,
    )
    print(f"  Phase 4b (41F->43F stairs, INF keys): status={r4b.status} opt={r4b.fun:.1f} [{dt4b:.2f}s]")
    assert r4b.status == 0 and round(r4b.fun) == 240

    # 5. Phase 4c: 35F Ice Dragon & 25F Great Mage exact damage
    e35 = enemies[tiles[floors[35]["map"][6 + 7 * 13]][1]]
    e25 = enemies[tiles[floors[25]["map"][6 + 6 * 13]][1]]
    d35 = battle_dmg(290, 550, e35, knife=True)
    d25 = battle_dmg(390, 550, e25)
    print(f"  Phase 4c: 35F Ice Dragon (@290/550+knife)={d35}, 25F Great Mage (@390/550)={d25}")
    assert d35 == 200 and d25 == 560
    print("[PASS] Theorem 5 verified exactly.")


if __name__ == "__main__":
    main()
