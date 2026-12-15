#!/usr/bin/env python3
"""
Completely independent pure-Python 9x9 Shogi rule engine & legal move generator.
Uses 1-based (file, rank) sparse dict representation and explicit step/ray tables
(structurally independent from C++ tsume_oracle.cpp and kagero_tsume.cpp).
"""

from typing import Dict, List, Optional, Tuple

# Piece codes: uppercase = BLACK ('b'), lowercase = WHITE ('w')
# Base pieces: P, L, N, S, G, B, R, K
# Promoted: +P, +L, +N, +S, +B, +R

TOTAL_PIECES = {"P": 18, "L": 4, "N": 4, "S": 4, "G": 4, "B": 2, "R": 2, "K": 2}
PROMOTABLE = {"P", "L", "N", "S", "B", "R"}
HAND_ORDER = ("P", "L", "N", "S", "G", "B", "R")

# Step offsets in (df, dr) where file 1..9 (right-to-left, so +df = left/9-file),
# rank 1..9 (top-to-bottom, so BLACK forward is dr = -1, WHITE forward is dr = +1).
STEP_DELTAS = {
    "P": [(0, -1)],
    "N": [(-1, -2), (1, -2)],
    "S": [(-1, -1), (0, -1), (1, -1), (-1, 1), (1, 1)],
    "G": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (0, 1)],
    "+P": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (0, 1)],
    "+L": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (0, 1)],
    "+N": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (0, 1)],
    "+S": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (0, 1)],
    "+B": [(0, -1), (0, 1), (-1, 0), (1, 0)],
    "+R": [(-1, -1), (1, -1), (-1, 1), (1, 1)],
    "K": [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (-1, 1), (0, 1), (1, 1)],
}

RAY_DIRS = {
    "L": [(0, -1)],
    "B": [(-1, -1), (1, -1), (-1, 1), (1, 1)],
    "+B": [(-1, -1), (1, -1), (-1, 1), (1, 1)],
    "R": [(0, -1), (0, 1), (-1, 0), (1, 0)],
    "+R": [(0, -1), (0, 1), (-1, 0), (1, 0)],
}


def opp(side: str) -> str:
    return "w" if side == "b" else "b"


def base_piece(pt: str) -> str:
    return pt[1:] if pt.startswith("+") else pt


def in_promo_zone(side: str, rank: int) -> bool:
    return (rank <= 3) if side == "b" else (rank >= 7)


def is_dead_square(side: str, pt: str, rank: int) -> bool:
    if side == "b":
        if pt in ("P", "L") and rank == 1:
            return True
        if pt == "N" and rank <= 2:
            return True
    else:
        if pt in ("P", "L") and rank == 9:
            return True
        if pt == "N" and rank >= 8:
            return True
    return False


class PyPosition:
    __slots__ = ("board", "hand", "side")

    def __init__(
        self,
        board: Dict[Tuple[int, int], Tuple[str, str]],
        hand: Dict[str, Dict[str, int]],
        side: str,
    ):
        self.board = board  # (file 1..9, rank 1..9) -> (side 'b'|'w', pt 'P'..'+R')
        self.hand = hand    # {'b': {'P':n,...}, 'w': {'P':n,...}}
        self.side = side    # 'b' or 'w'

    def exact_key(self) -> Tuple:
        b_key = tuple(sorted(self.board.items()))
        hb = tuple(self.hand["b"][p] for p in HAND_ORDER)
        hw = tuple(self.hand["w"][p] for p in HAND_ORDER)
        return (self.side, b_key, hb, hw)

    def board_side_key(self) -> Tuple:
        return (self.side, tuple(sorted(self.board.items())))

    def black_hand_tuple(self) -> Tuple[int, ...]:
        return tuple(self.hand["b"][p] for p in HAND_ORDER)

    def find_king(self, side: str) -> Optional[Tuple[int, int]]:
        for sq, (c, pt) in self.board.items():
            if c == side and pt == "K":
                return sq
        return None


def parse_sfen_strict(sfen: str, white_hand_policy: str = "remaining") -> PyPosition:
    parts = sfen.strip().split()
    if len(parts) not in (3, 4):
        raise ValueError("invalid SFEN token count")
    board_str, side_str, hand_str = parts[0], parts[1], parts[2]
    if len(parts) == 4:
        if not parts[3].isdigit() or int(parts[3]) < 1:
            raise ValueError("invalid move count")
    if side_str not in ("b", "w", "B", "W"):
        raise ValueError("invalid side")
    side = side_str.lower()

    ranks = board_str.split("/")
    if len(ranks) != 9:
        raise ValueError("board must have 9 ranks")

    board: Dict[Tuple[int, int], Tuple[str, str]] = {}
    counts = {p: 0 for p in TOTAL_PIECES}
    kings = {"b": 0, "w": 0}
    pawns_on_file = {"b": set(), "w": set()}

    for r_idx, r_str in enumerate(ranks):
        rank = r_idx + 1
        file_val = 9
        promo = False
        prev_digit = False
        for ch in r_str:
            if ch in "123456789":
                if promo or prev_digit:
                    raise ValueError("invalid digit placement")
                file_val -= int(ch)
                prev_digit = True
            elif ch == "+":
                if promo:
                    raise ValueError("double +")
                promo = True
                prev_digit = False
            else:
                if file_val < 1:
                    raise ValueError("rank overflow")
                c = "b" if ch.isupper() else "w"
                u = ch.upper()
                if u not in TOTAL_PIECES:
                    raise ValueError(f"unknown piece {ch}")
                if promo:
                    if u not in PROMOTABLE:
                        raise ValueError(f"cannot promote {u}")
                    pt = "+" + u
                else:
                    pt = u
                if pt == "K":
                    kings[c] += 1
                    counts["K"] += 1
                else:
                    counts[u] += 1
                    if pt == "P":
                        if file_val in pawns_on_file[c]:
                            raise ValueError("initial nifu")
                        pawns_on_file[c].add(file_val)
                    if is_dead_square(c, pt, rank):
                        raise ValueError("dead-end piece on board")
                board[(file_val, rank)] = (c, pt)
                file_val -= 1
                promo = False
                prev_digit = False
        if file_val != 0 or promo:
            raise ValueError("invalid rank width")

    if kings["w"] != 1 or kings["b"] > 1:
        raise ValueError("invalid king count")

    hand = {"b": {p: 0 for p in HAND_ORDER}, "w": {p: 0 for p in HAND_ORDER}}
    explicit_w = {p: 0 for p in HAND_ORDER}
    seen = {"b": set(), "w": set()}
    if hand_str != "-":
        num_buf = ""
        for ch in hand_str:
            if ch.isdigit():
                if not num_buf and ch == "0":
                    raise ValueError("leading zero in hand")
                num_buf += ch
                if int(num_buf) > 18:
                    raise ValueError("hand count > 18")
            else:
                if num_buf and int(num_buf) < 2:
                    raise ValueError("1P form not allowed")
                n = int(num_buf) if num_buf else 1
                num_buf = ""
                c = "b" if ch.isupper() else "w"
                u = ch.upper()
                if u not in HAND_ORDER:
                    raise ValueError(f"invalid hand piece {ch}")
                if u in seen[c]:
                    raise ValueError("duplicate hand piece")
                seen[c].add(u)
                if c == "b":
                    hand["b"][u] += n
                else:
                    explicit_w[u] += n
        if num_buf:
            raise ValueError("dangling digits in hand")

    for p in HAND_ORDER:
        used = counts[p] + hand["b"][p] + explicit_w[p]
        if used > TOTAL_PIECES[p]:
            raise ValueError("piece count exceeds total")
        if white_hand_policy == "remaining":
            hand["w"][p] = TOTAL_PIECES[p] - counts[p] - hand["b"][p]
        else:
            hand["w"][p] = explicit_w[p]

    pos = PyPosition(board, hand, side)
    if in_check(pos, opp(side)):
        raise ValueError("non-mover king already in check")
    return pos


def attacks_square(pos: PyPosition, target: Tuple[int, int], attacker: str) -> bool:
    tf, tr = target
    sign = 1 if attacker == "b" else -1
    for (f, r), (c, pt) in pos.board.items():
        if c != attacker:
            continue
        for df, dr in STEP_DELTAS.get(pt, ()):
            if f + df == tf and r + dr * sign == tr:
                return True
        for df, dr in RAY_DIRS.get(pt, ()):
            step_r = dr * sign
            cf, cr = f + df, r + step_r
            while 1 <= cf <= 9 and 1 <= cr <= 9:
                if cf == tf and cr == tr:
                    return True
                if (cf, cr) in pos.board:
                    break
                cf += df
                cr += step_r
    return False


def in_check(pos: PyPosition, defender: str) -> bool:
    ksq = pos.find_king(defender)
    if ksq is None:
        return False
    return attacks_square(pos, ksq, opp(defender))


def sq_to_usi(f: int, r: int) -> str:
    return f"{f}{chr(ord('a') + r - 1)}"


def apply_usi_unchecked(pos: PyPosition, usi: str) -> PyPosition:
    new_board = dict(pos.board)
    new_hand = {"b": dict(pos.hand["b"]), "w": dict(pos.hand["w"])}
    us = pos.side
    if "*" in usi:
        pt = usi[0]
        tf = int(usi[2])
        tr = ord(usi[3]) - ord("a") + 1
        new_hand[us][pt] -= 1
        new_board[(tf, tr)] = (us, pt)
    else:
        ff = int(usi[0])
        fr = ord(usi[1]) - ord("a") + 1
        tf = int(usi[2])
        tr = ord(usi[3]) - ord("a") + 1
        promo = usi.endswith("+")
        _, pt = new_board.pop((ff, fr))
        if (tf, tr) in new_board:
            _, cap_pt = new_board[(tf, tr)]
            if cap_pt != "K":
                new_hand[us][base_piece(cap_pt)] += 1
        final_pt = ("+" + pt) if promo else pt
        new_board[(tf, tr)] = (us, final_pt)
    return PyPosition(new_board, new_hand, opp(us))


def pseudo_legal_moves(pos: PyPosition) -> List[str]:
    us = pos.side
    sign = 1 if us == "b" else -1
    moves: List[str] = []

    def emit_board_move(ff: int, fr: int, tf: int, tr: int, pt: str):
        dst = pos.board.get((tf, tr))
        if dst is not None and dst[0] == us:
            return
        can_p = (pt in PROMOTABLE) and (in_promo_zone(us, fr) or in_promo_zone(us, tr))
        can_u = not is_dead_square(us, pt, tr)
        base = sq_to_usi(ff, fr) + sq_to_usi(tf, tr)
        if can_p:
            moves.append(base + "+")
        if can_u:
            moves.append(base)

    for (f, r), (c, pt) in pos.board.items():
        if c != us:
            continue
        for df, dr in STEP_DELTAS.get(pt, ()):
            tf, tr = f + df, r + dr * sign
            if 1 <= tf <= 9 and 1 <= tr <= 9:
                emit_board_move(f, r, tf, tr, pt)
        for df, dr in RAY_DIRS.get(pt, ()):
            step_r = dr * sign
            cf, cr = f + df, r + step_r
            while 1 <= cf <= 9 and 1 <= cr <= 9:
                dst = pos.board.get((cf, cr))
                if dst is not None and dst[0] == us:
                    break
                emit_board_move(f, r, cf, cr, pt)
                if dst is not None:
                    break
                cf += df
                cr += step_r

    pawn_files = {f for (f, r), (c, pt) in pos.board.items() if c == us and pt == "P"}
    for pt in HAND_ORDER:
        if pos.hand[us][pt] <= 0:
            continue
        for r in range(1, 10):
            if is_dead_square(us, pt, r):
                continue
            for f in range(1, 10):
                if (f, r) in pos.board:
                    continue
                if pt == "P" and f in pawn_files:
                    continue
                moves.append(f"{pt}*{sq_to_usi(f, r)}")

    return moves


def total_hand_pawns(pos: PyPosition) -> int:
    return pos.hand["b"]["P"] + pos.hand["w"]["P"]


def has_any_legal_evasion(pos: PyPosition, def_uchifuzume: str = "forbid") -> bool:
    us = pos.side
    them = opp(us)
    cur_pawns = total_hand_pawns(pos)
    for m in pseudo_legal_moves(pos):
        nxt = apply_usi_unchecked(pos, m)
        if in_check(nxt, us):
            continue
        if m.startswith("P*") and in_check(nxt, them):
            apply_rule = (us == "b") or (def_uchifuzume == "forbid")
            if apply_rule:
                assert total_hand_pawns(nxt) == cur_pawns - 1
                if not has_any_legal_evasion(nxt, def_uchifuzume):
                    continue
        return True
    return False


def legal_general_moves(pos: PyPosition, def_uchifuzume: str = "forbid") -> List[str]:
    us = pos.side
    them = opp(us)
    cur_pawns = total_hand_pawns(pos)
    out: List[str] = []
    for m in pseudo_legal_moves(pos):
        nxt = apply_usi_unchecked(pos, m)
        if in_check(nxt, us):
            continue
        if m.startswith("P*") and in_check(nxt, them):
            apply_rule = (us == "b") or (def_uchifuzume == "forbid")
            if apply_rule:
                assert total_hand_pawns(nxt) == cur_pawns - 1
                if not has_any_legal_evasion(nxt, def_uchifuzume):
                    continue
        out.append(m)
    out.sort()
    return out


def legal_tsume_checks(pos: PyPosition, def_uchifuzume: str = "forbid") -> List[str]:
    us = pos.side
    them = opp(us)
    cur_pawns = total_hand_pawns(pos)
    out: List[str] = []
    for m in pseudo_legal_moves(pos):
        nxt = apply_usi_unchecked(pos, m)
        if not in_check(nxt, them):
            continue
        if in_check(nxt, us):
            continue
        if m.startswith("P*"):
            assert total_hand_pawns(nxt) == cur_pawns - 1
            if not has_any_legal_evasion(nxt, def_uchifuzume):
                continue
        out.append(m)
    out.sort()
    return out


def legal_tsume_evasions(pos: PyPosition, def_uchifuzume: str = "forbid") -> List[str]:
    if not in_check(pos, pos.side):
        return []
    return legal_general_moves(pos, def_uchifuzume)
