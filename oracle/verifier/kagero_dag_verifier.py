#!/usr/bin/env python3
"""
100% Independent Zero-Trust `kagero.cert.v1` DAG & Bound-Composition Verifier.

Built strictly on `independent_shogi.py` (zero dependency on Kagero C++ `src/proof/verifier.cpp`).
Implements:
  - TASK-19: SatBound Option 1 formal ruling (`9dd7799`: `BOUND_EXHAUSTED` requires `¬IsMated`,
             `Finite(k) ⇔ L*(P) >= k + 1`, root threshold `proven_lb(root) >= Finite(bound_plies)`).
  - TASK-20: Independent Stage 2C `mate` & `value_upper_bound` DAG verification
             (exact state key, full legal evasion coverage, acyclic DAG sharing, history revisit guard).
  - TASK-21: Stage 2D pre-implementation `value_lower_bound` DAG verification &
             Upper/Lower Bound Composition (`verify_shortest_composition`) with strict
             contract matching, contradiction rejection, and Shortest vs Sakui separation.
"""

from __future__ import annotations

import json
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, List, Optional, Set, Tuple

VERIFIER_DIR = Path(__file__).resolve().parent
if str(VERIFIER_DIR) not in sys.path:
    sys.path.insert(0, str(VERIFIER_DIR))

import independent_shogi as shogi  # type: ignore

MAX_FINITE = 0xFFFFFFFE  # UINT32_MAX - 1
ALLOWED_ROOT_FIELDS = {
    "format_version",
    "certificate_kind",
    "ruleset",
    "initial_sfen",
    "initial_history_moves",
    "attacker",
    "bound_plies",
    "claim",
    "claim_scope",
    "dag",
}
ALLOWED_RULESET_FIELDS = {
    "king_mode",
    "defender_hand_mode",
    "history_contract",
    "mudaai_mode",
    "uchifuzume",
}
EXPECTED_CLAIM = {
    "mate": "forced_mate",
    "no_mate": "unbounded_no_mate",
    "value_upper_bound": "mate_upper_bound",
    "value_lower_bound": "mate_lower_bound",
}


@dataclass(frozen=True)
class SatBound:
    """Option 1 SatBound: Infinite | Finite(0..MAX_FINITE)."""
    is_inf: bool
    val: int = 0

    @staticmethod
    def infinite() -> "SatBound":
        return SatBound(True, 0)

    @staticmethod
    def finite(v: int) -> "SatBound":
        if v < 0 or v > MAX_FINITE:
            raise ValueError(f"SatBound out of range: {v}")
        return SatBound(False, v)

    def add1(self) -> Tuple["SatBound", bool]:
        if self.is_inf:
            return SatBound.infinite(), False
        if self.val >= MAX_FINITE:
            return self, True  # saturated, never promoted to Infinite
        return SatBound(False, self.val + 1), False

    @staticmethod
    def min_bound(a: "SatBound", b: "SatBound") -> "SatBound":
        if a.is_inf:
            return b
        if b.is_inf:
            return a
        return a if a.val <= b.val else b

    def ge(self, other: "SatBound") -> bool:
        if self.is_inf:
            return True
        if other.is_inf:
            return False
        return self.val >= other.val

    def to_json(self) -> Any:
        return "INF" if self.is_inf else self.val


def _fail(status: str, kind: str, msg: str, **extra: Any) -> Dict[str, Any]:
    out: Dict[str, Any] = {
        "status": status,
        "failure_kind": kind,
        "message": msg,
    }
    out.update(extra)
    return out


def verify_kagero_cert(
    cert: Any,
    scope: str = "kagero_internal",
    max_verify_nodes: int = 2_000_000,
    max_verify_edges: int = 8_000_000,
    max_verify_bytes: int = 0,
    allow_explicit_hand: bool = False,
) -> Dict[str, Any]:
    """
    Independently verify a `kagero.cert.v1` JSON object (dict or raw JSON str).
    """
    if isinstance(cert, str):
        if max_verify_bytes > 0 and len(cert.encode("utf-8")) > max_verify_bytes:
            return _fail("UNKNOWN", "VERIFY_MEMORY_LIMIT", "raw JSON exceeds max_verify_bytes")
        try:
            cert = json.loads(cert)
        except Exception as e:
            return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"JSON parse error: {e}")

    if not isinstance(cert, dict):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "root must be JSON object")

    # Step 1: format_version FIRST (4-stage evaluation order)
    fv = cert.get("format_version")
    if not isinstance(fv, str):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "missing or non-string format_version")
    if fv != "kagero.cert.v1":
        return _fail("UNKNOWN", "UNSUPPORTED_FORMAT_VERSION", f"unsupported format_version: {fv}")

    # Step 2a: unknown root fields
    unknown_root = set(cert.keys()) - ALLOWED_ROOT_FIELDS
    if unknown_root:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"unknown root fields: {sorted(unknown_root)}")

    # Step 2b: ruleset & profile check
    rs = cert.get("ruleset")
    if not isinstance(rs, dict):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "missing or non-object ruleset")
    unknown_rs = set(rs.keys()) - ALLOWED_RULESET_FIELDS
    if unknown_rs:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"unknown ruleset fields: {sorted(unknown_rs)}")

    for req_k in ("king_mode", "defender_hand_mode", "history_contract", "mudaai_mode", "uchifuzume"):
        if req_k not in rs or not isinstance(rs[req_k], str):
            return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"missing or invalid ruleset.{req_k}")

    king_mode = rs["king_mode"]
    def_hand = rs["defender_hand_mode"]
    hist_contract = rs["history_contract"]
    mudaai_mode = rs["mudaai_mode"]
    uchifuzume = rs["uchifuzume"]

    if king_mode not in ("single_king", "dual_king"):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"invalid king_mode: {king_mode}")
    if king_mode != "single_king":
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported king_mode: {king_mode}")
    if def_hand not in ("remaining", "explicit"):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"invalid defender_hand_mode: {def_hand}")
    if def_hand != "remaining" and not allow_explicit_hand:
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported defender_hand_mode: {def_hand}")
    if hist_contract != "contract_b":
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported history_contract: {hist_contract}")
    if mudaai_mode != "none_base_model":
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported mudaai_mode: {mudaai_mode}")
    if uchifuzume != "forbidden":
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported uchifuzume: {uchifuzume}")

    # Step 3: header metadata & SFEN & initial_history_moves
    ck = cert.get("certificate_kind")
    if ck not in EXPECTED_CLAIM:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"invalid certificate_kind: {ck}")
    claim = cert.get("claim")
    if claim != EXPECTED_CLAIM[ck]:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"claim mismatch: {claim} vs {ck}")

    attacker = cert.get("attacker")
    if attacker != "black":
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", f"unsupported attacker: {attacker}")

    ihm = cert.get("initial_history_moves")
    if not isinstance(ihm, list) or not all(isinstance(m, str) for m in ihm):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "invalid initial_history_moves")

    if scope == "core_v1" and len(ihm) > 0:
        return _fail("UNKNOWN", "UNSUPPORTED_PROFILE", "core_v1 forbids non-empty initial_history_moves")

    claim_scope = cert.get("claim_scope")
    if claim_scope not in ("positional_and_history", "conditional_on_initial_history"):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"invalid claim_scope: {claim_scope}")
    if len(ihm) == 0 and claim_scope != "positional_and_history":
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "empty history requires positional_and_history")
    if len(ihm) > 0 and claim_scope != "conditional_on_initial_history":
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "non-empty history requires conditional_on_initial_history")

    bp = cert.get("bound_plies")
    if ck in ("mate", "no_mate"):
        if bp is not None:
            return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"{ck} requires bound_plies=null")
    else:
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 0 or bp > MAX_FINITE:
            return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"bound_plies out of SatBound finite range: {bp}")
        if ck == "value_upper_bound" and bp % 2 == 0:
            return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"value_upper_bound requires odd bound_plies, got {bp}")

    sfen = cert.get("initial_sfen")
    if not isinstance(sfen, str):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "missing initial_sfen")

    # Strict lowercase turn check to match 9dd7799
    sfen_parts = sfen.strip().split()
    if len(sfen_parts) not in (3, 4) or sfen_parts[1] not in ("b", "w"):
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "invalid SFEN turn or structure")

    try:
        pos = shogi.parse_sfen_strict(sfen, def_hand)
    except Exception as e:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", f"SFEN invalid: {e}")

    if king_mode == "single_king" and pos.find_king("b") is not None:
        return _fail("INVALID", "MALFORMED_HEADER_OR_SFEN", "single_king ruleset forbids attacker king on board")

    # Replay initial_history_moves
    init_hist_keys: List[Tuple[Any, ...]] = []
    cur_pos = pos
    for mv_usi in ihm:
        init_hist_keys.append(cur_pos.exact_key())
        legal = set(shogi.legal_general_moves(cur_pos, "forbid"))
        if mv_usi not in legal:
            return _fail("INVALID", "ILLEGAL_MOVE", f"illegal move in initial_history_moves: {mv_usi}")
        cur_pos = shogi.apply_usi_unchecked(cur_pos, mv_usi)

    root_pos = cur_pos
    init_hist_set: Set[Tuple[Any, ...]] = set(init_hist_keys)

    # Step 4: DAG structural checks
    dag = cert.get("dag")
    if not isinstance(dag, dict):
        return _fail("INVALID", "MALFORMED_DAG", "missing dag object")
    root_id = dag.get("root")
    nodes_list = dag.get("nodes")
    if not isinstance(nodes_list, list) or len(nodes_list) == 0:
        return _fail("INVALID", "MALFORMED_DAG", "dag.nodes must be non-empty list")
    if len(nodes_list) > max_verify_nodes:
        return _fail("UNKNOWN", "RESOURCE_LIMIT", "node count exceeds max_verify_nodes")
    if not isinstance(root_id, int) or isinstance(root_id, bool) or root_id < 0 or root_id >= len(nodes_list):
        return _fail("INVALID", "MALFORMED_DAG", f"invalid dag.root: {root_id}")

    total_edges = 0
    for idx, n in enumerate(nodes_list):
        if not isinstance(n, dict) or n.get("id") != idx:
            return _fail("INVALID", "MALFORMED_DAG", f"non-canonical node id at index {idx}")
        edges = n.get("edges")
        if not isinstance(edges, list):
            return _fail("INVALID", "MALFORMED_DAG", f"node {idx} missing edges array")
        total_edges += len(edges)
        if total_edges > max_verify_edges:
            return _fail("UNKNOWN", "RESOURCE_LIMIT", "edge count exceeds max_verify_edges")
        for e in edges:
            if not isinstance(e, dict) or not isinstance(e.get("move"), str):
                return _fail("INVALID", "MALFORMED_DAG", f"malformed edge at node {idx}")
            cid = e.get("child")
            if not isinstance(cid, int) or isinstance(cid, bool) or cid < 0 or cid >= len(nodes_list):
                return _fail("INVALID", "MALFORMED_DAG", f"edge child out of range at node {idx}: {cid}")

    # Reachability check from root
    visited_reach: Set[int] = set()
    stack = [root_id]
    while stack:
        u = stack.pop()
        if u in visited_reach:
            continue
        visited_reach.add(u)
        for e in nodes_list[u]["edges"]:
            stack.append(e["child"])
    if len(visited_reach) != len(nodes_list):
        return _fail("INVALID", "UNREACHABLE_NODE", f"unreachable nodes exist: {len(nodes_list) - len(visited_reach)}")

    if ck in ("mate", "value_upper_bound"):
        return _verify_mate_dag(nodes_list, root_id, root_pos, init_hist_set, ck, bp)
    elif ck == "value_lower_bound":
        return _verify_lb_dag(nodes_list, root_id, root_pos, init_hist_set, bp)
    else:
        return _verify_nomate_dag(nodes_list, root_id, root_pos, init_hist_set)


def _verify_mate_dag(
    nodes: List[Dict[str, Any]],
    root_id: int,
    root_pos: shogi.PyPosition,
    init_hist_set: Set[Tuple[Any, ...]],
    ck: str,
    bound_plies: Optional[int],
) -> Dict[str, Any]:
    node_key: Dict[int, Tuple[Any, ...]] = {}
    memo_ub: Dict[int, int] = {}
    in_stack: Set[int] = set()
    path_keys: Set[Tuple[Any, ...]] = set(init_hist_set)
    shared_hits = 0
    verified_edges = 0

    def dfs(u: int, pos: shogi.PyPosition) -> Tuple[Optional[int], Optional[Dict[str, Any]]]:
        nonlocal shared_hits, verified_edges
        k = pos.exact_key()
        if k in path_keys:
            return None, _fail("INVALID", "HISTORY_REVISIT", f"mate DAG revisits ancestor state at node {u}")
        if u in in_stack:
            return None, _fail("INVALID", "DAG_CYCLE", f"cycle detected at node {u}")
        if u in memo_ub:
            if node_key[u] != k:
                return None, _fail("INVALID", "STATE_MISMATCH", f"DAG node {u} shared across distinct ExactBoardKeys")
            shared_hits += 1
            return memo_ub[u], None

        node_key[u] = k
        n = nodes[u]
        nkind = n.get("kind")
        edges = n["edges"]

        if nkind not in ("attack_or", "defend_and", "mated"):
            return None, _fail("INVALID", "FORBIDDEN_NODE_KIND", f"node {u} has forbidden kind '{nkind}' in {ck}")

        in_stack.add(u)
        path_keys.add(k)

        try:
            if nkind == "mated":
                if len(edges) != 0:
                    return None, _fail("INVALID", "INVALID_TERMINAL", f"mated node {u} must have 0 edges")
                if pos.side != "w" or not shogi.in_check(pos, "w"):
                    return None, _fail("INVALID", "INVALID_TERMINAL", f"mated node {u} not in defender check")
                evasions = shogi.legal_tsume_evasions(pos, "forbid")
                if len(evasions) != 0:
                    return None, _fail("INVALID", "INVALID_TERMINAL", f"mated node {u} has {len(evasions)} legal evasions")
                memo_ub[u] = 0
                return 0, None

            if nkind == "attack_or":
                if pos.side != "b":
                    return None, _fail("INVALID", "TURN_MISMATCH", f"attack_or node {u} at white turn")
                if len(edges) != 1:
                    return None, _fail("INVALID", "MALFORMED_DAG", f"attack_or node {u} must have 1 edge, got {len(edges)}")
                checks = set(shogi.legal_tsume_checks(pos, "forbid"))
                mv = edges[0]["move"]
                if mv not in checks:
                    return None, _fail("INVALID", "ILLEGAL_MOVE", f"attack_or node {u} move '{mv}' is not a legal check")
                verified_edges += 1
                nxt = shogi.apply_usi_unchecked(pos, mv)
                cub, err = dfs(edges[0]["child"], nxt)
                if err is not None:
                    return None, err
                assert cub is not None
                memo_ub[u] = cub + 1
                return cub + 1, None

            # defend_and
            if pos.side != "w" or not shogi.in_check(pos, "w"):
                return None, _fail("INVALID", "TURN_MISMATCH", f"defend_and node {u} not in defender check")
            evasions = set(shogi.legal_tsume_evasions(pos, "forbid"))
            if len(evasions) == 0:
                return None, _fail("INVALID", "INVALID_TERMINAL", f"defend_and node {u} has 0 evasions (should be mated)")
            seen_moves: Set[str] = set()
            max_cub = -1
            for e in edges:
                mv = e["move"]
                if mv in seen_moves:
                    return None, _fail("INVALID", "DUPLICATE_BRANCH", f"duplicate evasion '{mv}' at node {u}")
                if mv not in evasions:
                    return None, _fail("INVALID", "ILLEGAL_MOVE", f"illegal evasion '{mv}' at node {u}")
                seen_moves.add(mv)
                verified_edges += 1
                nxt = shogi.apply_usi_unchecked(pos, mv)
                cub, err = dfs(e["child"], nxt)
                if err is not None:
                    return None, err
                assert cub is not None
                if cub > max_cub:
                    max_cub = cub
            if seen_moves != evasions:
                missing = sorted(evasions - seen_moves)
                return None, _fail("INVALID", "MISSING_BRANCH", f"defend_and node {u} missing evasions: {missing[:5]}")
            memo_ub[u] = max_cub + 1
            return max_cub + 1, None
        finally:
            in_stack.remove(u)
            path_keys.remove(k)

    root_ub, err = dfs(root_id, root_pos)
    if err is not None:
        return err
    assert root_ub is not None
    if ck == "value_upper_bound" and bound_plies is not None and root_ub > bound_plies:
        return _fail("INVALID", "BOUND_VIOLATION", f"proven upper bound {root_ub} exceeds bound_plies {bound_plies}")

    return {
        "status": "VALID",
        "failure_kind": "NONE",
        "message": "ok",
        "proven_upper_bound": root_ub,
        "proven_lower_bound": None,
        "verified_nodes": len(memo_ub),
        "verified_edges": verified_edges,
        "dag_shared_nodes": shared_hits,
        "path_dependent_nodes": 0,
    }


def _verify_lb_dag(
    nodes: List[Dict[str, Any]],
    root_id: int,
    root_pos: shogi.PyPosition,
    init_hist_set: Set[Tuple[Any, ...]],
    bound_plies: Optional[int],
) -> Dict[str, Any]:
    node_key: Dict[int, Tuple[Any, ...]] = {}
    memo_res: Dict[int, Tuple[SatBound, bool]] = {}
    in_stack: Set[int] = set()
    path_keys: Set[Tuple[Any, ...]] = set(init_hist_set)
    shared_hits = 0
    verified_edges = 0
    pdep_count = 0

    def dfs(u: int, pos: shogi.PyPosition) -> Tuple[Optional[SatBound], bool, Optional[Dict[str, Any]]]:
        nonlocal shared_hits, verified_edges, pdep_count
        k = pos.exact_key()
        if u in in_stack:
            return None, False, _fail("INVALID", "DAG_CYCLE", f"cycle detected in value_lower_bound at node {u}")

        n = nodes[u]
        nkind = n.get("kind")
        edges = n["edges"]

        if u in memo_res:
            if node_key[u] != k:
                return None, False, _fail("INVALID", "STATE_MISMATCH", f"DAG node {u} shared across distinct ExactBoardKeys")
            prev_lb, prev_dep = memo_res[u]
            if prev_dep:
                return None, False, _fail("INVALID", "UNSAFE_PATH_DEP_SHARING", f"path-dependent node {u} (Dep!=empty) shared across paths")
            shared_hits += 1
            return prev_lb, False, None

        node_key[u] = k
        if nkind not in ("attack_all", "defend_choice", "no_checks", "repetition", "bound_exhausted"):
            return None, False, _fail("INVALID", "FORBIDDEN_NODE_KIND", f"node {u} has forbidden kind '{nkind}' in value_lower_bound")

        if nkind == "repetition":
            if len(edges) != 0:
                return None, False, _fail("INVALID", "INVALID_TERMINAL", f"repetition node {u} must have 0 edges")
            if k not in path_keys:
                return None, False, _fail("INVALID", "INVALID_TERMINAL", f"repetition node {u} has no matching ancestor in path")
            pdep_count += 1
            memo_res[u] = (SatBound.infinite(), True)
            return SatBound.infinite(), True, None

        if nkind == "bound_exhausted":
            if len(edges) != 0:
                return None, False, _fail("INVALID", "INVALID_TERMINAL", f"bound_exhausted node {u} must have 0 edges")
            # Option 1 formal ruling (9dd7799): BOUND_EXHAUSTED MUST verify ¬IsMated!
            if pos.side == "w" and shogi.in_check(pos, "w"):
                evasions = shogi.legal_tsume_evasions(pos, "forbid")
                if len(evasions) == 0:
                    return None, False, _fail("INVALID", "INVALID_TERMINAL", f"bound_exhausted node {u} is actually MATED (Option 1 violation)")
            memo_res[u] = (SatBound.finite(0), False)
            return SatBound.finite(0), False, None

        if nkind == "no_checks":
            if len(edges) != 0:
                return None, False, _fail("INVALID", "INVALID_TERMINAL", f"no_checks node {u} must have 0 edges")
            if pos.side != "b":
                return None, False, _fail("INVALID", "TURN_MISMATCH", f"no_checks node {u} at white turn")
            checks = shogi.legal_tsume_checks(pos, "forbid")
            if len(checks) != 0:
                return None, False, _fail("INVALID", "INVALID_TERMINAL", f"no_checks node {u} has {len(checks)} legal checks")
            memo_res[u] = (SatBound.infinite(), False)
            return SatBound.infinite(), False, None

        in_stack.add(u)
        path_keys.add(k)
        try:
            if nkind == "attack_all":
                if pos.side != "b":
                    return None, False, _fail("INVALID", "TURN_MISMATCH", f"attack_all node {u} at white turn")
                checks = set(shogi.legal_tsume_checks(pos, "forbid"))
                if len(checks) == 0:
                    return None, False, _fail("INVALID", "INVALID_TERMINAL", f"attack_all node {u} has 0 legal checks (use no_checks)")
                seen: Set[str] = set()
                min_child: Optional[SatBound] = None
                any_dep = False
                for e in edges:
                    mv = e["move"]
                    if mv in seen:
                        return None, False, _fail("INVALID", "DUPLICATE_BRANCH", f"duplicate check '{mv}' at node {u}")
                    if mv not in checks:
                        return None, False, _fail("INVALID", "ILLEGAL_MOVE", f"illegal check '{mv}' at node {u}")
                    seen.add(mv)
                    verified_edges += 1
                    nxt = shogi.apply_usi_unchecked(pos, mv)
                    clb, cdep, err = dfs(e["child"], nxt)
                    if err is not None:
                        return None, False, err
                    assert clb is not None
                    min_child = clb if min_child is None else SatBound.min_bound(min_child, clb)
                    any_dep = any_dep or cdep
                if seen != checks:
                    missing = sorted(checks - seen)
                    return None, False, _fail("INVALID", "MISSING_BRANCH", f"attack_all node {u} missing checks: {missing[:5]}")
                assert min_child is not None
                res_lb, _ = min_child.add1()
                if any_dep:
                    pdep_count += 1
                memo_res[u] = (res_lb, any_dep)
                return res_lb, any_dep, None

            # defend_choice
            if pos.side != "w" or not shogi.in_check(pos, "w"):
                return None, False, _fail("INVALID", "TURN_MISMATCH", f"defend_choice node {u} not in defender check")
            if len(edges) != 1:
                return None, False, _fail("INVALID", "MALFORMED_DAG", f"defend_choice node {u} must have 1 edge, got {len(edges)}")
            evasions = set(shogi.legal_tsume_evasions(pos, "forbid"))
            mv = edges[0]["move"]
            if mv not in evasions:
                return None, False, _fail("INVALID", "ILLEGAL_MOVE", f"defend_choice node {u} move '{mv}' is not a legal evasion")
            verified_edges += 1
            nxt = shogi.apply_usi_unchecked(pos, mv)
            clb, cdep, err = dfs(edges[0]["child"], nxt)
            if err is not None:
                return None, False, err
            assert clb is not None
            res_lb, _ = clb.add1()
            if cdep:
                pdep_count += 1
            memo_res[u] = (res_lb, cdep)
            return res_lb, cdep, None
        finally:
            in_stack.remove(u)
            path_keys.remove(k)

    root_lb, _, err = dfs(root_id, root_pos)
    if err is not None:
        return err
    assert root_lb is not None
    assert bound_plies is not None
    req = SatBound.finite(bound_plies)
    if not root_lb.ge(req):
        return _fail("INVALID", "BOUND_VIOLATION", f"proven lower bound {root_lb.to_json()} < required bound_plies {bound_plies}")

    return {
        "status": "VALID",
        "failure_kind": "NONE",
        "message": "ok",
        "proven_upper_bound": None,
        "proven_lower_bound": root_lb.to_json(),
        "verified_nodes": len(memo_res),
        "verified_edges": verified_edges,
        "dag_shared_nodes": shared_hits,
        "path_dependent_nodes": pdep_count,
    }


def _verify_nomate_dag(
    nodes: List[Dict[str, Any]],
    root_id: int,
    root_pos: shogi.PyPosition,
    init_hist_set: Set[Tuple[Any, ...]],
) -> Dict[str, Any]:
    node_key: Dict[int, Tuple[Any, ...]] = {}
    verified: Set[int] = set()
    verified_edges = 0
    path_keys: Set[Tuple[Any, ...]] = set(init_hist_set)

    def dfs(u: int, pos: shogi.PyPosition) -> Optional[Dict[str, Any]]:
        nonlocal verified_edges
        k = pos.exact_key()
        if u in verified:
            if node_key[u] != k:
                return _fail("INVALID", "STATE_MISMATCH", f"no_mate node {u} shared across distinct keys")
            return None
        node_key[u] = k
        n = nodes[u]
        nkind = n.get("kind")
        edges = n["edges"]
        if nkind not in ("attack_all", "defend_choice", "no_checks", "repetition"):
            return _fail("INVALID", "FORBIDDEN_NODE_KIND", f"node {u} forbidden kind '{nkind}' in no_mate")
        if nkind == "repetition":
            if len(edges) != 0 or k not in path_keys:
                return _fail("INVALID", "INVALID_TERMINAL", f"invalid repetition leaf at node {u}")
            verified.add(u)
            return None
        if nkind == "no_checks":
            if len(edges) != 0 or pos.side != "b" or len(shogi.legal_tsume_checks(pos, "forbid")) != 0:
                return _fail("INVALID", "INVALID_TERMINAL", f"invalid no_checks leaf at node {u}")
            verified.add(u)
            return None

        verified.add(u)
        path_keys.add(k)
        try:
            if nkind == "attack_all":
                if pos.side != "b":
                    return _fail("INVALID", "TURN_MISMATCH", f"attack_all node {u} at white turn")
                checks = set(shogi.legal_tsume_checks(pos, "forbid"))
                if not checks:
                    return _fail("INVALID", "INVALID_TERMINAL", f"attack_all node {u} has 0 checks")
                seen: Set[str] = set()
                for e in edges:
                    mv = e["move"]
                    if mv in seen or mv not in checks:
                        return _fail("INVALID", "ILLEGAL_MOVE", f"bad check '{mv}' at node {u}")
                    seen.add(mv)
                    verified_edges += 1
                    err = dfs(e["child"], shogi.apply_usi_unchecked(pos, mv))
                    if err is not None:
                        return err
                if seen != checks:
                    return _fail("INVALID", "MISSING_BRANCH", f"attack_all node {u} missing checks")
                return None
            # defend_choice
            if pos.side != "w" or not shogi.in_check(pos, "w") or len(edges) != 1:
                return _fail("INVALID", "MALFORMED_DAG", f"bad defend_choice at node {u}")
            evasions = set(shogi.legal_tsume_evasions(pos, "forbid"))
            mv = edges[0]["move"]
            if mv not in evasions:
                return _fail("INVALID", "ILLEGAL_MOVE", f"illegal evasion '{mv}' at node {u}")
            verified_edges += 1
            return dfs(edges[0]["child"], shogi.apply_usi_unchecked(pos, mv))
        finally:
            path_keys.remove(k)

    err = dfs(root_id, root_pos)
    if err is not None:
        return err
    return {
        "status": "VALID",
        "failure_kind": "NONE",
        "message": "ok",
        "proven_upper_bound": None,
        "proven_lower_bound": "INF",
        "verified_nodes": len(verified),
        "verified_edges": verified_edges,
        "dag_shared_nodes": 0,
        "path_dependent_nodes": 0,
    }


def verify_shortest_composition(
    ub_cert: Dict[str, Any],
    lb_cert: Optional[Dict[str, Any]],
    scope: str = "kagero_internal",
    allow_explicit_hand: bool = False,
) -> Dict[str, Any]:
    ub_res = verify_kagero_cert(ub_cert, scope=scope, allow_explicit_hand=allow_explicit_hand)
    if ub_res["status"] != "VALID":
        return _fail("INVALID", "UB_CERT_INVALID", f"upper bound cert failed: {ub_res['failure_kind']}: {ub_res['message']}")
    if ub_cert.get("certificate_kind") not in ("mate", "value_upper_bound"):
        return _fail("INVALID", "WRONG_CERT_KIND", "ub_cert must be mate or value_upper_bound")

    ub = ub_res["proven_upper_bound"]
    assert isinstance(ub, int)

    if ub == 1:
        if lb_cert is not None:
            return _fail("INVALID", "UNNECESSARY_LB_CERT", "1-ply mate is trivially shortest; lb_cert must be null")
        return {
            "status": "VALID",
            "failure_kind": "NONE",
            "proven_shortest_plies": 1,
            "cert_grade": "SHORTEST_MATE_ONLY_NOT_SAKUI",
            "ub_result": ub_res,
            "lb_result": None,
        }

    if lb_cert is None:
        return _fail("INVALID", "MISSING_LB_CERT", f"shortest mate for ub={ub} >= 3 requires value_lower_bound cert")
    if lb_cert.get("certificate_kind") != "value_lower_bound":
        return _fail("INVALID", "WRONG_CERT_KIND", "lb_cert must be value_lower_bound")

    for field in ("initial_sfen", "initial_history_moves", "attacker", "ruleset", "claim_scope"):
        if ub_cert.get(field) != lb_cert.get(field):
            return _fail("INVALID", "CONTRACT_MISMATCH", f"ub_cert and lb_cert disagree on '{field}'")

    lb_res = verify_kagero_cert(lb_cert, scope=scope, allow_explicit_hand=allow_explicit_hand)
    if lb_res["status"] != "VALID":
        return _fail("INVALID", "LB_CERT_INVALID", f"lower bound cert failed: {lb_res['failure_kind']}: {lb_res['message']}")

    lb = lb_res["proven_lower_bound"]
    if lb == "INF" or (isinstance(lb, int) and lb >= ub):
        return _fail("INVALID", "BOUND_CONTRADICTION", f"contradictory bounds: ub={ub} vs lb={lb}")

    assert isinstance(lb, int)
    min_required_lb = ub - 2 if (ub % 2 == 1) else (ub - 1)
    if lb < min_required_lb:
        return _fail("INVALID", "INSUFFICIENT_LOWER_BOUND", f"lb={lb} insufficient to certify ub={ub} is shortest (need >= {min_required_lb})")

    return {
        "status": "VALID",
        "failure_kind": "NONE",
        "proven_shortest_plies": ub,
        "proven_lower_bound": lb,
        "cert_grade": "SHORTEST_MATE_ONLY_NOT_SAKUI",
        "ub_result": ub_res,
        "lb_result": lb_res,
    }
