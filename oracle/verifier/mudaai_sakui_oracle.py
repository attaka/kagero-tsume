#!/usr/bin/env python3
"""
TASK-17: Independent Reference Judge & Certifier for Mudaai (無駄合) and Sakui (作意).

Strictly separates:
  - Layer 1 (Base Game M*): full-width AND/OR search via `tsume_oracle` + `oracle.cert.v1`.
  - Layer 2 (Sakui & Mudaai Game):
      1. Safe sequential mudaai classifier (`ExactPrice`-preserving reduction with explicit
         non-confluence / simultaneous-reduction detection, aligned with GMN-01 TASK-32/33).
      2. `CookFreeAt` sakui mainline certifier & zero-trust `sakui.cert.v1` verifier
         (aligned with GMN-01 TASK-34).
      3. Explicit separation of provable vs undecidable ranges (budget `UNKNOWN`,
         non-unique maximal safe sets, aesthetic tie-breaking).

Terminology note: strictly uses 「作意」 (sakui) throughout.
"""

import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
VERIFIER_DIR = ROOT_DIR / "verifier"
sys.path.insert(0, str(VERIFIER_DIR))

from cert_checker import verify_certificate  # noqa: E402
from independent_shogi import (  # noqa: E402
    apply_usi_unchecked,
    in_check,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)


def run_oracle(
    sfen: str,
    max_plies: int,
    white_hand: str = "remaining",
    prefix_moves: Optional[List[str]] = None,
    max_nodes: int = 500000,
    emit_cert: bool = False,
    any_mate: bool = False,
) -> Dict[str, Any]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--white-hand", white_hand,
        "--max-nodes", str(max_nodes),
    ]
    if prefix_moves:
        cmd.extend(["--prefix-moves", " ".join(prefix_moves)])
    if any_mate:
        cmd.append("--any-mate")
    if emit_cert:
        cmd.extend(["--emit-cert", "-"])
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    if p.returncode != 0:
        raise RuntimeError(f"tsume_oracle failed: {p.stderr or p.stdout}")
    return json.loads(p.stdout)


def eval_defender_node_evasions(
    sfen: str,
    prefix_moves: List[str],
    max_plies: int,
    white_hand: str = "remaining",
    max_nodes: int = 500000,
) -> Dict[str, Any]:
    """
    Evaluate every legal defender evasion at `apply(sfen, prefix_moves)` in the Base Game M*,
    classifying each evasion and running sequential ExactPrice-preserving mudaai reduction.
    """
    pos = parse_sfen_strict(sfen, white_hand_policy=white_hand)
    for m_usi in prefix_moves:
        pos = apply_usi_unchecked(pos, m_usi)
    if pos.side != "w" or not in_check(pos, "w"):
        raise ValueError("eval_defender_node_evasions expects a WHITE-to-move checked position")

    evasions = list(legal_tsume_evasions(pos))
    evasion_evals: List[Dict[str, Any]] = []
    # For each defender reply e, find attacker's shortest mate in remaining plies (max_plies - len(prefix) - 1)
    rem_after_evasion = max_plies - len(prefix_moves) - 1
    for e_usi in evasions:
        r = run_oracle(
            sfen,
            rem_after_evasion,
            white_hand=white_hand,
            prefix_moves=prefix_moves + [e_usi],
            max_nodes=max_nodes,
        )
        verdict = r.get("verdict")
        child_plies = r.get("plies") if verdict == "MATE" else None
        # Total plies from root = len(prefix_moves) + 1 (this evasion) + child_plies
        total_ply = (len(prefix_moves) + 1 + child_plies) if child_plies is not None else None
        is_drop = "*" in e_usi
        # Check if evasion gives counter-check to Black king (if dual-king)
        child_pos = apply_usi_unchecked(pos, e_usi)
        counter_check = in_check(child_pos, "b")
        evasion_evals.append({
            "move": e_usi,
            "kind": "drop_interposition" if is_drop else "board_evasion_or_moving_interp",
            "counter_check": counter_check,
            "child_verdict": verdict,
            "child_shortest_guaranteed": r.get("shortest_guaranteed"),
            "child_mate_plies": child_plies,
            "total_root_plies": total_ply,
        })

    # Determine base node value (max resistance over all legal evasions)
    if any(ev["child_verdict"] != "MATE" for ev in evasion_evals):
        base_node_mate = False
        base_max_total_ply = None
    else:
        base_node_mate = True
        base_max_total_ply = max(ev["total_root_plies"] for ev in evasion_evals)

    # Identify candidate mudaai moves (interpositions that could be 0-costed):
    # In Layer 2, setting edge_cost(u, w) = 0 effectively reduces that edge's contributed resistance
    # from (1 + child_plies) to (0 + child_plies) = child_plies (or removes the 2-ply futile cycle).
    # Following GMN-01 TASK-32/33: setting edge_cost(u, w) = 0 shifts w's resistance from total_ply to total_ply - 1.
    # Safe single-edge reduction holds iff max_{w' != w} res(w') >= base_max_total_ply (there is a surviving
    # unreduced sibling achieving at least base_max_total_ply!).
    individually_safe: List[str] = []
    individually_unsafe: List[str] = []
    if base_node_mate and base_max_total_ply is not None:
        for ev in evasion_evals:
            other_max = max(
                (o["total_root_plies"] for o in evasion_evals if o["move"] != ev["move"]),
                default=-1,
            )
            # If removing 1 cost from `ev` leaves max(other_max, ev.total - 1) == base_max_total_ply,
            # then single-edge reduction preserves ExactPrice at u.
            if max(other_max, ev["total_root_plies"] - 1) == base_max_total_ply:
                individually_safe.append(ev["move"])
            else:
                individually_unsafe.append(ev["move"])

    # Simultaneous reduction check: what happens if ALL individually_safe edges are reduced simultaneously?
    simultaneous_safe = None
    simultaneous_collapsed_value = None
    if base_node_mate and base_max_total_ply is not None and individually_safe:
        sim_vals = []
        for ev in evasion_evals:
            if ev["move"] in individually_safe:
                sim_vals.append(ev["total_root_plies"] - 1)
            else:
                sim_vals.append(ev["total_root_plies"])
        simultaneous_collapsed_value = max(sim_vals)
        simultaneous_safe = (simultaneous_collapsed_value == base_max_total_ply)

    # Sequential re-evaluated reduction (TASK-33 Algorithm):
    # Apply in forward order and reverse order to test confluence!
    def run_sequential(order: List[str]) -> Dict[str, Any]:
        reduced: List[str] = []
        current_res = {ev["move"]: ev["total_root_plies"] for ev in evasion_evals}
        for m in order:
            if not base_node_mate or base_max_total_ply is None:
                break
            trial_res = dict(current_res)
            trial_res[m] = trial_res[m] - 1
            if max(trial_res.values()) == base_max_total_ply:
                current_res = trial_res
                reduced.append(m)
        return {
            "order": order,
            "reduced_set": reduced,
            "preserved_value": max(current_res.values()) if current_res else None,
        }

    seq_fwd = run_sequential(list(individually_safe))
    seq_rev = run_sequential(list(reversed(individually_safe)))
    non_confluent = (set(seq_fwd["reduced_set"]) != set(seq_rev["reduced_set"]))

    return {
        "sfen": sfen,
        "white_hand": white_hand,
        "prefix_moves": prefix_moves,
        "evasion_count": len(evasions),
        "evasions": evasion_evals,
        "base_node_mate": base_node_mate,
        "base_max_total_ply": base_max_total_ply,
        "individually_safe_mudaai": individually_safe,
        "individually_unsafe": individually_unsafe,
        "simultaneous_reduction_safe": simultaneous_safe,
        "simultaneous_collapsed_value": simultaneous_collapsed_value,
        "sequential_forward": seq_fwd,
        "sequential_reverse": seq_rev,
        "non_confluent_maximal_sets": non_confluent,
    }


def certify_sakui_mainline(
    sfen: str,
    max_plies: int,
    white_hand: str = "remaining",
    max_nodes: int = 500000,
) -> Dict[str, Any]:
    """
    Build a `sakui.cert.v1` bundle for `sfen` (aligned with GMN-01 TASK-34):
    1. Prove exact shortest mate M*(P_0) = U with `oracle.cert.v1` (with shorter_refutation).
    2. For every attacker node P_{2i} along sakui_pv, verify CookFreeAt:
       every alternative legal check m' != m*_{2i+1} is refuted within remaining budget U - 2i - 1.
    3. Check leftover attacker hand pieces at terminal mate state P_U.
    """
    mate_cert = run_oracle(sfen, max_plies, white_hand=white_hand, max_nodes=max_nodes, emit_cert=True)
    if mate_cert.get("cert_kind") != "MATE_PROOF":
        return {
            "format_version": "sakui.cert.v1",
            "target_sfen": sfen,
            "white_hand": white_hand,
            "status": "NO_BASE_MATE",
            "base_claim": mate_cert.get("cert_kind"),
        }
    if not mate_cert.get("claimed_shortest_guaranteed"):
        return {
            "format_version": "sakui.cert.v1",
            "target_sfen": sfen,
            "white_hand": white_hand,
            "status": "UNDECIDABLE_SHORTEST_UNPROVEN",
            "base_height": mate_cert.get("claimed_plies"),
        }

    # Extract principal variation (max-resistance defender branch) from the MATE_PROOF tree
    def extract_pv(node: Dict[str, Any]) -> Tuple[int, List[str]]:
        kind = node["kind"]
        if kind == "MATED":
            return 0, []
        if kind == "OR_CHOICE":
            h, tail = extract_pv(node["child"])
            return h + 1, [node["move"]] + tail
        if kind == "AND_ALL":
            best_h = -1
            best_pv: List[str] = []
            for br in node["branches"]:
                h, tail = extract_pv(br["child"])
                if h > best_h:
                    best_h = h
                    best_pv = [br["move"]] + tail
            return best_h + 1, best_pv
        raise ValueError(f"unexpected node kind in MATE_PROOF: {kind}")

    U, sakui_pv = extract_pv(mate_cert["root"])
    pos = parse_sfen_strict(sfen, white_hand_policy=white_hand)
    cook_free_proofs: List[Dict[str, Any]] = []
    cooks_found: List[Dict[str, Any]] = []
    budget_unknowns: List[Dict[str, Any]] = []

    prefix: List[str] = []
    for ply_idx, chosen_usi in enumerate(sakui_pv):
        if ply_idx % 2 == 0:
            # Attacker node P_{2i}: remaining total budget to avoid a cook <= U - ply_idx
            # After playing alternative move m', remaining plies for defender+attacker is U - ply_idx - 1.
            alt_budget = U - ply_idx - 1
            all_checks = list(legal_tsume_checks(pos))
            for alt_usi in all_checks:
                if alt_usi == chosen_usi:
                    continue
                alt_cert = run_oracle(
                    sfen,
                    alt_budget,
                    white_hand=white_hand,
                    prefix_moves=prefix + [alt_usi],
                    max_nodes=max_nodes,
                    emit_cert=True,
                )
                claim = alt_cert.get("cert_kind")
                if claim in ("BOUNDED_NO_MATE_PROOF", "UNBOUNDED_NO_MATE_PROOF"):
                    cook_free_proofs.append({
                        "atk_ply_index": ply_idx,
                        "prefix_moves": list(prefix),
                        "chosen_move": chosen_usi,
                        "alt_move": alt_usi,
                        "alt_budget_plies": alt_budget,
                        "alt_refutation_cert": alt_cert,
                    })
                elif claim == "MATE_PROOF":
                    cooks_found.append({
                        "atk_ply_index": ply_idx,
                        "prefix_moves": list(prefix),
                        "chosen_move": chosen_usi,
                        "cook_move": alt_usi,
                        "cook_child_plies": alt_cert.get("claimed_plies"),
                        "cook_total_plies": ply_idx + 1 + alt_cert.get("claimed_plies", 0),
                    })
                else:
                    budget_unknowns.append({
                        "atk_ply_index": ply_idx,
                        "alt_move": alt_usi,
                        "claim": claim,
                    })
        pos = apply_usi_unchecked(pos, chosen_usi)
        prefix.append(chosen_usi)

    # Check leftover attacker hand pieces at terminal mate state P_U
    leftover_black = {k: v for k, v in pos.hand["b"].items() if v > 0}
    leftover_clean = (len(leftover_black) == 0)

    if cooks_found:
        status = "COOKED"
    elif budget_unknowns:
        status = "UNDECIDABLE_BUDGET"
    elif not leftover_clean:
        status = "COOK_FREE_WITH_LEFTOVER"
    else:
        status = "CERTIFIED_SAKUI_CLEAN"

    return {
        "format_version": "sakui.cert.v1",
        "target_sfen": sfen,
        "white_hand": white_hand,
        "status": status,
        "mate_plies": U,
        "sakui_pv": sakui_pv,
        "variation_policy": "mainline_cook_free_only",
        "leftover_pieces_check": {
            "mainline_clean": leftover_clean,
            "black_hand_remaining": leftover_black,
        },
        "mate_cert": mate_cert,
        "cook_free_proofs": cook_free_proofs,
        "cooks_found": cooks_found,
        "budget_unknowns": budget_unknowns,
    }


def verify_sakui_cert(bundle: Dict[str, Any]) -> Tuple[bool, Dict[str, Any]]:
    """
    Zero-trust independent verifier for `sakui.cert.v1`.
    Trusts NOTHING from the bundle's status field:
      1. Independently verifies `mate_cert` via `cert_checker.verify_certificate` and confirms
         `verified_shortest_guaranteed == True` and `verified_height == U`.
      2. Replays `sakui_pv` from `target_sfen` and verifies it is a valid root-to-MATED
         path inside `mate_cert` of length U.
      3. At every attacker node P_{2i} on `sakui_pv`, independently enumerates ALL legal checks
         and verifies that EVERY alternative check m' != m*_{2i+1} has a verified refutation
         certificate (`BOUNDED_NO_MATE_PROOF` with max_plies >= U - 2i - 1, or
         `UNBOUNDED_NO_MATE_PROOF`) whose sfen, white_hand, and prefix_moves match exactly.
      4. Independently verifies `leftover_pieces_check.mainline_clean` against the replayed
         terminal state P_U.
    """
    if bundle.get("format_version") != "sakui.cert.v1":
        return False, {"error": "wrong format_version"}
    sfen = bundle.get("target_sfen")
    wh = bundle.get("white_hand", "remaining")
    sakui_pv = bundle.get("sakui_pv")
    mate_cert = bundle.get("mate_cert")
    if not isinstance(sakui_pv, list) or not isinstance(mate_cert, dict):
        return False, {"error": "missing sakui_pv or mate_cert"}

    # 1. Verify base mate_cert
    ok_m, info_m = verify_certificate(mate_cert)
    if not ok_m:
        return False, {"error": f"mate_cert invalid: {info_m}"}
    if not info_m.get("verified_shortest_guaranteed"):
        return False, {"error": "mate_cert does not prove shortest_guaranteed"}
    U = info_m.get("verified_height")
    if len(sakui_pv) != U:
        return False, {"error": f"sakui_pv length {len(sakui_pv)} != verified_height {U}"}

    # 2. Check sakui_pv lies inside mate_cert and ends at MATED
    node = mate_cert["root"]
    for idx, mv_usi in enumerate(sakui_pv):
        if idx % 2 == 0:
            if node.get("kind") != "OR_CHOICE" or node.get("move") != mv_usi:
                return False, {"error": f"sakui_pv[{idx}]={mv_usi} not matched by mate_cert OR_CHOICE"}
            node = node["child"]
        else:
            if node.get("kind") != "AND_ALL":
                return False, {"error": f"expected AND_ALL at ply {idx}"}
            matched = [br["child"] for br in node.get("branches", []) if br.get("move") == mv_usi]
            if not matched:
                return False, {"error": f"sakui_pv[{idx}]={mv_usi} not found in mate_cert AND_ALL"}
            node = matched[0]
    if node.get("kind") != "MATED":
        return False, {"error": "sakui_pv does not terminate at MATED"}

    # 3. Verify CookFreeAt at every attacker node P_{2i}
    proof_map: Dict[Tuple[int, str], Dict[str, Any]] = {}
    for entry in bundle.get("cook_free_proofs", []):
        key = (entry.get("atk_ply_index"), entry.get("alt_move"))
        proof_map[key] = entry

    pos = parse_sfen_strict(sfen, white_hand_policy=wh)
    prefix: List[str] = []
    verified_alt_count = 0
    for idx, chosen_usi in enumerate(sakui_pv):
        if idx % 2 == 0:
            alt_budget = U - idx - 1
            all_checks = list(legal_tsume_checks(pos))
            if chosen_usi not in all_checks:
                return False, {"error": f"chosen move {chosen_usi} at ply {idx} is not a legal check"}
            for alt_usi in all_checks:
                if alt_usi == chosen_usi:
                    continue
                entry = proof_map.get((idx, alt_usi))
                if entry is None:
                    return False, {"error": f"missing CookFreeAt refutation for ply {idx} alt {alt_usi}"}
                alt_cert = entry.get("alt_refutation_cert")
                if not isinstance(alt_cert, dict):
                    return False, {"error": f"missing alt_refutation_cert for ply {idx} alt {alt_usi}"}
                if alt_cert.get("initial_sfen") != sfen:
                    return False, {"error": f"alt_cert sfen mismatch at ply {idx} alt {alt_usi}"}
                if alt_cert.get("prefix_moves", []) != prefix + [alt_usi]:
                    return False, {"error": f"alt_cert prefix_moves mismatch at ply {idx} alt {alt_usi}"}
                if alt_cert.get("policy", {}).get("white_hand") != wh:
                    return False, {"error": f"alt_cert white_hand mismatch at ply {idx} alt {alt_usi}"}
                alt_claim = alt_cert.get("cert_kind")
                if alt_claim not in ("BOUNDED_NO_MATE_PROOF", "UNBOUNDED_NO_MATE_PROOF"):
                    return False, {"error": f"alt_cert claim {alt_claim} is not a refutation"}
                if alt_claim == "BOUNDED_NO_MATE_PROOF" and alt_cert.get("max_plies", -1) < alt_budget:
                    return False, {"error": f"alt_cert max_plies {alt_cert.get('max_plies')} < required {alt_budget}"}
                ok_a, info_a = verify_certificate(alt_cert)
                if not ok_a:
                    return False, {"error": f"alt_cert failed verification at ply {idx} alt {alt_usi}: {info_a}"}
                verified_alt_count += 1
        pos = apply_usi_unchecked(pos, chosen_usi)
        prefix.append(chosen_usi)

    # 4. Verify terminal leftover pieces claim
    actual_leftover = {k: v for k, v in pos.hand["b"].items() if v > 0}
    actual_clean = (len(actual_leftover) == 0)
    claimed_clean = bundle.get("leftover_pieces_check", {}).get("mainline_clean")
    if claimed_clean != actual_clean:
        return False, {
            "error": f"forged leftover_pieces_check: claimed {claimed_clean}, actual {actual_clean} ({actual_leftover})"
        }

    return True, {
        "verified_mate_plies": U,
        "verified_alt_refutations": verified_alt_count,
        "verified_leftover_clean": actual_clean,
    }


def run_adversarial_sakui_tests(clean_bundle: Dict[str, Any]) -> List[Dict[str, Any]]:
    import copy
    results = []

    # A1: Valid clean sakui.cert.v1 must pass
    ok, info = verify_sakui_cert(clean_bundle)
    results.append({"id": "SAKUI_ADV_01_valid_clean", "expected": True, "actual": ok, "detail": info})

    # A2: Drop one alternative refutation -> must reject (forged CookFreeAt)
    b2 = copy.deepcopy(clean_bundle)
    if b2["cook_free_proofs"]:
        b2["cook_free_proofs"].pop()
        ok2, info2 = verify_sakui_cert(b2)
        results.append({"id": "SAKUI_ADV_02_missing_alt_refutation", "expected": False, "actual": ok2, "detail": info2})

    # A3: Forge leftover_pieces_check.mainline_clean = False (flip) -> must reject
    b3 = copy.deepcopy(clean_bundle)
    b3["leftover_pieces_check"]["mainline_clean"] = not b3["leftover_pieces_check"]["mainline_clean"]
    ok3, info3 = verify_sakui_cert(b3)
    results.append({"id": "SAKUI_ADV_03_forged_leftover_flag", "expected": False, "actual": ok3, "detail": info3})

    # A4: Under-budget alt_refutation_cert (shrink max_plies by 1) -> must reject
    b4 = copy.deepcopy(clean_bundle)
    for e in b4["cook_free_proofs"]:
        if e["alt_refutation_cert"].get("cert_kind") == "BOUNDED_NO_MATE_PROOF":
            e["alt_refutation_cert"]["max_plies"] -= 1
            break
    ok4, info4 = verify_sakui_cert(b4)
    results.append({"id": "SAKUI_ADV_04_underbudget_alt_cert", "expected": False, "actual": ok4, "detail": info4})

    return results


def main() -> int:
    print("=== TASK-17: Mudaai & Sakui Independent Reference Oracle ===")

    # Part 1: Mudaai Non-Confluence & Interposition Corpus (GMN-01 TASK-32/33 alignment)
    mudaai_cases = [
        {
            "id": "CE-SHOGI-01",
            "desc": "GMN-01 2-interposition non-confluence (explicit hand pl, 3-ply mate)",
            "sfen": "7bk/8p/9/7B1/7R1/9/9/9/9 b pl 1",
            "prefix_moves": ["2d3c+"],
            "max_plies": 5,
            "white_hand": "explicit",
        },
        {
            "id": "CE-SHOGI-02",
            "desc": "GMN-01 6-interposition non-confluence (remaining hand, 3-ply mate)",
            "sfen": "7bk/8p/9/7B1/7R1/9/9/9/9 b - 1",
            "prefix_moves": ["2d3c+"],
            "max_plies": 5,
            "white_hand": "remaining",
        },
        {
            "id": "CE-MOVING-INTERP-03",
            "desc": "GMN-01 moving-interposition chain (explicit, 5-ply mate)",
            "sfen": "7bk/6s1p/4B3s/9/6RR1/9/9/9/9 b - 1",
            "prefix_moves": ["5c4d"],
            "max_plies": 7,
            "white_hand": "explicit",
        },
    ]

    mudaai_results = []
    for mc in mudaai_cases:
        res = eval_defender_node_evasions(
            mc["sfen"], mc["prefix_moves"], mc["max_plies"], white_hand=mc["white_hand"]
        )
        res["id"] = mc["id"]
        res["desc"] = mc["desc"]
        mudaai_results.append(res)
        print(
            f"  [MUDAAI] {mc['id']:20s} evasions={res['evasion_count']} base_ply={res['base_max_total_ply']} "
            f"indiv_safe={len(res['individually_safe_mudaai'])} sim_safe={res['simultaneous_reduction_safe']} "
            f"(sim_val={res['simultaneous_collapsed_value']}) non_confluent={res['non_confluent_maximal_sets']}"
        )

    # Assert CE-SHOGI-01 & CE-SHOGI-02 non-confluence & simultaneous collapse
    assert mudaai_results[0]["base_max_total_ply"] == 3
    assert mudaai_results[0]["evasion_count"] == 2
    assert mudaai_results[0]["simultaneous_reduction_safe"] is False
    assert mudaai_results[0]["simultaneous_collapsed_value"] == 2
    assert mudaai_results[0]["non_confluent_maximal_sets"] is True

    assert mudaai_results[1]["base_max_total_ply"] == 3
    assert mudaai_results[1]["evasion_count"] == 6
    assert mudaai_results[1]["simultaneous_reduction_safe"] is False
    assert mudaai_results[1]["simultaneous_collapsed_value"] == 2
    assert mudaai_results[1]["non_confluent_maximal_sets"] is True

    # Part 2: Sakui Mainline Certification (`sakui.cert.v1`) Corpus
    sakui_cases = [
        {
            "id": "SAKUI-CLEAN-01",
            "desc": "1-ply head-gold mate, unique check, zero leftover",
            "sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "max_plies": 3,
            "white_hand": "remaining",
            "expected_status": "CERTIFIED_SAKUI_CLEAN",
        },
        {
            "id": "SAKUI-CLEAN-02",
            "desc": "5-ply corridor forced mate, unique mainline, zero leftover (explicit)",
            "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/2k1G3R b - 1",
            "max_plies": 5,
            "white_hand": "explicit",
            "expected_status": "CERTIFIED_SAKUI_CLEAN",
        },
        {
            "id": "SAKUI-COOKED-01",
            "desc": "1-ply mate with 2 distinct mating drops (G*5b and R*5b) -> COOKED",
            "sfen": "3pkp3/9/4P4/9/9/9/9/9/9 b RG 1",
            "max_plies": 3,
            "white_hand": "remaining",
            "expected_status": "COOKED",
        },
        {
            "id": "SAKUI-LEFTOVER-01",
            "desc": "1-ply unique mate with surplus Silver in hand -> COOK_FREE_WITH_LEFTOVER",
            "sfen": "4k4/9/4P4/9/9/9/9/9/9 b GS 1",
            "max_plies": 3,
            "white_hand": "remaining",
            "expected_status": "COOK_FREE_WITH_LEFTOVER",
        },
        {
            "id": "SAKUI-CORRIDOR-09",
            "desc": "9-ply Gold+Rook corridor chase, unique mainline, zero leftover",
            "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b - 1",
            "max_plies": 9,
            "white_hand": "explicit",
            "expected_status": "CERTIFIED_SAKUI_CLEAN",
        },
    ]

    sakui_summaries = []
    clean_bundle_for_adv = None
    failures = []

    for sc in sakui_cases:
        bundle = certify_sakui_mainline(sc["sfen"], sc["max_plies"], white_hand=sc["white_hand"])
        status = bundle["status"]
        cert_ok = None
        cert_info = None
        if status in ("CERTIFIED_SAKUI_CLEAN", "COOK_FREE_WITH_LEFTOVER"):
            cert_ok, cert_info = verify_sakui_cert(bundle)
            if status == "CERTIFIED_SAKUI_CLEAN" and len(bundle.get("cook_free_proofs", [])) > 0 and clean_bundle_for_adv is None:
                clean_bundle_for_adv = bundle

        ok = (status == sc["expected_status"]) and (cert_ok is None or cert_ok is True)
        if not ok:
            failures.append(sc["id"])

        summary = {
            "id": sc["id"],
            "desc": sc["desc"],
            "sfen": sc["sfen"],
            "white_hand": sc["white_hand"],
            "expected_status": sc["expected_status"],
            "actual_status": status,
            "mate_plies": bundle.get("mate_plies"),
            "sakui_pv": bundle.get("sakui_pv"),
            "alt_refutations_count": len(bundle.get("cook_free_proofs", [])),
            "cooks_found": bundle.get("cooks_found", []),
            "leftover_pieces_check": bundle.get("leftover_pieces_check"),
            "sakui_cert_verified": cert_ok,
            "sakui_cert_info": cert_info,
            "pass": ok,
        }
        sakui_summaries.append(summary)
        print(
            f"  [SAKUI ] {sc['id']:20s} status={status:24s} ply={bundle.get('mate_plies')} "
            f"alts={len(bundle.get('cook_free_proofs', [])):2d} cooks={len(bundle.get('cooks_found', []))} "
            f"cert_ok={cert_ok}"
        )

    assert clean_bundle_for_adv is not None, "Need at least one clean sakui bundle with alt proofs for adversarial tests"
    adv_results = run_adversarial_sakui_tests(clean_bundle_for_adv)
    for ar in adv_results:
        passed = (ar["actual"] == ar["expected"])
        if not passed:
            failures.append(ar["id"])
        print(f"  [ADV   ] {ar['id']:36s} expected={str(ar['expected']):5s} actual={str(ar['actual']):5s} {'PASS' if passed else 'FAIL'}")

    report = {
        "task": "TASK-17",
        "mudaai_non_confluence_corpus": mudaai_results,
        "sakui_certification_corpus": sakui_summaries,
        "adversarial_sakui_verifier_tests": adv_results,
        "provable_vs_undecidable_boundary": {
            "provable_in_oracle": [
                "Exact Layer-1 shortest mate M*(P_0) = U via dual oracle.cert.v1",
                "Safe single-edge & sequential ExactPrice-preserving mudaai classification at bounded defender nodes",
                "Mainline CookFreeAt certification (sakui.cert.v1) for all alternative legal checks on sakui_pv",
                "Terminal leftover attacker hand pieces check (mainline_clean)",
            ],
            "undecidable_or_out_of_scope": [
                "Unique canonical reduced DAG (provably non-confluent / non-unique maximal safe sets: CE-SHOGI-01/02)",
                "Budget-exhausted subtrees (UNKNOWN -> conservatively UNDECIDABLE_BUDGET, never COOK_FREE)",
                "Aesthetic / human-normative sakui tie-breaking among equally optimal maximal-resistance lines (SelectRep)",
                "Unbounded variation-tree cook-freedom beyond node budget on high-branching positions",
            ],
        },
        "overall_pass": len(failures) == 0,
        "failures": failures,
    }

    out_path = ROOT_DIR / "results" / "mudaai_sakui_report.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2, ensure_ascii=False)

    print(f"\nTASK-17 Summary: mudaai={len(mudaai_results)}/3, sakui={sum(1 for s in sakui_summaries if s['pass'])}/{len(sakui_summaries)}, adv={sum(1 for a in adv_results if a['actual']==a['expected'])}/{len(adv_results)}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
