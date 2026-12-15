#!/usr/bin/env python3
"""
Zero-Trust Independent Proof-Tree Certificate Checker for `oracle.cert.v1`.

Does NOT trust solver verdicts, move generation, or `path_dependent` flags.
Independently replays `initial_sfen` + `prefix_moves`, checks full coverage of
all legal defender evasions (MATE_PROOF) or all legal attacker checks
(UNBOUNDED_NO_MATE_PROOF / BOUNDED_NO_MATE_PROOF), terminal conditions,
history repetition predicates, and depth bounds using `independent_shogi.py`.
"""

import argparse
import copy
import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Tuple

from independent_shogi import (
    PyPosition,
    apply_usi_unchecked,
    in_check,
    legal_general_moves,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)


def is_repetition_independent(
    pos: PyPosition, history: List[PyPosition], policy: Dict[str, Any]
) -> Tuple[bool, List[int]]:
    contract = policy.get("history_contract", "contract_b")
    threshold = int(policy.get("rep_threshold", 2))
    rep_key = policy.get("rep_key", "exact")
    start_idx = 1 if contract == "contract_a" else 0

    matched: List[int] = []
    cur_exact = pos.exact_key()
    cur_bs = pos.board_side_key()
    cur_bh = pos.black_hand_tuple()

    for i in range(start_idx, len(history)):
        anc = history[i]
        if rep_key == "exact":
            hit = cur_exact == anc.exact_key()
        elif rep_key == "inferior_hand":
            anc_bh = anc.black_hand_tuple()
            hit = (cur_bs == anc.board_side_key()) and all(a <= b for a, b in zip(cur_bh, anc_bh))
        else:
            raise ValueError(f"unsupported rep_key: {rep_key}")
        if hit:
            matched.append(i)
    return (len(matched) + 1 >= threshold), matched


def verify_certificate(cert: Dict[str, Any]) -> Tuple[bool, Dict[str, Any]]:
    """
    Zero-trust verification of an `oracle.cert.v1` JSON object.
    Returns (ok, report_dict).
    """
    if cert.get("schema") != "oracle.cert.v1":
        return False, {"error": f"unsupported schema: {cert.get('schema')}"}

    cert_kind = cert.get("cert_kind")
    if cert_kind not in ("MATE_PROOF", "UNBOUNDED_NO_MATE_PROOF", "BOUNDED_NO_MATE_PROOF"):
        return False, {"error": f"invalid or non-proof cert_kind: {cert_kind}"}

    root = cert.get("root")
    if not isinstance(root, dict):
        return False, {"error": "missing root node"}

    policy = cert.get("policy", {})
    white_hand = policy.get("white_hand", "remaining")
    def_uchifuzume = policy.get("def_uchifuzume", "forbid")
    terminal_order = policy.get("terminal_order", "rep_first")
    max_plies = cert.get("max_plies")
    if not isinstance(max_plies, int) or max_plies < 0:
        return False, {"error": f"invalid max_plies: {max_plies}"}

    try:
        pos = parse_sfen_strict(cert["initial_sfen"], white_hand_policy=white_hand)
    except Exception as e:
        return False, {"error": f"invalid initial_sfen: {e}"}

    history: List[PyPosition] = []
    for mv in cert.get("prefix_moves", []):
        legal = (
            legal_tsume_evasions(pos, def_uchifuzume)
            if (pos.side == "w" and in_check(pos, "w"))
            else legal_general_moves(pos, def_uchifuzume)
        )
        if mv not in legal:
            return False, {"error": f"illegal prefix move: {mv}"}
        history.append(pos)
        pos = apply_usi_unchecked(pos, mv)

    stats = {
        "nodes_checked": 0,
        "mated_leaves": 0,
        "no_checks_leaves": 0,
        "rep_leaves": 0,
        "bound_exhausted_leaves": 0,
        "max_depth_seen": 0,
    }

    def check_node(node: Dict[str, Any], cur_pos: PyPosition, hist: List[PyPosition], expected_plies_left: int, depth: int) -> Tuple[bool, str, int]:
        if not isinstance(node, dict):
            return False, "node is not an object", 0
        stats["nodes_checked"] += 1
        if depth > stats["max_depth_seen"]:
            stats["max_depth_seen"] = depth

        kind = node.get("kind")
        pl = node.get("plies_left")
        if pl != expected_plies_left:
            return False, f"plies_left mismatch at depth {depth}: got {pl}, expected {expected_plies_left}", 0
        if expected_plies_left < 0:
            return False, f"negative plies_left at depth {depth}", 0

        is_rep, matched_idx = is_repetition_independent(cur_pos, hist, policy)

        if cert_kind == "MATE_PROOF":
            # No repetition allowed anywhere in a mate proof!
            if is_rep:
                return False, f"history repetition encountered inside MATE_PROOF at depth {depth}", 0

            if kind == "MATED":
                if cur_pos.side != "w" or not in_check(cur_pos, "w"):
                    return False, f"MATED leaf not defender-in-check at depth {depth}", 0
                evasions = legal_tsume_evasions(cur_pos, def_uchifuzume)
                if evasions:
                    return False, f"forged MATED leaf at depth {depth}: {len(evasions)} evasions remain", 0
                stats["mated_leaves"] += 1
                return True, "ok", 0

            elif kind == "OR_CHOICE":
                if cur_pos.side != "b":
                    return False, f"OR_CHOICE on non-black side at depth {depth}", 0
                if expected_plies_left <= 0:
                    return False, f"OR_CHOICE at plies_left==0 (depth {depth})", 0
                mv = node.get("move")
                checks = legal_tsume_checks(cur_pos, def_uchifuzume)
                if mv not in checks:
                    return False, f"OR_CHOICE illegal check move {mv} at depth {depth}", 0
                nxt = apply_usi_unchecked(cur_pos, mv)
                ok, msg, ch_h = check_node(node.get("child"), nxt, hist + [cur_pos], expected_plies_left - 1, depth + 1)
                return ok, msg, ch_h + 1

            elif kind == "AND_ALL":
                if cur_pos.side != "w" or not in_check(cur_pos, "w"):
                    return False, f"AND_ALL on non-defender-in-check at depth {depth}", 0
                if expected_plies_left <= 0:
                    return False, f"AND_ALL at plies_left==0 (depth {depth})", 0
                evasions = legal_tsume_evasions(cur_pos, def_uchifuzume)
                if not evasions:
                    return False, f"AND_ALL has 0 evasions (should be MATED) at depth {depth}", 0
                branches = node.get("branches")
                if not isinstance(branches, list):
                    return False, f"AND_ALL missing branches list at depth {depth}", 0
                seen_moves = []
                max_h = 0
                for br in branches:
                    mv = br.get("move")
                    seen_moves.append(mv)
                if len(seen_moves) != len(set(seen_moves)):
                    return False, f"AND_ALL duplicate move in branches at depth {depth}", 0
                if set(seen_moves) != set(evasions):
                    missing = sorted(set(evasions) - set(seen_moves))
                    extra = sorted(set(seen_moves) - set(evasions))
                    return False, f"AND_ALL evasion coverage mismatch at depth {depth}: missing={missing[:5]}, extra={extra[:5]}", 0
                for br in branches:
                    mv = br["move"]
                    nxt = apply_usi_unchecked(cur_pos, mv)
                    ok, msg, ch_h = check_node(br.get("child"), nxt, hist + [cur_pos], expected_plies_left - 1, depth + 1)
                    if not ok:
                        return False, msg, 0
                    if ch_h + 1 > max_h:
                        max_h = ch_h + 1
                return True, "ok", max_h

            else:
                return False, f"disallowed node kind {kind} in MATE_PROOF at depth {depth}", 0

        else:
            # UNBOUNDED_NO_MATE_PROOF or BOUNDED_NO_MATE_PROOF
            if kind == "NO_CHECKS":
                if cur_pos.side != "b":
                    return False, f"NO_CHECKS on non-black side at depth {depth}", 0
                checks = legal_tsume_checks(cur_pos, def_uchifuzume)
                if checks:
                    return False, f"forged NO_CHECKS at depth {depth}: {len(checks)} checks exist", 0
                stats["no_checks_leaves"] += 1
                return True, "ok", 0

            elif kind == "REPETITION":
                if not is_rep:
                    return False, f"forged REPETITION at depth {depth}: history does not satisfy repetition predicate", 0
                stats["rep_leaves"] += 1
                return True, "ok", 0

            elif kind == "BOUND_EXHAUSTED":
                if cert_kind == "UNBOUNDED_NO_MATE_PROOF":
                    return False, f"illegal BOUND_EXHAUSTED inside UNBOUNDED_NO_MATE_PROOF at depth {depth}", 0
                if expected_plies_left != 0:
                    return False, f"forged BOUND_EXHAUSTED with plies_left={expected_plies_left} != 0 at depth {depth}", 0
                if cur_pos.side == "w":
                    if not in_check(cur_pos, "w"):
                        return False, f"BOUND_EXHAUSTED defender not in check at depth {depth}", 0
                    evasions = legal_tsume_evasions(cur_pos, def_uchifuzume)
                    if not evasions:
                        return False, f"forged BOUND_EXHAUSTED on MATED position at depth {depth}", 0
                if terminal_order == "rep_first" and is_rep:
                    return False, f"BOUND_EXHAUSTED used when REPETITION takes precedence (rep_first) at depth {depth}", 0
                stats["bound_exhausted_leaves"] += 1
                return True, "ok", 0

            elif kind == "OR_ALL":
                if cur_pos.side != "b":
                    return False, f"OR_ALL on non-black side at depth {depth}", 0
                if expected_plies_left <= 0:
                    return False, f"OR_ALL at plies_left==0 (depth {depth})", 0
                checks = legal_tsume_checks(cur_pos, def_uchifuzume)
                if not checks:
                    return False, f"OR_ALL has 0 checks (should be NO_CHECKS) at depth {depth}", 0
                branches = node.get("branches")
                if not isinstance(branches, list):
                    return False, f"OR_ALL missing branches list at depth {depth}", 0
                seen_moves = [br.get("move") for br in branches]
                if len(seen_moves) != len(set(seen_moves)):
                    return False, f"OR_ALL duplicate move at depth {depth}", 0
                if set(seen_moves) != set(checks):
                    missing = sorted(set(checks) - set(seen_moves))
                    extra = sorted(set(seen_moves) - set(checks))
                    return False, f"OR_ALL check coverage mismatch at depth {depth}: missing={missing[:5]}, extra={extra[:5]}", 0
                max_h = 0
                for br in branches:
                    mv = br["move"]
                    nxt = apply_usi_unchecked(cur_pos, mv)
                    ok, msg, ch_h = check_node(br.get("child"), nxt, hist + [cur_pos], expected_plies_left - 1, depth + 1)
                    if not ok:
                        return False, msg, 0
                    if ch_h + 1 > max_h:
                        max_h = ch_h + 1
                return True, "ok", max_h

            elif kind == "AND_CHOICE":
                if cur_pos.side != "w" or not in_check(cur_pos, "w"):
                    return False, f"AND_CHOICE on non-defender-in-check at depth {depth}", 0
                if expected_plies_left <= 0:
                    return False, f"AND_CHOICE at plies_left==0 (depth {depth})", 0
                mv = node.get("move")
                evasions = legal_tsume_evasions(cur_pos, def_uchifuzume)
                if mv not in evasions:
                    return False, f"AND_CHOICE illegal evasion {mv} at depth {depth}", 0
                nxt = apply_usi_unchecked(cur_pos, mv)
                ok, msg, ch_h = check_node(node.get("child"), nxt, hist + [cur_pos], expected_plies_left - 1, depth + 1)
                return ok, msg, ch_h + 1

            else:
                return False, f"disallowed node kind {kind} in {cert_kind} at depth {depth}", 0

    ok, msg, height = check_node(root, pos, history, max_plies, 0)
    if not ok:
        return False, {"error": msg, "stats": stats}

    if cert_kind == "BOUNDED_NO_MATE_PROOF" and stats["bound_exhausted_leaves"] == 0:
        return False, {"error": "BOUNDED_NO_MATE_PROOF contains zero BOUND_EXHAUSTED leaves", "stats": stats}

    if cert_kind == "MATE_PROOF" and height > max_plies:
        return False, {"error": f"verified mate height {height} exceeds max_plies {max_plies}", "stats": stats}

    def normalized_policy(pol: Any) -> Dict[str, Any]:
        if not isinstance(pol, dict):
            return {}
        return {
            "white_hand": pol.get("white_hand", "remaining"),
            "def_uchifuzume": pol.get("def_uchifuzume", "forbid"),
            "history_contract": pol.get("history_contract", "contract_b"),
            "rep_threshold": int(pol.get("rep_threshold", 2)),
            "rep_key": pol.get("rep_key", "exact"),
            "terminal_order": pol.get("terminal_order", "rep_first"),
        }

    if cert_kind == "MATE_PROOF":
        # TASK-14: Root-turn parity invariant (MATED is always side='w', edges flip turn)
        if pos.side == "b" and (height % 2 != 1):
            return False, {"error": f"OR-root MATE_PROOF has invalid even height={height}", "stats": stats}
        if pos.side == "w" and (height % 2 != 0):
            return False, {"error": f"AND-root MATE_PROOF has invalid odd height={height}", "stats": stats}

    claimed_shortest = bool(cert.get("claimed_shortest_guaranteed", False))
    verified_shortest = False
    shorter_ref_stats = None

    if cert_kind == "MATE_PROOF" and claimed_shortest:
        claimed_plies = cert.get("claimed_plies")
        if not isinstance(claimed_plies, int) or isinstance(claimed_plies, bool) or claimed_plies != height:
            return False, {
                "error": f"claimed_shortest_guaranteed=true requires claimed_plies ({claimed_plies}) == verified_height ({height})",
                "stats": stats,
            }
        if (pos.side == "w" and height == 0) or (pos.side == "b" and height == 1):
            if cert.get("shorter_refutation") is not None:
                return False, {
                    "error": f"trivial shortest mate (side={pos.side}, height={height}) must have shorter_refutation=null",
                    "stats": stats,
                }
            verified_shortest = True
        else:
            ref = cert.get("shorter_refutation")
            if not isinstance(ref, dict):
                return False, {
                    "error": f"claimed_shortest_guaranteed=true for height={height} requires non-null shorter_refutation",
                    "stats": stats,
                }
            if ref.get("schema") != "oracle.cert.v1":
                return False, {"error": f"shorter_refutation invalid schema: {ref.get('schema')}", "stats": stats}
            if ref.get("cert_kind") != "BOUNDED_NO_MATE_PROOF":
                return False, {
                    "error": f"shorter_refutation must be BOUNDED_NO_MATE_PROOF, got {ref.get('cert_kind')}",
                    "stats": stats,
                }
            if ref.get("claimed_shortest_guaranteed") is True or ref.get("shorter_refutation") is not None:
                return False, {
                    "error": "shorter_refutation must not carry nested shortest claims or refutations",
                    "stats": stats,
                }
            if ref.get("initial_sfen") != cert.get("initial_sfen"):
                return False, {"error": "shorter_refutation initial_sfen mismatch", "stats": stats}
            if ref.get("prefix_moves", []) != cert.get("prefix_moves", []):
                return False, {"error": "shorter_refutation prefix_moves mismatch", "stats": stats}
            if normalized_policy(ref.get("policy")) != normalized_policy(policy):
                return False, {"error": "shorter_refutation policy mismatch", "stats": stats}
            ref_bound = ref.get("max_plies")
            # TASK-14: Both OR-root (odd height >= 3) and AND-root (even height >= 2)
            # cannot have a mate at height - 1 due to parity; thus max_plies in {h-2, h-1}
            # is necessary and sufficient to refute all shorter forced mates.
            allowed_bounds = (height - 2, height - 1)
            if not isinstance(ref_bound, int) or isinstance(ref_bound, bool) or ref_bound not in allowed_bounds:
                return False, {
                    "error": f"shorter_refutation max_plies={ref_bound} does not cover all shorter mates for side={pos.side}, height={height} (expected in {allowed_bounds})",
                    "stats": stats,
                }
            ref_ok, ref_info = verify_certificate(ref)
            if not ref_ok:
                return False, {
                    "error": f"shorter_refutation verification failed: {ref_info.get('error')}",
                    "stats": stats,
                }
            verified_shortest = True
            shorter_ref_stats = ref_info.get("stats")

    return True, {
        "verified_cert_kind": cert_kind,
        "verified_height": height,
        "verified_shortest_guaranteed": verified_shortest,
        "verified_path_dependent": stats["rep_leaves"] > 0,
        "stats": stats,
        "shorter_refutation_stats": shorter_ref_stats,
    }


def run_adversarial_tamper_tests(oracle_bin: Path) -> Tuple[int, int, List[str]]:
    """
    Generate genuine MATE_PROOF, BOUNDED_NO_MATE_PROOF, and UNBOUNDED_NO_MATE_PROOF
    certificates, verify each passes, then apply adversarial mutations (including
    forged shortest_guaranteed claims) and confirm the zero-trust checker rejects ALL.
    """
    def emit_cert(sfen: str, max_plies: int, extra: List[str] = None) -> Dict[str, Any]:
        cmd = [str(oracle_bin), "--sfen", sfen, "--max-plies", str(max_plies), "--emit-cert", "-"]
        if extra:
            cmd.extend(extra)
        p = subprocess.run(cmd, capture_output=True, text=True, check=True)
        return json.loads(p.stdout)

    passed = 0
    failed = 0
    notes: List[str] = []

    def expect(name: str, cond: bool, detail: str = ""):
        nonlocal passed, failed
        if cond:
            passed += 1
        else:
            failed += 1
            notes.append(f"FAIL {name}: {detail}")

    # 1. Genuine MATE_PROOF (3-ply mate with shortest_guaranteed + shorter_refutation)
    c_mate = emit_cert("7kl/9/7G1/9/9/9/9/9/9 b RP 1", 3)
    ok, info = verify_certificate(c_mate)
    expect(
        "T01_valid_mate3_cert",
        ok and info["verified_height"] == 3 and info["verified_shortest_guaranteed"] is True,
        str(info),
    )

    # 2. Genuine BOUNDED_NO_MATE_PROOF (3-ply mate at d=1)
    c_bnm = emit_cert("7kl/9/7G1/9/9/9/9/9/9 b RP 1", 1)
    ok, info = verify_certificate(c_bnm)
    expect("T02_valid_bounded_nomate_cert", ok and info["stats"]["bound_exhausted_leaves"] > 0, str(info))

    # 3. Genuine UNBOUNDED_NO_MATE_PROOF (no checks / uchifuzume)
    c_unm = emit_cert("7lk/7p1/8K/9/9/9/9/9/9 b P 1", 3)
    ok, info = verify_certificate(c_unm)
    expect("T03_valid_unbounded_nomate_no_checks", ok and info["stats"]["no_checks_leaves"] == 1, str(info))

    # 4. Genuine UNBOUNDED_NO_MATE_PROOF via REPETITION
    c_rep = emit_cert("9/9/9/9/4k4/3R5/9/9/9 b - 1", 0, ["--prefix-moves", "6f5f 5e6e 5f6f 6e5e"])
    ok, info = verify_certificate(c_rep)
    expect("T04_valid_unbounded_nomate_repetition", ok and info["verified_path_dependent"], str(info))

    # 5. Tamper A: Drop one evasion branch from AND_ALL in MATE_PROOF -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["root"]["child"]["branches"].pop()
    ok, info = verify_certificate(t)
    expect("T05_reject_missing_evasion", not ok and "evasion coverage mismatch" in info.get("error", ""), str(info))

    # 6. Tamper B: Forge MATED on a non-mated AND node -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["root"]["child"] = {"kind": "MATED", "plies_left": 2}
    ok, info = verify_certificate(t)
    expect("T06_reject_forged_mated", not ok and "forged MATED" in info.get("error", ""), str(info))

    # 7. Tamper C: Promote BOUNDED_NO_MATE_PROOF to UNBOUNDED_NO_MATE_PROOF -> MUST REJECT
    t = copy.deepcopy(c_bnm)
    t["cert_kind"] = "UNBOUNDED_NO_MATE_PROOF"
    ok, info = verify_certificate(t)
    expect("T07_reject_bounded_to_unbounded_promotion", not ok and "BOUND_EXHAUSTED" in info.get("error", ""), str(info))

    # 8. Tamper D: Drop one check branch from OR_ALL in BOUNDED_NO_MATE_PROOF -> MUST REJECT
    t = copy.deepcopy(c_bnm)
    t["root"]["branches"].pop()
    ok, info = verify_certificate(t)
    expect("T08_reject_missing_check_in_nomate", not ok and "check coverage mismatch" in info.get("error", ""), str(info))

    # 9. Tamper E: Forge REPETITION leaf with no actual repetition in history -> MUST REJECT
    t = copy.deepcopy(c_unm)
    t["root"] = {"kind": "REPETITION", "plies_left": 3, "matched_ancestor_indices": [0]}
    ok, info = verify_certificate(t)
    expect("T09_reject_forged_repetition", not ok and "forged REPETITION" in info.get("error", ""), str(info))

    # 10. Tamper F: Forge BOUND_EXHAUSTED at plies_left > 0 -> MUST REJECT
    t = copy.deepcopy(c_bnm)
    t["max_plies"] = 2
    t["root"] = {"kind": "BOUND_EXHAUSTED", "plies_left": 2}
    ok, info = verify_certificate(t)
    expect("T10_reject_bound_exhausted_nonzero_plies", not ok and "plies_left=2" in info.get("error", ""), str(info))

    # 11. Tamper G: Replace OR_CHOICE move with illegal move (uchifuzume P*2b) -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["root"]["move"] = "P*2b"
    ok, info = verify_certificate(t)
    expect("T11_reject_illegal_move_in_mate", not ok and "illegal check move" in info.get("error", ""), str(info))

    # 12. Tamper H (TASK-07): Forge claimed_shortest_guaranteed=true without shorter_refutation -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"] = None
    ok, info = verify_certificate(t)
    expect(
        "T12_reject_forged_shortest_missing_refutation",
        not ok and "requires non-null shorter_refutation" in info.get("error", ""),
        str(info),
    )

    # 13. Tamper I (TASK-07): Forge shorter_refutation with insufficient bound (max_plies=0 for 3-ply mate) -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"] = emit_cert("7kl/9/7G1/9/9/9/9/9/9 b RP 1", 0)
    ok, info = verify_certificate(t)
    expect(
        "T13_reject_forged_shortest_wrong_bound",
        not ok and "does not cover all shorter mates" in info.get("error", ""),
        str(info),
    )

    # 14. Tamper J (TASK-07): Forge claimed_shortest_guaranteed=true with tampered shorter_refutation (dropped check branch) -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"]["root"]["branches"].pop()
    ok, info = verify_certificate(t)
    expect(
        "T14_reject_forged_shortest_tampered_refutation",
        not ok and "shorter_refutation verification failed" in info.get("error", ""),
        str(info),
    )

    # 15. Valid non-shortest (--any-mate) MATE_PROOF: claimed_shortest_guaranteed=false, shorter_refutation=null -> MUST ACCEPT with verified_shortest_guaranteed=False
    c_any = emit_cert("7kl/9/7G1/9/9/9/9/9/9 b RP 1", 3, ["--any-mate"])
    ok, info = verify_certificate(c_any)
    expect(
        "T15_accept_any_mate_without_shortest_claim",
        ok and c_any.get("claimed_shortest_guaranteed") is False and info["verified_shortest_guaranteed"] is False,
        str(info),
    )

    # 16. Tamper K (TASK-14): Policy mismatch in shorter_refutation (explicit vs remaining) -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"]["policy"]["white_hand"] = "explicit"
    ok, info = verify_certificate(t)
    expect(
        "T16_reject_shortest_policy_mismatch",
        not ok and "policy mismatch" in info.get("error", ""),
        str(info),
    )

    # 17. Tamper L (TASK-14): Prefix history mismatch in shorter_refutation -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"]["prefix_moves"] = ["R*1a"]
    ok, info = verify_certificate(t)
    expect(
        "T17_reject_shortest_prefix_mismatch",
        not ok and "prefix_moves mismatch" in info.get("error", ""),
        str(info),
    )

    # 18. Tamper M (TASK-14): SFEN mismatch in shorter_refutation -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"] = emit_cert("7k1/9/9/8R/9/9/9/9/9 b G 1", 1)
    ok, info = verify_certificate(t)
    expect(
        "T18_reject_shortest_sfen_mismatch",
        not ok and "initial_sfen mismatch" in info.get("error", ""),
        str(info),
    )

    # 19. Tamper N (TASK-14): Contradictory UNBOUNDED_NO_MATE_PROOF as shorter_refutation -> MUST REJECT
    t = copy.deepcopy(c_mate)
    t["shorter_refutation"] = copy.deepcopy(c_unm)
    t["shorter_refutation"]["initial_sfen"] = c_mate["initial_sfen"]
    t["shorter_refutation"]["max_plies"] = 1
    ok, info = verify_certificate(t)
    expect(
        "T19_reject_shortest_unbounded_contradiction",
        not ok and "must be BOUNDED_NO_MATE_PROOF" in info.get("error", ""),
        str(info),
    )

    # 20. Valid AND-root even-ply shortest mate (TASK-14): 2-ply mate with shorter_refutation at d=0 -> MUST ACCEPT
    c_and2 = emit_cert("7kl/9/7G1/9/9/9/9/9/9 b RP 1", 2, ["--prefix-moves", c_mate["root"]["move"]])
    ok, info = verify_certificate(c_and2)
    expect(
        "T20_valid_and_root_even_ply_shortest",
        ok and info["verified_height"] == 2 and info["verified_shortest_guaranteed"] is True,
        str(info),
    )

    # 21. Tamper O (TASK-14): Trivial h=1 OR-root mate carrying a non-null shorter_refutation -> MUST REJECT
    c_mate1 = emit_cert("4k4/9/4G4/9/9/9/9/9/9 b G 1", 1)
    t = copy.deepcopy(c_mate1)
    t["shorter_refutation"] = copy.deepcopy(c_bnm)
    ok, info = verify_certificate(t)
    expect(
        "T21_reject_trivial_h1_nonnull_refutation",
        not ok and "must have shorter_refutation=null" in info.get("error", ""),
        str(info),
    )

    return passed, failed, notes


def main():
    parser = argparse.ArgumentParser(description="Zero-trust checker for oracle.cert.v1 proof trees")
    parser.add_argument("--cert", help="Path to oracle.cert.v1 JSON file")
    parser.add_argument("--test-adversarial", action="store_true", help="Run adversarial tamper self-tests")
    parser.add_argument("--oracle-bin", default=str(Path(__file__).resolve().parent.parent / "tsume_oracle"))
    args = parser.parse_args()

    if args.test_adversarial:
        p, f, notes = run_adversarial_tamper_tests(Path(args.oracle_bin))
        print(f"Independent Certificate Checker Self-Test: {p}/{p+f} PASS")
        for n in notes:
            print(" ", n)
        sys.exit(0 if f == 0 else 1)

    if not args.cert:
        parser.print_help()
        sys.exit(2)

    with open(args.cert, "r", encoding="utf-8") as fh:
        cert = json.load(fh)
    ok, info = verify_certificate(cert)
    print(json.dumps({"valid": ok, **info}, ensure_ascii=False))
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
