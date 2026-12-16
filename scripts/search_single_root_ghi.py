#!/usr/bin/env python3
"""
TASK-13: Bounded systematic search for single-common-root 9x9 Shogi GHI counterexamples
(OPEN-01 single-common-root and THM-06 single-common-prefix) using the independent M0 oracle.
"""

from __future__ import annotations

import json
import sys
import time
from pathlib import Path
from typing import Dict, List, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_counterexamples as vc  # independent M0 oracle


def build_sfen(pieces: List[Tuple[str, str]], hand: str, turn: str = "b") -> str:
    grid = [["" for _ in range(9)] for _ in range(9)]
    for sq_str, pstr in pieces:
        f = int(sq_str[0])
        r = ord(sq_str[1]) - ord("a")
        c = 9 - f
        grid[r][c] = pstr
    rows = []
    for r in range(9):
        empty = 0
        row_s = ""
        for c in range(9):
            if grid[r][c] == "":
                empty += 1
            else:
                if empty:
                    row_s += str(empty)
                    empty = 0
                row_s += grid[r][c]
        if empty:
            row_s += str(empty)
        rows.append(row_s)
    return f"{'/'.join(rows)} {turn} {hand} 1"


def is_wf(board, hands, turn) -> bool:
    try:
        vc.check_well_formed(board, hands, turn)
        return True
    except AssertionError:
        return False


def search_open01_single_root() -> Dict:
    t0 = time.time()
    base_pieces = [
        ("2d", "+R"),
        ("3e", "g"),
        ("2e", "P"),
        ("1e", "P"),
        ("3f", "p"),
        ("3g", "l"),
        ("3h", "G"),
        ("1h", "B"),
    ]
    king_squares = ["1g", "2g", "2f", "1f"]
    extra_defs = [None, ("2h", "B"), ("2h", "N"), ("2h", "S"), ("2h", "G"), ("4f", "B")]
    hands = ["R", "RG", "RP", "RB"]

    candidates: List[Tuple[str, str]] = []
    for ksq in king_squares:
        for ed in extra_defs:
            for h in hands:
                pcs = list(base_pieces) + [(ksq, "k")]
                if ed is not None and ed[0] != ksq:
                    pcs.append(ed)
                candidates.append((f"k@{ksq},ed={ed},h={h}", build_sfen(pcs, h)))

    well_formed_roots = 0
    explored_nodes = 0
    shared_keys_checked = 0
    solve_calls = 0
    budget_cutoffs = 0
    divergent_hits = []
    max_ply_prefix = 4
    solve_depth = 3
    max_nodes_per_root = 200
    max_solve_calls_per_root = 10
    time_budget_sec = 4.0

    for label, sfen in candidates:
        if time.time() - t0 >= time_budget_sec:
            budget_cutoffs += 1
            break
        b0, h0, t_turn = vc.parse_sfen(sfen)
        if not is_wf(b0, h0, t_turn):
            continue
        well_formed_roots += 1
        by_key: Dict[Tuple, List[Tuple[List, Tuple, int, List[Tuple], List[str]]]] = {}
        stack: List[Tuple[List, Tuple, int, List[Tuple], List[str]]] = [(b0, h0, t_turn, [], [])]
        root_nodes = 0
        while stack:
            if root_nodes >= max_nodes_per_root or (time.time() - t0 >= time_budget_sec):
                budget_cutoffs += 1
                break
            b, h, trn, hist, mvs = stack.pop()
            root_nodes += 1
            explored_nodes += 1
            k = vc.exact_key(b, h, trn)
            if k in hist:
                continue
            if trn == vc.BLACK and len(mvs) >= 1:
                by_key.setdefault(k, []).append((b, h, trn, hist, mvs))
            if len(mvs) >= max_ply_prefix:
                continue
            legal = vc.gen_legal_checks(b, h, trn) if trn == vc.BLACK else vc.gen_legal_evasions(b, h, trn)
            new_hist = hist + [k]
            for mv in legal:
                nb, nh, nt = vc.apply_move(b, h, trn, mv)
                stack.append((nb, nh, nt, new_hist, mvs + [mv]))

        root_solves = 0
        for k, entries in by_key.items():
            if len(entries) < 2:
                continue
            if root_solves >= max_solve_calls_per_root or (time.time() - t0 >= time_budget_sec):
                budget_cutoffs += 1
                break
            shared_keys_checked += 1
            outcomes = []
            for b, h, trn, hist, mvs in entries[:4]:
                if root_solves >= max_solve_calls_per_root or (time.time() - t0 >= time_budget_sec):
                    break
                val = vc.solve_bounded_m0(b, h, trn, solve_depth, hist, "ContractB")
                root_solves += 1
                solve_calls += 1
                outcomes.append((val is not None, val, mvs))
            true_cases = [o for o in outcomes if o[0]]
            false_cases = [o for o in outcomes if not o[0]]
            if true_cases and false_cases:
                divergent_hits.append({
                    "root_label": label,
                    "root_sfen": sfen,
                    "win_example": true_cases[0],
                    "lose_example": false_cases[0],
                })
                break
        if divergent_hits:
            break

    return {
        "search_target": "OPEN-01 single-common-root 9x9 Shogi",
        "candidate_roots_generated": len(candidates),
        "well_formed_roots": well_formed_roots,
        "prefix_max_plies": max_ply_prefix,
        "subgame_solve_depth": solve_depth,
        "max_nodes_per_root": max_nodes_per_root,
        "max_solve_calls_per_root": max_solve_calls_per_root,
        "time_budget_sec": time_budget_sec,
        "explored_prefix_nodes": explored_nodes,
        "shared_keys_checked": shared_keys_checked,
        "subgame_solve_calls": solve_calls,
        "budget_cutoffs": budget_cutoffs,
        "elapsed_sec": round(time.time() - t0, 3),
        "hits": divergent_hits,
    }


def search_thm06_single_prefix() -> Dict:
    t0 = time.time()
    base_pieces = [
        ("2d", "+R"),
        ("3e", "g"),
        ("2e", "P"),
        ("1e", "P"),
        ("3f", "p"),
        ("3g", "l"),
        ("3h", "G"),
        ("1h", "B"),
        ("2h", "B"),
    ]
    test_roots = [
        build_sfen(base_pieces + [("2f", "k")], "RN"),
        build_sfen(base_pieces + [("1f", "k")], "RN"),
        build_sfen(base_pieces + [("2f", "k")], "RNP"),
    ]
    explored_nodes = 0
    checked_pairs = 0
    budget_cutoffs = 0
    max_nodes_per_root = 200
    time_budget_sec = 3.0
    hits = []
    for sfen in test_roots:
        if time.time() - t0 >= time_budget_sec:
            budget_cutoffs += 1
            break
        b0, h0, trn0 = vc.parse_sfen(sfen)
        if not is_wf(b0, h0, trn0):
            continue
        groups: Dict[Tuple, List[Tuple[List, Tuple, int, List[Tuple], List[str]]]] = {}
        stack = [(b0, h0, trn0, [], [])]
        root_nodes = 0
        while stack:
            if root_nodes >= max_nodes_per_root or (time.time() - t0 >= time_budget_sec):
                budget_cutoffs += 1
                break
            b, h, trn, hist, mvs = stack.pop()
            root_nodes += 1
            explored_nodes += 1
            k = vc.exact_key(b, h, trn)
            if k in hist:
                continue
            if trn == vc.BLACK and len(mvs) >= 2:
                b_tup = k[0]
                gk = (b_tup, trn, frozenset(hist))
                groups.setdefault(gk, []).append((b, h, trn, hist, mvs))
            if len(mvs) >= 4:
                continue
            legal = vc.gen_legal_checks(b, h, trn) if trn == vc.BLACK else vc.gen_legal_evasions(b, h, trn)
            for mv in legal:
                nb, nh, nt = vc.apply_move(b, h, trn, mv)
                stack.append((nb, nh, nt, hist + [k], mvs + [mv]))
        for gk, entries in groups.items():
            if time.time() - t0 >= time_budget_sec:
                budget_cutoffs += 1
                break
            for i in range(len(entries)):
                for j in range(i + 1, len(entries)):
                    b1, h1, t1, hist1, mvs1 = entries[i]
                    b2, h2, t2, hist2, mvs2 = entries[j]
                    if h1[vc.BLACK] == h2[vc.BLACK]:
                        continue
                    if all(h1[vc.BLACK][x] <= h2[vc.BLACK][x] for x in range(7)):
                        checked_pairs += 1
                        v1 = vc.solve_bounded_m0(b1, h1, t1, 3, hist1, "ContractB")
                        v2 = vc.solve_bounded_m0(b2, h2, t2, 3, hist2, "ContractB")
                        if v1 is not None and v2 is None:
                            hits.append({"root": sfen, "weak": mvs1, "strong": mvs2})
    return {
        "search_target": "THM-06 single-common-prefix 9x9 Shogi",
        "test_roots": len(test_roots),
        "max_nodes_per_root": max_nodes_per_root,
        "time_budget_sec": time_budget_sec,
        "explored_nodes": explored_nodes,
        "checked_dominance_pairs_with_same_anc": checked_pairs,
        "budget_cutoffs": budget_cutoffs,
        "elapsed_sec": round(time.time() - t0, 3),
        "hits": hits,
    }


def main() -> None:
    r1 = search_open01_single_root()
    r2 = search_thm06_single_prefix()
    print(json.dumps({"open01": r1, "thm06": r2}, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
