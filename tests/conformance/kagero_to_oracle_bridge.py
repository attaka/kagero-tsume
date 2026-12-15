#!/usr/bin/env python3
"""
TASK-16: Thin Zero-Repair Bridge from `kagero.cert.v1` to GMN-02 `oracle.cert.v1`.

Strict Governance Rules:
  1. ZERO proof completion (never add missing branches or infer missing moves).
  2. ZERO defect repair (never fix malformed headers, invalid moves, or cycles).
  3. ZERO semantic mutation (never drop fields whose violation would be hidden by oracle.cert.v1).
  4. Explicit classification of every non-convertible case as `INCOMPARABLE` with a typed reason.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ORACLE_DIR = Path("/Users/ataka/kagero-tsume-oracle/oracle/verifier")
sys.path.insert(0, str(ORACLE_DIR))
import cert_checker  # type: ignore  # GMN-02 independent zero-trust checker

REPO_ROOT = Path(__file__).resolve().parents[2]
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
NATIVE_MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "native_direct" / "native_manifest.json"

MAX_UNFOLDED_NODES = 5000

KIND_MAP = {
    "mate": "MATE_PROOF",
    "value_upper_bound": "MATE_PROOF",
    "no_mate": "UNBOUNDED_NO_MATE_PROOF",
    "value_lower_bound": "BOUNDED_NO_MATE_PROOF",
}

EXPECTED_CLAIM = {
    "mate": "forced_mate",
    "no_mate": "unbounded_no_mate",
    "value_upper_bound": "mate_upper_bound",
    "value_lower_bound": "mate_lower_bound",
}


def bridge_kagero_to_oracle(cert_path: Path) -> Tuple[Optional[Dict[str, Any]], str]:
    """
    Returns (oracle_cert_dict, "CONVERTED") or (None, "UNCONVERTIBLE_<REASON>").
    """
    try:
        with open(cert_path, "r", encoding="utf-8") as f:
            c = json.load(f)
    except Exception:
        return None, "UNCONVERTIBLE_NON_JSON"

    if not isinstance(c, dict):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"

    if c.get("format_version") != "kagero.cert.v1":
        return None, "UNCONVERTIBLE_UNSUPPORTED_VERSION"

    ck = c.get("certificate_kind")
    if ck not in KIND_MAP:
        return None, "UNCONVERTIBLE_UNSUPPORTED_KIND"

    # Never hide claim/certificate_kind mismatch (oracle.cert.v1 has no separate claim field)
    if c.get("claim") != EXPECTED_CLAIM[ck]:
        return None, "UNCONVERTIBLE_CLAIM_FIELD_MISMATCH_UNREPRESENTABLE"

    rs = c.get("ruleset", {})
    if not isinstance(rs, dict):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
    if rs.get("king_mode", "single_king") != "single_king":
        return None, "UNCONVERTIBLE_DUAL_KING_UNSUPPORTED_BY_ORACLE_V1"
    if rs.get("defender_hand_mode", "remaining") != "remaining":
        return None, "UNCONVERTIBLE_EXPLICIT_HAND_UNSUPPORTED"
    if c.get("attacker", "black") != "black":
        return None, "UNCONVERTIBLE_WHITE_ATTACKER_UNSUPPORTED_BY_ORACLE_V1"

    bp = c.get("bound_plies")
    if ck in ("value_upper_bound", "value_lower_bound"):
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 0 or bp > 0xFFFFFFFE:
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"
        if ck == "value_upper_bound" and (bp % 2 == 0 or bp > 0xFFFFFFFD):
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"
    else:
        if bp is not None:
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"

    dag = c.get("dag")
    if not isinstance(dag, dict) or not isinstance(dag.get("nodes"), list):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"

    nodes_list = dag["nodes"]
    by_id: Dict[int, Dict[str, Any]] = {}
    for idx, n in enumerate(nodes_list):
        if not isinstance(n, dict) or n.get("id") != idx:
            return None, "UNCONVERTIBLE_NON_CANONICAL_OR_DUP_NODE_ID"
        by_id[idx] = n

    root_id = dag.get("root")
    if not isinstance(root_id, int) or root_id not in by_id:
        return None, "UNCONVERTIBLE_ROOT_OUT_OF_RANGE"

    # Detect cycles and compute exact max depth without repairing or pruning anything
    visiting: set[int] = set()
    memo_depth: Dict[int, int] = {}

    def compute_max_depth(nid: int) -> Tuple[Optional[int], str]:
        if nid not in by_id:
            return None, "UNCONVERTIBLE_NODE_ID_OUT_OF_RANGE"
        if nid in visiting:
            return None, "UNCONVERTIBLE_CYCLIC_DAG"
        if nid in memo_depth:
            return memo_depth[nid], "OK"
        visiting.add(nid)
        edges = by_id[nid].get("edges", [])
        if not isinstance(edges, list):
            return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
        mx = 0
        for e in edges:
            if not isinstance(e, dict) or not isinstance(e.get("child"), int):
                return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
            cd, err = compute_max_depth(e["child"])
            if cd is None:
                return None, err
            if cd + 1 > mx:
                mx = cd + 1
        visiting.remove(nid)
        memo_depth[nid] = mx
        return mx, "OK"

    max_depth, err = compute_max_depth(root_id)
    if max_depth is None:
        return None, err

    # Unreachable nodes would be silently dropped by tree unfolding -> refuse to hide defect!
    if len(memo_depth) != len(by_id):
        return None, "UNCONVERTIBLE_UNREACHABLE_NODES_UNREPRESENTABLE"

    # Determine oracle max_plies strictly without fabricating bounds
    if ck in ("value_upper_bound", "value_lower_bound"):
        max_plies = int(bp)
    else:
        max_plies = max_depth

    node_counter = [0]

    def unfold(nid: int, plies_left: int) -> Tuple[Optional[Dict[str, Any]], str]:
        node_counter[0] += 1
        if node_counter[0] > MAX_UNFOLDED_NODES:
            return None, "UNCONVERTIBLE_NODE_EXPLOSION"

        n = by_id[nid]
        k = n.get("kind")
        edges = n.get("edges", [])

        if k == "mated":
            return {"kind": "MATED", "plies_left": plies_left}, "OK"
        if k == "no_checks":
            return {"kind": "NO_CHECKS", "plies_left": plies_left}, "OK"
        if k == "repetition":
            return {"kind": "REPETITION", "plies_left": plies_left}, "OK"
        if k == "bound_exhausted":
            return {"kind": "BOUND_EXHAUSTED", "plies_left": plies_left}, "OK"

        if k in ("attack_or", "defend_choice"):
            if len(edges) != 1:
                return None, "UNCONVERTIBLE_MALFORMED_SINGLE_EDGE_NODE"
            ch, e2 = unfold(edges[0]["child"], plies_left - 1)
            if ch is None:
                return None, e2
            okind = "OR_CHOICE" if k == "attack_or" else "AND_CHOICE"
            return {"kind": okind, "plies_left": plies_left, "move": edges[0]["move"], "child": ch}, "OK"

        if k in ("defend_and", "attack_all"):
            branches = []
            for e in edges:
                ch, e2 = unfold(e["child"], plies_left - 1)
                if ch is None:
                    return None, e2
                branches.append({"move": e["move"], "child": ch})
            okind = "AND_ALL" if k == "defend_and" else "OR_ALL"
            return {"kind": okind, "plies_left": plies_left, "branches": branches}, "OK"

        return None, "UNCONVERTIBLE_UNKNOWN_NODE_KIND"

    root_tree, uerr = unfold(root_id, max_plies)
    if root_tree is None:
        return None, uerr

    oracle_cert = {
        "schema": "oracle.cert.v1",
        "cert_kind": KIND_MAP[ck],
        "initial_sfen": c["initial_sfen"],
        "prefix_moves": c.get("initial_history_moves", []),
        "max_plies": max_plies,
        "claimed_shortest_guaranteed": False,
        "policy": {
            "white_hand": "remaining",
            "def_uchifuzume": "forbid",
            "history_contract": rs.get("history_contract", "contract_b"),
            "rep_threshold": 2,
            "rep_key": "exact",
            "terminal_order": "rep_first",
        },
        "root": root_tree,
    }
    return oracle_cert, "CONVERTED"


def run_bridge_audit() -> int:
    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    common_cases = [c for c in manifest["cases"] if c.get("portability_class") == "common_semantics"]

    converted = 0
    unconvertible: Dict[str, List[str]] = {}
    agree = 0
    contradiction = 0
    contradictions_detail: List[str] = []

    for c in common_cases:
        cid = c["case_id"]
        cpath = MANIFEST_PATH.parent / c["file"]
        expected = c["expected_status"]
        ocert, status = bridge_kagero_to_oracle(cpath)
        if ocert is None:
            unconvertible.setdefault(status, []).append(cid)
            continue
        converted += 1
        ok, info = cert_checker.verify_certificate(ocert)
        got = "VALID" if ok else "INVALID"
        if expected == "UNKNOWN":
            unconvertible.setdefault("INCOMPARABLE_EXPECTED_UNKNOWN", []).append(cid)
        elif got == expected:
            agree += 1
        else:
            contradiction += 1
            contradictions_detail.append(f"{cid}: expected={expected} oracle={got} info={info.get('error', '')}")

    print(f"=== TASK-16: kagero.cert.v1 -> oracle.cert.v1 Bridge Audit (35 common_semantics) ===")
    print(f"Converted & checked by GMN-02 cert_checker.py : {converted}/{len(common_cases)}")
    print(f"ORACLE-AGREE (definite_agreement)             : {agree}")
    print(f"ORACLE-CONTRADICTION (definite_contradiction) : {contradiction}")
    print(f"INCOMPARABLE (explicitly unconvertible)       : {sum(len(v) for v in unconvertible.values())}")
    for reason, cids in sorted(unconvertible.items()):
        print(f"  - {reason} ({len(cids)}): {', '.join(cids)}")
    for d in contradictions_detail:
        print(f"  [CONTRADICTION] {d}")

    # Also test NAT-BE-01 and NAT-BE-02 directly through GMN-02 cert_checker!
    print("\n=== Bridge Check on SatBound Distinguishers (NAT-BE-01 / NAT-BE-02) ===")
    with open(NATIVE_MANIFEST_PATH, "r", encoding="utf-8") as f:
        nm = json.load(f)
    for nc in nm["cases"]:
        if nc["case_id"] in ("NAT-01", "NAT-BE-01", "NAT-BE-02"):
            npath = NATIVE_MANIFEST_PATH.parent / nc["file"]
            ocert, status = bridge_kagero_to_oracle(npath)
            if ocert is None:
                print(f"  {nc['case_id']}: {status}")
            else:
                ok, info = cert_checker.verify_certificate(ocert)
                print(f"  {nc['case_id']}: CONVERTED -> oracle={'VALID' if ok else 'INVALID'} ({info.get('error', 'ok')})")

    return 0 if contradiction == 0 else 1


if __name__ == "__main__":
    raise SystemExit(run_bridge_audit())
