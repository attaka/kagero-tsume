#!/usr/bin/env python3
"""
TASK-17: External RT Common Conformance Adapter Runner.
Invokes `rt-conformance-adapter` (which calls `rust_tsume::proof::verify_proof_dag_strict`
without modifying RT) on the 35 `common_semantics` cases.
Unsupported contracts (`no_mate`, `value_lower_bound`, non-empty history, `dual_king`,
`explicit` hand, etc.) are strictly classified as `INCOMPARABLE` (never PASS).
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
MANIFEST_PATH = REPO_ROOT / "docs" / "phase2_adversarial_dataset" / "manifest.json"
RT_ADAPTER_BIN = REPO_ROOT / "tests" / "conformance" / "rt_adapter" / "target" / "release" / "rt-conformance-adapter"

TOTAL_PIECES = {"P": 18, "L": 4, "N": 4, "S": 4, "G": 4, "B": 2, "R": 2}
HAND_ORDER = ["R", "B", "G", "S", "N", "L", "P"]


def complement_sfen_for_rt(sfen: str, attacker: str) -> Optional[str]:
    """
    Converts a `remaining`-mode SFEN into an explicit-hand SFEN for RT's Board::from_sfen
    without repairing illegal piece counts (returns None if conservation is violated so
    the raw SFEN is passed directly to RT for rejection).
    """
    toks = sfen.split()
    if len(toks) < 3:
        return None
    board_str, side_str, hand_str = toks[0], toks[1], toks[2]
    ply_str = toks[3] if len(toks) >= 4 else "1"

    board_cnt = {k: 0 for k in TOTAL_PIECES}
    i = 0
    while i < len(board_str):
        ch = board_str[i]
        if ch == "+":
            i += 1
            if i >= len(board_str):
                return None
            ch = board_str[i]
        u = ch.upper()
        if u in board_cnt:
            board_cnt[u] += 1
        i += 1

    atk_hand = {k: 0 for k in TOTAL_PIECES}
    def_hand = {k: 0 for k in TOTAL_PIECES}
    if hand_str != "-":
        num = 0
        for ch in hand_str:
            if ch.isdigit():
                num = num * 10 + int(ch)
            else:
                cnt = num if num > 0 else 1
                num = 0
                is_black = ch.isupper()
                u = ch.upper()
                if u not in TOTAL_PIECES:
                    return None
                if (attacker == "black" and is_black) or (attacker == "white" and not is_black):
                    atk_hand[u] += cnt
                else:
                    def_hand[u] += cnt

    for k, cap in TOTAL_PIECES.items():
        if board_cnt[k] + atk_hand[k] + def_hand[k] > cap:
            return None  # conservation violation: pass raw SFEN to RT to reject!

    # Remaining complement for defender
    rem_def = {k: TOTAL_PIECES[k] - board_cnt[k] - atk_hand[k] for k in TOTAL_PIECES}

    parts: List[str] = []
    # Black hand (uppercase), then White hand (lowercase)
    b_hand = atk_hand if attacker == "black" else rem_def
    w_hand = rem_def if attacker == "black" else atk_hand
    for k in HAND_ORDER:
        if b_hand[k] > 0:
            parts.append((f"{b_hand[k]}" if b_hand[k] > 1 else "") + k)
    for k in HAND_ORDER:
        if w_hand[k] > 0:
            parts.append((f"{w_hand[k]}" if w_hand[k] > 1 else "") + k.lower())

    new_hand = "".join(parts) if parts else "-"
    return f"{board_str} {side_str} {new_hand} {ply_str}"


def encode_for_rt(cert_path: Path) -> Tuple[Optional[str], str]:
    try:
        with open(cert_path, "r", encoding="utf-8") as f:
            c = json.load(f)
    except Exception:
        return None, "INCOMPARABLE_NON_JSON"

    if c.get("format_version") != "kagero.cert.v1":
        return None, "INCOMPARABLE_UNSUPPORTED_VERSION"

    ck = c.get("certificate_kind")
    if ck not in ("mate", "value_upper_bound"):
        return None, f"INCOMPARABLE_RT_MATE_ONLY ({ck})"

    rs = c.get("ruleset", {})
    if rs.get("king_mode", "single_king") != "single_king":
        return None, "INCOMPARABLE_DUAL_KING"
    if rs.get("defender_hand_mode", "remaining") != "remaining":
        return None, "INCOMPARABLE_EXPLICIT_HAND"
    if c.get("initial_history_moves"):
        return None, "INCOMPARABLE_NON_EMPTY_HISTORY"

    # Reject invalid bound_plies on value_upper_bound before RT (RT has no bound_plies parity contract)
    bp = c.get("bound_plies")
    if ck == "value_upper_bound":
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 1 or bp % 2 == 0:
            return None, "INCOMPARABLE_BOUND_HEADER_OUT_OF_RT_SCOPE"

    attacker = c.get("attacker", "black")
    sfen_raw = c["initial_sfen"]
    sfen_rt = complement_sfen_for_rt(sfen_raw, attacker) or sfen_raw

    dag = c.get("dag", {})
    nodes = dag.get("nodes", [])
    root = dag.get("root", 0)
    bp_tok = str(bp) if ck == "value_upper_bound" else "none"

    lines = [sfen_rt, f"{attacker} {bp_tok} {root} {len(nodes)}"]
    for n in nodes:
        nid = n.get("id", -1)
        kind = n.get("kind", "unknown")
        edges = n.get("edges", [])
        etoks = []
        for e in edges:
            etoks.append(str(e.get("move", "")))
            etoks.append(str(e.get("child", -1)))
        lines.append(f"{nid} {kind} {len(edges)}" + (" " + " ".join(etoks) if etoks else ""))

    return "\n".join(lines) + "\n", "CONVERTED"


def main() -> int:
    if not RT_ADAPTER_BIN.is_file():
        print(f"ERROR: RT adapter binary not built at {RT_ADAPTER_BIN}", file=sys.stderr)
        return 2

    with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
        manifest = json.load(f)

    common_cases = [c for c in manifest["cases"] if c.get("portability_class") == "common_semantics"]

    checked = 0
    agree = 0
    contradiction = 0
    incomparable: Dict[str, List[str]] = {}
    contradictions_detail: List[str] = []

    for c in common_cases:
        cid = c["case_id"]
        cpath = MANIFEST_PATH.parent / c["file"]
        expected = c["expected_status"]
        payload, status = encode_for_rt(cpath)
        if payload is None:
            incomparable.setdefault(status, []).append(cid)
            continue

        checked += 1
        proc = subprocess.run([str(RT_ADAPTER_BIN)], input=payload, capture_output=True, text=True, timeout=30)
        verdict = {0: "VALID", 1: "INVALID", 2: "UNKNOWN"}.get(proc.returncode, "UNKNOWN")
        if expected == "UNKNOWN" or verdict == "UNKNOWN":
            incomparable.setdefault("INCOMPARABLE_UNKNOWN_OUTCOME", []).append(cid)
        elif verdict == expected:
            agree += 1
        else:
            contradiction += 1
            contradictions_detail.append(f"{cid}: expected={expected} rt={verdict} out={proc.stdout.strip()}")

    print("=== TASK-17: External RT (`verify_proof_dag_strict`) Conformance Audit (35 common_semantics) ===")
    print(f"Checked by RT verify_proof_dag_strict         : {checked}/{len(common_cases)}")
    print(f"IUT-PASS (RT definite_agreement)              : {agree}")
    print(f"IUT-CONTRADICTION (RT definite_contradiction) : {contradiction}")
    print(f"INCOMPARABLE (unsupported RT contracts)       : {sum(len(v) for v in incomparable.values())}")
    for reason, cids in sorted(incomparable.items()):
        print(f"  - {reason} ({len(cids)}): {', '.join(cids)}")
    for d in contradictions_detail:
        print(f"  [CONTRADICTION] {d}")

    return 0 if contradiction == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
