#!/usr/bin/env python3
"""
TASK-08: `oracle.cert.v1` -> `positional.nomate.v1` Normalizer & Zero-Trust Verifier.

Collapse Lemma (PROVEN for empty-history root under ContractB + exact + rep_threshold=2):
  Given a verified UNBOUNDED_NO_MATE_PROOF tree T from an empty-history OR root:
    - Every distinct OR ExactKey u appearing in T is expanded at least once as OR_ALL
      (or NO_CHECKS), because a REPETITION leaf only occurs when u already appeared
      higher on the same path, where it was expanded as OR_ALL.
    - Every distinct AND ExactKey v appearing in T is expanded at least once as AND_CHOICE
      (never MATED), for the same ancestor-expansion reason.
    - Fixing ANY single escaping move sigma(v) from v's AND_CHOICE occurrences yields a
      closed, memoryless (positional) defender trap:
        * For every u in V_OR and every m in Checks(u), apply(u, m) in V_AND.
        * For every v in V_AND, sigma(v) in Evasions(v) and apply(v, sigma(v)) in V_OR.
    - BFS pruning from root retains only states reachable under sigma, producing a minimal
      `positional.nomate.v1` graph whose semantics preservation is independently verified
      by `verify_positional_nomate` without trusting the solver or normalizer.
"""

import argparse
import copy
import json
import subprocess
import sys
from collections import deque
from pathlib import Path
from typing import Any, Dict, List, Set, Tuple

VERIFIER_DIR = Path(__file__).resolve().parent
ROOT_DIR = VERIFIER_DIR.parent
sys.path.insert(0, str(VERIFIER_DIR))

from cert_checker import verify_certificate  # noqa: E402
from independent_shogi import (  # noqa: E402
    PyPosition,
    apply_usi_unchecked,
    in_check,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)


def normalize_oracle_cert_to_positional(cert: Dict[str, Any]) -> Dict[str, Any]:
    """
    Convert a verified empty-history `oracle.cert.v1` UNBOUNDED_NO_MATE_PROOF tree
    into a closed, memoryless `positional.nomate.v1` strategy graph.
    """
    ok, vinfo = verify_certificate(cert)
    if not ok:
        raise ValueError(f"input oracle.cert.v1 failed verification: {vinfo.get('error')}")
    if cert.get("cert_kind") != "UNBOUNDED_NO_MATE_PROOF":
        raise ValueError(f"normalizer requires UNBOUNDED_NO_MATE_PROOF, got {cert.get('cert_kind')}")
    if cert.get("prefix_moves"):
        raise ValueError("normalizer requires empty prefix_moves (empty-history root)")

    pol = cert.get("policy", {})
    if pol.get("history_contract") != "contract_b":
        raise ValueError(f"normalizer requires contract_b, got {pol.get('history_contract')}")
    if pol.get("rep_key") != "exact":
        raise ValueError(f"normalizer requires rep_key=exact, got {pol.get('rep_key')}")
    if int(pol.get("rep_threshold", 2)) != 2:
        raise ValueError(f"normalizer requires rep_threshold=2, got {pol.get('rep_threshold')}")

    white_hand = pol.get("white_hand", "remaining")
    root_pos = parse_sfen_strict(cert["initial_sfen"], white_hand_policy=white_hand)
    if root_pos.side != "b":
        raise ValueError("normalizer requires OR (black-to-move) root")

    # Collect all OR_ALL / NO_CHECKS and AND_CHOICE expansions keyed by ExactKey
    or_transitions: Dict[Tuple, Dict[str, Tuple]] = {}
    and_all_choices: Dict[Tuple, List[Tuple[str, Tuple]]] = {}
    tree_nodes = 0

    def walk(node: Dict[str, Any], cur_pos: PyPosition):
        nonlocal tree_nodes
        tree_nodes += 1
        kind = node["kind"]
        k = cur_pos.exact_key()
        if kind == "REPETITION":
            return
        elif kind == "NO_CHECKS":
            or_transitions.setdefault(k, {})
        elif kind == "OR_ALL":
            trans = or_transitions.setdefault(k, {})
            for br in node["branches"]:
                mv = br["move"]
                nxt = apply_usi_unchecked(cur_pos, mv)
                trans[mv] = nxt.exact_key()
                walk(br["child"], nxt)
        elif kind == "AND_CHOICE":
            mv = node["move"]
            nxt = apply_usi_unchecked(cur_pos, mv)
            and_all_choices.setdefault(k, []).append((mv, nxt.exact_key()))
            walk(node["child"], nxt)
        else:
            raise ValueError(f"unexpected node kind in UNBOUNDED_NO_MATE_PROOF: {kind}")

    walk(cert["root"], root_pos)

    multi_choice_and = sum(
        1 for choices in and_all_choices.values() if len({mv for mv, _ in choices}) > 1
    )

    # Collapse: pick a single deterministic escaping move per AND ExactKey
    # (first observed choice from the verified proof tree; Collapse Lemma guarantees closure)
    sigma: Dict[Tuple, Tuple[str, Tuple]] = {}
    for k, choices in and_all_choices.items():
        sigma[k] = choices[0]

    # BFS from root_key to prune unreachable states under sigma
    root_key = root_pos.exact_key()
    assert root_key in or_transitions, "root OR state must be expanded"

    visited_or: Set[Tuple] = {root_key}
    visited_and: Set[Tuple] = set()
    q = deque([("OR", root_key)])

    while q:
        role, k = q.popleft()
        if role == "OR":
            for mv, nxt_k in or_transitions[k].items():
                if nxt_k not in visited_and:
                    assert nxt_k in sigma, "Collapse Lemma invariant violated: missing AND state"
                    visited_and.add(nxt_k)
                    q.append(("AND", nxt_k))
        else:
            _, nxt_k = sigma[k]
            if nxt_k not in visited_or:
                assert nxt_k in or_transitions, "Collapse Lemma invariant violated: missing OR state"
                visited_or.add(nxt_k)
                q.append(("OR", nxt_k))

    # Assign compact deterministic state IDs (BFS order starting from S0 = root)
    id_map: Dict[Tuple[str, Tuple], str] = {}
    states_json: Dict[str, Any] = {}
    bfs_order: List[Tuple[str, Tuple]] = [("OR", root_key)]
    seen_order: Set[Tuple[str, Tuple]] = {("OR", root_key)}

    idx = 0
    while idx < len(bfs_order):
        role, k = bfs_order[idx]
        sid = f"S{idx}"
        id_map[(role, k)] = sid
        if role == "OR":
            for mv in sorted(or_transitions[k].keys()):
                nxt_item = ("AND", or_transitions[k][mv])
                if nxt_item not in seen_order:
                    seen_order.add(nxt_item)
                    bfs_order.append(nxt_item)
        else:
            _, nxt_k = sigma[k]
            nxt_item = ("OR", nxt_k)
            if nxt_item not in seen_order:
                seen_order.add(nxt_item)
                bfs_order.append(nxt_item)
        idx += 1

    for role, k in bfs_order:
        sid = id_map[(role, k)]
        if role == "OR":
            states_json[sid] = {
                "role": "OR",
                "checks": {
                    mv: id_map[("AND", or_transitions[k][mv])]
                    for mv in sorted(or_transitions[k].keys())
                },
            }
        else:
            mv, nxt_k = sigma[k]
            states_json[sid] = {
                "role": "AND",
                "evasion": mv,
                "next": id_map[("OR", nxt_k)],
            }

    total_before_prune = len(or_transitions) + len(and_all_choices)
    total_after_prune = len(visited_or) + len(visited_and)

    return {
        "schema": "positional.nomate.v1",
        "source_schema": cert["schema"],
        "initial_sfen": cert["initial_sfen"],
        "policy": pol,
        "root_state_id": "S0",
        "states": states_json,
        "stats": {
            "source_tree_nodes": tree_nodes,
            "source_distinct_or_states": len(or_transitions),
            "source_distinct_and_states": len(and_all_choices),
            "source_multi_choice_and_states": multi_choice_and,
            "normalized_or_states": len(visited_or),
            "normalized_and_states": len(visited_and),
            "pruned_unreachable_states": total_before_prune - total_after_prune,
        },
    }


def verify_positional_nomate(pcert: Dict[str, Any]) -> Tuple[bool, Dict[str, Any]]:
    """
    Zero-trust independent verifier for `positional.nomate.v1`.
    Replays all transitions from `initial_sfen` using `independent_shogi.py` and proves:
      1. `root_state_id` is an OR state matching `initial_sfen`.
      2. Every reachable OR state covers 100% of legal checking moves (or has 0 checks).
      3. Every reachable AND state is in check, non-mated, and specifies a single legal
         evasion leading to a closed OR state.
      4. Every state ID maps to a unique consistent ExactKey across all incoming edges.
    """
    if pcert.get("schema") != "positional.nomate.v1":
        return False, {"error": f"unsupported schema: {pcert.get('schema')}"}

    states = pcert.get("states")
    root_id = pcert.get("root_state_id")
    if not isinstance(states, dict) or root_id not in states:
        return False, {"error": "missing states dict or root_state_id"}

    pol = pcert.get("policy", {})
    white_hand = pol.get("white_hand", "remaining")
    def_uchifuzume = pol.get("def_uchifuzume", "forbid")

    try:
        root_pos = parse_sfen_strict(pcert["initial_sfen"], white_hand_policy=white_hand)
    except Exception as e:
        return False, {"error": f"invalid initial_sfen: {e}"}

    if root_pos.side != "b":
        return False, {"error": "root position is not black-to-move (OR)"}

    # Map state_id -> verified PyPosition (and exact_key)
    resolved: Dict[str, PyPosition] = {root_id: root_pos}
    resolved_keys: Dict[str, Tuple] = {root_id: root_pos.exact_key()}
    q = deque([root_id])
    verified_or = 0
    verified_and = 0
    edges_checked = 0

    while q:
        sid = q.popleft()
        st = states.get(sid)
        if not isinstance(st, dict):
            return False, {"error": f"state {sid} is not an object"}
        pos = resolved[sid]
        role = st.get("role")

        if role == "OR":
            if pos.side != "b":
                return False, {"error": f"OR state {sid} has non-black side {pos.side}"}
            checks_map = st.get("checks")
            if not isinstance(checks_map, dict):
                return False, {"error": f"OR state {sid} missing checks dict"}
            legal = legal_tsume_checks(pos, def_uchifuzume)
            if set(checks_map.keys()) != set(legal):
                missing = sorted(set(legal) - set(checks_map.keys()))
                extra = sorted(set(checks_map.keys()) - set(legal))
                return False, {
                    "error": f"OR state {sid} check coverage mismatch: missing={missing[:5]}, extra={extra[:5]}"
                }
            verified_or += 1
            for mv, nxt_sid in checks_map.items():
                edges_checked += 1
                if nxt_sid not in states:
                    return False, {"error": f"OR state {sid} move {mv} points to missing state {nxt_sid}"}
                if states[nxt_sid].get("role") != "AND":
                    return False, {"error": f"OR state {sid} move {mv} points to non-AND state {nxt_sid}"}
                nxt_pos = apply_usi_unchecked(pos, mv)
                nxt_key = nxt_pos.exact_key()
                if nxt_sid in resolved_keys:
                    if resolved_keys[nxt_sid] != nxt_key:
                        return False, {"error": f"state {nxt_sid} ExactKey mismatch along edge {sid}--{mv}-->{nxt_sid}"}
                else:
                    resolved[nxt_sid] = nxt_pos
                    resolved_keys[nxt_sid] = nxt_key
                    q.append(nxt_sid)

        elif role == "AND":
            if pos.side != "w" or not in_check(pos, "w"):
                return False, {"error": f"AND state {sid} is not defender-in-check"}
            evasions = legal_tsume_evasions(pos, def_uchifuzume)
            if not evasions:
                return False, {"error": f"AND state {sid} is MATED (0 evasions)"}
            ev = st.get("evasion")
            nxt_sid = st.get("next")
            if ev not in evasions:
                return False, {"error": f"AND state {sid} illegal evasion {ev}"}
            if nxt_sid not in states:
                return False, {"error": f"AND state {sid} evasion {ev} points to missing state {nxt_sid}"}
            if states[nxt_sid].get("role") != "OR":
                return False, {"error": f"AND state {sid} evasion {ev} points to non-OR state {nxt_sid}"}
            edges_checked += 1
            verified_and += 1
            nxt_pos = apply_usi_unchecked(pos, ev)
            nxt_key = nxt_pos.exact_key()
            if nxt_sid in resolved_keys:
                if resolved_keys[nxt_sid] != nxt_key:
                    return False, {"error": f"state {nxt_sid} ExactKey mismatch along edge {sid}--{ev}-->{nxt_sid}"}
            else:
                resolved[nxt_sid] = nxt_pos
                resolved_keys[nxt_sid] = nxt_key
                q.append(nxt_sid)

        else:
            return False, {"error": f"state {sid} has invalid role {role}"}

    return True, {
        "verified_schema": "positional.nomate.v1",
        "verified_or_states": verified_or,
        "verified_and_states": verified_and,
        "edges_checked": edges_checked,
    }


def _emit_oracle_cert(oracle_bin: Path, sfen: str, max_plies: int, extra: List[str] = None) -> Dict[str, Any]:
    cmd = [str(oracle_bin), "--sfen", sfen, "--max-plies", str(max_plies), "--emit-cert", "-"]
    if extra:
        cmd.extend(extra)
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def run_adversarial_tests(oracle_bin: Path) -> Tuple[int, int, List[str]]:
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

    # N01: Valid normalization on a cyclic UNBOUNDED_NO_MATE_PROOF
    sfen_cyc = "9/9/9/3lll3/3nkn3/3R5/9/9/9 b - 1"
    c_cyc = _emit_oracle_cert(oracle_bin, sfen_cyc, 7)
    p_cyc = normalize_oracle_cert_to_positional(c_cyc)
    ok, info = verify_positional_nomate(p_cyc)
    expect("N01_valid_positional_nomate_cycle", ok and info["verified_or_states"] >= 1, str(info))

    # N02: Reject non-empty prefix_moves in normalizer
    c_pref = _emit_oracle_cert(oracle_bin, "9/9/9/9/4k4/3R5/9/9/9 b - 1", 0, ["--prefix-moves", "6f5f 5e6e 5f6f 6e5e"])
    try:
        normalize_oracle_cert_to_positional(c_pref)
        expect("N02_reject_nonempty_prefix", False, "unexpectedly succeeded")
    except ValueError as e:
        expect("N02_reject_nonempty_prefix", "empty prefix_moves" in str(e), str(e))

    # N03: Reject BOUNDED_NO_MATE_PROOF in normalizer
    c_bnm = _emit_oracle_cert(oracle_bin, "7kl/9/7G1/9/9/9/9/9/9 b RP 1", 1)
    try:
        normalize_oracle_cert_to_positional(c_bnm)
        expect("N03_reject_bounded_nomate", False, "unexpectedly succeeded")
    except ValueError as e:
        expect("N03_reject_bounded_nomate", "UNBOUNDED_NO_MATE_PROOF" in str(e), str(e))

    # N04: Tamper positional cert — drop one legal check from S0 -> MUST REJECT
    t = copy.deepcopy(p_cyc)
    first_mv = next(iter(t["states"]["S0"]["checks"].keys()))
    del t["states"]["S0"]["checks"][first_mv]
    ok, info = verify_positional_nomate(t)
    expect("N04_reject_missing_check_in_positional", not ok and "check coverage mismatch" in info.get("error", ""), str(info))

    # N05: Tamper positional cert — replace AND evasion with illegal move -> MUST REJECT
    t = copy.deepcopy(p_cyc)
    and_sid = next(sid for sid, st in t["states"].items() if st["role"] == "AND")
    t["states"][and_sid]["evasion"] = "9a9b"
    ok, info = verify_positional_nomate(t)
    expect("N05_reject_illegal_evasion_in_positional", not ok and "illegal evasion" in info.get("error", ""), str(info))

    # N06: Tamper positional cert — redirect AND next to wrong OR state (ExactKey mismatch) -> MUST REJECT
    # Find a positional cert with >=2 OR states, or swap target with S0 if distinct
    sfen_multi = "6gkl/9/6G2/9/9/9/9/9/9 b - 1"
    c_m = _emit_oracle_cert(oracle_bin, sfen_multi, 7)
    p_m = normalize_oracle_cert_to_positional(c_m)
    or_sids = [sid for sid, st in p_m["states"].items() if st["role"] == "OR"]
    and_sids = [sid for sid, st in p_m["states"].items() if st["role"] == "AND"]
    if len(or_sids) >= 2 and and_sids:
        t = copy.deepcopy(p_m)
        a0 = and_sids[0]
        cur_next = t["states"][a0]["next"]
        alt_or = next(s for s in or_sids if s != cur_next)
        t["states"][a0]["next"] = alt_or
        ok, info = verify_positional_nomate(t)
        expect("N06_reject_exactkey_mismatch_edge", not ok and "ExactKey mismatch" in info.get("error", ""), str(info))
    else:
        expect("N06_reject_exactkey_mismatch_edge", False, "need >=2 OR states")

    # N07: Tamper positional cert — dangling state ID -> MUST REJECT
    t = copy.deepcopy(p_cyc)
    and_sid = next(sid for sid, st in t["states"].items() if st["role"] == "AND")
    t["states"][and_sid]["next"] = "S9999"
    ok, info = verify_positional_nomate(t)
    expect("N07_reject_dangling_state_id", not ok and "missing state" in info.get("error", ""), str(info))

    return passed, failed, notes


def run_g5_regression(oracle_bin: Path) -> Dict[str, Any]:
    """
    Reproduce the exact G5 corpus (28 curated + 200 seed-20261215 randomized tight boxes),
    normalize ALL UNBOUNDED_NO_MATE_PROOF trees (including all 23 multi-choice AND cases)
    to `positional.nomate.v1`, and verify 100% zero-trust semantics preservation.
    """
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
        for _ in range(rng.choice([1, 2])):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(att_pool)
        for _ in range(rng.choice([1, 2, 3])):
            sq = (rng.randint(1, 4), rng.randint(1, 3))
            if sq not in board:
                board[sq] = rng.choice(def_pool)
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
        if in_check(pos, "w") or not legal_tsume_checks(pos):
            continue
        seen_sfens.add(sfen)
        g5_candidates.append(sfen)
        gen_added += 1

    total_unm = 0
    multi_choice_cases = []
    verified_positional = 0
    failed_cases = []

    for sfen in g5_candidates:
        try:
            parse_sfen_strict(sfen)
        except ValueError:
            continue
        c = _emit_oracle_cert(oracle_bin, sfen, 7, ["--max-nodes", "200000"])
        if c.get("cert_kind") != "UNBOUNDED_NO_MATE_PROOF":
            continue
        total_unm += 1
        pcert = normalize_oracle_cert_to_positional(c)
        ok, vinfo = verify_positional_nomate(pcert)
        if not ok:
            failed_cases.append({"sfen": sfen, "error": vinfo.get("error")})
        else:
            verified_positional += 1
            if pcert["stats"]["source_multi_choice_and_states"] > 0:
                multi_choice_cases.append({
                    "sfen": sfen,
                    "source_tree_nodes": pcert["stats"]["source_tree_nodes"],
                    "source_multi_choice_and_states": pcert["stats"]["source_multi_choice_and_states"],
                    "normalized_or_states": pcert["stats"]["normalized_or_states"],
                    "normalized_and_states": pcert["stats"]["normalized_and_states"],
                    "pruned_unreachable_states": pcert["stats"]["pruned_unreachable_states"],
                    "edges_checked": vinfo["edges_checked"],
                })

    summary = {
        "total_unbounded_nomate_checked": total_unm,
        "verified_positional_nomate": verified_positional,
        "multi_choice_regression_count": len(multi_choice_cases),
        "failed_count": len(failed_cases),
        "failed_cases": failed_cases,
        "multi_choice_cases": multi_choice_cases,
    }
    out_path = ROOT_DIR / "results" / "cert_normalizer_g5.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as fh:
        json.dump(summary, fh, indent=2, ensure_ascii=False)
    return summary


def main():
    parser = argparse.ArgumentParser(description="oracle.cert.v1 -> positional.nomate.v1 normalizer & verifier")
    parser.add_argument("--normalize", help="Input oracle.cert.v1 JSON path")
    parser.add_argument("--out", help="Output positional.nomate.v1 JSON path")
    parser.add_argument("--verify", help="Verify an existing positional.nomate.v1 JSON path")
    parser.add_argument("--test-adversarial", action="store_true", help="Run adversarial normalizer/verifier tests")
    parser.add_argument("--test-g5", action="store_true", help="Run G5 23-case regression normalization suite")
    parser.add_argument("--oracle-bin", default=str(ROOT_DIR / "tsume_oracle"))
    args = parser.parse_args()

    oracle_bin = Path(args.oracle_bin)
    rc = 0

    if args.test_adversarial:
        p, f, notes = run_adversarial_tests(oracle_bin)
        print(f"Positional Normalizer Adversarial Tests: {p}/{p+f} PASS")
        for n in notes:
            print(" ", n)
        if f > 0:
            rc = 1

    if args.test_g5:
        summary = run_g5_regression(oracle_bin)
        print(
            f"G5 Regression Normalization: {summary['verified_positional_nomate']}/{summary['total_unbounded_nomate_checked']} "
            f"UNBOUNDED_NO_MATE normalized & verified "
            f"(multi-choice AND cases: {summary['multi_choice_regression_count']}, failures: {summary['failed_count']})"
        )
        if summary["failed_count"] > 0 or summary["multi_choice_regression_count"] != 23:
            rc = 1

    if args.normalize:
        with open(args.normalize, "r", encoding="utf-8") as fh:
            cert = json.load(fh)
        pcert = normalize_oracle_cert_to_positional(cert)
        ok, info = verify_positional_nomate(pcert)
        if not ok:
            print(json.dumps({"valid": False, **info}, ensure_ascii=False))
            sys.exit(1)
        if args.out:
            with open(args.out, "w", encoding="utf-8") as fh:
                json.dump(pcert, fh, indent=2, ensure_ascii=False)
        else:
            print(json.dumps(pcert, indent=2, ensure_ascii=False))

    if args.verify:
        with open(args.verify, "r", encoding="utf-8") as fh:
            pcert = json.load(fh)
        ok, info = verify_positional_nomate(pcert)
        print(json.dumps({"valid": ok, **info}, ensure_ascii=False))
        if not ok:
            rc = 1

    sys.exit(rc)


if __name__ == "__main__":
    main()
