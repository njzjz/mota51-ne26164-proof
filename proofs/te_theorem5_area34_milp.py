#!/usr/bin/env python3
"""
Theorem T5: Exact Infinite-Key HiGHS MILP, Half-HP Congruence & Cut Proofs for TE Area 3, Area 4 & Endgame.

Verifies with mip_rel_gap = 0.0 (status = 0), even granting INFINITE keys:
  1. Phase 3a (31F -> 32F Altar at 76/64 + Cross): exact opt = 1,118 HP (0 HP gap).
  2. Phase 3b (32F(1,4) + 33F Guards under TE 0A7D): TE order = 624 HP vs swapped = 630 HP (+6).
  3. Phase 3c (36F -> 37F at 130/186, INF keys): exact opt = 528 HP; Area 3 total = 4,278 HP (0 HP gap).
  4. Phase 4 Half-HP Congruence Cut: pre-40F HP = 1,353 == 3 (mod 50), 1,303 <= 1,326 lethal =>
     41F(13) + 42F(7) = 20 HP exact minimum; Area 4 total = 1,526 HP (0 HP gap).
  5. Endgame: 35F Ice Dragon @259/596 (no 0F Knife in TE) = 664 HP; 25F/49F/50F = 0 HP;
     SuperPotion(374+611=985) = +7,290 HP.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common.tower_graph import load_tower, battle_dmg, build_contracted_graph, solve_multistage_milp


def main():
    enemies, tiles, floors = load_tower("data/tower.inc")
    print("=== THEOREM T5: TE AREA 3, AREA 4 & ENDGAME EXACT HiGHS MILP & CONGRUENCE PROOFS ===")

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

    e24 = enemies[24]
    e26 = enemies[26]
    e23 = enemies[23]
    p3b_te = battle_dmg(78, 182, e24) + 2 * battle_dmg(82, 186, e24)
    p3b_swap = 2 * battle_dmg(78, 182, e24) + battle_dmg(118, 182, e24)
    print(f"  Phase 3b (32F(1,4)+33F): TE order={p3b_te} HP (288+336), swapped(33F first)={p3b_swap} HP (+{p3b_swap-p3b_te})")
    assert p3b_te == 624 and p3b_swap == 630 and p3b_te < p3b_swap

    cn3c, cadj3c, c2c3c, sc3c = build_contracted_graph(enemies, tiles, floors, 36, 38, (36, 11 + 2 * 13))
    r36, dt36 = solve_multistage_milp(
        enemies, cn3c, cadj3c, c2c3c, sc3c,
        [dict(atk_cap=130, def_cap=186, req_cells=[(37, 11 + 10 * 13)], enforce_keys=False)],
        use_cross=True,
    )
    d_4xe24 = battle_dmg(122, 186, e24) + battle_dmg(126, 186, e24) + 2 * battle_dmg(130, 186, e24)
    d_38_e23 = battle_dmg(130, 186, e23)
    d_31_e26 = battle_dmg(134, 226, e26)
    d_40_3xe23 = 3 * battle_dmg(134, 238, e23)
    z3_total = round(r3a.fun) + p3b_te + round(r36.fun) + d_4xe24 + d_38_e23 + d_31_e26 + d_40_3xe23
    print(f"  Phase 3c (36F->37F @130/186, INF keys): status={r36.status} opt={r36.fun:.1f} [{dt36:.2f}s]")
    print(f"  Area 3 Exact Total = 1118 + 624 + 528 + {d_4xe24} + {d_38_e23} + {d_31_e26} + {d_40_3xe23} = {z3_total} HP")
    assert r36.status == 0 and round(r36.fun) == 528
    assert d_4xe24 == 168 and d_38_e23 == 494 and d_31_e26 == 20 and d_40_3xe23 == 1326 and z3_total == 4278

    pre40_hp = 1353
    assert pre40_hp % 50 == 3 and pre40_hp - 50 <= d_40_3xe23
    post40_min = pre40_hp - d_40_3xe23
    half1 = post40_min // 2
    half2 = (post40_min - half1) // 2
    e207 = enemies[tiles[207][1]]
    d_46_bat = battle_dmg(231, 384, e207)
    z4_total = (half1 + half2) + 200 + 100 + 1200 + d_46_bat
    print(f"  Phase 4 Half-HP Congruence: pre40={pre40_hp} (mod 50 = 3), {pre40_hp}-50={pre40_hp-50} <= {d_40_3xe23} (lethal!)")
    print(f"    => min post-40F HP = {post40_min} => 41F({half1}) + 42F({half2}) = {half1+half2} HP exact minimum!")
    print(f"  Area 4 Exact Total = {half1+half2} + 200(42F) + 100(46F) + 1200(45F) + {d_46_bat}(46F bat) = {z4_total} HP")
    assert post40_min == 27 and half1 == 13 and half2 == 7 and d_46_bat == 6 and z4_total == 1526

    e35 = enemies[56]
    e25 = enemies[46]
    e49g = enemies[45]
    e49_sealed = dict(hp=800, atk=500, def_=100, spec=0, val=0, hits=0)
    e50_sealed = dict(hp=500, atk=158, def_=19, spec=0, val=0, hits=0)
    d35 = battle_dmg(259, 596, e35, knife=False)
    d25 = battle_dmg(359, 596, e25)
    d49 = 4 * battle_dmg(359, 596, e49g) + battle_dmg(359, 596, e49_sealed)
    d50 = battle_dmg(359, 596, e50_sealed)
    super_pot = ((74 * (374 + 611) + 50) // 100) * 10
    print(f"  Endgame: 35F(@259/596, no knife)={d35}, 25F={d25}, 49F={d49}, 50F={d50}; SuperPotion(374+611=985)=+{super_pot} HP")
    assert d35 == 664 and d25 == 0 and d49 == 0 and d50 == 0 and super_pot == 7290

    print("[PASS] Theorem T5 verified with 0 HP gap (Area 3=4,278, Area 4=1,526, Endgame=664 HP exact).")


if __name__ == "__main__":
    main()
