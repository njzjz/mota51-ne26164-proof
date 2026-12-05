"""
Shared lossless tower parser, exact battle-damage evaluator, and region-contracted
multi-stage HiGHS MILP builder for 50-Floor Magic Tower Pure Edition (Ver 3.0 / 1725).

Mathematical guarantee (Proposition 1 in paper):
  1. Merging adjacent free-passable cells on the same floor into Region nodes while
     keeping every barrier (door, enemy, iron gate, scripted cost) as its own node
     preserves exact reachability, keys, items, and battle damage.
  2. Evaluating every stage-t enemy at an upper bound (atk_cap_t, def_cap_t) on
     the player's stats during stage t yields a 100% admissible lower bound on
     every legal gameplay trajectory.
"""
from __future__ import annotations

import re
import time
from collections import deque
from pathlib import Path
import numpy as np
from scipy.optimize import milp, LinearConstraint, Bounds
from scipy.sparse import csc_matrix, lil_matrix


def load_tower(tower_inc: str | Path = "data/tower.inc"):
    """Parse exact enemy, tile, and 51-floor grid tables directly from data/tower.inc."""
    txt = Path(tower_inc).read_text(encoding="utf-8")

    em = re.search(r"enemies = \{\{(.*?)\}\};", txt, re.S)
    enemies = []
    for line in em.group(1).strip().splitlines():
        nums = [int(x) for x in re.findall(r"-?\d+", line)]
        if len(nums) == 7:
            enemies.append(
                dict(hp=nums[0], atk=nums[1], def_=nums[2], gold=nums[3],
                     spec=nums[4], val=nums[5], hits=nums[6])
            )

    eid_m = re.search(r"enum EnemyId : int \{(.*?)\};", txt, re.S)
    enemy_names = [x.strip() for x in eid_m.group(1).split(",")]
    enemy_id_map = {name: i for i, name in enumerate(enemy_names)}

    tm = re.search(r"tiles = \{\{(.*?)\}\};", txt, re.S)
    tiles = []
    for line in tm.group(1).strip().splitlines():
        s = line.strip().rstrip(",")
        if "Kind::enemy" in s:
            en = re.search(r"(id_\w+)", s).group(1)
            tiles.append(("enemy", enemy_id_map[en]))
        elif "Kind::door" in s:
            if "-1" in s:
                tiles.append(("fakewall", -1))
            elif "id_yellowKey" in s:
                tiles.append(("door", 0))
            elif "id_blueKey" in s:
                tiles.append(("door", 1))
            elif "id_redKey" in s:
                tiles.append(("door", 2))
            else:
                tiles.append(("door", 3))
        elif "Kind::wall" in s:
            tiles.append(("wall", -1))
        elif "Kind::stair" in s:
            tiles.append(("stair", -1))
        elif "Kind::item" in s:
            im = re.search(r"(id_\w+)", s).group(1)
            tiles.append(("item", im))
        elif "Kind::script" in s:
            tiles.append(("script", -1))
        else:
            tiles.append(("empty", -1))

    fm = re.search(r"floors = \{\{(.*)\}\};", txt, re.S)
    header_pat = re.findall(
        r"\{(\d+),\s*(-?\d+),\s*(-?\d+),\s*(true|false),\s*(true|false),\s*(true|false),",
        fm.group(1),
    )
    grids = re.findall(r"\{\s*((?:-?\d+(?:,\s*-?\d+){12}\s*,?\s*){13})\}", fm.group(1))
    assert len(grids) == 51 * 3
    floors = []
    for fl in range(51):
        ratio, up_land, down_land = int(header_pat[fl][0]), int(header_pat[fl][1]), int(header_pat[fl][2])
        raw_map = [int(x) for x in re.findall(r"-?\d+", grids[fl * 3])]
        vis_map = [0 if (v & 0x8000) else (v & 0x3FFF) for v in raw_map]
        floors.append(dict(ratio=ratio, up_land=up_land, down_land=down_land, map=vis_map))
    return enemies, tiles, floors


def battle_dmg(atk: int, def_: int, e: dict, cross: bool = False, knife: bool = False) -> int | None:
    """Exact pure-mode combat damage formula matching src/game.cpp."""
    a = atk
    if cross and (e["hp"], e["atk"], e["def_"]) in ((260, 85, 5), (320, 120, 15), (444, 199, 66)):
        a *= 2
    if knife and (e["hp"], e["atk"], e["def_"]) == (1500, 600, 250):
        a *= 2
    edef = max(e["def_"], a - 1) if ((e["spec"] >> 3) & 1) else e["def_"]
    if a <= edef:
        return None
    hit = a - edef
    rounds = (e["hp"] + hit - 1) // hit
    retal = e["atk"] if ((e["spec"] >> 2) & 1) else max(0, e["atk"] - def_)
    if (e["spec"] >> 4) & 1:
        retal *= 2
    if (e["spec"] >> 5) & 1:
        retal *= 3
    if (e["spec"] >> 6) & 1:
        retal *= e["hits"] if e["hits"] else 4
    er = rounds - (0 if ((e["spec"] >> 1) & 1) else 1)
    cnt = rounds * (a // 10) if ((e["spec"] >> 8) & 1) else 0
    return er * retal + cnt


def build_contracted_graph(
    enemies,
    tiles,
    floors,
    fl_lo: int,
    fl_hi: int,
    start_coord: tuple[int, int],
    *,
    area1_post_prison: bool = False,
    passable_special_tiles: set[int] | None = None,
    extra_barriers: set[tuple[int, int]] | None = None,
    extra_edges: list[tuple[tuple[int, int], tuple[int, int]]] | None = None,
):
    """Build lossless region-contracted graph over floors[fl_lo..fl_hi]."""
    passable_special = passable_special_tiles or set()
    extra_bar = extra_barriers or set()
    fmaps = {fl: list(floors[fl]["map"]) for fl in range(fl_lo, fl_hi + 1)}

    if area1_post_prison:
        # Apply deterministic post-2F-prison escape map clears (step 24).
        fmaps[2][2 + 7 * 13] = 0
        fmaps[2][3 + 7 * 13] = 0
        fmaps[2][1 + 9 * 13] = 0
        if 3 in fmaps:
            for x, y in [(5, 7), (5, 8), (4, 9), (6, 9), (5, 10), (5, 9)]:
                fmaps[3][x + y * 13] = 0

    nodes, node_idx, node_info = [], {}, []
    for fl in range(fl_lo, fl_hi + 1):
        for pos in range(169):
            x, y = pos % 13, pos // 13
            if x == 0 or x == 12 or y == 0 or y == 12:
                continue
            if area1_post_prison and fl == 10 and 5 <= x <= 7 and 1 <= y <= 6:
                continue  # 10F boss interior added analytically
            t = fmaps[fl][pos]
            kind, arg = tiles[t]
            coord = (fl, pos)
            if t in (85, 168):
                idx = len(nodes)
                nodes.append(coord)
                node_idx[coord] = idx
                node_info.append(dict(fl=fl, pos=pos, tile=t, kind="gate", arg=0))
                continue
            if kind == "wall" and t not in passable_special and coord not in extra_bar:
                continue
            if kind == "script" and t not in passable_special and coord not in extra_bar:
                continue
            if kind == "door" and arg == 3:
                continue
            if area1_post_prison and kind == "enemy" and enemies[arg]["def_"] >= 40:
                continue  # unbeatable 2F gold guards in Area 1
            idx = len(nodes)
            nodes.append(coord)
            node_idx[coord] = idx
            node_info.append(dict(fl=fl, pos=pos, tile=t, kind=kind, arg=arg))

    adj = [[] for _ in range(len(nodes))]
    for i, info in enumerate(node_info):
        fl, pos = info["fl"], info["pos"]
        for off in (-13, 1, 13, -1):
            j = node_idx.get((fl, pos + off))
            if j is not None:
                adj[i].append(j)
        if info["tile"] == 87 and fl < fl_hi:
            j = node_idx.get((fl + 1, floors[fl + 1]["down_land"]))
            if j is not None:
                adj[i].append(j)
        elif info["tile"] == 88 and fl > fl_lo:
            j = node_idx.get((fl - 1, floors[fl - 1]["up_land"]))
            if j is not None:
                adj[i].append(j)
    for src, dst in (extra_edges or []):
        if src in node_idx and dst in node_idx:
            adj[node_idx[src]].append(node_idx[dst])

    def is_barrier(info):
        return info["kind"] in ("door", "enemy", "gate") or (info["fl"], info["pos"]) in extra_bar

    comp_of = [-1] * len(nodes)
    cnodes = []
    for i, info in enumerate(node_info):
        if comp_of[i] != -1:
            continue
        if is_barrier(info):
            cid = len(cnodes)
            comp_of[i] = cid
            cnodes.append(
                dict(
                    id=cid,
                    kind=info["kind"],
                    fl=info["fl"],
                    pos=info["pos"],
                    cells=[(info["fl"], info["pos"])],
                    yk=0, bk=0, rk=0,
                    key_type=info["arg"] if info["kind"] == "door" else -1,
                    enemy_id=info["arg"] if info["kind"] == "enemy" else -1,
                )
            )
        else:
            cid = len(cnodes)
            q = deque([i])
            comp_of[i] = cid
            rec = dict(id=cid, kind="region", fl=info["fl"], pos=info["pos"], cells=[],
                       yk=0, bk=0, rk=0, key_type=-1, enemy_id=-1)
            while q:
                u = q.popleft()
                ui = node_info[u]
                rec["cells"].append((ui["fl"], ui["pos"]))
                if ui["kind"] == "item":
                    if ui["arg"] == "id_yellowKey":
                        rec["yk"] += 1
                    elif ui["arg"] == "id_blueKey":
                        rec["bk"] += 1
                    elif ui["arg"] == "id_redKey":
                        rec["rk"] += 1
                for v in adj[u]:
                    if comp_of[v] == -1 and not is_barrier(node_info[v]) and node_info[v]["fl"] == ui["fl"]:
                        comp_of[v] = cid
                        q.append(v)
            cnodes.append(rec)

    cadj = [set() for _ in range(len(cnodes))]
    for u in range(len(nodes)):
        for v in adj[u]:
            if comp_of[u] != comp_of[v]:
                cadj[comp_of[u]].add(comp_of[v])
    cadj = [sorted(s) for s in cadj]
    cell_to_c = {nodes[i]: comp_of[i] for i in range(len(nodes))}
    return cnodes, cadj, cell_to_c, cell_to_c[start_coord]


def solve_multistage_milp(
    enemies,
    cnodes,
    cadj,
    cell_to_c,
    s_c: int,
    stages: list[dict],
    *,
    gate_rules: dict | None = None,
    extra_cost_cells: dict | None = None,
    use_cross: bool = False,
    time_limit: float = 60.0,
):
    """Solve exact T-stage monotone contracted MILP via HiGHS (mip_rel_gap = 0.0)."""
    gate_rules = gate_rules or {}
    extra_cost_cells = extra_cost_cells or {}
    N = len(cnodes)
    T = len(stages)
    arcs = [(u, v) for u in range(N) for v in cadj[u]]
    M = len(arcs)
    in_arcs = [[] for _ in range(N)]
    out_arcs = [[] for _ in range(N)]
    for e_idx, (u, v) in enumerate(arcs):
        out_arcs[u].append(e_idx)
        in_arcs[v].append(e_idx)

    stride = N + M
    nvars = T * stride
    vx = lambda t, u: t * stride + u
    vf = lambda t, e: t * stride + N + e

    c = np.zeros(nvars)
    integrality = np.zeros(nvars, dtype=int)
    lb = np.zeros(nvars)
    ub = np.full(nvars, float(N))
    for t in range(T):
        integrality[t * stride : t * stride + N] = 1
        ub[t * stride : t * stride + N] = 1.0

    for u, cn in enumerate(cnodes):
        coord = (cn["fl"], cn["pos"])
        if cn["kind"] == "enemy":
            dmgs = []
            for t in range(T):
                d = battle_dmg(stages[t]["atk_cap"], stages[t]["def_cap"], enemies[cn["enemy_id"]], cross=use_cross)
                if d is None:
                    ub[vx(t, u)] = 0.0
                    d = 0
                dmgs.append(d)
            for t in range(T - 1):
                c[vx(t, u)] = float(dmgs[t] - dmgs[t + 1])
            c[vx(T - 1, u)] = float(dmgs[T - 1])
        elif coord in extra_cost_cells:
            c[vx(T - 1, u)] = float(extra_cost_cells[coord])

    rows_A, rows_lb, rows_ub = [], [], []
    def add(ent, rlb, rub):
        rows_A.append(ent)
        rows_lb.append(rlb)
        rows_ub.append(rub)

    for t in range(T):
        st = stages[t]
        add([(vx(t, s_c), 1.0)], 1.0, 1.0)
        for rc in st.get("req_cells", []):
            add([(vx(t, cell_to_c[rc]), 1.0)], 1.0, 1.0)
        for fc in st.get("forbid_cells", []):
            if fc in cell_to_c:
                ub[vx(t, cell_to_c[fc])] = 0.0
        if t > 0:
            for u in range(N):
                add([(vx(t, u), 1.0), (vx(t - 1, u), -1.0)], 0.0, np.inf)

        # Single-commodity flow enforces exact rooted-tree reachability from s_c.
        for v in range(N):
            if v != s_c:
                ent = (
                    [(vf(t, e), 1.0) for e in in_arcs[v]]
                    + [(vf(t, e), -1.0) for e in out_arcs[v]]
                    + [(vx(t, v), -1.0)]
                )
                add(ent, 0.0, 0.0)
            if out_arcs[v]:
                add([(vf(t, e), 1.0) for e in out_arcs[v]] + [(vx(t, v), -float(N))], -np.inf, 0.0)
            if v != s_c and in_arcs[v]:
                add([(vf(t, e), 1.0) for e in in_arcs[v]] + [(vx(t, v), -float(N))], -np.inf, 0.0)

        if st.get("enforce_keys", True):
            ye, be, re_ = [], [], []
            for u, cn in enumerate(cnodes):
                if cn["kind"] == "door":
                    if cn["key_type"] == 0:
                        ye.append((vx(t, u), 1.0))
                    elif cn["key_type"] == 1:
                        be.append((vx(t, u), 1.0))
                    elif cn["key_type"] == 2:
                        re_.append((vx(t, u), 1.0))
                elif cn["kind"] == "region":
                    if cn["yk"]:
                        ye.append((vx(t, u), -float(cn["yk"])))
                    if cn["bk"]:
                        be.append((vx(t, u), -float(cn["bk"])))
                    if cn["rk"]:
                        re_.append((vx(t, u), -float(cn["rk"])))
            add(ye, -np.inf, float(st.get("extra_y", 0)))
            add(be, -np.inf, float(st.get("extra_b", 0)))
            add(re_, -np.inf, float(st.get("extra_r", 0)))

        for g_coord, guards in gate_rules.items():
            if g_coord in cell_to_c:
                gu = cell_to_c[g_coord]
                for gc in guards:
                    add([(vx(t, gu), 1.0), (vx(t, cell_to_c[gc]), -1.0)], -np.inf, 0.0)

    A = lil_matrix((len(rows_A), nvars))
    for r_idx, ent in enumerate(rows_A):
        for col, val in ent:
            A[r_idx, col] += val
    t0 = time.time()
    res = milp(
        c=c,
        integrality=integrality,
        bounds=Bounds(lb, ub),
        constraints=LinearConstraint(csc_matrix(A), rows_lb, rows_ub),
        options={"time_limit": time_limit, "mip_rel_gap": 0.0},
    )
    return res, time.time() - t0
