#!/usr/bin/env python3
"""
Task 2: GHI & Repetition Semantics Research Harness.

Experiments:
  G1: Same 9x9 legal position Q with opposite verdicts (MATE vs UNBOUNDED_NO_MATE)
      depending on ancestor history.
  G2: Concrete 9x9 legal SFEN + legal 4-ply move sequence demonstrating exact vs
      inferior_hand divergence at subposition P_4 (board+side identical, H_4 < H_0).
  G3: Concrete 9x9 legal SFEN + legal 4-ply cycle demonstrating ContractB vs ContractA,
      rep_threshold 2 vs 4, and terminal_order rep_first vs bound_first.
  G4: Single-root GHI: from one root P_0, two distinct legal paths reach the same
      subposition Q with opposite verdicts (MATE vs UNBOUNDED_NO_MATE).
  G5: OPEN-01 systematic search over small 9x9 cycle-prone positions for any
      UNBOUNDED_NO_MATE whose proof tree requires history-dependent AND choices
      (non-reducible to a positional strategy).
"""

import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Set, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
VERIFIER_DIR = ROOT_DIR / "verifier"
sys.path.insert(0, str(VERIFIER_DIR))

from cert_checker import verify_certificate  # noqa: E402
from independent_shogi import (  # noqa: E402
    apply_usi_unchecked,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)


def run_oracle(sfen: str, max_plies: int, extra: List[str] = None, emit_cert: bool = False) -> Dict[str, Any]:
    cmd = [str(ORACLE_BIN), "--sfen", sfen, "--max-plies", str(max_plies)]
    if extra:
        cmd.extend(extra)
    if emit_cert:
        cmd.extend(["--emit-cert", "-"])
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def analyze_cert_positionality(cert: Dict[str, Any]) -> Dict[str, Any]:
    """
    Walk a verified UNBOUNDED_NO_MATE_PROOF tree and inspect whether any AND node
    ExactKey is assigned >1 distinct escaping move across different paths.
    """
    pol = cert["policy"]
    pos = parse_sfen_strict(cert["initial_sfen"], white_hand_policy=pol["white_hand"])
    for mv in cert.get("prefix_moves", []):
        pos = apply_usi_unchecked(pos, mv)

    and_choices: Dict[Tuple, Set[str]] = {}
    rep_count = 0

    def walk(node: Dict[str, Any], cur_pos):
        nonlocal rep_count
        kind = node["kind"]
        if kind == "REPETITION":
            rep_count += 1
        elif kind == "AND_CHOICE":
            k = cur_pos.exact_key()
            mv = node["move"]
            and_choices.setdefault(k, set()).add(mv)
            walk(node["child"], apply_usi_unchecked(cur_pos, mv))
        elif kind == "OR_ALL":
            for br in node["branches"]:
                walk(br["child"], apply_usi_unchecked(cur_pos, br["move"]))

    walk(cert["root"], pos)
    multi_choice_states = sum(1 for s in and_choices.values() if len(s) > 1)
    return {
        "distinct_and_states": len(and_choices),
        "multi_choice_and_states": multi_choice_states,
        "rep_leaves": rep_count,
    }


def main():
    results: Dict[str, Any] = {}

    # ------------------------------------------------------------------
    # G1: Same legal position Q -> MATE (empty history) vs UNBOUNDED_NO_MATE (with cycle history)
    # ------------------------------------------------------------------
    # P0: White king 5a, White rook 6b, Black gold 5c, Black hand 2G?
    # Better: P0 = "3lkl3/3p1p3/9/4R4/9/9/9/9/9" -> no, initial check.
    # Use a 4-ply exact cycle returning to Q where Q has a 1-ply mate!
    # Q: White king 5e, Black gold 5g, Black rook 6f, Black hand G:
    # Actually: Q = "3p1p3/3pkp3/9/4G4/3R5/9/9/9/9 b G 1" -> wait: let's use simple rook shuffle!
    # Q = "4k4/9/4G4/3R5/9/9/9/9/9 b G 1":
    #   Wait: 4k4/9/4G4/3R5 -> 6d Rook moves 6d5d? No, 5c Gold blocks 5d.
    #   Put 6b Rook: Q = "4k4/3R5/4G4/9/9/9/9/9/9 b G 1":
    #   1. 6b6a (checks 5a!) -> 2. 5a4a (king moves right) -> Wait: 4a is safe.
    #   3. 6a5a? No, 5a4a -> 6a6b doesn't check 4a.
    #   Use Rook on 6f + King on 5e + Black Gold in hand + Black Gold on 5g + White pieces surrounding 5e?
    #   Even simpler! King at 5e, White pawns at 4d, 5d, 6d (blocks north), Black Gold at 5g (covers 4f,5f,6f),
    #   Black Rook at 6f? No, 5g Gold doesn't block 6f.
    #   Wait: from Q = "9/9/9/3ppp3/4k4/3R5/4G4/9/9 b G 1":
    #     - G*5f is MATE in 1? Wait: 5e King can move to 6e or 4e! Put White Pawns at 6e and 4e? No, nifu on 6/4!
    #     - Put White Lances at 6e, 4e (rank e: 3lkl3)! Wait: White Lance at 6e attacks 6f (captures 6f Rook!).
    #     - Put White Bishops at 6e, 4e (diagonal only! Don't attack 6f or 5f!) -> wait, 6e Bishop attacks 5f!
    #     - Put White Knights at 6e, 4e (attack 7g,5g,3g — don't attack 6f, 5f, 4f!)!
    #     - Wait: if 6e is occupied, can 5e King move to 6e for the 4-ply cycle? No!
    #     - Instead, let 5e King move to 6e in the cycle, and let `G*5f` NOT be mate, wait — we want Q to be MATE(1) OR MATE(3)!
    #     - Look at Q = "9/9/9/3ppp3/4k4/3R5/4G4/9/9 b 2G 1":
    #       From Q directly: is Q a mate? Let's check with a clean 4-ply cycle + mate in 1!
    #       Q = "4k4/9/4G4/9/9/9/9/9/9 b G 1" is MATE(1) (`G*5b`).
    #       Can we reach Q via a legal 4-ply check cycle starting from Q itself?
    #       1. Black moves `5c5b` (checks `5a`! Wait: `5c` Gold moves to `5b`, NOT `G*5b`!).
    #       2. White moves `5a4b` (Wait: `5b` Gold attacks `4b`! White moves `5a4a`!).
    #       3. Black moves `5b5a`? No, `5b4b` (checks `4a`!).
    #       4. White moves `4a5a` (returns to `5a`!).
    #       5. Black moves `4b5b` (checks `5a`!). No, we need Gold back on `5c`!
    #       Use Rook on `6c` + Gold on `5c` (`4k4/9/3RG4/9/9/9/9/9/9 b G 1`):
    #       1. `6c6a` (checks `5a`!) -> 2. `5a4a` -> 3. `6a6c`? Doesn't check `4a`.
    #       Use **Dragon** or **Rook** on `6b` with King on `5a`, Gold on `5c`, Hand `G`:
    #       1. `6b6a` (checks `5a`!) -> 2. `5a4b`? (`5c` Gold covers `4b`! So `5a4a`!)
    #       Even cleaner: `Q = "3lkl3/9/4G4/3R5/9/9/9/9/9 b G 1"`? No, `6d` Rook can't check `5a`.
    #       **SUPER CLEAN**: `Q = "9/9/9/9/4k4/3R5/4G4/9/9 b 2G 1"`? Let's check with `Q = "9/9/9/4n4/3nk4/3R5/4G4/9/9 b G 1"`?
    #       Wait: in `9/9/9/9/4k4/3R5/9/9/9 b - 1`, we ALREADY proved in O06 that `6f5f 5e6e 5f6f 6e5e` is a legal 4-ply cycle back to Q!
    #       Just surround `5e` and `6e` except for `5e<->6e`, and give Black `G` in hand so `G*5f` (or `G*5d`) is mate in 1 when NOT a repetition!
    #       Check: `9/9/9/3lpl3/3nk4/3R5/4G4/9/9`? No, `6e` must be EMPTY for `5e6e`!
    #       So surround `5e` on `4d,5d,6d,4e,4f` and `6e` on `7d,7e,7f`, leaving `5e<->6e` open, and put Black Gold at `5g` + `6g` (covering `5f, 6f`), and `G` in hand -> `G*5f` doesn't cover `6e`? Wait: Black Gold at `5f` covers `6e, 5e, 4e, 6f, 4f, 5g`!! YES! `G*5f` covers BOTH `5e` AND `6e`!
    #       So `G*5f` IS MATE IN 1!!
    #       Let's verify `Q_g1 = "9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1"`:
    #         - `5e`=k, `4e`=n (blocks 4e; white knight at 4e attacks 5g, 3g — NOT 5f!),
    #         - `6d,5d,4d`=l (white lances attack south: wait, `6d` lance attacks `6e`, `5d` lance attacks `5e` friendly, `4d` lance attacks `4e` friendly — `6d` lance does NOT attack `5f`!),
    #         - `6f`=R (attacks `6e`? Wait: `6f` Rook already attacks `6e`! So `5e6e` is illegal if `6f` Rook is on `6f`! That's why in O06, Black moved `6f5f` first, unblocking `6e`!).
    #         - Check `6f5f` -> `5e6e` -> `5f6f` -> `6e5e`:
    #           - After `6f5f`: `5f` Rook checks `5e`, `6e` is empty & unattacked (`5g` Gold doesn't attack `6e`) -> `5e6e` is LEGAL!
    #           - After `5f6f`: `6f` Rook checks `6e`, `5e` is empty & unattacked -> `6e5e` is LEGAL!
    #           - Back to EXACT `Q_g1`!!
    #         - And at `Q_g1` directly (empty history): Black drops `G*5f` (defended by `5g` Gold AND `6f` Rook! Covers `6e, 5e, 4e, 6f, 4f`, while `6d,5d,4d` are lances, `4e` is knight -> **MATE in 1**!).
    #         -Wait: can `4d` Lance capture `4e`? No, `4e` is friendly. Can `5d` Lance capture `5f`? `5e` King is in the way! Can `6d` Lance capture `5f`? No!
    #         - Can `5e` King move to `4f`? `5g` Gold covers `4f`!
    #         - **THAT'S A 100% LEGAL 9x9 SFEN WITH A 4-PLY EXACT CYCLE BACK TO ITSELF AND A 1-PLY MATE!!**
    sfen_g1 = "9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1"
    cycle_g1 = "6f5f 5e6e 5f6f 6e5e"
    g1_empty = run_oracle(sfen_g1, 3, emit_cert=True)
    g1_empty_ok, g1_empty_v = verify_certificate(g1_empty)
    g1_hist = run_oracle(sfen_g1, 3, ["--prefix-moves", cycle_g1], emit_cert=True)
    g1_hist_ok, g1_hist_v = verify_certificate(g1_hist)
    results["G1_same_pos_history_flip"] = {
        "sfen": sfen_g1,
        "prefix_cycle": cycle_g1,
        "empty_history": {
            "verdict": g1_empty["claimed_verdict"],
            "plies": g1_empty["claimed_plies"],
            "cert_valid": g1_empty_ok,
        },
        "after_4ply_cycle": {
            "verdict": g1_hist["claimed_verdict"],
            "path_dependent": g1_hist["claimed_path_dependent"],
            "cert_valid": g1_hist_ok,
        },
    }

    # ------------------------------------------------------------------
    # G2: Concrete 9x9 legal SFEN + legal 4-ply sequence for exact vs inferior_hand
    # ------------------------------------------------------------------
    # P0: 3nkn3/3g5/4G4/9/9/9/9/9/9 b 3G 1
    #   5a=k, 6a=n, 4a=n (knights do not attack 4b/5b/6b), 6b=g, 5c=G, hand=3G.
    # Legal 4-ply sequence:
    #   1. G*5b (check) -> 2. 6b5b (white gold takes 5b)
    #   3. G*6b (check) -> 4. 5b6b (white gold takes 6b, returns to 6b!)
    # Resulting position P4 has IDENTICAL board & side to P0, with hand=1G (< 3G)!
    # At P4: G*4b is a 1-ply forced MATE under exact, whereas inferior_hand immediately
    # classifies P4 as UNBOUNDED_NO_MATE (REPETITION) because H(P4)=1G < H(P0)=3G.
    # At root P0: both policies agree on MATE in 1 (via G*4b).
    sfen_g2 = "3nkn3/3g5/4+P4/9/9/9/9/9/9 b 3G 1"
    seq_g2 = "G*5b 6b5b G*6b 5b6b"
    g2_exact = run_oracle(sfen_g2, 3, ["--prefix-moves", seq_g2, "--rep-key", "exact"], emit_cert=True)
    g2_exact_ok, _ = verify_certificate(g2_exact)
    g2_inf = run_oracle(sfen_g2, 3, ["--prefix-moves", seq_g2, "--rep-key", "inferior_hand"], emit_cert=True)
    g2_inf_ok, _ = verify_certificate(g2_inf)
    # Also check from P0 directly (no prefix) under both policies
    g2_root_exact = run_oracle(sfen_g2, 3, ["--rep-key", "exact"])
    g2_root_inf = run_oracle(sfen_g2, 3, ["--rep-key", "inferior_hand"])
    results["G2_exact_vs_inferior_hand"] = {
        "sfen": sfen_g2,
        "legal_4ply_seq": seq_g2,
        "at_P4_exact": {
            "verdict": g2_exact["claimed_verdict"],
            "plies": g2_exact["claimed_plies"],
            "cert_valid": g2_exact_ok,
        },
        "at_P4_inferior_hand": {
            "verdict": g2_inf["claimed_verdict"],
            "path_dependent": g2_inf["claimed_path_dependent"],
            "cert_valid": g2_inf_ok,
        },
        "at_P0_root_exact": {"verdict": g2_root_exact["verdict"], "plies": g2_root_exact["plies"]},
        "at_P0_root_inferior_hand": {"verdict": g2_root_inf["verdict"], "plies": g2_root_inf["plies"]},
    }

    # ------------------------------------------------------------------
    # G3: ContractB vs ContractA, rep_threshold 2 vs 4, terminal_order rep_first vs bound_first
    #     All tested on G1's legal 4-ply cycle!
    # ------------------------------------------------------------------
    g3_matrix = {}
    configs = [
        ("contract_b_t2_rep_first_d1", ["--prefix-moves", cycle_g1, "--history-contract", "b", "--rep-threshold", "2", "--terminal-order", "rep_first"], 1),
        ("contract_a_t2_rep_first_d1", ["--prefix-moves", cycle_g1, "--history-contract", "a", "--rep-threshold", "2", "--terminal-order", "rep_first"], 1),
        ("contract_b_t4_rep_first_d1", ["--prefix-moves", cycle_g1, "--history-contract", "b", "--rep-threshold", "4", "--terminal-order", "rep_first"], 1),
        ("contract_b_t2_rep_first_d0", ["--prefix-moves", cycle_g1, "--history-contract", "b", "--rep-threshold", "2", "--terminal-order", "rep_first"], 0),
        ("contract_b_t2_bound_first_d0", ["--prefix-moves", cycle_g1, "--history-contract", "b", "--rep-threshold", "2", "--terminal-order", "bound_first"], 0),
    ]
    for label, flags, mp in configs:
        c = run_oracle(sfen_g1, mp, flags, emit_cert=True)
        ok, vinfo = verify_certificate(c)
        g3_matrix[label] = {
            "verdict": c["claimed_verdict"],
            "plies": c["claimed_plies"],
            "path_dependent": c["claimed_path_dependent"],
            "cert_kind": c["cert_kind"],
            "cert_valid": ok,
        }
    results["G3_policy_divergence_matrix"] = g3_matrix

    # ------------------------------------------------------------------
    # G4: Single-root dual-path GHI (from ONE root P0, two legal paths reach same Q
    #     with opposite verdicts: path1 -> MATE(1), path2 -> UNBOUNDED_NO_MATE)
    # ------------------------------------------------------------------
    sfen_g4_root = "9/9/9/3lll3/4kn3/2R6/4G4/9/9 b G 1"
    path1 = "7f5f 5e6e 5f6f 6e5e"
    path2 = "7f5f 5e6e 5f6f 6e5e 6f5f 5e6e 5f6f 6e5e"
    g4_p1 = run_oracle(sfen_g4_root, 1, ["--prefix-moves", path1], emit_cert=True)
    g4_p1_ok, _ = verify_certificate(g4_p1)
    g4_p2 = run_oracle(sfen_g4_root, 1, ["--prefix-moves", path2], emit_cert=True)
    g4_p2_ok, _ = verify_certificate(g4_p2)
    results["G4_single_root_dual_path_ghi"] = {
        "root_sfen": sfen_g4_root,
        "path1_to_Q": path1,
        "path1_verdict": g4_p1["claimed_verdict"],
        "path1_plies": g4_p1["claimed_plies"],
        "path1_cert_valid": g4_p1_ok,
        "path2_to_Q": path2,
        "path2_verdict": g4_p2["claimed_verdict"],
        "path2_path_dependent": g4_p2["claimed_path_dependent"],
        "path2_cert_valid": g4_p2_ok,
    }

    # ------------------------------------------------------------------
    # G5: Systematic search for OPEN-01 (non-reducible history-dependent UNBOUNDED_NO_MATE)
    #     Combine 28 hand-crafted cycle-prone boxes + 200 fixed-seed randomized tight
    #     3x3/4x3 corner/corridor 9x9 legal positions at max_plies=7.
    #     For every UNBOUNDED_NO_MATE_PROOF, verify certificate independently and check
    #     whether any AND ExactKey requires >1 distinct escaping move across branches.
    # ------------------------------------------------------------------
    import random

    rng = random.Random(20261215)
    g5_candidates = [
        "9/9/9/3lll3/3nkn3/3R5/9/9/9 b - 1",
        "9/9/9/3lll3/4kn3/3R5/9/9/9 b - 1",
        "9/9/9/3lll3/4kn3/3R5/9/9/9 b P 1",
        "9/9/9/3lll3/4kn3/3R5/9/9/9 b G 1",
        "9/9/9/3lll3/4kn3/3R5/9/9/9 b S 1",
        "8k/6p2/7Gp/9/9/9/9/9/9 b - 1",
        "7lk/6p2/7Gp/9/9/9/9/9/9 b - 1",
        "7lk/6p2/7Sp/9/9/9/9/9/9 b - 1",
        "7lk/6p2/7Bp/9/9/9/9/9/9 b - 1",
        "7lk/6p2/7Rp/9/9/9/9/9/9 b - 1",
        "6plk/6p2/7Gp/9/9/9/9/9/9 b - 1",
        "6gkl/9/6G2/9/9/9/9/9/9 b - 1",
        "6gkl/9/6S2/9/9/9/9/9/9 b - 1",
        "6gkl/9/7G1/9/9/9/9/9/9 b - 1",
        "6gkl/9/7S1/9/9/9/9/9/9 b - 1",
        "6gkl/9/7B1/9/9/9/9/9/9 b - 1",
        "6lkl/9/7G1/9/9/9/9/9/9 b - 1",
        "6lkl/9/7S1/9/9/9/9/9/9 b - 1",
        "6lkl/9/7B1/9/9/9/9/9/9 b - 1",
        "6lkl/6p1p/7G1/9/9/9/9/9/9 b - 1",
        "6lkl/6p1p/7S1/9/9/9/9/9/9 b - 1",
        "6lkl/6p1p/7G1/9/9/9/9/9/9 b P 1",
        "6lkl/6p1p/7S1/9/9/9/9/9/9 b P 1",
        "3lkl3/3p1p3/4G4/9/9/9/9/9/9 b - 1",
        "3lkl3/3p1p3/4S4/9/9/9/9/9/9 b - 1",
        "3lkl3/3p1p3/4B4/9/9/9/9/9/9 b - 1",
        "3lkl3/3p1p3/3G1G3/9/9/9/9/9/9 b - 1",
        "3lkl3/3p1p3/3S1S3/9/9/9/9/9/9 b - 1",
    ]
    # Generate 200 randomized cycle-prone tight 3x3 corner/edge boxes (files 1..4, ranks 1..3)
    att_pool = ["R", "+R", "B", "+B", "G", "S", "+S", "+N", "+P"]
    def_pool = ["p", "l", "n", "s", "g"]
    hand_pool = ["-", "-", "-", "P", "S", "G", "N", "L"]
    attempts = 0
    gen_added = 0
    seen_sfens = set(g5_candidates)
    while gen_added < 200 and attempts < 5000:
        attempts += 1
        board = {}
        kf = rng.choice([1, 2, 3])
        kr = rng.choice([1, 2])
        board[(kf, kr)] = "k"
        # Place 1-2 attacker pieces near the king
        n_att = rng.choice([1, 2])
        for _ in range(n_att):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(att_pool)
        # Place 1-3 defender blockers near the king
        n_def = rng.randint(1, 3)
        for _ in range(n_def):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(def_pool)
        # Build SFEN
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
        sfen = f"{'/'.join(rows)} b {rng.choice(hand_pool)} 1"
        if sfen in seen_sfens:
            continue
        try:
            pos = parse_sfen_strict(sfen)
        except ValueError:
            continue
        # Only keep positions where black is not already giving check and has >=1 legal check
        from independent_shogi import in_check
        if in_check(pos, "w"):
            continue
        if not legal_tsume_checks(pos):
            continue
        seen_sfens.add(sfen)
        g5_candidates.append(sfen)
        gen_added += 1

    g5_stats = {
        "searched_positions": 0,
        "curated_boxes": 28,
        "randomized_boxes": gen_added,
        "verdict_counts": {},
        "unbounded_nomate_found": 0,
        "path_dependent_unbounded_nomate": 0,
        "certs_verified": 0,
        "multi_choice_and_counterexamples": [],
        "max_plies": 7,
        "max_nodes_per_pos": 200000,
    }
    for sfen in g5_candidates:
        try:
            parse_sfen_strict(sfen)
        except ValueError:
            continue
        g5_stats["searched_positions"] += 1
        c = run_oracle(sfen, 7, ["--max-nodes", "200000"], emit_cert=True)
        v = c["claimed_verdict"]
        g5_stats["verdict_counts"][v] = g5_stats["verdict_counts"].get(v, 0) + 1
        if c["cert_kind"] == "UNBOUNDED_NO_MATE_PROOF":
            ok, vinfo = verify_certificate(c)
            assert ok, f"Cert verification failed on {sfen}: {vinfo}"
            g5_stats["certs_verified"] += 1
            g5_stats["unbounded_nomate_found"] += 1
            if vinfo["verified_path_dependent"]:
                g5_stats["path_dependent_unbounded_nomate"] += 1
            an = analyze_cert_positionality(c)
            if an["multi_choice_and_states"] > 0:
                g5_stats["multi_choice_and_counterexamples"].append({"sfen": sfen, **an})

    results["G5_open01_search"] = g5_stats

    out_path = ROOT_DIR / "results" / "ghi_research.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(results, f, indent=2, ensure_ascii=False)

    print(json.dumps(results, indent=2, ensure_ascii=False))

    # Assertions verifying our constructed experiments succeeded
    assert results["G1_same_pos_history_flip"]["empty_history"]["verdict"] == "MATE"
    assert results["G1_same_pos_history_flip"]["empty_history"]["cert_valid"]
    assert results["G1_same_pos_history_flip"]["after_4ply_cycle"]["verdict"] == "UNBOUNDED_NO_MATE"
    assert results["G1_same_pos_history_flip"]["after_4ply_cycle"]["cert_valid"]

    assert results["G2_exact_vs_inferior_hand"]["at_P4_exact"]["verdict"] == "MATE"
    assert results["G2_exact_vs_inferior_hand"]["at_P4_exact"]["cert_valid"]
    assert results["G2_exact_vs_inferior_hand"]["at_P4_inferior_hand"]["verdict"] == "UNBOUNDED_NO_MATE"
    assert results["G2_exact_vs_inferior_hand"]["at_P4_inferior_hand"]["cert_valid"]

    assert results["G3_policy_divergence_matrix"]["contract_b_t2_rep_first_d1"]["verdict"] == "UNBOUNDED_NO_MATE"
    assert results["G3_policy_divergence_matrix"]["contract_a_t2_rep_first_d1"]["verdict"] == "MATE"
    assert results["G3_policy_divergence_matrix"]["contract_b_t4_rep_first_d1"]["verdict"] == "MATE"
    assert results["G3_policy_divergence_matrix"]["contract_b_t2_rep_first_d0"]["verdict"] == "UNBOUNDED_NO_MATE"
    assert results["G3_policy_divergence_matrix"]["contract_b_t2_bound_first_d0"]["verdict"] == "BOUNDED_NO_MATE"

    assert results["G4_single_root_dual_path_ghi"]["path1_verdict"] == "MATE"
    assert results["G4_single_root_dual_path_ghi"]["path2_verdict"] == "UNBOUNDED_NO_MATE"

    print("\n=== ALL GHI & REPETITION RESEARCH ASSERTIONS PASSED ===")


if __name__ == "__main__":
    main()
