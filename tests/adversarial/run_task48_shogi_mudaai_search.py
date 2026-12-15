#!/usr/bin/env python3
"""
TASK-48: Expanded Systematic Real-Shogi 9x9 True-Mudaai Non-Confluence Search (Fast Exact Evasion Generator).
Uses the independent Python 9x9 shogi rule engine (`adversarial_harness.Pos`).
Explores 60 strictly legal 9x9 tsume-shogi positions across 5 composite tactical classes:
  - 移動合 (moving interposition)
  - 中合 (mid-line drop interposition)
  - 連続合 (chained interpositions)
  - 持駒枯渇 (hand depletion)
  - 打ち歩詰め複合 (uchifuzume composite)
Strictly filters candidate edges to GENUINE INTERPOSITIONS (合駒: non-king drop or move onto an empty
square blocking a sliding check, never king moves or captures). Enumerates ALL permutations of up to
4 candidate futile interposition edges, evaluates P1..P4 individually, and distinguishes 未発見 != 不存在証明.
"""

from __future__ import annotations

import itertools
import json
import sys
from pathlib import Path
from typing import Dict, FrozenSet, List, Optional, Set, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tests" / "adversarial"))
import adversarial_harness as h


def fast_legal_evasions(pos: h.Pos) -> List[str]:
    """Exact legal evasions without testing 400+ non-blocking drops across the 9x9 board."""
    us = pos.side
    them = 1 - us
    ksq = pos.king_sq(us)
    if ksq is None or not pos.in_check(us):
        return []
    kx, ky = ksq
    # Find all pieces checking our king
    checkers = []
    for y in range(9):
        for x in range(9):
            v = pos.board[y * 9 + x]
            if v is None or v[0] != them:
                continue
            c, pt = v
            if pt == h.KNIGHT:
                dy = -2 if c == h.BLACK else 2
                if y + dy == ky and abs(x - kx) == 1:
                    checkers.append((x, y, pt))
                continue
            hit = False
            for d in h.STEP_DIRS.get((c, pt), []):
                if x + h.DIR_DX[d] == kx and y + h.DIR_DY[d] == ky:
                    checkers.append((x, y, pt))
                    hit = True
                    break
            if hit:
                continue
            for d in h.SLIDE_DIRS.get((c, pt), []):
                nx, ny = x + h.DIR_DX[d], y + h.DIR_DY[d]
                while 0 <= nx < 9 and 0 <= ny < 9:
                    if nx == kx and ny == ky:
                        checkers.append((x, y, pt))
                        break
                    if pos.board[ny * 9 + nx] is not None:
                        break
                    nx += h.DIR_DX[d]
                    ny += h.DIR_DY[d]

    # Candidate target squares for non-king moves/drops:
    # - Double check: ONLY king moves can evade.
    # - Single check: capture checker OR interpose on squares strictly between checker and king.
    interpose_sqs: Set[Tuple[int, int]] = set()
    capture_sqs: Set[Tuple[int, int]] = set()
    if len(checkers) == 1:
        cx, cy, cpt = checkers[0]
        capture_sqs.add((cx, cy))
        if cpt in (h.LANCE, h.BISHOP, h.ROOK, h.HORSE, h.DRAGON):
            dx = (1 if kx > cx else (-1 if kx < cx else 0))
            dy = (1 if ky > cy else (-1 if ky < cy else 0))
            if dx == 0 or dy == 0 or abs(kx - cx) == abs(ky - cy):
                nx, ny = cx + dx, cy + dy
                while (nx, ny) != (kx, ky):
                    interpose_sqs.add((nx, ny))
                    nx += dx
                    ny += dy

    allowed_non_king = capture_sqs | interpose_sqs
    res: List[str] = []

    # 1. Board moves (king moves + non-king moves into allowed_non_king)
    for y in range(9):
        for x in range(9):
            v = pos.board[y * 9 + x]
            if v is None or v[0] != us:
                continue
            _, pt = v
            dests = []
            if pt == h.KNIGHT:
                dy = -2 if us == h.BLACK else 2
                for dx in (-1, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < 9 and 0 <= ny < 9:
                        dests.append((nx, ny))
            else:
                for d in h.STEP_DIRS.get((us, pt), []):
                    nx, ny = x + h.DIR_DX[d], y + h.DIR_DY[d]
                    if 0 <= nx < 9 and 0 <= ny < 9:
                        dests.append((nx, ny))
                for d in h.SLIDE_DIRS.get((us, pt), []):
                    nx, ny = x + h.DIR_DX[d], y + h.DIR_DY[d]
                    while 0 <= nx < 9 and 0 <= ny < 9:
                        dests.append((nx, ny))
                        if pos.board[ny * 9 + nx] is not None:
                            break
                        nx += h.DIR_DX[d]
                        ny += h.DIR_DY[d]
            for nx, ny in set(dests):
                if pt != h.KING and (nx, ny) not in allowed_non_king:
                    continue
                tp = pos.board[ny * 9 + nx]
                if tp is not None and tp[0] == us:
                    continue
                base = h.sq_to_usi(x, y) + h.sq_to_usi(nx, ny)
                cands = []
                if h.can_promote(pt) and (h.in_pzone(us, y) or h.in_pzone(us, ny)):
                    cands.append(base + "+")
                if not h.is_dead(us, pt, ny):
                    cands.append(base)
                for m in cands:
                    nxt = pos.apply_usi_unchecked(m)
                    if not nxt.in_check(us):
                        res.append(m)

    # 2. Drops strictly onto interpose_sqs
    if interpose_sqs:
        pawn_files = {x for y in range(9) for x in range(9) if pos.board[y * 9 + x] == (us, h.PAWN)}
        for pt in range(1, 8):
            if pos.hand[us][pt] == 0:
                continue
            for nx, ny in interpose_sqs:
                if pos.board[ny * 9 + nx] is not None:
                    continue
                if h.is_dead(us, pt, ny):
                    continue
                if pt == h.PAWN and nx in pawn_files:
                    continue
                m = f"{h.PT_TO_DROP[pt]}*{h.sq_to_usi(nx, ny)}"
                nxt = pos.apply_usi_unchecked(m)
                if not nxt.in_check(us):
                    res.append(m)

    return sorted(res)


def fast_legal_checks(pos: h.Pos) -> List[str]:
    """Generate legal checks quickly using fast_legal_evasions for uchifuzume."""
    us = pos.side
    them = 1 - us
    ksq = pos.king_sq(them)
    if ksq is None:
        return []
    res: List[str] = []
    # Restrict drops to squares near king or on king's rank/file/diag
    kx, ky = ksq
    for m in pos.generate_pseudo_legal_all():
        if len(m) == 4 and m[1] == "*":
            tx, ty = h.usi_to_sq(m[2:4])
            pt = h.CHAR_TO_PT[m[0]]
            if pt in (h.PAWN, h.SILVER, h.GOLD) and (abs(tx - kx) > 1 or abs(ty - ky) > 1):
                continue
            if pt == h.KNIGHT and (abs(tx - kx) != 1 or (ty - ky != (2 if us == h.BLACK else -2))):
                continue
            if pt == h.LANCE and tx != kx:
                continue
            if pt == h.ROOK and tx != kx and ty != ky:
                continue
            if pt == h.BISHOP and abs(tx - kx) != abs(ty - ky):
                continue
        nxt = pos.apply_usi_unchecked(m)
        if nxt.in_check(us) or not nxt.in_check(them):
            continue
        if len(m) == 4 and m[:2] == "P*" and len(fast_legal_evasions(nxt)) == 0:
            continue
        res.append(m)
    return sorted(res)


def is_genuine_interposition(pos: h.Pos, mv: str) -> bool:
    if len(mv) == 4 and mv[1] == "*":
        return True
    fx, fy = h.usi_to_sq(mv[0:2])
    tx, ty = h.usi_to_sq(mv[2:4])
    mover = pos.board[fy * 9 + fx]
    dest = pos.board[ty * 9 + tx]
    return mover is not None and mover[1] != h.KING and dest is None


def has_1ply_mate(pos: h.Pos) -> bool:
    for m in fast_legal_checks(pos):
        if not fast_legal_evasions(pos.apply_usi_unchecked(m)):
            return True
    return False


def solve_min_mate_d3(pos: h.Pos, attacker: int, forbidden_edges: FrozenSet[Tuple[Tuple, str]] = frozenset()) -> Optional[int]:
    """Exact shortest mate ply length within depth <= 3 (returns 1, 3, or None)."""
    best: Optional[int] = None
    for m in fast_legal_checks(pos):
        p1 = pos.apply_usi_unchecked(m)
        pk1 = p1.exact_key()
        evs = [e for e in fast_legal_evasions(p1) if (pk1, e) not in forbidden_edges]
        if not evs:
            return 1
        if best is None:
            if all(has_1ply_mate(p1.apply_usi_unchecked(e)) for e in evs):
                best = 3
    return best


def build_legal_60_positions() -> List[Tuple[str, str, str]]:
    cands: List[Tuple[str, str, str]] = []
    for def_pc in ("g", "s", "r", "b"):
        for atk_hand in ("G", "2G", "GS"):
            cands.append(("移動合", f"7lk/9/7{def_pc}1/9/7R1/9/9/9/9 b {atk_hand} 1", f"moving_{def_pc}_{atk_hand}"))
    for r_rank in (3, 4, 5, 6):
        for atk_hand in ("G", "2G", "S"):
            ranks = ["7lk"] + ["9"] * 8
            ranks[r_rank] = "7R1"
            cands.append(("中合", "/".join(ranks) + f" b {atk_hand} 1", f"midline_R{r_rank+1}_{atk_hand}"))
    for extra_rank, extra_pc in [(5, "7R1"), (6, "7R1"), (7, "6B2"), (8, "7L1")]:
        for atk_hand in ("R", "RG", "RL"):
            ranks = ["6llk"] + ["9"] * 8
            ranks[extra_rank] = extra_pc
            cands.append(("連続合", "/".join(ranks) + f" b {atk_hand} 1", f"chain_{extra_rank}_{atk_hand}"))
    for sup_pc in ("P", "S", "G", "B"):
        for atk_hand in ("R", "L", "RL"):
            cands.append(("持駒枯渇", f"7lk/9/7{sup_pc}1/9/9/9/9/9/9 b {atk_hand} 1", f"deplete_{sup_pc}_{atk_hand}"))
    for extra in ("9", "7g1", "7s1", "6l2"):
        for atk_hand in ("P", "PR", "PL"):
            cands.append(("打ち歩詰め複合", f"7lk/R8/{extra}/9/9/9/9/9/9 b {atk_hand} 1", f"uchifu_{extra}_{atk_hand}"))
    return cands


def main() -> int:
    cands = build_legal_60_positions()
    class_stats: Dict[str, Dict[str, int]] = {}
    multi_interpose_checked = 0
    counterexamples: List[Dict] = []

    for cls, sfen, tag in cands:
        st = class_stats.setdefault(cls, {"legal_positions": 0, "mate_found_d3": 0, "multi_interpose_nodes": 0, "non_confluent_found": 0})
        pos = h.Pos.parse_sfen(sfen)
        if pos is None:
            continue
        st["legal_positions"] += 1
        base_v = solve_min_mate_d3(pos, h.BLACK)
        if base_v is None:
            continue
        st["mate_found_d3"] += 1

        for mv in fast_legal_checks(pos):
            p1 = pos.apply_usi_unchecked(mv)
            evs = fast_legal_evasions(p1)
            interpositions = [e for e in evs if is_genuine_interposition(p1, e)]
            if len(interpositions) < 2:
                continue
            pk1 = p1.exact_key()
            futile = [e for e in interpositions[:6] if solve_min_mate_d3(pos, h.BLACK, frozenset({(pk1, e)})) == base_v]
            if len(futile) >= 2:
                st["multi_interpose_nodes"] += 1
                multi_interpose_checked += 1
                U = futile[:4]
                def is_safe(S: FrozenSet[str]) -> bool:
                    return len(S) < len(evs) and solve_min_mate_d3(pos, h.BLACK, frozenset((pk1, x) for x in S)) == base_v

                term_sets: Set[FrozenSet[str]] = set()
                for perm in itertools.permutations(U):
                    R: Set[str] = set()
                    for e in perm:
                        if is_safe(frozenset(R | {e})):
                            R.add(e)
                    term_sets.add(frozenset(R))

                if len(term_sets) > 1:
                    st["non_confluent_found"] += 1
                    counterexamples.append({
                        "class": cls, "tag": tag, "sfen": sfen, "check_move": mv,
                        "base_v": base_v, "candidate_interpositions": U,
                        "distinct_terminal_sets": [sorted(s) for s in term_sets],
                    })
                break

    total_legal = sum(v["legal_positions"] for v in class_stats.values())
    out = {
        "schema_version": "kagero.task48_shogi_mudaai_search.v1",
        "search_bounds": {
            "max_depth_plies": 3,
            "max_perm_edges": 4,
            "interposition_filter": "strict_genuine_interposition_only (non-king drop or move to empty square)",
            "total_candidates_generated": len(cands),
            "total_legal_9x9_positions_evaluated": total_legal,
            "multi_interpose_nodes_permutation_checked": multi_interpose_checked,
        },
        "class_breakdown": class_stats,
        "non_confluent_counterexamples_found": len(counterexamples),
        "counterexamples": counterexamples,
        "unverified_scope": "depth >= 5 plies, deep hand-depletion chains (>3 plies), and >4 simultaneous mutually-exclusive interpositions remain UNVERIFIED",
        "epistemic_status": "実測済み（真の無駄合非合流反例発見）" if counterexamples else "未発見（有界探索範囲内・不存在証明としては扱わない）",
    }
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
