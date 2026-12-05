#!/usr/bin/env python3
"""
Theorem 4a/4b: Exact Region-Contracted HiGHS MILP Proofs for Area 2 (11F-20F).

Verifies with mip_rel_gap = 0.0 (status = 0):
  1. Phase 2a+2b (11F -> 12F(2A) -> 16F gem -> 17F Silver Sword -> 11F Silver Shield):
     exact opt = 1,088 HP (0 HP gap vs ne26164).
  2. Skipping 16F gem (38/30 -> 17F Sword -> 58/30 -> 11F Shield): opt = 1,102 HP (+14 HP worse).
  3. Taking 11F Silver Shield BEFORE 17F Silver Sword (even with infinite Y keys):
     opt = 1,302 HP before even reaching 17F Sword (> 1,088 HP).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common.tower_graph import load_tower, build_contracted_graph, solve_multistage_milp


def main():
    enemies, tiles, floors = load_tower("data/tower.inc")
    # Tiles 123 (15F Thief) and 330 (hidden wall cleared by 15F Thief) are passable.
    cn, cadj, c2c, sc = build_contracted_graph(
        enemies, tiles, floors, 11, 20, (11, floors[11]["down_land"]),
        passable_special_tiles={123, 330},
    )
    gate_rules = {
        (11, 2 + 4 * 13): [(11, 1 + 5 * 13), (11, 3 + 5 * 13)],
        (17, 2 + 7 * 13): [(17, 1 + 8 * 13), (17, 3 + 8 * 13)],
        (17, 2 + 4 * 13): [(17, 1 + 5 * 13), (17, 3 + 5 * 13)],
        (17, 10 + 7 * 13): [(17, 9 + 8 * 13), (17, 11 + 8 * 13)],
        (17, 10 + 4 * 13): [(17, 9 + 5 * 13), (17, 11 + 5 * 13)],
        (15, 6 + 3 * 13): [(15, 6 + 6 * 13)],
        (20, 6 + 3 * 13): [(20, 6 + 6 * 13)],
    }
    altar12 = (12, 6 + 10 * 13)
    g16_r = (16, 1 + 5 * 13)
    sw17 = (17, 2 + 2 * 13)
    sh11 = (11, 2 + 2 * 13)

    print(f"=== THEOREM 4a/4b: AREA 2 CONTRACTED HiGHS MILP ({len(cn)} nodes for 11F-20F) ===")

    # 1. Exact 2a+2b with 16F gem (Y=3 from Area 1, B=1 in 2a via 15F merch -> B=2 in 2b via 6F merch)
    r1, dt1 = solve_multistage_milp(
        enemies, cn, cadj, c2c, sc,
        [
            dict(atk_cap=30, def_cap=30, req_cells=[altar12], forbid_cells=[sw17, sh11], extra_y=3, extra_b=0),
            dict(atk_cap=38, def_cap=30, req_cells=[g16_r], forbid_cells=[sw17, sh11], extra_y=3, extra_b=1),
            dict(atk_cap=40, def_cap=32, req_cells=[sw17], forbid_cells=[sh11], extra_y=3, extra_b=1),
            dict(atk_cap=60, def_cap=32, req_cells=[sh11], forbid_cells=[], extra_y=3, extra_b=2),
        ],
        gate_rules=gate_rules,
    )
    print(f"  Phase 2a+2b (with 16F gem):    status={r1.status} opt={r1.fun:.1f} [{dt1:.2f}s]")
    assert r1.status == 0 and round(r1.fun) == 1088

    # 2. Skipping 16F gem
    r2, dt2 = solve_multistage_milp(
        enemies, cn, cadj, c2c, sc,
        [
            dict(atk_cap=30, def_cap=30, req_cells=[altar12], forbid_cells=[sw17, sh11], extra_y=3, extra_b=0),
            dict(atk_cap=38, def_cap=30, req_cells=[sw17], forbid_cells=[sh11], extra_y=3, extra_b=1),
            dict(atk_cap=58, def_cap=30, req_cells=[sh11], forbid_cells=[], extra_y=3, extra_b=2),
        ],
        gate_rules=gate_rules,
    )
    print(f"  Phase 2a+2b (no 16F gem):      status={r2.status} opt={r2.fun:.1f} [{dt2:.2f}s]")
    assert r2.status == 0 and round(r2.fun) == 1102

    # 3. 11F Silver Shield BEFORE 17F Silver Sword (even with infinite Y keys!)
    r3, dt3 = solve_multistage_milp(
        enemies, cn, cadj, c2c, sc,
        [
            dict(atk_cap=30, def_cap=30, req_cells=[altar12], forbid_cells=[sw17, sh11], extra_y=100, extra_b=2),
            dict(atk_cap=40, def_cap=32, req_cells=[sh11], forbid_cells=[sw17], extra_y=100, extra_b=2),
        ],
        gate_rules=gate_rules,
    )
    print(f"  Alt (11F Shield FIRST, INF Y): status={r3.status} opt={r3.fun:.1f} [{dt3:.2f}s]")
    assert r3.status == 0 and round(r3.fun) == 1302
    print("[PASS] Theorem 4a/4b verified exactly.")


if __name__ == "__main__":
    main()
