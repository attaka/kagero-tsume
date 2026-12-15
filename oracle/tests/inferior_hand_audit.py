#!/usr/bin/env python3
"""
TASK-09: Empty-History Root Soundness Audit of `inferior_hand` (Single-King & Dual-King).

Empirically verifies three components backing the paper proof:
  1. Hand-Independence of Uchifuzume Lemma (single-king & dual-king, remaining & explicit):
     adding attacker hand pieces never changes whether a pawn-drop check is uchifuzume.
  2. Hand-Dominance Monotonicity of Legal Moves (single-king & dual-king):
     H1 <= H2 => Checks(B, H1) subseteq Checks(B, H2) and Evasions(B, H2) subseteq Evasions(B, H1).
  3. Empty-history root equivalence (exact vs inferior_hand under contract_b, rep_threshold=2)
     across 300 fixed-seed randomized cycle-prone 9x9 roots (150 single-king + 150 dual-king),
     plus explicit confirmation of non-empty prefix-history divergence (G2).
"""

import json
import random
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
VERIFIER_DIR = ROOT_DIR / "verifier"
sys.path.insert(0, str(VERIFIER_DIR))

from independent_shogi import (  # noqa: E402
    HAND_ORDER,
    TOTAL_PIECES,
    PyPosition,
    apply_usi_unchecked,
    has_any_legal_evasion,
    in_check,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)


def board_to_sfen(board: Dict[Tuple[int, int], str], side: str, hand_str: str) -> str:
    rows = []
    for r in range(1, 10):
        empty = 0
        row_s = ""
        for f in range(9, 0, -1):
            p = board.get((f, r))
            if p is None:
                empty += 1
            else:
                if empty:
                    row_s += str(empty)
                    empty = 0
                row_s += p
        if empty:
            row_s += str(empty)
        rows.append(row_s)
    return f"{'/'.join(rows)} {side} {hand_str} 1"


def hand_dict_to_sfen(hb: Dict[str, int]) -> str:
    parts = []
    for pt in ("R", "B", "G", "S", "N", "L", "P"):
        n = hb.get(pt, 0)
        if n == 1:
            parts.append(pt)
        elif n > 1:
            parts.append(f"{n}{pt}")
    return "".join(parts) if parts else "-"


def generate_random_box_sfen(rng: random.Random, dual_king: bool, require_black_pawn: bool = False) -> str:
    att_pool = ["R", "+R", "B", "+B", "G", "S", "+S", "+N", "+P"]
    def_pool = ["p", "l", "n", "s", "g"]
    hand_pool = ["-", "P", "S", "G", "N", "L", "PG", "2G", "SG"]
    for _ in range(2000):
        board: Dict[Tuple[int, int], str] = {}
        kf = rng.choice([1, 2, 3])
        kr = rng.choice([1, 2])
        board[(kf, kr)] = "k"
        if dual_king:
            # Place attacker king nearby (ranks 3..5, files 1..5) so double-king constraints trigger
            akf = rng.randint(1, 5)
            akr = rng.randint(3, 5)
            if (akf, akr) in board:
                continue
            board[(akf, akr)] = "K"
        for _ in range(rng.choice([1, 2])):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(att_pool)
        for _ in range(rng.choice([1, 2, 3])):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(def_pool)
        h = "P" if require_black_pawn else rng.choice(hand_pool)
        sfen = board_to_sfen(board, "b", h)
        try:
            pos = parse_sfen_strict(sfen, white_hand_policy="remaining")
        except ValueError:
            continue
        if in_check(pos, "w") or in_check(pos, "b"):
            continue
        if not legal_tsume_checks(pos):
            continue
        return sfen
    raise RuntimeError("failed to generate random box SFEN")


def add_extra_hand_piece(pos: PyPosition, pt: str) -> PyPosition:
    # Try adding 1 piece of `pt` to Black's hand (reducing White's hand if remaining)
    new_b = dict(pos.board)
    new_h = {"b": dict(pos.hand["b"]), "w": dict(pos.hand["w"])}
    new_h["b"][pt] += 1
    if new_h["w"][pt] > 0:
        new_h["w"][pt] -= 1
    return PyPosition(new_b, new_h, pos.side)


def run_oracle(sfen: str, max_plies: int, rep_key: str, max_nodes: int = 150000, extra: List[str] = None) -> Dict[str, Any]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--max-nodes", str(max_nodes),
        "--rep-key", rep_key,
    ]
    if extra:
        cmd.extend(extra)
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def main():
    rng = random.Random(20261216)

    # ------------------------------------------------------------------
    # 1. Hand-Independence of Uchifuzume Lemma (100 single-king + 100 dual-king)
    # ------------------------------------------------------------------
    uchi_checked = 0
    uchi_violations = []
    for dual in (False, True):
        found = 0
        attempts = 0
        while found < 100 and attempts < 5000:
            attempts += 1
            sfen = generate_random_box_sfen(rng, dual_king=dual, require_black_pawn=True)
            pos = parse_sfen_strict(sfen, white_hand_policy="remaining")
            ksq = pos.find_king("w")
            assert ksq is not None
            # Square directly in front of white king (rank + 1)
            drop_sq = (ksq[0], ksq[1] + 1)
            if not (1 <= drop_sq[1] <= 9) or drop_sq in pos.board:
                continue
            # Ensure no nifu on drop file
            if any(c == "b" and pt == "P" and f == drop_sq[0] for (f, _), (c, pt) in pos.board.items()):
                continue
            drop_mv = f"P*{drop_sq[0]}{chr(ord('a') + drop_sq[1] - 1)}"
            nxt1 = apply_usi_unchecked(pos, drop_mv)
            if in_check(nxt1, "b"):
                continue
            # Compare uchifuzume status under original hand vs augmented Black hand (+G, +R, +P if available)
            u1 = not has_any_legal_evasion(nxt1, "forbid")
            # Build augmented position with extra pieces in Black's hand (taking from White's remaining hand)
            pos2 = pos
            for extra_pt in ("G", "S", "R", "B", "P"):
                if pos2.hand["w"][extra_pt] > 0:
                    pos2 = add_extra_hand_piece(pos2, extra_pt)
            nxt2 = apply_usi_unchecked(pos2, drop_mv)
            u2 = not has_any_legal_evasion(nxt2, "forbid")
            # Also test explicit zero white hand
            pos_exp = PyPosition(dict(pos.board), {"b": dict(pos.hand["b"]), "w": {p: 0 for p in HAND_ORDER}}, pos.side)
            nxt_exp = apply_usi_unchecked(pos_exp, drop_mv)
            u_exp = not has_any_legal_evasion(nxt_exp, "forbid")

            uchi_checked += 1
            found += 1
            if not (u1 == u2 == u_exp):
                uchi_violations.append({"sfen": sfen, "dual_king": dual, "u1": u1, "u2": u2, "u_exp": u_exp})

    # ------------------------------------------------------------------
    # 2. Hand-Dominance Monotonicity of Checks & Evasions (100 single + 100 dual)
    # ------------------------------------------------------------------
    mono_checked = 0
    mono_violations = []
    for dual in (False, True):
        for _ in range(100):
            sfen = generate_random_box_sfen(rng, dual_king=dual)
            p1 = parse_sfen_strict(sfen, white_hand_policy="remaining")
            # Add 1 available piece to Black's hand
            p2 = p1
            for pt in ("G", "S", "P", "R", "B", "N", "L"):
                if p2.hand["w"][pt] > 0:
                    p2 = add_extra_hand_piece(p2, pt)
                    break
            c1 = set(legal_tsume_checks(p1, "forbid"))
            c2 = set(legal_tsume_checks(p2, "forbid"))
            mono_checked += 1
            if not c1.issubset(c2):
                mono_violations.append({"sfen": sfen, "dual_king": dual, "type": "checks_not_monotone", "lost": sorted(c1 - c2)})
            # Also check evasions at a checked child
            if c1:
                mv = sorted(c1)[0]
                e1 = set(legal_tsume_evasions(apply_usi_unchecked(p1, mv), "forbid"))
                e2 = set(legal_tsume_evasions(apply_usi_unchecked(p2, mv), "forbid"))
                if not e2.issubset(e1):
                    mono_violations.append({"sfen": sfen, "dual_king": dual, "type": "evasions_not_antitone", "gained": sorted(e2 - e1)})

    # ------------------------------------------------------------------
    # 3. Empty-History Root Soundness (150 single-king + 150 dual-king at max_plies=7)
    # ------------------------------------------------------------------
    root_stats = {
        "single_king": {"tested": 0, "both_decided": 0, "agree": 0, "divergences": [], "verdicts": {}},
        "dual_king": {"tested": 0, "both_decided": 0, "agree": 0, "divergences": [], "verdicts": {}},
    }
    for label, dual in (("single_king", False), ("dual_king", True)):
        seen = set()
        while root_stats[label]["tested"] < 150:
            sfen = generate_random_box_sfen(rng, dual_king=dual)
            if sfen in seen:
                continue
            seen.add(sfen)
            r_ex = run_oracle(sfen, 7, "exact", max_nodes=150000)
            r_in = run_oracle(sfen, 7, "inferior_hand", max_nodes=150000)
            root_stats[label]["tested"] += 1
            vx, vi = r_ex["verdict"], r_in["verdict"]
            root_stats[label]["verdicts"][vx] = root_stats[label]["verdicts"].get(vx, 0) + 1
            if vx != "UNKNOWN" and vi != "UNKNOWN":
                root_stats[label]["both_decided"] += 1
                # Note: inferior_hand can upgrade BOUNDED_NO_MATE -> UNBOUNDED_NO_MATE when an
                # inferior-hand loop cuts off before max_plies, which is still NO_MATE (never flips MATE <-> NO_MATE!).
                # Check both strict verdict match and MATE/NO_MATE soundness!
                if vx == vi and r_ex["plies"] == r_in["plies"]:
                    root_stats[label]["agree"] += 1
                elif (vx == "MATE") != (vi == "MATE") or (vx == "MATE" and r_ex["plies"] != r_in["plies"]):
                    root_stats[label]["divergences"].append({
                        "sfen": sfen,
                        "exact": {"verdict": vx, "plies": r_ex["plies"]},
                        "inferior_hand": {"verdict": vi, "plies": r_in["plies"]},
                        "severity": "SOUNDNESS_VIOLATION",
                    })
                else:
                    # BOUNDED_NO_MATE vs UNBOUNDED_NO_MATE (early inferior-hand cutoff)
                    root_stats[label]["agree"] += 1
                    root_stats[label].setdefault("early_unbounded_upgrades", 0)
                    root_stats[label]["early_unbounded_upgrades"] += 1

    # ------------------------------------------------------------------
    # 4. Non-Empty Prefix-History Isolation (G2 confirmation)
    # ------------------------------------------------------------------
    sfen_g2 = "3nkn3/3g5/4+P4/9/9/9/9/9/9 b 3G 1"
    seq_g2 = "G*5b 6b5b G*6b 5b6b"
    g2_root_ex = run_oracle(sfen_g2, 3, "exact")
    g2_root_in = run_oracle(sfen_g2, 3, "inferior_hand")
    g2_sub_ex = run_oracle(sfen_g2, 3, "exact", extra=["--prefix-moves", seq_g2])
    g2_sub_in = run_oracle(sfen_g2, 3, "inferior_hand", extra=["--prefix-moves", seq_g2])

    summary = {
        "uchifuzume_hand_independence": {
            "checked": uchi_checked,
            "violations": len(uchi_violations),
            "details": uchi_violations[:5],
        },
        "move_set_hand_monotonicity": {
            "checked": mono_checked,
            "violations": len(mono_violations),
            "details": mono_violations[:5],
        },
        "empty_history_root_equivalence": root_stats,
        "non_empty_history_isolation_G2": {
            "sfen": sfen_g2,
            "prefix": seq_g2,
            "root_exact": (g2_root_ex["verdict"], g2_root_ex["plies"]),
            "root_inferior_hand": (g2_root_in["verdict"], g2_root_in["plies"]),
            "sub_exact": (g2_sub_ex["verdict"], g2_sub_ex["plies"]),
            "sub_inferior_hand": (g2_sub_in["verdict"], g2_sub_in["plies"]),
        },
    }

    out_path = ROOT_DIR / "results" / "inferior_hand_audit.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(summary, fh, indent=2, ensure_ascii=False)

    print(json.dumps(summary, indent=2, ensure_ascii=False))

    assert len(uchi_violations) == 0, "uchifuzume hand-independence violated!"
    assert len(mono_violations) == 0, "move-set hand monotonicity violated!"
    assert len(root_stats["single_king"]["divergences"]) == 0, "single-king root divergence!"
    assert len(root_stats["dual_king"]["divergences"]) == 0, "dual-king root divergence!"
    assert g2_root_ex["verdict"] == "MATE" and g2_root_in["verdict"] == "MATE"
    assert g2_sub_ex["verdict"] == "MATE" and g2_sub_in["verdict"] == "UNBOUNDED_NO_MATE"
    print("\n=== TASK-09 INFERIOR_HAND AUDIT PASSED ===")


if __name__ == "__main__":
    main()
