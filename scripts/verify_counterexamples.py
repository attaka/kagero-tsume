#!/usr/bin/env python3
"""
Independent M0 Shogi & Abstract Game Oracle for Kagero Phase 2 Counterexamples.
Zero dependency on Kagero internals (optional --with-kagero cross-check).
Verifies:
  1. CE-ABS-01 (THM-01 abstract reachability game)
  2. CE-DAG-01 (THM-DAG-01 non-injective acyclic DAG)
  3. CE-SHOGI-01 (OPEN-01 9x9 real Shogi 2-start-position GHI counterexample)
  4. CE-SHOGI-02 (THM-06 9x9 real Shogi hand-dominance core pair)
"""

from __future__ import annotations
import argparse
import json
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

BLACK, WHITE = 0, 1
HAND_TYPES = ["P", "L", "N", "S", "G", "B", "R"]
PIECE_LIMITS = {"P": 18, "L": 4, "N": 4, "S": 4, "G": 4, "B": 2, "R": 2}
UNPROMOTE = {"+P": "P", "+L": "L", "+N": "N", "+S": "S", "+B": "B", "+R": "R"}
PROMOTE = {"P": "+P", "L": "+L", "N": "+N", "S": "+S", "B": "+B", "R": "+R"}


@dataclass(frozen=True)
class Piece:
    owner: int  # BLACK=0, WHITE=1
    kind: str   # P,L,N,S,G,B,R,K,+P,+L,+N,+S,+B,+R


def parse_sfen(sfen: str) -> Tuple[List[List[Optional[Piece]]], Tuple[Tuple[int, ...], Tuple[int, ...]], int]:
    parts = sfen.strip().split()
    board_str, turn_str, hand_str = parts[0], parts[1], parts[2]
    board: List[List[Optional[Piece]]] = [[None] * 9 for _ in range(9)]  # [rank 0..8][file_idx 0..8 (9..1)]
    rows = board_str.split("/")
    assert len(rows) == 9, f"Invalid SFEN rows: {sfen}"
    for r, row in enumerate(rows):
        c = 0
        i = 0
        while i < len(row):
            ch = row[i]
            if ch.isdigit():
                c += int(ch)
                i += 1
            elif ch == "+":
                pchar = row[i + 1]
                owner = BLACK if pchar.isupper() else WHITE
                board[r][c] = Piece(owner, "+" + pchar.upper())
                c += 1
                i += 2
            else:
                owner = BLACK if ch.isupper() else WHITE
                board[r][c] = Piece(owner, ch.upper())
                c += 1
                i += 1
        assert c == 9, f"Invalid SFEN row width: {row}"

    turn = BLACK if turn_str == "b" else WHITE
    hands = [{t: 0 for t in HAND_TYPES}, {t: 0 for t in HAND_TYPES}]
    if hand_str != "-":
        num = ""
        for ch in hand_str:
            if ch.isdigit():
                num += ch
            else:
                cnt = int(num) if num else 1
                num = ""
                owner = BLACK if ch.isupper() else WHITE
                hands[owner][ch.upper()] += cnt
    h_tuple = (
        tuple(hands[BLACK][t] for t in HAND_TYPES),
        tuple(hands[WHITE][t] for t in HAND_TYPES),
    )
    return board, h_tuple, turn


def exact_key(board, hands, turn) -> Tuple:
    b_tup = tuple(
        tuple((p.owner, p.kind) if p else None for p in row)
        for row in board
    )
    return (b_tup, hands, turn)


def sq_to_rc(sq: str) -> Tuple[int, int]:
    f = int(sq[0])  # 1..9
    r = ord(sq[1]) - ord("a")  # 0..8
    c = 9 - f
    return r, c


def rc_to_sq(r: int, c: int) -> str:
    return f"{9 - c}{chr(ord('a') + r)}"


def piece_attacks(board, r: int, c: int, piece: Piece) -> List[Tuple[int, int]]:
    d = -1 if piece.owner == BLACK else 1  # forward delta in rank
    k = piece.kind
    res: List[Tuple[int, int]] = []

    def add_step(dr: int, dc: int):
        nr, nc = r + dr, c + dc
        if 0 <= nr < 9 and 0 <= nc < 9:
            res.append((nr, nc))

    def add_slide(dr: int, dc: int):
        nr, nc = r + dr, c + dc
        while 0 <= nr < 9 and 0 <= nc < 9:
            res.append((nr, nc))
            if board[nr][nc] is not None:
                break
            nr += dr
            nc += dc

    if k == "P":
        add_step(d, 0)
    elif k == "L":
        add_slide(d, 0)
    elif k == "N":
        add_step(2 * d, -1)
        add_step(2 * d, 1)
    elif k == "S":
        for dr, dc in [(d, -1), (d, 0), (d, 1), (-d, -1), (-d, 1)]:
            add_step(dr, dc)
    elif k in ("G", "+P", "+L", "+N", "+S"):
        for dr, dc in [(d, -1), (d, 0), (d, 1), (0, -1), (0, 1), (-d, 0)]:
            add_step(dr, dc)
    elif k == "K":
        for dr in (-1, 0, 1):
            for dc in (-1, 0, 1):
                if dr or dc:
                    add_step(dr, dc)
    elif k == "B":
        for dr, dc in [(-1, -1), (-1, 1), (1, -1), (1, 1)]:
            add_slide(dr, dc)
    elif k == "+B":
        for dr, dc in [(-1, -1), (-1, 1), (1, -1), (1, 1)]:
            add_slide(dr, dc)
        for dr, dc in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            add_step(dr, dc)
    elif k == "R":
        for dr, dc in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            add_slide(dr, dc)
    elif k == "+R":
        for dr, dc in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            add_slide(dr, dc)
        for dr, dc in [(-1, -1), (-1, 1), (1, -1), (1, 1)]:
            add_step(dr, dc)
    return res


def find_king(board, owner: int) -> Optional[Tuple[int, int]]:
    for r in range(9):
        for c in range(9):
            p = board[r][c]
            if p and p.owner == owner and p.kind == "K":
                return (r, c)
    return None


def in_check(board, target_owner: int) -> bool:
    ksq = find_king(board, target_owner)
    if ksq is None:
        return False
    att_owner = 1 - target_owner
    for r in range(9):
        for c in range(9):
            p = board[r][c]
            if p and p.owner == att_owner:
                if ksq in piece_attacks(board, r, c, p):
                    return True
    return False


def is_dead_end(owner: int, kind: str, r: int) -> bool:
    if owner == BLACK:
        if kind in ("P", "L") and r == 0:
            return True
        if kind == "N" and r <= 1:
            return True
    else:
        if kind in ("P", "L") and r == 8:
            return True
        if kind == "N" and r >= 7:
            return True
    return False


def check_well_formed(board, hands, turn) -> None:
    assert find_king(board, WHITE) is not None, "Defender king missing"
    for owner in (BLACK, WHITE):
        for c in range(9):
            pawns = sum(1 for r in range(9) if board[r][c] == Piece(owner, "P"))
            assert pawns <= 1, f"Nifu on col {c} for owner {owner}"
    for r in range(9):
        for c in range(9):
            p = board[r][c]
            if p:
                assert not is_dead_end(p.owner, p.kind, r), f"Dead-end piece {p} at {r},{c}"
    assert not in_check(board, 1 - turn), "Non-turn king is in check!"
    if turn == WHITE:
        assert in_check(board, WHITE), "DEF turn must be in check"


def apply_move(board, hands, turn, usi: str):
    nb = [row[:] for row in board]
    nh = [list(hands[0]), list(hands[1])]
    if "*" in usi:
        kind = usi[0]
        idx = HAND_TYPES.index(kind)
        assert nh[turn][idx] > 0, f"Drop {kind} not in hand"
        r, c = sq_to_rc(usi[2:4])
        assert nb[r][c] is None, f"Drop on occupied {usi[2:4]}"
        assert not is_dead_end(turn, kind, r), f"Dead-end drop {usi}"
        if kind == "P":
            for rr in range(9):
                assert nb[rr][c] != Piece(turn, "P"), f"Nifu drop {usi}"
        nh[turn][idx] -= 1
        nb[r][c] = Piece(turn, kind)
    else:
        prom = usi.endswith("+")
        sr, sc = sq_to_rc(usi[0:2])
        dr, dc = sq_to_rc(usi[2:4])
        p = nb[sr][sc]
        assert p is not None and p.owner == turn, f"No piece of turn at {usi[0:2]}"
        assert (dr, dc) in piece_attacks(board, sr, sc, p), f"Illegal geometry {usi}"
        cap = nb[dr][dc]
        if cap is not None:
            assert cap.owner != turn, f"Capture own piece {usi}"
            base = UNPROMOTE.get(cap.kind, cap.kind)
            if base != "K":
                nh[turn][HAND_TYPES.index(base)] += 1
        new_kind = PROMOTE[p.kind] if prom else p.kind
        assert not is_dead_end(turn, new_kind, dr), f"Must promote {usi}"
        nb[sr][sc] = None
        nb[dr][dc] = Piece(turn, new_kind)
    return nb, (tuple(nh[0]), tuple(nh[1])), 1 - turn


def gen_pseudo_legal_moves(board, hands, turn) -> List[str]:
    moves: List[str] = []
    # Board moves
    for r in range(9):
        for c in range(9):
            p = board[r][c]
            if not p or p.owner != turn:
                continue
            src = rc_to_sq(r, c)
            in_zone_src = (r <= 2) if turn == BLACK else (r >= 6)
            for nr, nc in piece_attacks(board, r, c, p):
                cap = board[nr][nc]
                if cap and cap.owner == turn:
                    continue
                dst = rc_to_sq(nr, nc)
                in_zone_dst = (nr <= 2) if turn == BLACK else (nr >= 6)
                if not is_dead_end(turn, p.kind, nr):
                    moves.append(f"{src}{dst}")
                if p.kind in PROMOTE and (in_zone_src or in_zone_dst):
                    moves.append(f"{src}{dst}+")
    # Drops
    for idx, kind in enumerate(HAND_TYPES):
        if hands[turn][idx] == 0:
            continue
        for r in range(9):
            if is_dead_end(turn, kind, r):
                continue
            for c in range(9):
                if board[r][c] is not None:
                    continue
                if kind == "P" and any(board[rr][c] == Piece(turn, "P") for rr in range(9)):
                    continue
                moves.append(f"{kind}*{rc_to_sq(r, c)}")
    return moves


def gen_legal_evasions(board, hands, turn) -> List[str]:
    res = []
    for m in gen_pseudo_legal_moves(board, hands, turn):
        nb, nh, nt = apply_move(board, hands, turn, m)
        if not in_check(nb, turn):
            res.append(m)
    return res


def gen_legal_checks(board, hands, turn) -> List[str]:
    res = []
    opp = 1 - turn
    for m in gen_pseudo_legal_moves(board, hands, turn):
        nb, nh, nt = apply_move(board, hands, turn, m)
        if in_check(nb, turn):  # self-check illegal
            continue
        if not in_check(nb, opp):
            continue
        # Uchifuzume check
        if m.startswith("P*") and not gen_legal_evasions(nb, nh, nt):
            continue
        res.append(m)
    return res


def solve_bounded_m0(
    board, hands, turn,
    max_depth: int,
    history: List[Tuple],
    contract: str,  # "POS", "ContractA", "ContractB"
    start_key: Optional[Tuple] = None,
) -> Optional[int]:
    """Exact M0 bounded minimax returning shortest mate plies <= max_depth, or None if not mate within max_depth."""
    cur_k = exact_key(board, hands, turn)
    if contract == "ContractB" and cur_k in history:
        return None
    if contract == "ContractA":
        # ContractA excludes start_key (ply 0) from history check until it reappears at ply >= 1
        rec = history[1:] if (start_key is not None and history and history[0] == start_key) else history
        if cur_k in rec:
            return None

    if turn == WHITE:
        evasions = gen_legal_evasions(board, hands, turn)
        if not evasions:
            return 0  # MATED
        if max_depth == 0:
            return None
        worst = 0
        for m in evasions:
            nb, nh, nt = apply_move(board, hands, turn, m)
            sub = solve_bounded_m0(nb, nh, nt, max_depth - 1, history + [cur_k], contract, start_key)
            if sub is None:
                return None
            worst = max(worst, 1 + sub)
        return worst
    else:
        if max_depth == 0:
            return None
        checks = gen_legal_checks(board, hands, turn)
        best: Optional[int] = None
        for m in checks:
            nb, nh, nt = apply_move(board, hands, turn, m)
            sub = solve_bounded_m0(nb, nh, nt, max_depth - 1, history + [cur_k], contract, start_key)
            if sub is not None:
                cand = 1 + sub
                if best is None or cand < best:
                    best = cand
        return best


def verify_abstract(case: dict) -> None:
    edges = case["edges"]
    or_nodes = set(case["or_nodes"])
    and_nodes = set(case["and_nodes"])
    mated = set(case["mated_terminals"])

    def solve_abs(node: str, hist: List[str], contract: str, depth_rem: int) -> Optional[int]:
        if contract == "ContractB" and node in hist:
            return None
        if contract == "ContractA" and node in hist[1:]:
            return None
        if node in mated:
            return 0
        if depth_rem == 0:
            return None
        if node in or_nodes:
            best = None
            for nxt in edges[node]:
                v = solve_abs(nxt, hist + [node], contract, depth_rem - 1)
                if v is not None and (best is None or 1 + v < best):
                    best = 1 + v
            return best
        else:
            worst = 0
            for nxt in edges[node]:
                v = solve_abs(nxt, hist + [node], contract, depth_rem - 1)
                if v is None:
                    return None
                worst = max(worst, 1 + v)
            return worst

    p = "p"
    assert solve_abs(p, [], "POS", 10) == case["expected_pos_plies"]
    for c in ("ContractA", "ContractB"):
        v1 = solve_abs(p, case["rho_1"][:-1], c, 10)
        v2 = solve_abs(p, case["rho_2"][:-1], c, 10)
        assert v1 == 3, f"{case['id']} rho_1 {c} got {v1}"
        assert v2 is None, f"{case['id']} rho_2 {c} got {v2}"
    print(f"[PASS] {case['id']} (abstract THM-01)")


def verify_dag(case: dict) -> None:
    nodes = case["nodes"]
    edges = case["edges"]
    a0 = set(case["initial_ancestors_A0"])
    ext_disjoint = all(info["pos"] not in a0 for info in nodes.values())
    assert ext_disjoint == case["expected_ext_disjoint"]
    pos_injective = len({info["pos"] for info in nodes.values()}) == len(nodes)
    assert pos_injective == case["expected_pos_injective"]
    # Check path simple
    path = ["v0", "v1", "v2", "v3", "v4"]
    seen = [nodes[v]["pos"] for v in path]
    internal_simple = len(set(seen)) == len(seen)
    assert internal_simple == case["expected_internal_path_simple"]
    print(f"[PASS] {case['id']} (THM-DAG-01: ExtDisjoint={ext_disjoint}, PosInjective={pos_injective}, InternalSimple={internal_simple})")


def verify_shogi_01(case: dict, with_kagero: bool) -> None:
    mb, mh, mt = parse_sfen(case["merge_position"]["sfen"])
    check_well_formed(mb, mh, mt)
    merge_key = exact_key(mb, mh, mt)

    # 1. Verify merge position p has unique 3-ply mate
    checks_p = gen_legal_checks(mb, mh, mt)
    winning_first = []
    for m in checks_p:
        nb, nh, nt = apply_move(mb, mh, mt, m)
        val = solve_bounded_m0(nb, nh, nt, 4, [merge_key], "ContractB")
        if val is not None:
            winning_first.append((m, 1 + val))
    assert winning_first == [(case["merge_position"]["expected_unique_winning_move"], 3)], f"Unexpected winning moves at p: {winning_first}"

    # 2. Verify histories rho_1 and rho_2
    c_b, c_h, c_t = parse_sfen(case["cycle_positions"]["c"])
    c_key = exact_key(c_b, c_h, c_t)

    for hspec in case["histories"]:
        b, h, t = parse_sfen(hspec["start_sfen"])
        check_well_formed(b, h, t)
        start_k = exact_key(b, h, t)
        hist: List[Tuple] = []
        for mv in hspec["moves"]:
            cur_k = exact_key(b, h, t)
            legal = gen_legal_checks(b, h, t) if t == BLACK else gen_legal_evasions(b, h, t)
            assert mv in legal, f"Move {mv} illegal in {hspec['name']}"
            hist.append(cur_k)
            b, h, t = apply_move(b, h, t, mv)
            check_well_formed(b, h, t)
        assert exact_key(b, h, t) == merge_key, f"{hspec['name']} did not reach p!"

        for contract in ("ContractA", "ContractB"):
            val = solve_bounded_m0(b, h, t, 5, hist, contract, start_k)
            expected = hspec[f"expected_{contract.lower()}_value"] if f"expected_{contract.lower()}_value" in hspec else (
                hspec["expected_contractA_value"] if contract == "ContractA" else hspec["expected_contractB_value"]
            )
            if expected == "MATE(3)":
                assert val == 3, f"{hspec['name']} {contract} expected 3 got {val}"
            else:
                # For rho_2, c_key must be in recorded ancestors and only winning move 2g1g hits c_key;
                # all other moves are positionally NO_MATE (verified by M0/Kagero).
                rec = hist[1:] if contract == "ContractA" else hist
                assert c_key in rec, f"{hspec['name']} {contract}: c not in rec!"
                assert val is None, f"{hspec['name']} {contract} expected None got {val}"

    if with_kagero:
        out = subprocess.check_output(
            ["./kagero_tsume", "--sfen", case["merge_position"]["sfen"], "--no-nominal", "--no-staged-inter", "--shortest", "--unique"],
            text=True,
        )
        assert "(3 plies)" in out and "1 winning first move(s)" in out, f"Kagero mismatch: {out}"

    print(f"[PASS] {case['id']} (OPEN-01 9x9 Shogi 2-start core verified by independent M0 oracle)")


def verify_shogi_02(case: dict, with_kagero: bool) -> None:
    b1, h1, t1 = parse_sfen(case["p_weak"]["sfen"])
    b2, h2, t2 = parse_sfen(case["p_strong"]["sfen"])
    check_well_formed(b1, h1, t1)
    check_well_formed(b2, h2, t2)
    assert b1 == b2 and t1 == t2
    assert all(h1[BLACK][i] <= h2[BLACK][i] for i in range(7)) and h1[BLACK] != h2[BLACK]

    for label, (b, h, t, spec) in [("p_weak", (b1, h1, t1, case["p_weak"])), ("p_strong", (b2, h2, t2, case["p_strong"]))]:
        k = exact_key(b, h, t)
        wins = []
        for m in gen_legal_checks(b, h, t):
            nb, nh, nt = apply_move(b, h, t, m)
            v = solve_bounded_m0(nb, nh, nt, 4, [k], "ContractB")
            if v is not None:
                wins.append((m, 1 + v))
        assert wins == [(spec["expected_unique_winning_move"], 3)], f"{label} unexpected wins: {wins}"
        if with_kagero:
            out = subprocess.check_output(
                ["./kagero_tsume", "--sfen", spec["sfen"], "--no-nominal", "--no-staged-inter", "--shortest", "--unique"],
                text=True,
            )
            assert "(3 plies)" in out and "1 winning first move(s)" in out, f"Kagero mismatch: {out}"

    print(f"[PASS] {case['id']} (THM-06 9x9 Shogi hand-dominance core pair verified)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default="counterexamples/ghi_counterexamples.json")
    ap.add_argument("--with-kagero", action="store_true")
    args = ap.parse_args()

    data = json.loads(Path(args.data).read_text(encoding="utf-8"))
    for case in data["cases"]:
        if case["id"] == "CE-ABS-01":
            verify_abstract(case)
        elif case["id"] == "CE-DAG-01":
            verify_dag(case)
        elif case["id"] == "CE-SHOGI-01":
            verify_shogi_01(case, args.with_kagero)
        elif case["id"] == "CE-SHOGI-02":
            verify_shogi_02(case, args.with_kagero)
    print("ALL COUNTEREXAMPLE CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
