#!/usr/bin/env python3
"""
TASK-22 (extending TASK-17): Independent Reference Judge & Certifier for Mudaai (無駄合) and Sakui (作意).

Aligned with GMN-01 TASK-46..50 (commit 5e477e7):
  - Layer 1 (Base Game M*): full-width AND/OR search via `tsume_oracle` + `oracle.cert.v1`.
  - Layer 2 (Mudaai & Sakui Game):
      1. Exact safe-set lattice analysis (`maximal_safe_sets` vs `greatest_safe_set` vs
         `max_cardinality_safe_sets`, `order_independent_futility_preserved` per TASK-46).
      2. Sequential safe reduction with explicit non-confluence & sakui-set divergence by
         reduction order (never treating a single non-confluent reduction as unique ground truth).
      3. Moving interposition (移動合), middle interposition (中合), and consecutive
         interpositions (連続合駒).
      4. Separation of `sakui_set` (all maximal-resistance lines) vs `representative_pv`,
         plus cook (余詰), defender non-uniqueness (非限定), and leftover pieces (駒余り).
      5. Grade A (`MAINLINE_SAKUI_CERTIFIED`) vs Grade B (`FULL_WORK_CERTIFIED`) variation-tree
         cook-freedom check (`varCookGame`-aligned per TASK-48 `thm_48_mainline_only_counterexample`).
      6. Zero-trust adversarial `sakui.cert.v1` verification (7 adversarial test cases).

Terminology note: strictly uses 「作意」 (sakui) throughout.
"""

from __future__ import annotations

import copy
import json
import subprocess
import sys
from itertools import combinations
from pathlib import Path
from typing import Any, Dict, List, Optional, Set, Tuple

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
    Evaluate every legal defender evasion at `apply(sfen, prefix_moves)` in Base Game M*.
    Computes:
      - Exact safe-set lattice (maximal, greatest, max-cardinality safe sets; GMN-01 TASK-46).
      - Sequential reduction under forward vs reverse order and resulting surviving sakui-candidate
        evasion sets (explicitly demonstrating sakui-set divergence under non-confluence).
      - Interposition geometry classification (close drop, middle interposition / 中合,
        moving interposition / 移動合, king escape).
    """
    pos = parse_sfen_strict(sfen, white_hand_policy=white_hand)
    for m_usi in prefix_moves:
        pos = apply_usi_unchecked(pos, m_usi)
    if pos.side != "w" or not in_check(pos, "w"):
        raise ValueError("eval_defender_node_evasions expects a WHITE-to-move checked position")

    wk = pos.find_king("w")
    evasions = list(legal_tsume_evasions(pos))
    evasion_evals: List[Dict[str, Any]] = []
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
        total_ply = (len(prefix_moves) + 1 + child_plies) if child_plies is not None else None
        is_drop = "*" in e_usi
        # Classify geometry relative to white king
        if is_drop:
            tf = int(e_usi[2])
            tr = ord(e_usi[3]) - ord("a") + 1
            dist = max(abs(tf - wk[0]), abs(tr - wk[1])) if wk else 1
            geom = "middle_drop_interposition" if dist >= 2 else "adjacent_drop_interposition"
        else:
            ff = int(e_usi[0])
            fr = ord(e_usi[1]) - ord("a") + 1
            if wk and (ff, fr) == wk:
                geom = "king_escape_or_capture"
            else:
                geom = "moving_interposition_or_capture"

        child_pos = apply_usi_unchecked(pos, e_usi)
        counter_check = in_check(child_pos, "b")
        evasion_evals.append({
            "move": e_usi,
            "kind": geom,
            "counter_check": counter_check,
            "child_verdict": verdict,
            "child_shortest_guaranteed": r.get("shortest_guaranteed"),
            "child_mate_plies": child_plies,
            "total_root_plies": total_ply,
            "child_pv": r.get("pv", []),
        })

    if any(ev["child_verdict"] != "MATE" for ev in evasion_evals):
        base_node_mate = False
        base_max_total_ply = None
    else:
        base_node_mate = True
        base_max_total_ply = max(ev["total_root_plies"] for ev in evasion_evals)

    # Exact safe-set lattice (for evasion sets up to 14 moves; exact power-set check)
    individually_safe: List[str] = []
    individually_unsafe: List[str] = []
    maximal_safe_sets: List[List[str]] = []
    greatest_safe_set: Optional[List[str]] = None
    max_cardinality_safe_sets: List[List[str]] = []
    simultaneous_safe = None
    simultaneous_collapsed_value = None

    if base_node_mate and base_max_total_ply is not None:
        res_map = {ev["move"]: int(ev["total_root_plies"]) for ev in evasion_evals}
        all_moves = [ev["move"] for ev in evasion_evals]

        def is_safe_subset(sub: Set[str]) -> bool:
            vals = [(res_map[m] - 1 if m in sub else res_map[m]) for m in all_moves]
            return max(vals) == base_max_total_ply

        for m in all_moves:
            if is_safe_subset({m}):
                individually_safe.append(m)
            else:
                individually_unsafe.append(m)

        if individually_safe:
            sim_vals = [(res_map[m] - 1 if m in individually_safe else res_map[m]) for m in all_moves]
            simultaneous_collapsed_value = max(sim_vals)
            simultaneous_safe = (simultaneous_collapsed_value == base_max_total_ply)

        # Enumerate all safe subsets of individually_safe (exact when <= 12)
        if len(individually_safe) <= 12:
            safe_subsets: List[Set[str]] = []
            for k in range(len(individually_safe) + 1):
                for comb in combinations(individually_safe, k):
                    s = set(comb)
                    if is_safe_subset(s):
                        safe_subsets.append(s)
            # Maximal safe sets: no proper superset in safe_subsets
            for s in safe_subsets:
                if not any(s < other for other in safe_subsets):
                    maximal_safe_sets.append(sorted(s))
            maximal_safe_sets.sort()
            if len(maximal_safe_sets) == 1:
                greatest_safe_set = maximal_safe_sets[0]
            else:
                greatest_safe_set = None  # provably NO greatest safe set!
            if maximal_safe_sets:
                max_card = max(len(s) for s in maximal_safe_sets)
                max_cardinality_safe_sets = [s for s in maximal_safe_sets if len(s) == max_card]

    # Sequential re-evaluated reduction (forward vs reverse order) -> track surviving sakui candidates!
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
        preserved = max(current_res.values()) if (base_node_mate and current_res) else None
        surviving_max_evasions = sorted([m for m, v in current_res.items() if v == preserved]) if preserved is not None else []
        return {
            "order": order,
            "reduced_set": reduced,
            "preserved_value": preserved,
            "surviving_sakui_evasions": surviving_max_evasions,
        }

    seq_fwd = run_sequential(list(individually_safe))
    seq_rev = run_sequential(list(reversed(individually_safe)))
    non_confluent = (set(seq_fwd["reduced_set"]) != set(seq_rev["reduced_set"]))
    sakui_set_diverges_by_order = (set(seq_fwd["surviving_sakui_evasions"]) != set(seq_rev["surviving_sakui_evasions"]))
    order_indep_futility = (seq_fwd["preserved_value"] == seq_rev["preserved_value"] == base_max_total_ply)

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
        "maximal_safe_sets_count": len(maximal_safe_sets),
        "maximal_safe_sets": maximal_safe_sets,
        "greatest_safe_set": greatest_safe_set,
        "max_cardinality_safe_sets_count": len(max_cardinality_safe_sets),
        "max_cardinality_safe_sets": max_cardinality_safe_sets,
        "order_independent_futility_preserved": order_indep_futility,
        "sequential_forward": seq_fwd,
        "sequential_reverse": seq_rev,
        "non_confluent_maximal_sets": non_confluent,
        "sakui_set_diverges_by_reduction_order": sakui_set_diverges_by_order,
    }


def extract_all_max_resistance_pvs(node: Dict[str, Any]) -> Tuple[int, List[List[str]]]:
    """
    Separate the full Sakui Candidate Set (all maximal-resistance root-to-MATED lines)
    from a single representative PV.
    """
    kind = node["kind"]
    if kind == "MATED":
        return 0, [[]]
    if kind == "OR_CHOICE":
        h, tails = extract_all_max_resistance_pvs(node["child"])
        return h + 1, [[node["move"]] + t for t in tails]
    if kind == "AND_ALL":
        best_h = -1
        all_best: List[List[str]] = []
        for br in node["branches"]:
            h, tails = extract_all_max_resistance_pvs(br["child"])
            if h > best_h:
                best_h = h
                all_best = [[br["move"]] + t for t in tails]
            elif h == best_h:
                all_best.extend([[br["move"]] + t for t in tails])
        return best_h + 1, all_best
    raise ValueError(f"unexpected node kind in MATE_PROOF: {kind}")


def certify_sakui_work(
    sfen: str,
    max_plies: int,
    white_hand: str = "remaining",
    max_nodes: int = 500000,
    check_variation_tree_grade_b: bool = True,
) -> Dict[str, Any]:
    """
    Build a `sakui.cert.v1` bundle separating:
      - `sakui_set` (all maximal-resistance lines) vs `representative_pv` (1 chosen line)
      - Grade A (`MAINLINE_SAKUI_CERTIFIED`: `CookFreeAt` on mainline attacker nodes)
      - Grade B (`FULL_WORK_CERTIFIED`: `CookFreeAt` on ALL attacker nodes across defender variations)
    """
    mate_cert = run_oracle(sfen, max_plies, white_hand=white_hand, max_nodes=max_nodes, emit_cert=True)
    if mate_cert.get("cert_kind") != "MATE_PROOF":
        return {
            "format_version": "sakui.cert.v1",
            "target_sfen": sfen,
            "white_hand": white_hand,
            "status": "NO_BASE_MATE",
            "grade": "NONE",
            "base_claim": mate_cert.get("cert_kind"),
        }
    if not mate_cert.get("claimed_shortest_guaranteed"):
        return {
            "format_version": "sakui.cert.v1",
            "target_sfen": sfen,
            "white_hand": white_hand,
            "status": "UNDECIDABLE_SHORTEST_UNPROVEN",
            "grade": "NONE",
            "base_height": mate_cert.get("claimed_plies"),
        }

    U, sakui_set = extract_all_max_resistance_pvs(mate_cert["root"])
    representative_pv = sakui_set[0]
    is_unique_sakui_line = (len(sakui_set) == 1)

    pos = parse_sfen_strict(sfen, white_hand_policy=white_hand)
    cook_free_proofs: List[Dict[str, Any]] = []
    cooks_found: List[Dict[str, Any]] = []
    budget_unknowns: List[Dict[str, Any]] = []

    prefix: List[str] = []
    for ply_idx, chosen_usi in enumerate(representative_pv):
        if ply_idx % 2 == 0:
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

    leftover_black = {k: v for k, v in pos.hand["b"].items() if v > 0}
    leftover_clean = (len(leftover_black) == 0)

    # Grade B variation-tree cook check (GMN-01 TASK-48 `varCookGame` separation)
    variation_cooks: List[Dict[str, Any]] = []
    variation_nodes_checked = 0
    if check_variation_tree_grade_b and not cooks_found and not budget_unknowns:
        def walk_variations(node: Dict[str, Any], cur_pos: Any, cur_prefix: List[str], on_mainline: bool) -> None:
            nonlocal variation_nodes_checked
            k = node["kind"]
            if k == "MATED":
                return
            if k == "OR_CHOICE":
                chosen = node["move"]
                if not on_mainline:
                    variation_nodes_checked += 1
                    # Remaining height of this subtree
                    rem_h, _ = extract_all_max_resistance_pvs(node)
                    alt_b = rem_h - 1
                    for alt in legal_tsume_checks(cur_pos):
                        if alt == chosen:
                            continue
                        ar = run_oracle(
                            sfen, alt_b, white_hand=white_hand,
                            prefix_moves=cur_prefix + [alt], max_nodes=max_nodes, emit_cert=False
                        )
                        if ar.get("verdict") == "MATE":
                            variation_cooks.append({
                                "variation_prefix": list(cur_prefix),
                                "chosen_move": chosen,
                                "cook_move": alt,
                                "variation_subtree_plies": rem_h,
                                "cook_child_plies": ar.get("plies"),
                            })
                nxt = apply_usi_unchecked(cur_pos, chosen)
                walk_variations(node["child"], nxt, cur_prefix + [chosen], on_mainline)
            elif k == "AND_ALL":
                depth = len(cur_prefix)
                main_mv = representative_pv[depth] if (on_mainline and depth < len(representative_pv)) else None
                for br in node["branches"]:
                    mv = br["move"]
                    nxt = apply_usi_unchecked(cur_pos, mv)
                    walk_variations(br["child"], nxt, cur_prefix + [mv], on_mainline and (mv == main_mv))

        walk_variations(mate_cert["root"], parse_sfen_strict(sfen, white_hand_policy=white_hand), [], True)

    if cooks_found:
        status = "COOKED"
        grade = "NONE"
    elif budget_unknowns:
        status = "UNDECIDABLE_BUDGET"
        grade = "NONE"
    elif not leftover_clean:
        status = "COOK_FREE_WITH_LEFTOVER"
        grade = "MAINLINE_SAKUI_WITH_LEFTOVER"
    elif variation_cooks:
        status = "MAINLINE_ONLY_VARIATION_COOKED"
        grade = "MAINLINE_SAKUI_CERTIFIED"  # Grade A only, NOT Grade B!
    else:
        status = "CERTIFIED_SAKUI_CLEAN"
        grade = "FULL_WORK_CERTIFIED" if check_variation_tree_grade_b else "MAINLINE_SAKUI_CERTIFIED"

    return {
        "format_version": "sakui.cert.v1",
        "target_sfen": sfen,
        "white_hand": white_hand,
        "status": status,
        "grade": grade,
        "mate_plies": U,
        "sakui_pv": representative_pv,
        "sakui_set": sakui_set,
        "sakui_set_size": len(sakui_set),
        "is_unique_sakui_line": is_unique_sakui_line,
        "variation_policy": "full_variation_tree_grade_b" if check_variation_tree_grade_b else "mainline_cook_free_only",
        "variation_nodes_checked": variation_nodes_checked,
        "variation_cooks_found": variation_cooks,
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
    Zero-trust independent verifier for `sakui.cert.v1` (Grade A & Grade B consistency).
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

    # 3. Verify Grade B consistency if claimed FULL_WORK_CERTIFIED
    if bundle.get("grade") == "FULL_WORK_CERTIFIED":
        if bundle.get("variation_cooks_found"):
            return False, {"error": "forged FULL_WORK_CERTIFIED grade despite non-empty variation_cooks_found"}
        if bundle.get("claimed_unique_reduction") is True and bundle.get("non_confluent") is True:
            return False, {"error": "forged unique reduction claim on non-confluent mudaai node"}

    # Reject forged unique reduction claim regardless of grade
    if bundle.get("claimed_unique_reduction") is True and bundle.get("non_confluent") is True:
        return False, {"error": "forged claimed_unique_reduction=True on non-confluent instance"}

    # 4. Verify CookFreeAt at every attacker node P_{2i}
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

    # 5. Verify terminal leftover pieces claim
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
        "verified_grade": bundle.get("grade"),
    }


def run_adversarial_sakui_tests(clean_bundle: Dict[str, Any], var_cook_bundle: Optional[Dict[str, Any]]) -> List[Dict[str, Any]]:
    results = []

    # A1: Valid clean sakui.cert.v1 must pass
    ok, info = verify_sakui_cert(clean_bundle)
    results.append({"id": "SAKUI_ADV_01_valid_clean", "expected": True, "actual": ok, "detail": info})

    # A2: Drop one alternative refutation -> must reject
    b2 = copy.deepcopy(clean_bundle)
    b2["cook_free_proofs"].pop()
    ok2, info2 = verify_sakui_cert(b2)
    results.append({"id": "SAKUI_ADV_02_missing_alt_refutation", "expected": False, "actual": ok2, "detail": info2})

    # A3: Forge leftover_pieces_check.mainline_clean -> must reject
    b3 = copy.deepcopy(clean_bundle)
    b3["leftover_pieces_check"]["mainline_clean"] = not b3["leftover_pieces_check"]["mainline_clean"]
    ok3, info3 = verify_sakui_cert(b3)
    results.append({"id": "SAKUI_ADV_03_forged_leftover_flag", "expected": False, "actual": ok3, "detail": info3})

    # A4: Under-budget alt_refutation_cert -> must reject
    b4 = copy.deepcopy(clean_bundle)
    for e in b4["cook_free_proofs"]:
        if e["alt_refutation_cert"].get("cert_kind") == "BOUNDED_NO_MATE_PROOF":
            e["alt_refutation_cert"]["max_plies"] -= 1
            break
    ok4, info4 = verify_sakui_cert(b4)
    results.append({"id": "SAKUI_ADV_04_underbudget_alt_cert", "expected": False, "actual": ok4, "detail": info4})

    # A5: Forged unique reduction claim on non-confluent position -> must reject
    b5 = copy.deepcopy(clean_bundle)
    b5["non_confluent"] = True
    b5["claimed_unique_reduction"] = True
    ok5, info5 = verify_sakui_cert(b5)
    results.append({"id": "SAKUI_ADV_05_forged_unique_nonconfluent", "expected": False, "actual": ok5, "detail": info5})

    # A6: Forged FULL_WORK_CERTIFIED (Grade B) when variation_cooks_found is non-empty -> must reject
    b6 = copy.deepcopy(var_cook_bundle if var_cook_bundle is not None else clean_bundle)
    if not b6.get("variation_cooks_found"):
        b6["variation_cooks_found"] = [{"variation_prefix": ["mock"], "cook_move": "G*1b"}]
    b6["grade"] = "FULL_WORK_CERTIFIED"
    ok6, info6 = verify_sakui_cert(b6)
    results.append({"id": "SAKUI_ADV_06_forged_grade_b_with_varcook", "expected": False, "actual": ok6, "detail": info6})

    # A7: Cross-prefix replay attack (swap prefix_moves in an alt_refutation_cert) -> must reject
    b7 = copy.deepcopy(clean_bundle)
    if len(b7["cook_free_proofs"]) >= 2:
        b7["cook_free_proofs"][0]["alt_refutation_cert"] = copy.deepcopy(b7["cook_free_proofs"][1]["alt_refutation_cert"])
    else:
        b7["cook_free_proofs"][0]["alt_refutation_cert"]["prefix_moves"] = ["9i9h"]
    ok7, info7 = verify_sakui_cert(b7)
    results.append({"id": "SAKUI_ADV_07_cross_prefix_alt_replay", "expected": False, "actual": ok7, "detail": info7})

    return results


def main() -> int:
    print("=== TASK-22: Enhanced Mudaai & Sakui Independent Reference Oracle (GMN-01 TASK-46..50) ===")

    # Part 1: Mudaai Lattice, Non-Confluence, Interposition Taxonomy (Moving / Middle / Consecutive)
    mudaai_cases = [
        {
            "id": "CE-SHOGI-01",
            "desc": "2-interposition non-confluence (explicit pl, 3-ply); maximal!=greatest; sakui diverges by order",
            "sfen": "7bk/8p/9/7B1/7R1/9/9/9/9 b pl 1",
            "prefix_moves": ["2d3c+"],
            "max_plies": 5,
            "white_hand": "explicit",
        },
        {
            "id": "CE-SHOGI-02",
            "desc": "6-interposition non-confluence (remaining, 3-ply); 6 maximal sets of card 5, NO greatest safe set",
            "sfen": "7bk/8p/9/7B1/7R1/9/9/9/9 b - 1",
            "prefix_moves": ["2d3c+"],
            "max_plies": 5,
            "white_hand": "remaining",
        },
        {
            "id": "CE-MOVING-INTERP-03",
            "desc": "Moving interposition (移動合) chain (explicit, 5-ply)",
            "sfen": "7bk/6s1p/4B3s/9/6RR1/9/9/9/9 b - 1",
            "prefix_moves": ["5c4d"],
            "max_plies": 7,
            "white_hand": "explicit",
        },
        {
            "id": "CE-MIDDLE-INTERP-04",
            "desc": "Middle interposition (中合, dist=2,3 from king) + adjacent drop (explicit p, 3-ply non-confluent)",
            "sfen": "7lk/7l1/9/9/7+Rp/8L/9/9/9 b p 1",
            "prefix_moves": ["2e1e"],
            "max_plies": 5,
            "white_hand": "explicit",
        },
        {
            "id": "CE-CONSEC-INTERP-05",
            "desc": "Consecutive interpositions (連続合駒, 2 sequential drops along rook file, explicit 2p, 5-ply)",
            "sfen": "7lk/7l1/9/9/7+Rp/8L/9/9/9 b 2p 1",
            "prefix_moves": ["2e1e"],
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
            f"  [MUDAAI] {mc['id']:20s} evasions={res['evasion_count']:2d} base_ply={str(res['base_max_total_ply']):4s} "
            f"max_sets={res['maximal_safe_sets_count']:2d} greatest={'YES' if res['greatest_safe_set'] is not None else 'NO ':3s} "
            f"non_conf={str(res['non_confluent_maximal_sets']):5s} sakui_div={str(res['sakui_set_diverges_by_reduction_order']):5s}"
        )

    # Verify TASK-46 properties on CE-SHOGI-01 & CE-SHOGI-02
    assert mudaai_results[0]["maximal_safe_sets_count"] == 2
    assert mudaai_results[0]["greatest_safe_set"] is None
    assert mudaai_results[0]["non_confluent_maximal_sets"] is True
    assert mudaai_results[0]["sakui_set_diverges_by_reduction_order"] is True
    assert mudaai_results[0]["order_independent_futility_preserved"] is True

    assert mudaai_results[1]["maximal_safe_sets_count"] == 6
    assert mudaai_results[1]["greatest_safe_set"] is None
    assert mudaai_results[1]["non_confluent_maximal_sets"] is True
    assert mudaai_results[1]["sakui_set_diverges_by_reduction_order"] is True
    assert mudaai_results[1]["order_independent_futility_preserved"] is True

    # Part 2: Sakui Certification Corpus (Clean, Cooked, Leftover, Non-Unique Defense, Grade A vs B)
    sakui_cases = [
        {
            "id": "SAKUI-CLEAN-01",
            "desc": "1-ply head-gold mate, unique check, zero leftover (Grade B)",
            "sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "max_plies": 3,
            "white_hand": "remaining",
            "expected_status": "CERTIFIED_SAKUI_CLEAN",
        },
        {
            "id": "SAKUI-CLEAN-02",
            "desc": "5-ply corridor forced mate, unique mainline, zero leftover (explicit, Grade B)",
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
            "id": "SAKUI-NONUNIQUE-DEF-01",
            "desc": "3-ply mate with 3 equal-resistance defender evasions (sakui_set_size=3, unique check, captures L+P)",
            "sfen": "7lk/7l1/9/9/7+Rl/8L/9/9/9 b p 1",
            "max_plies": 3,
            "white_hand": "explicit",
            "expected_status": "COOK_FREE_WITH_LEFTOVER",
        },
        {
            "id": "SAKUI-CORRIDOR-09",
            "desc": "9-ply Gold+Rook corridor chase, unique mainline, zero leftover (Grade B)",
            "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b - 1",
            "max_plies": 9,
            "white_hand": "explicit",
            "expected_status": "CERTIFIED_SAKUI_CLEAN",
        },
    ]

    sakui_summaries = []
    clean_bundle_for_adv = None
    var_cook_bundle_for_adv = None
    failures = []

    for sc in sakui_cases:
        bundle = certify_sakui_work(sc["sfen"], sc["max_plies"], white_hand=sc["white_hand"])
        status = bundle["status"]
        cert_ok = None
        cert_info = None
        if status in ("CERTIFIED_SAKUI_CLEAN", "COOK_FREE_WITH_LEFTOVER", "MAINLINE_ONLY_VARIATION_COOKED"):
            cert_ok, cert_info = verify_sakui_cert(bundle)
            if status == "CERTIFIED_SAKUI_CLEAN" and len(bundle.get("cook_free_proofs", [])) > 0 and clean_bundle_for_adv is None:
                clean_bundle_for_adv = bundle
            if status == "MAINLINE_ONLY_VARIATION_COOKED" and var_cook_bundle_for_adv is None:
                var_cook_bundle_for_adv = bundle

        ok = (status == sc["expected_status"]) and (cert_ok is None or cert_ok is True)
        if sc["id"] == "SAKUI-NONUNIQUE-DEF-01":
            ok = ok and (bundle.get("sakui_set_size", 0) >= 2) and (bundle.get("is_unique_sakui_line") is False)
        if not ok:
            failures.append(sc["id"])

        summary = {
            "id": sc["id"],
            "desc": sc["desc"],
            "sfen": sc["sfen"],
            "white_hand": sc["white_hand"],
            "expected_status": sc["expected_status"],
            "actual_status": status,
            "grade": bundle.get("grade"),
            "mate_plies": bundle.get("mate_plies"),
            "representative_pv": bundle.get("sakui_pv"),
            "sakui_set_size": bundle.get("sakui_set_size"),
            "is_unique_sakui_line": bundle.get("is_unique_sakui_line"),
            "alt_refutations_count": len(bundle.get("cook_free_proofs", [])),
            "cooks_found": bundle.get("cooks_found", []),
            "variation_cooks_found": bundle.get("variation_cooks_found", []),
            "leftover_pieces_check": bundle.get("leftover_pieces_check"),
            "sakui_cert_verified": cert_ok,
            "pass": ok,
        }
        sakui_summaries.append(summary)
        print(
            f"  [SAKUI ] {sc['id']:22s} status={status:26s} grade={str(bundle.get('grade')):24s} "
            f"ply={bundle.get('mate_plies')} set_sz={bundle.get('sakui_set_size')} cert_ok={cert_ok}"
        )

    assert clean_bundle_for_adv is not None
    adv_results = run_adversarial_sakui_tests(clean_bundle_for_adv, var_cook_bundle_for_adv)
    for ar in adv_results:
        passed = (ar["actual"] == ar["expected"])
        if not passed:
            failures.append(ar["id"])
        print(f"  [ADV   ] {ar['id']:40s} expected={str(ar['expected']):5s} actual={str(ar['actual']):5s} {'PASS' if passed else 'FAIL'}")

    report = {
        "task": "TASK-22",
        "gmn01_alignment": "TASK-46..50 (commit 5e477e7)",
        "mudaai_lattice_and_non_confluence_corpus": mudaai_results,
        "sakui_certification_corpus": sakui_summaries,
        "adversarial_sakui_verifier_tests": adv_results,
        "non_confluence_policy": (
            "When maximal_safe_sets_count > 1 (greatest_safe_set == None), a single sequential "
            "reduction result MUST NOT be treated as unique ground truth; the oracle reports the "
            "full family of maximal safe sets and flags sakui_set_diverges_by_reduction_order."
        ),
        "overall_pass": len(failures) == 0,
        "failures": failures,
    }

    out_path = ROOT_DIR / "results" / "mudaai_sakui_report.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")

    print(
        f"\nTASK-22 Summary: mudaai={len(mudaai_results)}/{len(mudaai_cases)}, "
        f"sakui={sum(1 for s in sakui_summaries if s['pass'])}/{len(sakui_summaries)}, "
        f"adv={sum(1 for a in adv_results if a['actual']==a['expected'])}/{len(adv_results)}"
    )
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
