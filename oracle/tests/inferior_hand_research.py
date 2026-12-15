#!/usr/bin/env python3
"""
TASK-15: General Soundness Research for `inferior_hand` Repetition Cut.

Executes three structured experiments across 9x9 single-king and dual-king positions
(under both `remaining` and `explicit` defender-hand policies, and both `forbid`/`allow`
defender-uchifuzume policies):

  Experiment A: 1-step move-set hand-monotonicity audit (400 pairs: 200 single-king + 200 dual-king),
                including explicit uchifuzume & defender-uchifuzume boundary probes.
  Experiment B: Empty-history root equivalence (`exact` vs `inferior_hand`) across 120 positions
                (single-king, dual-king, remaining, explicit, uchifuzume-active) up to max_plies=5.
  Experiment C: Non-empty history unsoundness counterexamples (single-king + dual-king) AND
                strict search-use vs proof-use separation (confirming `exact` checker rejects
                inferior_hand cuts as REPETITION leaves).
"""

from __future__ import annotations

import json
import random
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ORACLE_ROOT = Path(__file__).resolve().parents[1]
ORACLE_BIN = ORACLE_ROOT / "tsume_oracle"
sys.path.insert(0, str(ORACLE_ROOT / "verifier"))

import cert_checker  # type: ignore
from independent_shogi import (  # type: ignore
    PyPosition,
    in_check,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)

PIECE_CHARS = ["P", "L", "N", "S", "G", "B", "R"]
TOTAL_CAPS = {"P": 18, "L": 4, "N": 4, "S": 4, "G": 4, "B": 2, "R": 2}


def build_sfen(board: List[List[Optional[str]]], side: str, b_hand: Dict[str, int], w_hand: Dict[str, int]) -> str:
    rows = []
    for r in range(9):
        emp = 0
        s = ""
        for c in range(9):
            pc = board[r][c]
            if pc is None:
                emp += 1
            else:
                if emp:
                    s += str(emp)
                    emp = 0
                s += pc
        if emp:
            s += str(emp)
        rows.append(s)
    htoks = []
    for ch in ("R", "B", "G", "S", "N", "L", "P"):
        n = b_hand.get(ch, 0)
        if n == 1:
            htoks.append(ch)
        elif n > 1:
            htoks.append(f"{n}{ch}")
    for ch in ("R", "B", "G", "S", "N", "L", "P"):
        n = w_hand.get(ch, 0)
        lo = ch.lower()
        if n == 1:
            htoks.append(lo)
        elif n > 1:
            htoks.append(f"{n}{lo}")
    hstr = "".join(htoks) if htoks else "-"
    return f"{'/'.join(rows)} {side} {hstr} 1"


def gen_random_pair(rng: random.Random, dual_king: bool, want_and: bool, white_hand_pol: str) -> Optional[Tuple[str, str]]:
    board: List[List[Optional[str]]] = [[None] * 9 for _ in range(9)]
    wk_r = rng.randint(0, 2)
    wk_c = rng.randint(5, 8)
    board[wk_r][wk_c] = "k"
    used = {(wk_r, wk_c)}

    if dual_king:
        bk_r = rng.randint(2, 6)
        bk_c = rng.randint(2, 7)
        if (bk_r, bk_c) in used or (abs(bk_r - wk_r) <= 1 and abs(bk_c - wk_c) <= 1):
            return None
        board[bk_r][bk_c] = "K"
        used.add((bk_r, bk_c))

    counts = {k: 0 for k in TOTAL_CAPS}
    atk_pool = ["P", "L", "N", "S", "G", "B", "R", "+P", "+S", "+B", "+R"]
    def_pool = ["p", "l", "n", "s", "g", "b", "r"]

    for _ in range(rng.randint(3, 7)):
        r = rng.randint(0, 5)
        c = rng.randint(3, 8)
        if (r, c) in used:
            continue
        pc = rng.choice(atk_pool if rng.random() < 0.6 else def_pool)
        base = pc.replace("+", "").upper()
        if counts[base] >= TOTAL_CAPS[base] - 1:
            continue
        if pc in ("P", "L") and r == 0:
            continue
        if pc == "N" and r <= 1:
            continue
        if pc in ("p", "l") and r == 8:
            continue
        if pc == "n" and r >= 7:
            continue
        if pc == "P" and any(board[rr][c] == "P" for rr in range(9)):
            continue
        if pc == "p" and any(board[rr][c] == "p" for rr in range(9)):
            continue
        board[r][c] = pc
        used.add((r, c))
        counts[base] += 1

    b_lo: Dict[str, int] = {}
    b_hi: Dict[str, int] = {}
    w_exp: Dict[str, int] = {}
    added_any = False
    for ch in PIECE_CHARS:
        avail = TOTAL_CAPS[ch] - counts[ch]
        if avail <= 0:
            continue
        if white_hand_pol == "explicit" and avail >= 1 and rng.random() < 0.35:
            w_exp[ch] = 1
            avail -= 1
        lo = 1 if (avail >= 1 and rng.random() < 0.30) else 0
        hi = lo
        if avail - lo >= 1 and rng.random() < 0.45:
            hi = lo + 1
            added_any = True
        if lo > 0:
            b_lo[ch] = lo
        if hi > 0:
            b_hi[ch] = hi
    if not added_any:
        # Force add P or G if available
        for ch in ("P", "G", "S", "L"):
            avail = TOTAL_CAPS[ch] - counts[ch] - w_exp.get(ch, 0) - b_lo.get(ch, 0)
            if avail >= 1:
                b_hi[ch] = b_lo.get(ch, 0) + 1
                added_any = True
                break
    if not added_any:
        return None

    side = "w" if want_and else "b"
    s_lo = build_sfen(board, side, b_lo, w_exp if white_hand_pol == "explicit" else {})
    s_hi = build_sfen(board, side, b_hi, w_exp if white_hand_pol == "explicit" else {})
    try:
        p_lo = parse_sfen_strict(s_lo, white_hand_policy=white_hand_pol)
        p_hi = parse_sfen_strict(s_hi, white_hand_policy=white_hand_pol)
    except Exception:
        return None

    if want_and:
        if not in_check(p_lo, "w") or not in_check(p_hi, "w"):
            return None
    else:
        if in_check(p_lo, "w") or in_check(p_hi, "w"):
            return None
    return s_lo, s_hi


def run_oracle(sfen: str, max_plies: int, rep_key: str, white_hand: str, def_uchi: str, prefix_moves: str = "") -> Dict[str, Any]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--max-nodes", "200000",
        "--rep-key", rep_key,
        "--white-hand", white_hand,
        "--def-uchifuzume", def_uchi,
    ]
    if prefix_moves:
        cmd.extend(["--prefix-moves", prefix_moves])
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def main() -> int:
    rng = random.Random(20261215)

    # Experiment A: 1-step move-set monotonicity across 400 pairs (single/dual king x remaining/explicit x forbid/allow)
    exp_a_checked = 0
    exp_a_violations: List[Dict[str, Any]] = []

    # Include explicit uchifuzume & defender-uchifuzume crafted pairs first
    crafted_pairs = [
        # Single-king uchifuzume pair (b P vs b 2P / PG, remaining)
        ("6lkl/9/7G1/9/9/9/9/9/9 b P 1", "6lkl/9/7G1/9/9/9/9/9/9 b PG 1", "b", "remaining", "forbid"),
        ("6lkl/9/7G1/9/9/9/9/9/9 b P 1", "6lkl/9/7G1/9/9/9/9/9/9 b 2P 1", "b", "remaining", "forbid"),
        # Dual-king defender-uchifuzume pair (w p vs w p with extra Black hand G/P, explicit & remaining)
        ("3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w p 1", "3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w Gp 1", "w", "explicit", "forbid"),
        ("3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w p 1", "3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w Pp 1", "w", "explicit", "forbid"),
        ("3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w - 1", "3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w P 1", "w", "remaining", "forbid"),
        ("3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w - 1", "3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w G 1", "w", "remaining", "allow"),
    ]
    for s_lo, s_hi, side, wh, du in crafted_pairs:
        p_lo = parse_sfen_strict(s_lo, white_hand_policy=wh)
        p_hi = parse_sfen_strict(s_hi, white_hand_policy=wh)
        if side == "b":
            m_lo = set(legal_tsume_checks(p_lo, du))
            m_hi = set(legal_tsume_checks(p_hi, du))
            ok = m_lo.issubset(m_hi)
        else:
            m_lo = set(legal_tsume_evasions(p_lo, du))
            m_hi = set(legal_tsume_evasions(p_hi, du))
            ok = m_hi.issubset(m_lo)
        exp_a_checked += 1
        if not ok:
            exp_a_violations.append({"s_lo": s_lo, "s_hi": s_hi, "side": side, "wh": wh, "du": du})

    for dual_king in (False, True):
        for wh in ("remaining", "explicit"):
            for want_and in (False, True):
                got = 0
                attempts = 0
                while got < 50 and attempts < 4000:
                    attempts += 1
                    pair = gen_random_pair(rng, dual_king=dual_king, want_and=want_and, white_hand_pol=wh)
                    if pair is None:
                        continue
                    s_lo, s_hi = pair
                    p_lo = parse_sfen_strict(s_lo, white_hand_policy=wh)
                    p_hi = parse_sfen_strict(s_hi, white_hand_policy=wh)
                    for du in ("forbid", "allow"):
                        if not want_and:
                            m_lo = set(legal_tsume_checks(p_lo, du))
                            m_hi = set(legal_tsume_checks(p_hi, du))
                            ok = m_lo.issubset(m_hi)
                        else:
                            m_lo = set(legal_tsume_evasions(p_lo, du))
                            m_hi = set(legal_tsume_evasions(p_hi, du))
                            ok = m_hi.issubset(m_lo)
                        exp_a_checked += 1
                        if not ok:
                            exp_a_violations.append({
                                "dual_king": dual_king, "wh": wh, "want_and": want_and, "du": du,
                                "s_lo": s_lo, "s_hi": s_hi,
                            })
                    got += 1

    # Experiment B: Empty-history root `exact` vs `inferior_hand` across 120 positions
    exp_b_cases: List[Dict[str, Any]] = []
    exp_b_mate_discrepancies: List[Dict[str, Any]] = []
    exp_b_nomate_upgrades = 0  # cases where inferior_hand upgraded BOUNDED_NO_MATE -> UNBOUNDED_NO_MATE

    seed_sfens = [
        ("7kl/9/7G1/9/9/9/9/9/9 b RP 1", "remaining", "forbid", 3),
        ("7k1/9/9/8R/9/9/9/9/9 b G 1", "remaining", "forbid", 5),
        ("6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1", "remaining", "forbid", 5),
        ("7sk/9/7PP/9/9/9/9/9/9 b R2G 1", "remaining", "forbid", 3),
        ("4k4/9/4P4/9/9/9/9/9/4K4 b GP 1", "remaining", "forbid", 3),
        ("r7k/9/8G/9/9/9/9/G8/K8 b G 1", "remaining", "forbid", 3),
        ("7kl/9/7G1/9/9/9/9/9/4K4 b RP 1", "remaining", "forbid", 3),
        ("7kl/9/7G1/9/9/9/9/9/4K4 b RP 1", "explicit", "forbid", 3),
        ("6lkl/9/7G1/9/9/9/9/9/4K4 b P 1", "remaining", "forbid", 3),
        ("6lkl/9/7G1/9/9/9/9/9/4K4 b PG 1", "remaining", "allow", 3),
    ]
    # Add 110 random small positions (55 single-king + 55 dual-king)
    for dual_king in (False, True):
        added = 0
        attempts = 0
        while added < 55 and attempts < 5000:
            attempts += 1
            wh = "remaining" if (added % 2 == 0) else "explicit"
            du = "forbid" if (added % 3 != 0) else "allow"
            pair = gen_random_pair(rng, dual_king=dual_king, want_and=False, white_hand_pol=wh)
            if pair is None:
                continue
            seed_sfens.append((pair[1], wh, du, 3))
            added += 1

    for sfen, wh, du, mp in seed_sfens:
        r_ex = run_oracle(sfen, mp, "exact", wh, du)
        r_in = run_oracle(sfen, mp, "inferior_hand", wh, du)
        if r_ex["verdict"] == "UNKNOWN" or r_in["verdict"] == "UNKNOWN":
            continue
        ex_mate = (r_ex["verdict"] == "MATE")
        in_mate = (r_in["verdict"] == "MATE")
        if ex_mate != in_mate or (ex_mate and r_ex["plies"] != r_in["plies"]):
            exp_b_mate_discrepancies.append({
                "sfen": sfen, "wh": wh, "du": du, "max_plies": mp,
                "exact": {"verdict": r_ex["verdict"], "plies": r_ex["plies"]},
                "inferior_hand": {"verdict": r_in["verdict"], "plies": r_in["plies"]},
            })
        if r_ex["verdict"] == "BOUNDED_NO_MATE" and r_in["verdict"] == "UNBOUNDED_NO_MATE":
            exp_b_nomate_upgrades += 1
        exp_b_cases.append({
            "sfen": sfen, "wh": wh, "du": du, "max_plies": mp,
            "exact_verdict": r_ex["verdict"], "exact_plies": r_ex["plies"],
            "inf_verdict": r_in["verdict"], "inf_plies": r_in["plies"],
        })

    # Experiment C: Non-empty history unsoundness counterexamples (single-king & dual-king)
    # Construct legal 2-ply prefix where Black drops a Gold on a distant square and White moves king/captures it,
    # returning to the exact same board & side with strictly fewer Black hand pieces -> 1-ply mate lost under inferior_hand!
    # Simpler exact legal 4-ply prefix:
    # Start: "4k4/9/4G4/9/9/9/9/9/9 b 2G 1"
    #   1. Black drops G*6b (not check, legal general prefix move) -> White king? No, White captures G*6b? No, 5a king captures 6b!
    #   1. G*6b  2. 5a6b  3. ... wait, 5a6b moves White king to 6b.
    #   Better: 1. G*5b? That's check! Put Black Gold in hand (2G), White Rook at 9c:
    #   Start: "4k4/9/r3G4/9/9/9/9/9/9 b 2G 1"
    #   1. G*8c (Black drops Gold at 8c, legal general move) -> 2. 9c8c (White Rook captures 8c Gold)
    #   3. ... wait, Rook is now at 8c. Next: 3. G*9c (no, needs 3G) -> 4. 8c9c!
    #   Start with 3G in hand:
    #   1. G*8c, 2. 9c8c, 3. G*9c, 4. 8c9c -> Exact same board & side ("4k4/9/r3G4/9/9/9/9/9/9 b G 1"),
    #   Black hand dropped from 3G -> 1G, AND G*5b is an immediate 1-ply mate!
    nonempty_probes = [
        {
            "id": "C01_single_king_remaining",
            "sfen": "4k4/9/r3G4/9/9/9/9/9/9 b 3G 1",
            "prefix": "G*8c 9c8c G*9c 8c9c",
            "wh": "remaining",
            "du": "forbid",
        },
        {
            "id": "C02_single_king_explicit",
            "sfen": "4k4/9/r3G4/9/9/9/9/9/9 b 3G 1",
            "prefix": "G*8c 9c8c G*9c 8c9c",
            "wh": "explicit",
            "du": "forbid",
        },
        {
            "id": "C03_dual_king_remaining",
            "sfen": "4k4/9/r3G4/9/9/9/9/9/4K4 b 3G 1",
            "prefix": "G*8c 9c8c G*9c 8c9c",
            "wh": "remaining",
            "du": "forbid",
        },
        {
            "id": "C04_dual_king_explicit_allow",
            "sfen": "4k4/9/r3G4/9/9/9/9/9/4K4 b 3G 1",
            "prefix": "G*8c 9c8c G*9c 8c9c",
            "wh": "explicit",
            "du": "allow",
        },
    ]
    exp_c_results: List[Dict[str, Any]] = []
    for np in nonempty_probes:
        r_ex = run_oracle(np["sfen"], 1, "exact", np["wh"], np["du"], prefix_moves=np["prefix"])
        r_in = run_oracle(np["sfen"], 1, "inferior_hand", np["wh"], np["du"], prefix_moves=np["prefix"])
        exp_c_results.append({
            "id": np["id"],
            "sfen": np["sfen"],
            "prefix": np["prefix"],
            "wh": np["wh"],
            "du": np["du"],
            "exact": {"verdict": r_ex["verdict"], "plies": r_ex["plies"]},
            "inferior_hand": {"verdict": r_in["verdict"], "plies": r_in["plies"], "rep_leaves": r_in["stats"]["rep_leaves"]},
            "false_nomate_confirmed": (r_ex["verdict"] == "MATE" and r_in["verdict"] == "UNBOUNDED_NO_MATE"),
        })

    # Proof-use separation check: emit an inferior_hand certificate for C01, then verify that
    # `cert_checker.py` under `exact` policy REJECTS it!
    p_cert = subprocess.run(
        [
            str(ORACLE_BIN),
            "--sfen", nonempty_probes[0]["sfen"],
            "--prefix-moves", nonempty_probes[0]["prefix"],
            "--max-plies", "1",
            "--rep-key", "inferior_hand",
            "--emit-cert", "-",
        ],
        capture_output=True,
        text=True,
        check=True,
    )
    inf_cert = json.loads(p_cert.stdout)
    # Try smuggling it as an `exact` certificate
    smuggled = json.loads(json.dumps(inf_cert))
    smuggled["policy"]["rep_key"] = "exact"
    smuggled_ok, smuggled_info = cert_checker.verify_certificate(smuggled)

    summary = {
        "exp_a_monotonicity_checks": exp_a_checked,
        "exp_a_violations": len(exp_a_violations),
        "exp_b_empty_history_positions": len(exp_b_cases),
        "exp_b_mate_discrepancies": len(exp_b_mate_discrepancies),
        "exp_b_bounded_to_unbounded_upgrades": exp_b_nomate_upgrades,
        "exp_c_nonempty_history_counterexamples_confirmed": sum(1 for r in exp_c_results if r["false_nomate_confirmed"]),
        "exp_c_nonempty_history_total": len(exp_c_results),
        "proof_use_smuggle_rejected_by_exact_checker": (not smuggled_ok),
        "proof_use_smuggle_error": smuggled_info.get("error", ""),
    }

    out = {
        "summary": summary,
        "exp_a_violations_detail": exp_a_violations,
        "exp_b_mate_discrepancies_detail": exp_b_mate_discrepancies,
        "exp_c_nonempty_history_counterexamples": exp_c_results,
    }
    out_path = ORACLE_ROOT / "results" / "inferior_hand_research.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("=== TASK-15 inferior_hand General Soundness Research ===")
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    print(f"Saved: {out_path}")

    ok = (
        len(exp_a_violations) == 0
        and len(exp_b_mate_discrepancies) == 0
        and summary["exp_c_nonempty_history_counterexamples_confirmed"] == len(exp_c_results)
        and summary["proof_use_smuggle_rejected_by_exact_checker"]
    )
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
