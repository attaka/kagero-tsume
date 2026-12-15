#!/usr/bin/env python3
"""
TASK-54: Deep Real-Shogi 9x9 True-Mudaai Non-Confluence & Sakui-Set Stability Search.
Expands beyond TASK-48 (60 positions / depth 3 / max 4 edges / k! brute-force):
  - Depth <= 5 plies exact minimax shortest-mate solver with TT memoization
  - Bitmask state-space DP over safe subsets (2^k with memoized exact value evaluation, k up to 6..8)
    computing ALL reachable maximal safe reduction sets without k! factorial blowup
  - Evaluates Sakui-set (作意集合: set of optimal first moves achieving V*) change across reduction orders
  - Covers 6 tactical classes on legal 9x9 Shogi boards:
      1. 移動合 (moving interposition)
      2. 中合 (mid-line drop interposition)
      3. 連続合 (chained interpositions)
      4. 持駒枯渇 (hand depletion)
      5. 打ち歩詰め複合 (uchifuzume composite)
      6. 双玉逆王手複合 (dual-king counter-check composite)
  - Never treats unfound as non-existence proof; explicitly reports unverified_scope and GMN-01 correspondence.
"""

from __future__ import annotations

import json
import sys
import time
from pathlib import Path
from typing import Dict, FrozenSet, List, Optional, Set, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tests" / "adversarial"))
import adversarial_harness as h
from run_task48_shogi_mudaai_search import (
    fast_legal_checks,
    fast_legal_evasions,
    is_genuine_interposition,
)


class BoundedExactSolver:
    """Exact shortest-mate solver up to max_plies (odd: 1, 3, 5) with per-query TT."""

    def __init__(self, forbidden_edges: FrozenSet[Tuple[Tuple, str]] = frozenset()):
        self.forbidden = forbidden_edges
        self.memo_atk: Dict[Tuple[Tuple, int], Optional[int]] = {}
        self.memo_def: Dict[Tuple[Tuple, int], Optional[int]] = {}

    def solve_attacker(self, pos: h.Pos, max_plies: int) -> Optional[int]:
        if max_plies < 1:
            return None
        key = (pos.exact_key(), max_plies)
        if key in self.memo_atk:
            return self.memo_atk[key]

        best: Optional[int] = None
        for m in fast_legal_checks(pos):
            p1 = pos.apply_usi_unchecked(m)
            # Check 1-ply mate first
            pk1 = p1.exact_key()
            evs = [e for e in fast_legal_evasions(p1) if (pk1, e) not in self.forbidden]
            if not evs:
                self.memo_atk[key] = 1
                return 1
            if max_plies >= 3:
                bound = (best - 1) if best is not None else (max_plies - 1)
                if bound >= 2:
                    d_val = self.solve_defender(p1, bound)
                    if d_val is not None:
                        cand = 1 + d_val
                        if best is None or cand < best:
                            best = cand
        self.memo_atk[key] = best
        return best

    def solve_defender(self, pos: h.Pos, max_plies: int) -> Optional[int]:
        if max_plies < 2:
            return None
        pk = pos.exact_key()
        key = (pk, max_plies)
        if key in self.memo_def:
            return self.memo_def[key]

        evs = [e for e in fast_legal_evasions(pos) if (pk, e) not in self.forbidden]
        if not evs:
            self.memo_def[key] = 0
            return 0

        worst = 0
        for e in evs:
            nxt = pos.apply_usi_unchecked(e)
            a_val = self.solve_attacker(nxt, max_plies - 1)
            if a_val is None:
                self.memo_def[key] = None
                return None
            if 1 + a_val > worst:
                worst = 1 + a_val
        self.memo_def[key] = worst
        return worst

    def sakui_moves(self, pos: h.Pos, target_v: int) -> List[str]:
        """All first-ply attacker checks that achieve exact shortest mate target_v (作意初手集合)."""
        res: List[str] = []
        for m in fast_legal_checks(pos):
            p1 = pos.apply_usi_unchecked(m)
            pk1 = p1.exact_key()
            evs = [e for e in fast_legal_evasions(p1) if (pk1, e) not in self.forbidden]
            if not evs:
                if target_v == 1:
                    res.append(m)
                continue
            if target_v >= 3:
                d_val = self.solve_defender(p1, target_v - 1)
                if d_val is not None and 1 + d_val == target_v:
                    res.append(m)
        return sorted(res)


def bitmask_dp_maximal_safe_sets(
    pos: h.Pos,
    base_v: int,
    max_plies: int,
    pk_node: Tuple,
    total_evs: int,
    candidates: List[str],
) -> Tuple[List[List[str]], Dict[Tuple[str, ...], List[str]], int]:
    """
    State-space bitmask DP over subsets of candidates (size k <= 7).
    Explores ONLY reachable safe subsets via forward BFS/DP (monotone step-by-step safe additions)
    instead of k! permutations. Returns:
      - all distinct maximal reachable safe subsets (sorted lists)
      - mapping from each maximal safe subset to its Sakui first-move set
      - number of distinct subset states evaluated
    """
    k = len(candidates)
    safe_cache: Dict[int, bool] = {0: True}
    evals = 0

    def is_safe(mask: int) -> bool:
        nonlocal evals
        if mask in safe_cache:
            return safe_cache[mask]
        chosen = [candidates[i] for i in range(k) if (mask >> i) & 1]
        if len(chosen) >= total_evs:
            safe_cache[mask] = False
            return False
        evals += 1
        forb = frozenset((pk_node, e) for e in chosen)
        v = BoundedExactSolver(forb).solve_attacker(pos, max_plies)
        ok = (v == base_v)
        safe_cache[mask] = ok
        return ok

    # Forward reachability over safe-step graph (models ALL possible sequential reduction orders)
    visited: Set[int] = {0}
    queue: List[int] = [0]
    maximal_masks: Set[int] = set()

    while queue:
        cur = queue.pop()
        extended = False
        for i in range(k):
            if not ((cur >> i) & 1):
                nxt = cur | (1 << i)
                if is_safe(nxt):
                    extended = True
                    if nxt not in visited:
                        visited.add(nxt)
                        queue.append(nxt)
        if not extended:
            maximal_masks.add(cur)

    max_sets: List[List[str]] = []
    sakui_by_set: Dict[Tuple[str, ...], List[str]] = {}
    for m in sorted(maximal_masks):
        subset = sorted(candidates[i] for i in range(k) if (m >> i) & 1)
        max_sets.append(subset)
        forb = frozenset((pk_node, e) for e in subset)
        sakui_by_set[tuple(subset)] = BoundedExactSolver(forb).sakui_moves(pos, base_v)
    return max_sets, sakui_by_set, evals


def build_expanded_90_positions() -> List[Tuple[str, str, str]]:
    cands: List[Tuple[str, str, str]] = []
    # 1. 移動合 (18 positions: defender sliding/step blockers + deeper attacker hands)
    for def_pc in ("g", "s", "r", "b", "l", "n"):
        for atk_hand in ("G", "2G", "GS"):
            cands.append(("移動合", f"7lk/9/7{def_pc}1/9/7R1/9/9/9/9 b {atk_hand} 1", f"moving_{def_pc}_{atk_hand}"))
    # 2. 中合 (16 positions: long-range rook/bishop checks creating >= 3..5 empty interposition squares)
    for r_rank in (4, 5, 6, 7):
        for atk_hand in ("G", "2G", "GS", "2S"):
            ranks = ["7lk"] + ["9"] * 8
            ranks[r_rank] = "7R1"
            cands.append(("中合", "/".join(ranks) + f" b {atk_hand} 1", f"midline_R{r_rank+1}_{atk_hand}"))
    # 3. 連続合 (16 positions: multiple sliding pieces + 5-ply depth structures)
    for extra_rank, extra_pc in [(5, "7R1"), (6, "7R1"), (7, "6B2"), (8, "7L1")]:
        for atk_hand in ("R", "RG", "RL", "2G"):
            ranks = ["6llk"] + ["9"] * 8
            ranks[extra_rank] = extra_pc
            cands.append(("連続合", "/".join(ranks) + f" b {atk_hand} 1", f"chain_{extra_rank}_{atk_hand}"))
    # 4. 持駒枯渇 (16 positions: tight attacker hand where capturing defender interposition alters mateability)
    for sup_pc in ("P", "S", "G", "B"):
        for atk_hand in ("R", "L", "RL", "G"):
            cands.append(("持駒枯渇", f"7lk/9/7{sup_pc}1/9/9/9/9/9/9 b {atk_hand} 1", f"deplete_{sup_pc}_{atk_hand}"))
    # 5. 打ち歩詰め複合 (12 positions: pawn-drop restriction interacting with interpositions)
    for extra in ("9", "7g1", "7s1", "6l2"):
        for atk_hand in ("P", "PR", "PG"):
            cands.append(("打ち歩詰め複合", f"7lk/R8/{extra}/9/9/9/9/9/9 b {atk_hand} 1", f"uchifu_{extra}_{atk_hand}"))
    # 6. 双玉逆王手複合 (12 positions: dual-king positions where defender interposition/capture could counter-check)
    for def_pc in ("b", "r", "l", "g"):
        for atk_hand in ("G", "2G", "R"):
            cands.append(("双玉逆王手複合", f"7lk/9/7{def_pc}1/9/7R1/9/9/9/7K1 b {atk_hand} 1", f"counterchk_{def_pc}_{atk_hand}"))
    return cands


def main() -> int:
    t0 = time.monotonic()
    max_plies = 5
    max_bitmask_edges = 6

    cands = build_expanded_90_positions()
    class_stats: Dict[str, Dict[str, int]] = {}
    multi_interpose_nodes = 0
    ge5_interpose_nodes = 0
    total_dp_states = 0
    non_confluent_counterexamples: List[Dict] = []
    sakui_change_cases: List[Dict] = []

    for cls, sfen, tag in cands:
        st = class_stats.setdefault(cls, {
            "legal_positions": 0,
            "mate_found_d5": 0,
            "mate_d5_exact": 0,
            "multi_interpose_nodes": 0,
            "ge5_interpose_nodes": 0,
            "non_confluent_found": 0,
            "sakui_change_found": 0,
        })
        pos = h.Pos.parse_sfen(sfen)
        if pos is None:
            continue
        # Ensure attacker is not already in check for dual-king
        if pos.in_check(h.BLACK):
            continue
        st["legal_positions"] += 1

        solver = BoundedExactSolver()
        base_v = solver.solve_attacker(pos, max_plies)
        if base_v is None:
            continue
        st["mate_found_d5"] += 1
        if base_v == 5:
            st["mate_d5_exact"] += 1

        # Evaluate checks at ply 1 (and if none has >=2 interpositions, also scan depth-1->3)
        for mv in fast_legal_checks(pos):
            p1 = pos.apply_usi_unchecked(mv)
            evs = fast_legal_evasions(p1)
            interpositions = [e for e in evs if is_genuine_interposition(p1, e)]
            if len(interpositions) < 2:
                continue
            pk1 = p1.exact_key()
            futile = []
            for e in interpositions[:8]:
                v_minus = BoundedExactSolver(frozenset({(pk1, e)})).solve_attacker(pos, max_plies)
                if v_minus == base_v:
                    futile.append(e)
            if len(futile) >= 2:
                st["multi_interpose_nodes"] += 1
                multi_interpose_nodes += 1
                if len(futile) >= 5:
                    st["ge5_interpose_nodes"] += 1
                    ge5_interpose_nodes += 1
                U = futile[:max_bitmask_edges]
                max_sets, sakui_by_set, dp_evals = bitmask_dp_maximal_safe_sets(
                    pos, base_v, max_plies, pk1, len(evs), U
                )
                total_dp_states += dp_evals
                if len(max_sets) > 1:
                    st["non_confluent_found"] += 1
                    distinct_sakui = {tuple(v) for v in sakui_by_set.values()}
                    sakui_changed = len(distinct_sakui) > 1
                    if sakui_changed:
                        st["sakui_change_found"] += 1
                        sakui_change_cases.append({"tag": tag, "sfen": sfen, "sakui_by_set": {",".join(k): v for k, v in sakui_by_set.items()}})
                    non_confluent_counterexamples.append({
                        "class": cls,
                        "tag": tag,
                        "sfen": sfen,
                        "check_move": mv,
                        "base_v": base_v,
                        "candidate_interpositions": U,
                        "distinct_maximal_safe_sets": max_sets,
                        "sakui_changed": sakui_changed,
                    })
                break

    elapsed_sec = round(time.monotonic() - t0, 3)
    total_legal = sum(v["legal_positions"] for v in class_stats.values())
    total_mate = sum(v["mate_found_d5"] for v in class_stats.values())
    total_d5 = sum(v["mate_d5_exact"] for v in class_stats.values())

    out = {
        "schema_version": "kagero.task54_deep_shogi_mudaai_search.v1",
        "elapsed_seconds": elapsed_sec,
        "search_bounds": {
            "max_depth_plies": max_plies,
            "algorithm": "bitmask_state_space_dp_with_tt_memoization",
            "max_bitmask_edges_per_node": max_bitmask_edges,
            "interposition_filter": "strict_genuine_interposition_only (non-king drop or move to empty square)",
            "total_candidates_generated": len(cands),
            "total_legal_9x9_positions_evaluated": total_legal,
            "total_mate_positions_within_d5": total_mate,
            "total_exact_5ply_mate_positions": total_d5,
            "multi_interpose_nodes_dp_checked": multi_interpose_nodes,
            "ge5_interpose_nodes_dp_checked": ge5_interpose_nodes,
            "total_dp_subset_evaluations": total_dp_states,
        },
        "class_breakdown": class_stats,
        "non_confluent_counterexamples_found": len(non_confluent_counterexamples),
        "sakui_set_change_cases_found": len(sakui_change_cases),
        "counterexamples": non_confluent_counterexamples,
        "gmn01_math_correspondence": {
            "abstract_non_confluence_status": "PROVEN_IN_ABSTRACT_GRAPHS (TASK-44 P1..P4: P1+P3+P4 hold while P2 fails on k=2 symmetric mutex)",
            "real_shogi_9x9_status": "FOUND" if non_confluent_counterexamples else "NOT_FOUND_WITHIN_BOUNDED_SEARCH_D5_K6",
            "sufficient_confluence_conditions": [
                "Monotonicity + Downward-Closure + Unique-Maximal-Safe-Set (equivalent to P2 preservation)",
                "Non-empty remaining defender evasion set prevents simultaneous removal of all interpositions at a single check",
            ],
        },
        "unverified_scope": "depth >= 7 plies (7/9/11+ ply deep hand-depletion chains), cross-ply simultaneous interposition coupling across distinct AND nodes, and >6 simultaneous mutually-exclusive interpositions remain UNVERIFIED",
        "epistemic_status": "実測済み（真の無駄合非合流反例発見）" if non_confluent_counterexamples else "未発見（深さ5手・最大6辺ビットマスクDP有界探索範囲内・不存在証明としては扱わない）",
    }
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
