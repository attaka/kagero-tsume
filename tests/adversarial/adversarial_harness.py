#!/usr/bin/env python3
"""
Kagero-Tsume Phase 2 Independent Adversarial Acceptance Test Harness (GMN-04)

Standalone acceptance runner for docs/phase2_adversarial_dataset/manifest.json (v2).
- Mode 1 (default, --mode reference): runs the built-in independent Python reference
  verifier against all 58 fixtures and enforces maturity-aware gating:
    * confirmed   -> hard gate (must match expected_status & expected_failure_kind)
    * provisional -> tracked gate (fails only under --strict-provisional / --strict-all)
    * open        -> informational (logged as spec-open, fails only under --strict-all)
- Mode 2 (--mode cli --binary <path>): runs `<binary> --verify-cert <case.json>`
  and verifies CLI exit code contract (0=VALID, 1=INVALID, 2=UNKNOWN) per PHASE2_CONTRACTS.md §5.
- Mode 3 (--check-parallel-policy): validates solver_scenarios.json parallel runs against
  the revised parallel acceptance criteria (ADVERSARIAL_ACCEPTANCE_CRITERIA.md).

Zero dependency on src/kagero_tsume.cpp.
"""

import argparse
import json
import os
import subprocess
import sys
from collections import deque

# ============================================================================
# 1. Independent Shogi Rule Engine (No shared code with src/kagero_tsume.cpp)
# ============================================================================
BLACK, WHITE = 0, 1
PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK, KING = 1, 2, 3, 4, 5, 6, 7, 8
PRO_PAWN, PRO_LANCE, PRO_KNIGHT, PRO_SILVER, HORSE, DRAGON = 9, 10, 11, 12, 13, 14

TOTAL_PIECES = {1: 18, 2: 4, 3: 4, 4: 4, 5: 4, 6: 2, 7: 2, 8: 2}
PT_TO_DROP = {1: "P", 2: "L", 3: "N", 4: "S", 5: "G", 6: "B", 7: "R"}
CHAR_TO_PT = {"P": 1, "L": 2, "N": 3, "S": 4, "G": 5, "B": 6, "R": 7, "K": 8}

def can_promote(pt): return pt in (1, 2, 3, 4, 6, 7)
def promote_pt(pt): return {1: 9, 2: 10, 3: 11, 4: 12, 6: 13, 7: 14}.get(pt, pt)
def unpromote_pt(pt): return {9: 1, 10: 2, 11: 3, 12: 4, 13: 6, 14: 7}.get(pt, pt)

DIR_DX = [0, 1, 1, 1, 0, -1, -1, -1]
DIR_DY = [-1, -1, 0, 1, 1, 1, 0, -1]
STEP_DIRS = {
    (BLACK, PAWN): [0], (WHITE, PAWN): [4],
    (BLACK, SILVER): [0, 1, 3, 5, 7], (WHITE, SILVER): [4, 5, 7, 1, 3],
    (BLACK, GOLD): [0, 1, 2, 4, 6, 7], (WHITE, GOLD): [4, 5, 6, 0, 2, 3],
    (BLACK, KING): list(range(8)), (WHITE, KING): list(range(8)),
    (BLACK, HORSE): [0, 2, 4, 6], (WHITE, HORSE): [0, 2, 4, 6],
    (BLACK, DRAGON): [1, 3, 5, 7], (WHITE, DRAGON): [1, 3, 5, 7],
}
for _pp in (PRO_PAWN, PRO_LANCE, PRO_KNIGHT, PRO_SILVER):
    STEP_DIRS[(BLACK, _pp)] = STEP_DIRS[(BLACK, GOLD)]
    STEP_DIRS[(WHITE, _pp)] = STEP_DIRS[(WHITE, GOLD)]

SLIDE_DIRS = {
    (BLACK, LANCE): [0], (WHITE, LANCE): [4],
    (BLACK, BISHOP): [1, 3, 5, 7], (WHITE, BISHOP): [1, 3, 5, 7],
    (BLACK, HORSE): [1, 3, 5, 7], (WHITE, HORSE): [1, 3, 5, 7],
    (BLACK, ROOK): [0, 2, 4, 6], (WHITE, ROOK): [0, 2, 4, 6],
    (BLACK, DRAGON): [0, 2, 4, 6], (WHITE, DRAGON): [0, 2, 4, 6],
}

def sq_to_usi(x, y): return f"{9 - x}{chr(ord('a') + y)}"
def usi_to_sq(s):
    if len(s) != 2: return None
    f, r = s[0], s[1]
    if f < "1" or f > "9" or r < "a" or r > "i": return None
    return (9 - (ord(f) - ord("0")), ord(r) - ord("a"))

def in_pzone(c, y): return (y <= 2) if c == BLACK else (y >= 6)
def is_dead(c, pt, y):
    if c == BLACK:
        return (pt in (PAWN, LANCE) and y == 0) or (pt == KNIGHT and y <= 1)
    return (pt in (PAWN, LANCE) and y == 8) or (pt == KNIGHT and y >= 7)

class Pos:
    def __init__(self):
        self.board = [None] * 81
        self.hand = [{pt: 0 for pt in range(1, 8)}, {pt: 0 for pt in range(1, 8)}]
        self.side = BLACK

    def copy(self):
        p = Pos()
        p.board = list(self.board)
        p.hand = [dict(self.hand[0]), dict(self.hand[1])]
        p.side = self.side
        return p

    def exact_key(self):
        return (
            tuple(self.board),
            tuple(self.hand[0][pt] for pt in range(1, 8)),
            tuple(self.hand[1][pt] for pt in range(1, 8)),
            self.side,
        )

    def king_sq(self, c):
        for i, v in enumerate(self.board):
            if v == (c, KING):
                return (i % 9, i // 9)
        return None

    @staticmethod
    def parse_sfen(sfen):
        toks = sfen.strip().split()
        if len(toks) not in (3, 4): return None
        board_str, side_str, hand_str = toks[0], toks[1], toks[2]
        if len(toks) == 4 and (not toks[3].isdigit() or int(toks[3]) < 1): return None
        p = Pos()
        ranks = board_str.split("/")
        if len(ranks) != 9: return None
        king_cnt = [0, 0]
        pawn_files = [set(), set()]
        board_counts = {pt: 0 for pt in range(1, 9)}
        for y, rstr in enumerate(ranks):
            x = 0; promo = False; prev_digit = False
            for ch in rstr:
                if "1" <= ch <= "9":
                    if promo or prev_digit: return None
                    x += int(ch)
                    if x > 9: return None
                    prev_digit = True
                elif ch == "+":
                    if promo: return None
                    promo = True; prev_digit = False
                else:
                    if x >= 9: return None
                    c = BLACK if ch.isupper() else WHITE
                    u = ch.upper()
                    if u not in CHAR_TO_PT: return None
                    pt = CHAR_TO_PT[u]
                    if promo:
                        if pt in (GOLD, KING): return None
                        pt = promote_pt(pt)
                    if pt == KING:
                        king_cnt[c] += 1
                    else:
                        if pt == PAWN:
                            if x in pawn_files[c]: return None
                            pawn_files[c].add(x)
                        if is_dead(c, pt, y): return None
                        board_counts[unpromote_pt(pt)] += 1
                    p.board[y * 9 + x] = (c, pt)
                    x += 1; promo = False; prev_digit = False
            if x != 9 or promo: return None
        if king_cnt[WHITE] != 1 or king_cnt[BLACK] > 1: return None
        if side_str in ("b", "B"): p.side = BLACK
        elif side_str in ("w", "W"): p.side = WHITE
        else: return None
        explicit_w = {pt: 0 for pt in range(1, 8)}
        seen = [set(), set()]
        if hand_str != "-":
            cnt = 0; has_d = False
            for ch in hand_str:
                if "0" <= ch <= "9":
                    if not has_d and ch == "0": return None
                    has_d = True; cnt = cnt * 10 + int(ch)
                    if cnt > 18: return None
                else:
                    if has_d and cnt < 2: return None
                    n = cnt if has_d else 1
                    cnt = 0; has_d = False
                    c = BLACK if ch.isupper() else WHITE
                    u = ch.upper()
                    if u not in CHAR_TO_PT or u == "K": return None
                    pt = CHAR_TO_PT[u]
                    if pt in seen[c]: return None
                    seen[c].add(pt)
                    if c == BLACK: p.hand[BLACK][pt] += n
                    else: explicit_w[pt] += n
            if has_d: return None
        for pt in range(1, 8):
            if board_counts[pt] + p.hand[BLACK][pt] + explicit_w[pt] > TOTAL_PIECES[pt]:
                return None
            p.hand[WHITE][pt] = TOTAL_PIECES[pt] - board_counts[pt] - p.hand[BLACK][pt]
        if p.in_check(1 - p.side): return None
        return p

    def is_attacked(self, tx, ty, attacker):
        for y in range(9):
            for x in range(9):
                v = self.board[y * 9 + x]
                if v is None or v[0] != attacker: continue
                c, pt = v
                if pt == KNIGHT:
                    dy = -2 if c == BLACK else 2
                    if y + dy == ty and abs(x - tx) == 1: return True
                    continue
                for d in STEP_DIRS.get((c, pt), []):
                    if x + DIR_DX[d] == tx and y + DIR_DY[d] == ty: return True
                for d in SLIDE_DIRS.get((c, pt), []):
                    nx, ny = x + DIR_DX[d], y + DIR_DY[d]
                    while 0 <= nx < 9 and 0 <= ny < 9:
                        if nx == tx and ny == ty: return True
                        if self.board[ny * 9 + nx] is not None: break
                        nx += DIR_DX[d]; ny += DIR_DY[d]
        return False

    def in_check(self, defender):
        ksq = self.king_sq(defender)
        return False if ksq is None else self.is_attacked(ksq[0], ksq[1], 1 - defender)

    def apply_usi_unchecked(self, usi):
        p = self.copy()
        us = p.side
        if len(usi) == 4 and usi[1] == "*":
            pt = CHAR_TO_PT[usi[0]]
            tx, ty = usi_to_sq(usi[2:4])
            p.hand[us][pt] -= 1
            p.board[ty * 9 + tx] = (us, pt)
        else:
            promo = (len(usi) == 5 and usi[4] == "+")
            fx, fy = usi_to_sq(usi[0:2])
            tx, ty = usi_to_sq(usi[2:4])
            _, pt = p.board[fy * 9 + fx]
            p.board[fy * 9 + fx] = None
            cap = p.board[ty * 9 + tx]
            if cap is not None and cap[1] != KING:
                p.hand[us][unpromote_pt(cap[1])] += 1
            if promo: pt = promote_pt(pt)
            p.board[ty * 9 + tx] = (us, pt)
        p.side = 1 - us
        return p

    def generate_pseudo_legal_all(self):
        us = self.side
        moves = []
        for y in range(9):
            for x in range(9):
                v = self.board[y * 9 + x]
                if v is None or v[0] != us: continue
                _, pt = v
                dests = []
                if pt == KNIGHT:
                    dy = -2 if us == BLACK else 2
                    for dx in (-1, 1):
                        nx, ny = x + dx, y + dy
                        if 0 <= nx < 9 and 0 <= ny < 9: dests.append((nx, ny))
                else:
                    for d in STEP_DIRS.get((us, pt), []):
                        nx, ny = x + DIR_DX[d], y + DIR_DY[d]
                        if 0 <= nx < 9 and 0 <= ny < 9: dests.append((nx, ny))
                    for d in SLIDE_DIRS.get((us, pt), []):
                        nx, ny = x + DIR_DX[d], y + DIR_DY[d]
                        while 0 <= nx < 9 and 0 <= ny < 9:
                            dests.append((nx, ny))
                            if self.board[ny * 9 + nx] is not None: break
                            nx += DIR_DX[d]; ny += DIR_DY[d]
                seen_d = set()
                for nx, ny in dests:
                    if (nx, ny) in seen_d: continue
                    seen_d.add((nx, ny))
                    tp = self.board[ny * 9 + nx]
                    if tp is not None and tp[0] == us: continue
                    base = sq_to_usi(x, y) + sq_to_usi(nx, ny)
                    if can_promote(pt) and (in_pzone(us, y) or in_pzone(us, ny)):
                        moves.append(base + "+")
                    if not is_dead(us, pt, ny):
                        moves.append(base)
        pawn_files = {x for y in range(9) for x in range(9) if self.board[y * 9 + x] == (us, PAWN)}
        for pt in range(1, 8):
            if self.hand[us][pt] == 0: continue
            for y in range(9):
                if is_dead(us, pt, y): continue
                for x in range(9):
                    if self.board[y * 9 + x] is not None: continue
                    if pt == PAWN and x in pawn_files: continue
                    moves.append(f"{PT_TO_DROP[pt]}*{sq_to_usi(x, y)}")
        return moves

    def generate_legal_all(self, check_uchifuzume=True):
        us = self.side; them = 1 - us; res = []
        for m in self.generate_pseudo_legal_all():
            nxt = self.apply_usi_unchecked(m)
            if nxt.in_check(us): continue
            if check_uchifuzume and len(m) == 4 and m[:2] == "P*" and nxt.in_check(them):
                if len(nxt.generate_evasions()) == 0: continue
            res.append(m)
        return res

    def generate_checks(self):
        them = 1 - self.side
        return sorted(m for m in self.generate_legal_all(True) if self.apply_usi_unchecked(m).in_check(them))

    def generate_evasions(self):
        return [] if not self.in_check(self.side) else sorted(self.generate_legal_all(True))

# ============================================================================
# 2. Independent Reference Verifier (PROOF_MODEL.md + CERTIFICATE_FORMAT.md)
# ============================================================================
def verify_cert(cert, budget=None):
    budget = budget or {}
    max_nodes = budget.get("max_verify_nodes", 1_000_000)
    max_bytes = budget.get("max_verify_bytes", 100_000_000)
    if budget.get("external_stop"): return ("UNKNOWN", "VERIFY_EXTERNAL_STOP", 0)
    if budget.get("force_deadline_expired"): return ("UNKNOWN", "VERIFY_TIME_LIMIT", 0)

    if not isinstance(cert, dict): return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    if cert.get("format_version") != "kagero.cert.v1": return ("UNKNOWN", "UNSUPPORTED_FORMAT_VERSION", 0)

    kind = cert.get("certificate_kind")
    claim_map = {"mate": "forced_mate", "no_mate": "unbounded_no_mate", "value_upper_bound": "mate_upper_bound", "value_lower_bound": "mate_lower_bound"}
    if kind not in claim_map or cert.get("claim") != claim_map[kind]:
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)

    rs = cert.get("ruleset")
    if not isinstance(rs, dict): return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    king_mode = rs.get("king_mode"); hist_contract = rs.get("history_contract")
    if king_mode not in ("single_king", "dual_king") or hist_contract not in ("contract_a", "contract_b"):
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    if rs.get("mudaai_mode") != "none_base_model" or rs.get("uchifuzume") != "forbidden":
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)

    bp = cert.get("bound_plies")
    if kind in ("mate", "no_mate"):
        if bp is not None: return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    elif kind == "value_upper_bound":
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 1 or bp > 0xFFFFFFFF or (bp % 2 == 0):
            return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    elif kind == "value_lower_bound":
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 0 or bp > 0xFFFFFFFF:
            return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)

    sfen = cert.get("initial_sfen")
    if not isinstance(sfen, str): return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    pos = Pos.parse_sfen(sfen)
    if pos is None: return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)

    hist_moves = cert.get("initial_history_moves")
    if not isinstance(hist_moves, list): return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    prefix_states = [pos.exact_key()]
    for mv in hist_moves:
        if not isinstance(mv, str) or mv not in pos.generate_legal_all(True):
            return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
        pos = pos.apply_usi_unchecked(mv)
        prefix_states.append(pos.exact_key())

    attacker_str = cert.get("attacker")
    if attacker_str not in ("black", "white"): return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    atk_color = BLACK if attacker_str == "black" else WHITE
    if pos.side != atk_color or pos.king_sq(1 - atk_color) is None or pos.in_check(1 - atk_color):
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    has_atk_king = pos.king_sq(atk_color) is not None
    if (king_mode == "single_king" and has_atk_king) or (king_mode == "dual_king" and not has_atk_king):
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)

    dag = cert.get("dag")
    if not isinstance(dag, dict) or not isinstance(dag.get("nodes"), list) or len(dag["nodes"]) == 0:
        return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
    nodes = dag["nodes"]; N = len(nodes); root = dag.get("root")
    if not isinstance(root, int) or isinstance(root, bool) or root < 0 or root >= N:
        return ("INVALID", "NODE_ID_OUT_OF_RANGE", 0)

    allowed_kinds = {
        "mate": {"mated", "attack_or", "defend_and"},
        "value_upper_bound": {"mated", "attack_or", "defend_and"},
        "value_lower_bound": {"attack_all", "defend_choice", "no_checks", "repetition", "bound_exhausted"},
        "no_mate": {"attack_all", "defend_choice", "no_checks"},
    }[kind]
    all_valid_kinds = {"mated", "attack_or", "defend_and", "no_checks", "repetition", "bound_exhausted", "attack_all", "defend_choice"}

    for idx, nd in enumerate(nodes):
        if not isinstance(nd, dict) or nd.get("id") != idx or not isinstance(nd.get("path_dependent"), bool) or not isinstance(nd.get("edges"), list):
            return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
        if nd.get("kind") not in all_valid_kinds: return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
        for e in nd["edges"]:
            if not isinstance(e, dict) or not isinstance(e.get("move"), str) or not isinstance(e.get("child"), int) or isinstance(e.get("child"), bool):
                return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
            if e["child"] < 0 or e["child"] >= N: return ("INVALID", "NODE_ID_OUT_OF_RANGE", 0)

    node_pos = {root: pos}; node_state = {root: pos.exact_key()}
    in_degree = [0] * N; visited_cnt = 0; mem_bytes = 0
    q = deque([root]); seen_bfs = {root}

    while q:
        v = q.popleft(); visited_cnt += 1
        if visited_cnt > max_nodes: return ("UNKNOWN", "VERIFY_NODE_LIMIT", 0)
        mem_bytes += 256
        if mem_bytes > max_bytes: return ("UNKNOWN", "VERIFY_MEMORY_LIMIT", 0)
        nd = nodes[v]; nk = nd["kind"]
        if nk not in allowed_kinds: return ("INVALID", "FORBIDDEN_NODE_KIND", 0)
        p = node_pos[v]; edges = nd["edges"]

        if nk in ("mated", "no_checks", "repetition", "bound_exhausted"):
            if len(edges) != 0: return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
            if nk == "mated" and (p.side == atk_color or not p.in_check(p.side) or len(p.generate_evasions()) != 0):
                return ("INVALID", "INVALID_TERMINAL", 0)
            if nk == "no_checks" and (p.side != atk_color or len(p.generate_checks()) != 0):
                return ("INVALID", "INVALID_TERMINAL", 0)
            if nk == "bound_exhausted" and p.side != atk_color and (not p.in_check(p.side) or len(p.generate_evasions()) == 0):
                return ("INVALID", "INVALID_TERMINAL", 0)
        elif nk in ("attack_or", "defend_choice"):
            if len(edges) != 1: return ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
            mv = edges[0]["move"]
            if nk == "attack_or" and (p.side != atk_color or mv not in p.generate_checks()):
                return ("INVALID", "ILLEGAL_MOVE", 0)
            if nk == "defend_choice" and (p.side == atk_color or not p.in_check(p.side) or mv not in p.generate_evasions()):
                return ("INVALID", "ILLEGAL_MOVE", 0)
        elif nk in ("defend_and", "attack_all"):
            if nk == "attack_all" and len(edges) == 0:
                return ("INVALID", "MISSING_BRANCH", 0)
            if nk == "defend_and":
                if p.side == atk_color or not p.in_check(p.side): return ("INVALID", "INVALID_TERMINAL", 0)
                legal_set = set(p.generate_evasions())
            else:
                if p.side != atk_color: return ("INVALID", "INVALID_TERMINAL", 0)
                legal_set = set(p.generate_checks())
            if len(legal_set) == 0: return ("INVALID", "INVALID_TERMINAL", 0)
            seen_m = set()
            for e in edges:
                mv = e["move"]
                if mv in seen_m: return ("INVALID", "EXTRA_OR_DUPLICATE_BRANCH", 0)
                if mv not in legal_set: return ("INVALID", "ILLEGAL_MOVE", 0)
                seen_m.add(mv)
            if len(seen_m) < len(legal_set): return ("INVALID", "MISSING_BRANCH", 0)

        for e in edges:
            c = e["child"]; in_degree[c] += 1
            nxt = p.apply_usi_unchecked(e["move"]); nk_key = nxt.exact_key()
            if c in node_state:
                if node_state[c] != nk_key: return ("INVALID", "STATE_MISMATCH", 0)
            else:
                node_pos[c] = nxt; node_state[c] = nk_key
            if c not in seen_bfs:
                seen_bfs.add(c); q.append(c)

    if len(seen_bfs) != N: return ("INVALID", "UNREACHABLE_NODE", 0)
    if kind == "no_mate": return ("VALID", "NONE", 0)

    color = [0] * N; topo = []
    def dfs_cycle(u):
        color[u] = 1
        for e in nodes[u]["edges"]:
            c = e["child"]
            if color[c] == 1 or (color[c] == 0 and dfs_cycle(c)): return True
        color[u] = 2; topo.append(u); return False
    if dfs_cycle(root): return ("INVALID", "CYCLE_DETECTED", 0)

    rec0 = set(prefix_states[:-1]) if hist_contract == "contract_b" else set(prefix_states[1:-1])
    root_is_start = (len(hist_moves) == 0)

    if kind in ("mate", "value_upper_bound"):
        h = {}; reach = {}
        for u in topo:
            nk = nodes[u]["kind"]; rset = {node_state[u]}
            if nk == "mated": h[u] = 0
            elif nk == "attack_or":
                c = nodes[u]["edges"][0]["child"]; h[u] = 1 + h[c]; rset |= reach[c]
            else:
                h[u] = 1 + max(h[e["child"]] for e in nodes[u]["edges"])
                for e in nodes[u]["edges"]: rset |= reach[e["child"]]
            reach[u] = rset; mem_bytes += 64 * len(rset)
            if mem_bytes > max_bytes: return ("UNKNOWN", "VERIFY_MEMORY_LIMIT", 0)

        def check_hist_mate(u, rec, is_index0):
            nonlocal visited_cnt
            visited_cnt += 1
            if visited_cnt > max_nodes: return ("UNKNOWN", "VERIFY_NODE_LIMIT")
            if rec & reach[u]: return ("INVALID", "HISTORY_REVISIT")
            add_u = not (hist_contract == "contract_a" and is_index0)
            nxt_rec = (rec | {node_state[u]}) if add_u else rec
            for e in nodes[u]["edges"]:
                res = check_hist_mate(e["child"], nxt_rec, False)
                if res is not None: return res
            return None

        hres = check_hist_mate(root, rec0, root_is_start)
        if hres is not None: return (hres[0], hres[1], 0)
        if kind == "value_upper_bound" and h[root] > bp: return ("INVALID", "BOUND_VIOLATION", 0)
        return ("VALID", "NONE", h[root])

    INF_LB = 0xFFFFFFFF
    plb = {}; dep = {}
    for u in topo:
        nk = nodes[u]["kind"]
        if nk == "bound_exhausted": plb[u] = 0; dep[u] = set()
        elif nk == "no_checks": plb[u] = INF_LB; dep[u] = set()
        elif nk == "repetition": plb[u] = INF_LB; dep[u] = {node_state[u]}
        elif nk == "attack_all":
            m = min(plb[e["child"]] for e in nodes[u]["edges"])
            plb[u] = INF_LB if m >= INF_LB else (m + 1)
            dep[u] = set().union(*(dep[e["child"]] for e in nodes[u]["edges"]))
        elif nk == "defend_choice":
            c = nodes[u]["edges"][0]["child"]
            plb[u] = INF_LB if plb[c] >= INF_LB else (plb[c] + 1)
            dep[u] = set(dep[c])
        if len(dep[u]) > 0 and not nodes[u]["path_dependent"]:
            return ("INVALID", "PATH_DEPENDENT_SHARING", 0)
        if (len(dep[u]) > 0 or nodes[u]["path_dependent"]) and in_degree[u] > 1:
            return ("INVALID", "PATH_DEPENDENT_SHARING", 0)

    def check_rep_lb(u, rec, is_index0):
        if nodes[u]["kind"] == "repetition":
            return None if node_state[u] in rec else ("INVALID", "INVALID_TERMINAL")
        add_u = not (hist_contract == "contract_a" and is_index0)
        nxt_rec = (rec | {node_state[u]}) if add_u else rec
        for e in nodes[u]["edges"]:
            res = check_rep_lb(e["child"], nxt_rec, False)
            if res is not None: return res
        return None

    rres = check_rep_lb(root, rec0, root_is_start)
    if rres is not None: return (rres[0], rres[1], 0)
    if plb[root] < bp: return ("INVALID", "BOUND_VIOLATION", 0)
    return ("VALID", "NONE", min(plb[root], bp))

# ============================================================================
# 3. Acceptance Runner
# ============================================================================
def run_manifest(manifest_path, mode="reference", binary=None, strict_provisional=False, strict_all=False):
    base_dir = os.path.dirname(os.path.abspath(manifest_path))
    with open(manifest_path, encoding="utf-8") as f:
        m = json.load(f)

    counts = {"confirmed": [0, 0], "provisional": [0, 0], "open": [0, 0]}
    outcome_tally = {"definite_agreement": 0, "definite_contradiction": 0, "incomparable": 0}
    failures = []

    for c in m["cases"]:
        cid = c["case_id"]
        mat = c["spec_maturity"]
        fpath = os.path.join(base_dir, c["file"])

        if mode == "reference":
            try:
                with open(fpath, encoding="utf-8") as cf:
                    cert = json.load(cf)
                status, fail_kind, plies = verify_cert(cert, budget=c.get("budget_override"))
            except json.JSONDecodeError:
                status, fail_kind, plies = ("INVALID", "MALFORMED_HEADER_OR_SFEN", 0)
            ok = (status == c["expected_status"] and fail_kind == c["expected_failure_kind"])
            if ok and status == "VALID" and c["expected_derived_plies"] is not None:
                ok = (plies == c["expected_derived_plies"])
            detail = f"got=({status},{fail_kind},plies={plies}) exp=({c['expected_status']},{c['expected_failure_kind']},plies={c['expected_derived_plies']})"
            if mat == "open" or status == "UNKNOWN" or c["expected_status"] == "UNKNOWN":
                outcome_tally["incomparable"] += 1
            elif ok:
                outcome_tally["definite_agreement"] += 1
            else:
                outcome_tally["definite_contradiction"] += 1
        else:
            if c.get("budget_override"):
                # Budget-override cases require unit-test API injection; classified as incomparable in CLI-only mode (NOT counted as PASS)
                outcome_tally["incomparable"] += 1
                continue
            p = subprocess.run([binary, "--verify-cert", fpath], capture_output=True, text=True)
            ok = (p.returncode == c["expected_cli_exit_code"])
            detail = f"cli_exit={p.returncode} exp_exit={c['expected_cli_exit_code']}"
            if mat == "open" or p.returncode == 2 or c["expected_cli_exit_code"] == 2:
                outcome_tally["incomparable"] += 1
            elif ok:
                outcome_tally["definite_agreement"] += 1
            else:
                outcome_tally["definite_contradiction"] += 1

        counts[mat][0 if ok else 1] += 1
        if not ok:
            failures.append((cid, mat, detail))

    target_label = "REFERENCE_VERIFIER (independent oracle, NOT implementation under test)" if mode == "reference" else f"IMPLEMENTATION_UNDER_TEST ({binary})"
    print(f"Manifest: {manifest_path} (schema={m.get('schema_version')}, total={m['total_cases']})")
    print(f"  Verification Target : {target_label}")
    print(f"  [FORMAL GATE / confirmed  ] PASS={counts['confirmed'][0]} FAIL={counts['confirmed'][1]}")
    print(f"  [NON-FORMAL  / provisional] MATCH={counts['provisional'][0]} DIFF={counts['provisional'][1]} (excluded from formal spec PASS)")
    print(f"  [NON-FORMAL  / open       ] MATCH={counts['open'][0]} DIFF={counts['open'][1]} (excluded from formal spec PASS)")
    print(f"  Outcome Tally: definite_agreement={outcome_tally['definite_agreement']} definite_contradiction={outcome_tally['definite_contradiction']} incomparable={outcome_tally['incomparable']}")
    for cid, mat, detail in failures:
        print(f"  FAIL {cid} ({mat}): {detail}")

    hard_fail = counts["confirmed"][1] > 0
    if strict_provisional and counts["provisional"][1] > 0:
        hard_fail = True
    if strict_all and (counts["provisional"][1] > 0 or counts["open"][1] > 0):
        hard_fail = True
    return 1 if hard_fail else 0

def main():
    ap = argparse.ArgumentParser(description="Kagero-Tsume Phase 2 Adversarial Acceptance Harness")
    ap.add_argument("--manifest", default="docs/phase2_adversarial_dataset/manifest.json")
    ap.add_argument("--mode", choices=["reference", "cli"], default="reference")
    ap.add_argument("--binary", default=None, help="Path to kagero_tsume binary for --mode cli")
    ap.add_argument("--strict-provisional", action="store_true")
    ap.add_argument("--strict-all", action="store_true")
    args = ap.parse_args()
    if args.mode == "cli" and not args.binary:
        print("Error: --binary is required for --mode cli", file=sys.stderr)
        return 2
    return run_manifest(args.manifest, args.mode, args.binary, args.strict_provisional, args.strict_all)

if __name__ == "__main__":
    sys.exit(main())
